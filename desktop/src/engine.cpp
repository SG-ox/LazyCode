#include "engine.h"

#include <windows.h>
#include <timeapi.h>

#include <atomic>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <thread>

#include "core_log.h"
#include "input_capture.h"
#include "input_mapper.h"
#include "input_state.h"
#include "virtual_pad.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// -----------------------------------------------------------------------------
//  Log (core_log is the logging hook of lib/kbm_core)
// -----------------------------------------------------------------------------
namespace {
std::mutex g_log_mutex;
std::deque<std::string> g_log;
std::atomic<uint32_t> g_log_version{0};
std::string g_log_partial;  // text without a newline yet
constexpr size_t LOG_MAX = 500;
}  // namespace

void core_log(const char* fmt, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  OutputDebugStringA(buf);

  std::lock_guard<std::mutex> lock(g_log_mutex);
  for (const char* p = buf; *p; p++) {
    if (*p == '\r') continue;
    if (*p == '\n') {
      SYSTEMTIME t;
      GetLocalTime(&t);
      char stamp[16];
      snprintf(stamp, sizeof(stamp), "%02u:%02u:%02u  ", t.wHour, t.wMinute, t.wSecond);
      g_log.push_back(stamp + g_log_partial);
      g_log_partial.clear();
      if (g_log.size() > LOG_MAX) g_log.pop_front();
      g_log_version++;
    } else {
      g_log_partial += *p;
    }
  }
}

namespace engine {
namespace {

std::atomic<bool> g_running{false};

InputState g_state;
VirtualPad g_pad;
std::mutex g_pad_mutex;
std::string g_pad_error;
std::atomic<bool> g_pad_ok{false};

std::thread g_input_thread, g_worker_thread;
DWORD g_input_thread_id = 0;

std::atomic<uint32_t> g_tick_hz{1000};

// Posted to the input thread: capture state belongs to that thread.
constexpr UINT MSG_SET_CAPTURING = WM_APP + 1;

// Profile hand-over: GUI -> worker
std::mutex g_profile_mutex;
std::unique_ptr<cfg::Profile> g_pending_profile;

// Live status: worker -> GUI
std::mutex g_live_mutex;
Live g_live;

// -----------------------------------------------------------------------------
void input_thread(std::promise<bool> ready) {
  g_input_thread_id = GetCurrentThreadId();
  // Make sure this thread has a message queue before anyone posts to it.
  MSG msg;
  PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
  const bool ok = capture::start(&g_state);
  ready.set_value(ok);
  if (!ok) return;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (msg.hwnd == nullptr && msg.message == MSG_SET_CAPTURING) {
      capture::set_capturing(msg.wParam != 0);
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  capture::stop();
}

// -----------------------------------------------------------------------------
void worker_thread(cfg::Profile initial) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
  timeBeginPeriod(1);

  HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_ALL_ACCESS);
  if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);  // pre Windows 10 1803

