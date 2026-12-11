#include "input_state.h"

#include <string.h>

InputState::InputState() {
  memset(&s_, 0, sizeof(s_));
  // On the desktop the PC's own keyboard and mouse are always "present".
  s_.keyboards = 1;
  s_.mice = 1;
}

void InputState::set_key(uint8_t usage, bool down) {
  std::lock_guard<std::mutex> lock(mutex_);
  s_.set_key(usage, down);
  s_.reports++;
}

void InputState::set_mouse_button(uint8_t mask, bool down) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (down) s_.mouse_buttons |= mask;
  else      s_.mouse_buttons &= (uint8_t)~mask;
  s_.reports++;
}

void InputState::add_motion(int32_t dx, int32_t dy) {
  std::lock_guard<std::mutex> lock(mutex_);
  s_.mouse_dx += dx;
  s_.mouse_dy += dy;
  s_.reports++;
}

void InputState::add_wheel(int32_t detents) {
  std::lock_guard<std::mutex> lock(mutex_);
  s_.wheel += detents;
  s_.reports++;
}

void InputState::release_all() {
  std::lock_guard<std::mutex> lock(mutex_);
  memset(s_.keys, 0, sizeof(s_.keys));
  s_.mouse_buttons = 0;
  s_.mouse_dx = s_.mouse_dy = s_.wheel = 0;
}

void InputState::take(InputSnapshot& out) {
  std::lock_guard<std::mutex> lock(mutex_);
  out = s_;
  s_.mouse_dx = s_.mouse_dy = s_.wheel = 0;
}
