#include "input_capture.h"

#include <windows.h>
#include <atomic>
#include <bitset>
#include <stdio.h>

#include "core_log.h"
#include "profile.h"
#include "scancode_map.h"

namespace {

InputState* g_state = nullptr;
HHOOK g_kb_hook = nullptr;
HHOOK g_mouse_hook = nullptr;
HWND  g_raw_wnd = nullptr;

std::atomic<bool>     g_capturing{false};
std::atomic<bool>     g_fallback{false};
std::atomic<unsigned> g_toggles{0};
std::atomic<uint8_t>  g_toggle_key{0x45};  // F12
std::atomic<bool>     g_block{true};

// Learn mode: the GUI asks for "the next key or mouse button". Keys are caught
// anywhere; mouse buttons and the wheel only inside the GUI's learn box
// (screen coordinates), so the rest of the window stays clickable.
std::atomic<bool>     g_learning{false};
std::atomic<bool>     g_learn_done{false};
std::atomic<uint16_t> g_learned{0};  // Source << 8 | code
std::atomic<long>     g_learn_l{0}, g_learn_t{0}, g_learn_r{0}, g_learn_b{0};
uint8_t g_swallow_key_up = 0;     // the learned key's release is hidden too
uint8_t g_swallow_button_up = 0;

void learn_store(cfg::Input in) {
  g_learned.store((uint16_t)(((uint16_t)in.source << 8) | in.code));
  g_learning.store(false);
  g_learn_done.store(true);
}

bool in_learn_box(POINT p) {
  return p.x >= g_learn_l.load() && p.x < g_learn_r.load() && p.y >= g_learn_t.load() &&
         p.y < g_learn_b.load();
}

// Everything below is only touched on the main thread (hooks and WM_INPUT are
// both dispatched there), so it needs no locking.
bool g_toggle_held = false;
POINT g_anchor{};                 // cursor position pinned while capturing
unsigned g_hook_moves = 0;        // since capture started
unsigned g_raw_moves = 0;         // since capture started
int g_wheel_accum = 0;            // WHEEL_DELTA remainder (high resolution wheels)

// Keys / buttons Windows currently believes are held. When capture starts
// while e.g. Shift is held, its release must still reach Windows or it would
// stay "stuck" after capture ends.
std::bitset<256> g_os_key_down;
uint8_t g_os_buttons = 0;

constexpr unsigned FALLBACK_AFTER_MOVES = 64;

// -----------------------------------------------------------------------------
LRESULT CALLBACK keyboard_proc(int code, WPARAM wp, LPARAM lp) {
  if (code != HC_ACTION) return CallNextHookEx(nullptr, code, wp, lp);
  const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);

  // Synthetic input (on-screen keyboards, remote tools, macro software) is
  // left alone so we never fight other programs or ourselves.
  if (k->flags & LLKHF_INJECTED) return CallNextHookEx(nullptr, code, wp, lp);

  const bool down = !(k->flags & LLKHF_UP);
  const uint8_t vk = (uint8_t)(k->vkCode & 0xFF);
  const uint8_t usage =
      scancode_to_hid(k->scanCode, (k->flags & LLKHF_EXTENDED) != 0, k->vkCode);

  // Learn mode comes first, so any key (even the capture key) can be learned.
  if (g_learning.load() && down && usage != 0) {
    learn_store(cfg::key_input(usage));
    g_swallow_key_up = usage;
    return 1;
  }
  if (!down && usage != 0 && usage == g_swallow_key_up) {
    g_swallow_key_up = 0;
    return 1;
  }

  // Capture toggle: handled here, never forwarded.
  if (usage != 0 && usage == g_toggle_key.load()) {
    if (down && !g_toggle_held) capture::set_capturing(!g_capturing.load());
    g_toggle_held = down;
    return 1;
  }

  if (!g_capturing.load()) {
    g_os_key_down[vk] = down;
    return CallNextHookEx(nullptr, code, wp, lp);
  }

  if (usage) g_state->set_key(usage, down);

  if (!g_block.load()) {
    g_os_key_down[vk] = down;
    return CallNextHookEx(nullptr, code, wp, lp);
  }
  if (!down && g_os_key_down[vk]) {  // release of a key held before capture
    g_os_key_down[vk] = false;
    return CallNextHookEx(nullptr, code, wp, lp);
  }
  return 1;  // hidden from Windows and the game
}

