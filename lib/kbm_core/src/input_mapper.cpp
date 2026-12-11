#include "input_mapper.h"

#include <math.h>
#include "core_log.h"

using cfg::Target;

namespace {

static_assert(static_cast<uint8_t>(Target::SensReset) < 64, "Target enum must fit in 64 bits");

// Target -> wButtons bit. 0 for non-button targets.
uint16_t button_bit(Target t) {
  switch (t) {
    case Target::A:         return XBTN::A;
    case Target::B:         return XBTN::B;
    case Target::X:         return XBTN::X;
    case Target::Y:         return XBTN::Y;
    case Target::LB:        return XBTN::LB;
    case Target::RB:        return XBTN::RB;
    case Target::Start:     return XBTN::START;
    case Target::Back:      return XBTN::BACK;
    case Target::Guide:     return XBTN::GUIDE;
    case Target::L3:        return XBTN::L3;
    case Target::R3:        return XBTN::R3;
    case Target::DpadUp:    return XBTN::DPAD_UP;
    case Target::DpadDown:  return XBTN::DPAD_DOWN;
    case Target::DpadLeft:  return XBTN::DPAD_LEFT;
    case Target::DpadRight: return XBTN::DPAD_RIGHT;
    default:                return 0;
  }
}

inline int16_t clamp_axis(int32_t v) {
  return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

constexpr float INV_SQRT2 = 0.70710678f;

}  // namespace

// -----------------------------------------------------------------------------
//  Wheel detents -> timed button taps
// -----------------------------------------------------------------------------
void InputMapper::WheelTap::add(int32_t detents) {
  int32_t p = pending + detents;
  pending = (uint8_t)(p > cfg::WHEEL_MAX_QUEUED ? cfg::WHEEL_MAX_QUEUED : p);
}

bool InputMapper::WheelTap::tick(uint32_t now_ms) {
  if (pressed) {
    if (now_ms - changed_ms >= cfg::WHEEL_PRESS_MS) { pressed = false; changed_ms = now_ms; }
  } else if (pending && now_ms - changed_ms >= cfg::WHEEL_RELEASE_MS) {
    pending--;
    pressed = true;
    changed_ms = now_ms;
  }
  return pressed;
}

// -----------------------------------------------------------------------------
//  Left stick axis with SOCD cleaning.
//  Neutral       : both held -> 0.
//  LastInputWins : the direction pressed most recently wins while held; when
//                  it is released, the still-held opposite takes over again.
// -----------------------------------------------------------------------------
int16_t InputMapper::left_axis(bool neg, bool pos, bool& prev_neg, bool& prev_pos, int8_t& last) {
  if (neg && !prev_neg) last = -1;
  if (pos && !prev_pos) last = +1;
  prev_neg = neg;
  prev_pos = pos;

  if (neg && pos) {
    if (cfg::LS_SOCD_MODE == cfg::Socd::Neutral) return 0;
    return last < 0 ? -32767 : 32767;
  }
  if (neg) return -32767;
  if (pos) return 32767;
  return 0;
}

// -----------------------------------------------------------------------------
void InputMapper::release_all() {
  rs_.reset();
  prev_active_ = 0;
  prev_l_ = prev_r_ = prev_u_ = prev_d_ = false;
  last_x_ = last_y_ = 0;
  wheel_up_ = WheelTap{};
  wheel_down_ = WheelTap{};
}

// -----------------------------------------------------------------------------
XInputReport InputMapper::update(const InputSnapshot& in, float dt_s, uint32_t now_ms) {
  // ---- 1. Collect every active target from keys, mouse buttons and wheel ----
  Mask active = 0;
  for (const auto& kb : cfg::KEY_MAP)
    if (in.key(kb.key)) active |= tbit(kb.target);
  for (const auto& mb : cfg::MOUSE_MAP)
    if (in.mouse_buttons & mb.button_mask) active |= tbit(mb.target);

  if (in.wheel > 0) wheel_up_.add(in.wheel);
  if (in.wheel < 0) wheel_down_.add(-in.wheel);
  if (wheel_up_.tick(now_ms))   active |= tbit(cfg::WHEEL_UP_TARGET);
  if (wheel_down_.tick(now_ms)) active |= tbit(cfg::WHEEL_DOWN_TARGET);

  const Mask pressed = active & ~prev_active_;  // rising edges
  prev_active_ = active;
  auto on   = [&](Target t) { return (active & tbit(t)) != 0; };
  auto edge = [&](Target t) { return (pressed & tbit(t)) != 0; };

  // ---- 2. Runtime actions (edge triggered) ----
  if (edge(Target::ToggleMouseAim)) {
    aim_enabled_ = !aim_enabled_;
    rs_.reset();
    core_log("[map] mouse aim %s\r\n", aim_enabled_ ? "ON" : "OFF");
  }
  if (edge(Target::SensUp))    rs_.set_sensitivity(rs_.sensitivity() * cfg::SENS_STEP);
  if (edge(Target::SensDown))  rs_.set_sensitivity(rs_.sensitivity() / cfg::SENS_STEP);
  if (edge(Target::SensReset)) rs_.set_sensitivity(cfg::MOUSE_AIM.sensitivity);
  if (edge(Target::SensUp) || edge(Target::SensDown) || edge(Target::SensReset))
    core_log("[map] sensitivity %.2f\r\n", (double)rs_.sensitivity());

  XInputReport r;

  // ---- 3. Digital buttons ----
  for (uint8_t t = 0; t < 64; t++)
    if (active & (Mask(1) << t)) r.buttons |= button_bit(static_cast<Target>(t));

  // ---- 4. Triggers ----
  r.lt = on(Target::LT) ? cfg::TRIGGER_PRESSED_VALUE : 0;
  r.rt = on(Target::RT) ? cfg::TRIGGER_PRESSED_VALUE : 0;

  // ---- 5. Left stick: WASD with SOCD cleaning, circular diagonals, walk ----
  int32_t lx = left_axis(on(Target::LsLeft), on(Target::LsRight), prev_l_, prev_r_, last_x_);
  int32_t ly = left_axis(on(Target::LsDown), on(Target::LsUp),    prev_d_, prev_u_, last_y_);
  float scale = on(Target::Walk) ? cfg::LS_WALK_SCALE : 1.0f;
  if (cfg::LS_CIRCULAR_DIAGONALS && lx != 0 && ly != 0) scale *= INV_SQRT2;
  r.lx = clamp_axis((int32_t)lrintf(lx * scale));
  r.ly = clamp_axis((int32_t)lrintf(ly * scale));

  // ---- 6. Right stick: mouse translation + optional digital camera keys ----
  // The translator runs every tick even with no motion so decay is on time.
  if (aim_enabled_ && in.mice > 0) {
    rs_.update(in.mouse_dx, in.mouse_dy, dt_s);
  } else {
    rs_.reset();
  }
  int32_t rx = rs_.x(), ry = rs_.y();
  if (on(Target::RsLeft))  rx -= 32767;
  if (on(Target::RsRight)) rx += 32767;
  if (on(Target::RsUp))    ry += 32767;
  if (on(Target::RsDown))  ry -= 32767;
  r.rx = clamp_axis(rx);
  r.ry = clamp_axis(ry);

  return r;
}
