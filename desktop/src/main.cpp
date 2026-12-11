// =============================================================================
//  kbm2pad (desktop) : keyboard + mouse -> virtual Xbox 360 controller.
//
//  The software-only stage of the project. It runs exactly the same
//  translation code (lib/kbm_core) as the RP2040 firmware:
//
//    firmware : USB host  -> shared_input -> InputMapper -> USB XInput device
//    desktop  : WinAPI hooks -> InputState -> InputMapper -> ViGEm virtual pad
//
//  Threads
//    main   : message loop for the low-level hooks and Raw Input
//    worker : 1 kHz tick (high resolution waitable timer), translation, ViGEm
// =============================================================================
#include <windows.h>
#include <timeapi.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <thread>

#include "app_settings.h"
#include "core_log.h"
#include "input_capture.h"
#include "input_mapper.h"
#include "input_state.h"
#include "names.h"
#include "profile_io.h"
#include "virtual_pad.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace {

std::atomic<bool> g_running{true};
DWORD g_main_thread_id = 0;
std::mutex g_console;

}  // namespace

// Logging hook for lib/kbm_core. Clears the live status line first so the
// message starts on a clean line.
void core_log(const char* fmt, ...) {
  std::lock_guard<std::mutex> lock(g_console);
  printf("\r%-110s\r", "");
  va_list ap;
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  fflush(stdout);
}

namespace {

BOOL WINAPI console_ctrl_handler(DWORD type) {
  switch (type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
      g_running.store(false);
      PostThreadMessageW(g_main_thread_id, WM_QUIT, 0, 0);
      if (type == CTRL_CLOSE_EVENT) Sleep(500);  // give main() time to clean up
      return TRUE;
    default:
      return FALSE;
  }
}

void print_status(const XInputReport& r, float sens, bool aim, int player, uint8_t layer) {
  static const struct { uint16_t bit; const char* name; } kButtons[] = {
    {XBTN::A, "A"}, {XBTN::B, "B"}, {XBTN::X, "X"}, {XBTN::Y, "Y"},
    {XBTN::LB, "LB"}, {XBTN::RB, "RB"}, {XBTN::L3, "L3"}, {XBTN::R3, "R3"},
    {XBTN::START, "Start"}, {XBTN::BACK, "Back"}, {XBTN::GUIDE, "Guide"},
    {XBTN::DPAD_UP, "Up"}, {XBTN::DPAD_DOWN, "Down"}, {XBTN::DPAD_LEFT, "Left"},
    {XBTN::DPAD_RIGHT, "Right"},
  };
  char btn[96] = "";
  for (const auto& b : kButtons) {
    if (r.buttons & b.bit) {
      strncat(btn, b.name, sizeof(btn) - strlen(btn) - 2);
      strncat(btn, " ", sizeof(btn) - strlen(btn) - 1);
    }
  }
  std::lock_guard<std::mutex> lock(g_console);
  char layer_txt[8] = "";
  if (layer > 1) snprintf(layer_txt, sizeof(layer_txt), " L%u", layer);
  printf("\r[%s] P%d LS %6d %6d  RS %6d %6d  LT %3u RT %3u  sens %.2f%s%s  %-28s",
         capture::capturing() ? "ON " : "off", player + 1, r.lx, r.ly, r.rx, r.ry, r.lt, r.rt,
         (double)sens, aim ? "" : " (aim off)", layer_txt, btn);
  fflush(stdout);
}

// -----------------------------------------------------------------------------
//  Profile hand-over: the watcher thread loads files, the worker applies them.
// -----------------------------------------------------------------------------
struct ProfileSlot {
  std::mutex m;
  std::unique_ptr<cfg::Profile> pending;