// -----------------------------------------------------------------------------
uint8_t button_mask(WPARAM msg, DWORD mouse_data, bool& down) {
  switch (msg) {
    case WM_LBUTTONDOWN: down = true;  return (uint8_t)(1u << cfg::MOUSE_LEFT);
    case WM_LBUTTONUP:   down = false; return (uint8_t)(1u << cfg::MOUSE_LEFT);
    case WM_RBUTTONDOWN: down = true;  return (uint8_t)(1u << cfg::MOUSE_RIGHT);
    case WM_RBUTTONUP:   down = false; return (uint8_t)(1u << cfg::MOUSE_RIGHT);
    case WM_MBUTTONDOWN: down = true;  return (uint8_t)(1u << cfg::MOUSE_MIDDLE);
    case WM_MBUTTONUP:   down = false; return (uint8_t)(1u << cfg::MOUSE_MIDDLE);
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
      down = (msg == WM_XBUTTONDOWN);
      return (uint8_t)(1u << (HIWORD(mouse_data) == XBUTTON1 ? cfg::MOUSE_BACK : cfg::MOUSE_FORWARD));
    default: return 0;
  }
}

LRESULT CALLBACK mouse_proc(int code, WPARAM wp, LPARAM lp) {
  if (code != HC_ACTION) return CallNextHookEx(nullptr, code, wp, lp);
  const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
  if (m->flags & LLMHF_INJECTED) return CallNextHookEx(nullptr, code, wp, lp);

  bool down = false;
  const uint8_t mask = button_mask(wp, m->mouseData, down);

  if (g_learning.load() && in_learn_box(m->pt)) {
    if (mask && down) {
      uint8_t button = 0;
      while (button < 8 && !(mask & (1u << button))) button++;
      learn_store(cfg::mouse_input(button));
      g_swallow_button_up = mask;
      return 1;
    }
    if (wp == WM_MOUSEWHEEL) {
      const short delta = (short)HIWORD(m->mouseData);
      if (delta != 0) {
        learn_store(cfg::Input{delta > 0 ? cfg::Source::WheelUp : cfg::Source::WheelDown, 0});
        return 1;
      }
    }
  }
  if (mask && !down && (g_swallow_button_up & mask)) {
    g_swallow_button_up &= (uint8_t)~mask;
    return 1;
  }

  if (!g_capturing.load()) {
    if (mask) g_os_buttons = down ? (g_os_buttons | mask) : (g_os_buttons & ~mask);
    return CallNextHookEx(nullptr, code, wp, lp);
  }

  const bool block = g_block.load();

  switch (wp) {
    case WM_MOUSEMOVE:
      if (block) {
        g_hook_moves++;
        if (g_fallback.load()) {
          // Cursor stays pinned at g_anchor (moves are blocked), so the hook's
          // target point minus the anchor is this event's motion.
          const LONG dx = m->pt.x - g_anchor.x;
          const LONG dy = m->pt.y - g_anchor.y;
          if (dx || dy) g_state->add_motion(dx, dy);
        } else if (g_raw_moves == 0 && g_hook_moves > FALLBACK_AFTER_MOVES) {
          g_fallback.store(true);  // Raw Input is silent: measure in the hook
        }
      }
      break;

    case WM_MOUSEWHEEL: {
      g_wheel_accum += (short)HIWORD(m->mouseData);
      const int detents = g_wheel_accum / WHEEL_DELTA;
      g_wheel_accum -= detents * WHEEL_DELTA;
      if (detents) g_state->add_wheel(detents);
      break;
    }

    default:
      if (mask) {
        g_state->set_mouse_button(mask, down);
        if (block && !down && (g_os_buttons & mask)) {  // held before capture
          g_os_buttons &= (uint8_t)~mask;
          return CallNextHookEx(nullptr, code, wp, lp);
        }
        if (!block) g_os_buttons = down ? (g_os_buttons | mask) : (g_os_buttons & ~mask);
      }
      break;
  }

  return block ? 1 : CallNextHookEx(nullptr, code, wp, lp);
}

