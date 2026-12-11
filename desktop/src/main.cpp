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
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <thread>

#include "app_config.h"
#include "core_log.h"
#include "input_capture.h"
#include "input_mapper.h"
#include "input_state.h"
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

const char* key_name(uint8_t usage) {
  switch (usage) {
    case key::F12: return "F12";
    case key::F11: return "F11";
    case key::F10: return "F10";
    case key::F9: return "F9";
    case key::SCROLL_LOCK: return "Scroll Lock";
    case key::PAUSE: return "Pause";
    case key::INSERT: return "Insert";
    default: return "(see app_config.h)";
  }
}

void print_status(const XInputReport& r, float sens, bool aim, int player) {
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
  printf("\r[%s] P%d LS %6d %6d  RS %6d %6d  LT %3u RT %3u  sens %.2f%s  %-28s",
         capture::capturing() ? "ON " : "off", player + 1, r.lx, r.ly, r.rx, r.ry, r.lt, r.rt,
         (double)sens, aim ? "" : " (aim off)", btn);
  fflush(stdout);
}

// -----------------------------------------------------------------------------
//  1 kHz translation thread
// -----------------------------------------------------------------------------
void worker(InputState* state, VirtualPad* pad) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
  timeBeginPeriod(1);

  HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_ALL_ACCESS);
  if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);  // pre Windows 10 1803

  LARGE_INTEGER freq, last, now;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&last);
  const LONGLONG period_100ns = 10000000LL / app::TICK_HZ;

  InputMapper mapper;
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

    state->take(snap);

    // Capture toggled: start from a clean slate either way.
    const unsigned toggles = capture::toggle_count();
    if (toggles != seen_toggles) {
      seen_toggles = toggles;
      mapper.release_all();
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
    if (capture::capturing()) r = mapper.update(snap, dt, (uint32_t)now_ms);

    if (!have_sent || r != sent) {
      if (pad->update(r)) {
        sent = r;
        have_sent = true;
      }
    }

    if (app::SHOW_STATUS_LINE && now_ms >= next_status_ms) {
      next_status_ms = now_ms + app::STATUS_INTERVAL_MS;
      print_status(sent, mapper.sensitivity(), mapper.mouse_aim_enabled(), pad->player_index());
    }
  }

  pad->update(XInputReport{});  // leave the pad at neutral
  if (timer) CloseHandle(timer);
  timeEndPeriod(1);
}

}  // namespace

// -----------------------------------------------------------------------------
int main() {
  g_main_thread_id = GetCurrentThreadId();
  SetConsoleTitleW(L"kbm2pad");

  printf("kbm2pad: keyboard + mouse -> Xbox 360 controller\n");
  printf("  %s        toggle capture on/off\n", key_name(app::CAPTURE_TOGGLE_KEY));
  printf("  F8         mouse aim on/off\n");
  printf("  PgUp/PgDn  sensitivity +/- 10%%, End resets\n");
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

  capture::set_capturing(app::START_CAPTURING);
  printf("Capture is %s. Switch to your game and press %s.\n\n",
         app::START_CAPTURING ? "ON" : "OFF", key_name(app::CAPTURE_TOGGLE_KEY));

  std::thread translate(worker, &state, &pad);

  // Low-level hooks and Raw Input are delivered through this loop. It must
  // keep running promptly: Windows drops hooks that stall for ~1 second.
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  g_running.store(false);
  translate.join();
  capture::stop();
  pad.disconnect();
  printf("\nBye.\n");
  return 0;
}