  void put(const cfg::Profile& p) {
    std::lock_guard<std::mutex> lock(m);
    pending = std::make_unique<cfg::Profile>(p);
  }
  std::unique_ptr<cfg::Profile> take() {
    std::lock_guard<std::mutex> lock(m);
    return std::move(pending);
  }
};

void print_warnings(const std::vector<std::string>& warnings) {
  const size_t max = 12;
  for (size_t i = 0; i < warnings.size() && i < max; i++) core_log("  warning: %s\n", warnings[i].c_str());
  if (warnings.size() > max) core_log("  ... and %u more\n", (unsigned)(warnings.size() - max));
}

// Reloads the active profile whenever its file changes (save in any editor).
void watch_profile(std::filesystem::path file, ProfileSlot* slot) {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::file_time_type seen = fs::last_write_time(file, ec);
  while (g_running.load()) {
    Sleep(250);
    const fs::file_time_type now = fs::last_write_time(file, ec);
    if (ec || now == seen) continue;
    Sleep(100);  // let the editor finish writing
    seen = fs::last_write_time(file, ec);
    ProfileDoc doc;
    std::vector<std::string> warnings;
    std::string err;
    if (load_profile_file(file, doc, warnings, err)) {
      slot->put(doc.p);
      core_log("Profile '%s' reloaded.\n", doc.name.c_str());
      print_warnings(warnings);
    } else {
      core_log("Profile NOT reloaded, still using the previous version:\n  %s\n", err.c_str());
    }
  }
}

// -----------------------------------------------------------------------------
//  1 kHz translation thread
// -----------------------------------------------------------------------------
void worker(InputState* state, VirtualPad* pad, const AppSettings* settings,
            const cfg::Profile* initial, ProfileSlot* slot) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
  timeBeginPeriod(1);

  HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_ALL_ACCESS);
  if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);  // pre Windows 10 1803

  LARGE_INTEGER freq, last, now;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&last);
  const LONGLONG period_100ns = 10000000LL / settings->tick_hz;

  auto mapper = std::make_unique<InputMapper>(*initial);  // ~3 KB, keep it off the stack
  InputSnapshot snap{};
  XInputReport sent{};
  bool have_sent = false;
  unsigned seen_toggles = capture::toggle_count();
  bool seen_fallback = false;
  double next_status_ms = 0;

  while (g_running.load()) {
    LARGE_INTEGER due;
    due.QuadPart = -period_100ns;  // relative
    SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
    WaitForSingleObject(timer, 5);

    QueryPerformanceCounter(&now);
    float dt = (float)(now.QuadPart - last.QuadPart) / (float)freq.QuadPart;
    if (dt > 0.02f) dt = 0.02f;  // after a stall, do not fake a huge velocity
    last = now;
    const double now_ms = (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;

    if (auto p = slot->take()) mapper->set_profile(*p);

    state->take(snap);

    // Capture toggled: start from a clean slate either way.
    const unsigned toggles = capture::toggle_count();
    if (toggles != seen_toggles) {
      seen_toggles = toggles;
      mapper->release_all();
      core_log("Capture %s\n", capture::capturing()
                                   ? "ON: keyboard and mouse now drive the controller"
                                   : "OFF: keyboard and mouse are back to normal");
    }
    const bool fb = capture::using_motion_fallback();
    if (fb != seen_fallback) {
      seen_fallback = fb;
      core_log("Mouse motion source: %s\n", fb ? "hook fallback (Raw Input blocked)" : "Raw Input");
    }

    XInputReport r;  // neutral
    if (capture::capturing()) r = mapper->update(snap, dt, (uint32_t)now_ms);

    if (!have_sent || r != sent) {
      if (pad->update(r)) {
        sent = r;
        have_sent = true;
      }
    }

    if (settings->show_status_line && now_ms >= next_status_ms) {
      next_status_ms = now_ms + 100;
      print_status(sent, mapper->sensitivity(), mapper->mouse_aim_enabled(), pad->player_index(),
                   mapper->active_layer());
    }
  }

  pad->update(XInputReport{});  // leave the pad at neutral
  if (timer) CloseHandle(timer);
  timeEndPeriod(1);
}

// Keys bound to a target in the base layer, e.g. "F8" or "PageUp / Numpad9".
std::string keys_for(const cfg::Profile& p, cfg::Target t) {
  std::string s;
  for (uint8_t i = 0; i < p.binding_count; i++) {
    const cfg::Binding& b = p.bindings[i];
    if (b.layer != 1 || b.target_count != 1 || b.targets[0] != t) continue;
    if (!s.empty()) s += " / ";
    s += names::input_name(b.input);
  }
  return s.empty() ? "(not bound)" : s;
}

