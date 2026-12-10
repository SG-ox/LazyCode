#include "shared_input.h"

#include <string.h>
#include <atomic>
#include "pico/critical_section.h"

namespace {

critical_section_t g_lock;
std::atomic<bool>  g_ready{false};
InputSnapshot      g_state;  // only touched while holding g_lock

// Saturating add so a stalled Core 0 can never wrap the accumulators.
inline int32_t sat_add(int32_t a, int32_t b) {
  int64_t s = (int64_t)a + b;
  if (s > INT32_MAX) return INT32_MAX;
  if (s < INT32_MIN) return INT32_MIN;
  return (int32_t)s;
}

}  // namespace

namespace shared_input {

void init() {
  memset(&g_state, 0, sizeof(g_state));
  critical_section_init(&g_lock);
  g_ready.store(true, std::memory_order_release);
}

bool ready() { return g_ready.load(std::memory_order_acquire); }

void set_keys(const uint32_t keys[KEY_BITMAP_WORDS]) {
  critical_section_enter_blocking(&g_lock);
  memcpy(g_state.keys, keys, sizeof(g_state.keys));
  g_state.reports++;
  critical_section_exit(&g_lock);
}

void set_mouse_buttons(uint8_t buttons) {
  critical_section_enter_blocking(&g_lock);
  g_state.mouse_buttons = buttons;
  critical_section_exit(&g_lock);
}

void add_mouse_motion(int32_t dx, int32_t dy, int32_t wheel) {
  critical_section_enter_blocking(&g_lock);
  g_state.mouse_dx = sat_add(g_state.mouse_dx, dx);
  g_state.mouse_dy = sat_add(g_state.mouse_dy, dy);
  g_state.wheel    = sat_add(g_state.wheel, wheel);
  g_state.reports++;
  critical_section_exit(&g_lock);
}

void set_device_counts(uint8_t keyboards, uint8_t mice, uint8_t usb_devices) {
  critical_section_enter_blocking(&g_lock);
  g_state.keyboards   = keyboards;
  g_state.mice        = mice;
  g_state.usb_devices = usb_devices;
  critical_section_exit(&g_lock);
}

void clear_motion() {
  critical_section_enter_blocking(&g_lock);
  g_state.mouse_dx = g_state.mouse_dy = g_state.wheel = 0;
  critical_section_exit(&g_lock);
}

void take(InputSnapshot& out) {
  critical_section_enter_blocking(&g_lock);
  out = g_state;
  g_state.mouse_dx = 0;
  g_state.mouse_dy = 0;
  g_state.wheel    = 0;
  critical_section_exit(&g_lock);
}

}  // namespace shared_input