  LARGE_INTEGER freq, last, now;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&last);

  auto mapper = std::make_unique<InputMapper>(initial);
  InputSnapshot snap{};
  XInputReport sent{};
  bool have_sent = false;
  unsigned seen_toggles = capture::toggle_count();
  bool seen_fallback = false;
  int8_t mouse_visible = -1;  // per capture session, see Live
  bool seen_pad = false;

  while (g_running.load()) {
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(10000000LL / g_tick_hz.load());  // relative, 100 ns units
    SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
    WaitForSingleObject(timer, 5);

    QueryPerformanceCounter(&now);
    float dt = (float)(now.QuadPart - last.QuadPart) / (float)freq.QuadPart;
    if (dt > 0.02f) dt = 0.02f;  // after a stall, do not fake a huge velocity
    last = now;
    const double now_ms = (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;

    {
      std::unique_ptr<cfg::Profile> p;
      {
        std::lock_guard<std::mutex> lock(g_profile_mutex);
        p = std::move(g_pending_profile);
      }
      if (p) mapper->set_profile(*p);
    }

    g_state.take(snap);

    // Capture toggled: start from a clean slate either way.
    const unsigned toggles = capture::toggle_count();
    if (toggles != seen_toggles) {
      seen_toggles = toggles;
      mapper->release_all();
      mouse_visible = -1;
      core_log("Capture %s\n", capture::capturing()
                                   ? "ON: keyboard and mouse now drive the controller"
                                   : "OFF: keyboard and mouse are back to normal");
    }
    const bool fb = capture::using_motion_fallback();
    if (fb != seen_fallback) seen_fallback = fb;
    // First movement after capture starts tells whether Windows' block also
    // covers Raw Input. In fallback mode Raw Input went silent, so games that
    // read it are blind to the mouse too. Otherwise they still see it.
    if (capture::capturing() && mouse_visible < 0 && (snap.mouse_dx || snap.mouse_dy)) {
      const bool hidden = fb && capture::blocking();
      mouse_visible = hidden ? 0 : 1;
      if (hidden)
        core_log("Mouse: hidden from games (motion read in the hook, Raw Input is blocked)\n");
      else if (!capture::blocking())
        core_log("Mouse: visible to games, because \"Hide input from Windows\" is off\n");
      else
        core_log("Mouse: games that read Raw Input (many shooters do) still see mouse movement. "
                 "They may switch between controller and keyboard prompts. "
                 "Windows offers no way for an app to hide it; the hardware bridge avoids this.\n");
    }

    XInputReport r;  // neutral
    if (capture::capturing()) r = mapper->update(snap, dt, (uint32_t)now_ms);

    bool pad_ok = g_pad_ok.load();
    if (pad_ok != seen_pad) {  // (re)connected: send the current state again
      seen_pad = pad_ok;
      have_sent = false;
    }
    int player = -1;
    uint8_t rl = 0, rs = 0;
    if (pad_ok) {
      std::lock_guard<std::mutex> lock(g_pad_mutex);
      if (!have_sent || r != sent) {
        if (g_pad.update(r)) {
          sent = r;
          have_sent = true;
        }
      }
      player = g_pad.player_index();
      rl = g_pad.rumble_large();
      rs = g_pad.rumble_small();
    }

    {
      std::lock_guard<std::mutex> lock(g_live_mutex);
      g_live.report = r;
      g_live.active = capture::capturing() ? mapper->active_targets() : 0;
      g_live.sensitivity = mapper->sensitivity();
      g_live.aim_enabled = mapper->mouse_aim_enabled();
      g_live.layer = mapper->active_layer();
      g_live.capturing = capture::capturing();
      g_live.motion_fallback = fb;
      g_live.mouse_visible = mouse_visible;
      g_live.pad_connected = pad_ok;
      g_live.player = player;
      g_live.rumble_large = rl;
      g_live.rumble_small = rs;
    }
  }

  if (g_pad_ok.load()) {
    std::lock_guard<std::mutex> lock(g_pad_mutex);
    g_pad.update(XInputReport{});  // leave the pad at neutral
  }
  if (timer) CloseHandle(timer);
  timeEndPeriod(1);
}

}  // namespace

// -----------------------------------------------------------------------------
bool start(const AppSettings& settings, const cfg::Profile& profile, std::string& error) {
  set_settings(settings);
  g_running.store(true);

  std::promise<bool> ready;
  std::future<bool> hooks_ok = ready.get_future();
  g_input_thread = std::thread(input_thread, std::move(ready));
  if (!hooks_ok.get()) {
    g_input_thread.join();
    g_running.store(false);
    error = "Could not install the keyboard and mouse hooks. See the log for details.";
    return false;
  }

  connect_pad();
  set_capturing(settings.start_capturing);
  g_worker_thread = std::thread(worker_thread, profile);
  return true;
}

void stop() {
  if (!g_running.exchange(false)) return;
  if (g_worker_thread.joinable()) g_worker_thread.join();
  if (g_input_thread_id) PostThreadMessageW(g_input_thread_id, WM_QUIT, 0, 0);
  if (g_input_thread.joinable()) g_input_thread.join();
  std::lock_guard<std::mutex> lock(g_pad_mutex);
  g_pad.disconnect();
  g_pad_ok.store(false);
}

bool connect_pad() {
  std::lock_guard<std::mutex> lock(g_pad_mutex);
  if (g_pad_ok.load()) return true;
  std::string err;
  if (g_pad.connect(err)) {
    g_pad_ok.store(true);
    g_pad_error.clear();
    core_log("Virtual Xbox 360 controller connected.\n");
    return true;
  }
  g_pad_error = err;
  core_log("Virtual controller not available: %s\n", err.c_str());
  return false;
}

std::string pad_error() {
  std::lock_guard<std::mutex> lock(g_pad_mutex);
  return g_pad_error;
}

void set_profile(const cfg::Profile& p) {
  auto copy = std::make_unique<cfg::Profile>(p);
  std::lock_guard<std::mutex> lock(g_profile_mutex);
  g_pending_profile = std::move(copy);
}

void set_settings(const AppSettings& s) {
  capture::configure(s.capture_toggle_key, s.block_input);
  uint32_t hz = s.tick_hz;
  g_tick_hz.store(hz < 125 ? 125 : (hz > 2000 ? 2000 : hz));
}

void set_capturing(bool on) {
  if (g_input_thread_id) PostThreadMessageW(g_input_thread_id, MSG_SET_CAPTURING, on ? 1 : 0, 0);
}

Live live() {
  std::lock_guard<std::mutex> lock(g_live_mutex);
  return g_live;
}

uint32_t log_version() { return g_log_version.load(); }

std::vector<std::string> log_lines() {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  return std::vector<std::string>(g_log.begin(), g_log.end());
}

}  // namespace engine