// First start: settings.json, profiles/Default.json and names.txt.
void prepare_files(AppSettings& settings) {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::create_directories(paths::profiles_dir(), ec);
  std::string err;

  if (fs::exists(paths::settings_file(), ec)) {
    std::vector<std::string> warnings;
    if (!load_settings(settings, warnings, err))
      printf("settings.json could not be read, using defaults:\n  %s\n", err.c_str());
    print_warnings(warnings);
  } else if (!save_settings(settings, err)) {
    printf("Could not create settings.json: %s\n", err.c_str());
  }

  if (paths::list_profiles().empty()) {
    if (!save_profile_file(paths::profile_file("Default"), default_profile_doc(), err))
      printf("Could not create the Default profile: %s\n", err.c_str());
  }
  write_text_file(paths::profiles_dir() / L"names.txt", names_reference(), err);
}

}  // namespace

// -----------------------------------------------------------------------------
//  kbm2pad.exe [--profile NAME]
// -----------------------------------------------------------------------------
int main(int argc, char** argv) {
  g_main_thread_id = GetCurrentThreadId();
  SetConsoleTitleW(L"kbm2pad");
  SetConsoleOutputCP(CP_UTF8);

  AppSettings settings;
  prepare_files(settings);
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp(argv[i], "--profile") == 0) settings.active_profile = argv[i + 1];

  // ---- Profile ----
  ProfileDoc doc = default_profile_doc();
  std::filesystem::path profile_path = paths::profile_file(settings.active_profile);
  {
    std::error_code ec;
    if (!std::filesystem::exists(profile_path, ec)) {
      printf("Profile '%s' not found in %s\n", settings.active_profile.c_str(),
             paths::profiles_dir().u8string().c_str());
      const auto all = paths::list_profiles();
      settings.active_profile = all.empty() ? "Default" : all.front();
      profile_path = paths::profile_file(settings.active_profile);
      printf("Using '%s' instead.\n", settings.active_profile.c_str());
    }
    std::vector<std::string> warnings;
    std::string err;
    if (load_profile_file(profile_path, doc, warnings, err)) {
      print_warnings(warnings);
    } else {
      printf("Profile '%s' could not be loaded, using the built-in mapping until it is fixed:\n  %s\n",
             settings.active_profile.c_str(), err.c_str());
      doc = default_profile_doc();
    }
  }
  capture::configure(settings.capture_toggle_key, settings.block_input);

  const char* toggle = names::key_name(settings.capture_toggle_key);
  printf("kbm2pad: keyboard + mouse -> Xbox 360 controller\n");
  printf("  Profile    %s\n", profile_path.u8string().c_str());
  printf("             edit and save it: changes apply at once\n");
  printf("  %-10s toggle capture on/off\n", toggle ? toggle : "?");
  printf("  %-10s mouse aim on/off\n", keys_for(doc.p, cfg::Target::ToggleMouseAim).c_str());
  printf("  %s / %s  sensitivity +/-, %s resets\n",
         keys_for(doc.p, cfg::Target::SensUp).c_str(), keys_for(doc.p, cfg::Target::SensDown).c_str(),
         keys_for(doc.p, cfg::Target::SensReset).c_str());
  printf("  Ctrl+C     quit (or close this window)\n\n");

  VirtualPad pad;
  std::string err;
  if (!pad.connect(err)) {
    printf("ERROR: %s\n\nPress Enter to exit.", err.c_str());
    getchar();
    return 1;
  }
  printf("Virtual Xbox 360 controller connected.\n");

  InputState state;
  if (!capture::start(&state)) {
    printf("ERROR: could not install keyboard/mouse hooks.\n\nPress Enter to exit.");
    getchar();
    return 1;
  }
  SetConsoleCtrlHandler(console_ctrl_handler, TRUE);

  capture::set_capturing(settings.start_capturing);
  printf("Capture is %s. Switch to your game and press %s.\n\n",
         settings.start_capturing ? "ON" : "OFF", toggle ? toggle : "the capture key");

  ProfileSlot slot;
  std::thread translate(worker, &state, &pad, &settings, &doc.p, &slot);
  std::thread watcher(watch_profile, profile_path, &slot);

  // Low-level hooks and Raw Input are delivered through this loop. It must
  // keep running promptly: Windows drops hooks that stall for ~1 second.
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  g_running.store(false);
  translate.join();
  watcher.join();
  capture::stop();
  pad.disconnect();
  printf("\nBye.\n");
  return 0;
}