// -----------------------------------------------------------------------------
LRESULT CALLBACK raw_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_INPUT) {
    RAWINPUT ri;
    UINT size = sizeof(ri);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size,
                        sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
        ri.header.dwType == RIM_TYPEMOUSE) {
      const RAWMOUSE& rm = ri.data.mouse;
      const bool relative = (rm.usFlags & MOUSE_MOVE_ABSOLUTE) == 0;
      if (relative && (rm.lLastX || rm.lLastY) && g_capturing.load()) {
        // Raw Input arrives while the hook blocks motion: prefer it. The
        // fallback flag is only ever changed during capture, so what was
        // learned in one capture session carries over to the next.
        g_raw_moves++;
        g_fallback.store(false);
        g_state->add_motion(rm.lLastX, rm.lLastY);
      }
    }
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

// -----------------------------------------------------------------------------
namespace capture {

void learn_begin() {
  g_learn_done.store(false);
  g_learning.store(true);
}

void learn_cancel() { g_learning.store(false); }

bool learning() { return g_learning.load(); }

bool learn_result(cfg::Input& out) {
  if (!g_learn_done.exchange(false)) return false;
  const uint16_t v = g_learned.load();
  out.source = (cfg::Source)(v >> 8);
  out.code = (uint8_t)(v & 0xFF);
  return true;
}

void set_learn_box(long left, long top, long right, long bottom) {
  g_learn_l.store(left);
  g_learn_t.store(top);
  g_learn_r.store(right);
  g_learn_b.store(bottom);
}

void configure(uint8_t toggle_key, bool block_input) {
  g_toggle_key.store(toggle_key);
  g_block.store(block_input);
}

bool start(InputState* state) {
  g_state = state;
  HINSTANCE inst = GetModuleHandleW(nullptr);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = raw_wnd_proc;
  wc.hInstance = inst;
  wc.lpszClassName = L"kbm2pad_raw_input";
  if (!RegisterClassExW(&wc)) {
    core_log("RegisterClassEx failed (%lu)\n", GetLastError());
    return false;
  }
  // Message-only window: invisible, only receives WM_INPUT.
  g_raw_wnd = CreateWindowExW(0, wc.lpszClassName, L"kbm2pad", 0, 0, 0, 0, 0, HWND_MESSAGE,
                              nullptr, inst, nullptr);
  if (!g_raw_wnd) {
    core_log("CreateWindowEx failed (%lu)\n", GetLastError());
    return false;
  }

  RAWINPUTDEVICE rid{};
  rid.usUsagePage = 0x01;           // Generic Desktop
  rid.usUsage = 0x02;               // Mouse
  rid.dwFlags = RIDEV_INPUTSINK;    // receive even when not in the foreground
  rid.hwndTarget = g_raw_wnd;
  if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
    core_log("Raw Input unavailable (%lu), using hook motion\n", GetLastError());
    g_fallback.store(true);
  }

  g_kb_hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_proc, inst, 0);
  g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_proc, inst, 0);
  if (!g_kb_hook || !g_mouse_hook) {
    core_log("SetWindowsHookEx failed (%lu)\n", GetLastError());
    stop();
    return false;
  }
  return true;
}

void stop() {
  set_capturing(false);
  if (g_kb_hook) UnhookWindowsHookEx(g_kb_hook);
  if (g_mouse_hook) UnhookWindowsHookEx(g_mouse_hook);
  g_kb_hook = g_mouse_hook = nullptr;
  if (g_raw_wnd) {
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x02;
    rid.dwFlags = RIDEV_REMOVE;
    rid.hwndTarget = nullptr;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
    DestroyWindow(g_raw_wnd);
    g_raw_wnd = nullptr;
  }
}

bool capturing() { return g_capturing.load(); }

void set_capturing(bool on) {
  if (g_capturing.load() == on) return;
  if (g_state) g_state->release_all();
  if (on) {
    GetCursorPos(&g_anchor);
    g_hook_moves = 0;
    g_raw_moves = 0;
    g_wheel_accum = 0;
  }
  g_capturing.store(on);
  g_toggles.fetch_add(1);
}

bool using_motion_fallback() { return g_fallback.load(); }
bool blocking() { return g_block.load(); }
unsigned toggle_count() { return g_toggles.load(); }

}  // namespace capture
