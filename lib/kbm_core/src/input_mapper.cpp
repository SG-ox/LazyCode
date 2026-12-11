#include "input_mapper.h"

#include <math.h>
#include "core_log.h"

using cfg::Target;

namespace {

static_assert(cfg::TARGET_COUNT <= 64, "Target enum must fit in 64 bits");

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
inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

constexpr float INV_SQRT2 = 0.70710678f;

constexpr InputMapper::Mask LAYER_TARGETS =
    InputMapper::tbit(Target::Layer2) | InputMapper::tbit(Target::Layer3);

// Edge-triggered actions: Toggle / Turbo make no sense for them.
constexpr InputMapper::Mask ACTION_TARGETS =
    InputMapper::tbit(Target::ToggleMouseAim) | InputMapper::tbit(Target::SensUp) |
    InputMapper::tbit(Target::SensDown) | InputMapper::tbit(Target::SensReset);

}  // namespace

InputMapper::InputMapper() : InputMapper(cfg::default_profile()) {}

InputMapper::InputMapper(const cfg::Profile& p) : rs_(p.aim) { set_profile(p); }

void InputMapper::set_profile(const cfg::Profile& p) {
  // A changed base sensitivity in the profile wins over the hotkey-adjusted
  // value; otherwise the runtime value is kept.
  const bool keep_sens = (p.aim.sensitivity == p_.aim.sensitivity);
  p_ = p;
  if (p_.binding_count > cfg::MAX_BINDINGS) p_.binding_count = cfg::MAX_BINDINGS;
  rs_.set_tuning(p_.aim, keep_sens);
  rs_.set_sensitivity(fminf(fmaxf(rs_.sensitivity(), p_.sens_min), p_.sens_max));

  // A base binding is hidden while layer n is held if its input is used in layer n.
  for (uint8_t i = 0; i < p_.binding_count; i++) {
    overridden_[i] = 0;
    if (p_.bindings[i].layer != 1) continue;
    for (uint8_t j = 0; j < p_.binding_count; j++) {
      const cfg::Binding& o = p_.bindings[j];
      if (o.layer > 1 && o.layer < 8 && o.input == p_.bindings[i].input)
        overridden_[i] |= (uint8_t)(1u << o.layer);
    }
  }
  reset_bindings();
}

void InputMapper::reset_bindings() {
  for (auto& d : down_) d = false;
  for (auto& s : seq_) s = Sequence{};
  prev_raw_ = latched_ = out_ = 0;
  layer_ = 1;
}

// -----------------------------------------------------------------------------
//  Wheel detents -> timed button taps
// -----------------------------------------------------------------------------
void InputMapper::WheelTap::add(int32_t detents, uint8_t max_queued) {
  int32_t p = pending + detents;
  pending = (uint8_t)(p > max_queued ? max_queued : p);
}

bool InputMapper::WheelTap::tick(uint32_t now_ms, uint16_t press_ms, uint16_t release_ms,
                                 const WheelTap& other) {
  if (pressed) {
    if (now_ms - changed_ms >= press_ms) { pressed = false; changed_ms = now_ms; }
  } else if (pending && now_ms - changed_ms >= release_ms && !other.pressed &&
             now_ms - other.changed_ms >= release_ms) {
    pending--;
    pressed = true;
    changed_ms = now_ms;
  }
  return pressed;
}

// -----------------------------------------------------------------------------
bool InputMapper::input_down(const cfg::Input& in, const InputSnapshot& s) const {
  switch (in.source) {
    case cfg::Source::Key:       return s.key(in.code);
    case cfg::Source::Mouse:     return in.code < 8 && (s.mouse_buttons & (1u << in.code));
    case cfg::Source::WheelUp:   return wheel_up_held_;
    case cfg::Source::WheelDown: return wheel_down_held_;
    default:                     return false;
  }
}

// -----------------------------------------------------------------------------
//  Toggle / Turbo for the targets in `only`. Normal targets pass through.
// -----------------------------------------------------------------------------
InputMapper::Mask InputMapper::apply_behaviour(Mask raw, Mask only, uint32_t now_ms) {
  const Mask rising = raw & ~prev_raw_;
  Mask out = raw & only;
  float hz = p_.turbo_hz < 1.0f ? 1.0f : (p_.turbo_hz > 50.0f ? 50.0f : p_.turbo_hz);
  const uint32_t period = (uint32_t)lrintf(1000.0f / hz);
  const uint32_t on_ms = period / 2 ? period / 2 : 1;

  for (uint8_t t = 0; t < cfg::TARGET_COUNT; t++) {
    const Mask b = Mask(1) << t;
    if (!(only & b)) continue;
    switch (p_.behaviour[t]) {
      case cfg::Behaviour::Toggle:
        if (rising & b) latched_ ^= b;
        out = (out & ~b) | (latched_ & b);
        break;
      case cfg::Behaviour::Turbo:
        if (rising & b) turbo_start_ms_[t] = now_ms;
        if ((raw & b) && (now_ms - turbo_start_ms_[t]) % period >= on_ms) out &= ~b;
        break;
      default:
        break;
    }
  }
  return out;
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
    if (p_.socd == cfg::Socd::Neutral) return 0;
    return last < 0 ? -32767 : 32767;
  }
  if (neg) return -32767;
  if (pos) return 32767;
  return 0;
}

// -----------------------------------------------------------------------------
void InputMapper::release_all() {
  rs_.reset();
  reset_bindings();
  prev_l_ = prev_r_ = prev_u_ = prev_d_ = false;
  last_x_ = last_y_ = 0;
  wheel_up_ = WheelTap{};
  wheel_down_ = WheelTap{};
  wheel_up_held_ = wheel_down_held_ = false;
}

// -----------------------------------------------------------------------------
XInputReport InputMapper::update(const InputSnapshot& in, float dt_s, uint32_t now_ms) {
  // ---- 1. Wheel detents become timed taps of a virtual "wheel" input ----
  // Scrolling the other way drops the taps still queued for the old direction,
  // so a quick "one too far, one back" does not play out as a long detour.
  if (in.wheel > 0) { wheel_down_.pending = 0; wheel_up_.add(in.wheel, p_.wheel_max_queued); }
  if (in.wheel < 0) { wheel_up_.pending = 0; wheel_down_.add(-in.wheel, p_.wheel_max_queued); }
  wheel_up_held_   = wheel_up_.tick(now_ms, p_.wheel_press_ms, p_.wheel_release_ms, wheel_down_);
  wheel_down_held_ = wheel_down_.tick(now_ms, p_.wheel_press_ms, p_.wheel_release_ms, wheel_up_);

  // ---- 2. Layer: base-layer inputs bound to Layer2 / Layer3 ----
  Mask raw = 0;
  for (uint8_t i = 0; i < p_.binding_count; i++) {
    const cfg::Binding& b = p_.bindings[i];
    if (b.layer != 1 || b.mode != cfg::MacroMode::Together || !input_down(b.input, in)) continue;
    for (uint8_t k = 0; k < b.target_count; k++) raw |= tbit(b.targets[k]) & LAYER_TARGETS;
  }
  const Mask layer_out = apply_behaviour(raw, LAYER_TARGETS, now_ms);
  layer_ = (layer_out & tbit(Target::Layer3)) ? 3 : (layer_out & tbit(Target::Layer2)) ? 2 : 1;
  const uint8_t layer_bit = (uint8_t)(1u << layer_);

  // ---- 3. Every other target from the bindings of the active layer ----
  for (uint8_t i = 0; i < p_.binding_count; i++) {
    const cfg::Binding& b = p_.bindings[i];
    const bool down = input_down(b.input, in);
    const bool rising = down && !down_[i];
    down_[i] = down;

    const bool layer_ok = (b.layer == layer_) || (b.layer == 1 && !(overridden_[i] & layer_bit));

    if (b.mode == cfg::MacroMode::Sequence) {
      Sequence& s = seq_[i];
      if (rising && layer_ok && !s.running && b.target_count) {
        s = Sequence{true, true, 0, now_ms};
      } else if (s.running) {
        const uint32_t since = now_ms - s.changed_ms;
        if (s.pressed && since >= p_.macro_press_ms) {
          s.pressed = false;
          s.changed_ms = now_ms;
          if (++s.step >= b.target_count) s.running = false;
        } else if (!s.pressed && since >= (b.gap_ms ? b.gap_ms : p_.macro_gap_ms)) {
          s.pressed = true;
          s.changed_ms = now_ms;
        }
      }
      if (s.running && s.pressed) raw |= tbit(b.targets[s.step]) & ~LAYER_TARGETS;
    } else if (down && layer_ok) {
      for (uint8_t k = 0; k < b.target_count; k++) raw |= tbit(b.targets[k]) & ~LAYER_TARGETS;
    }
  }

  // ---- 4. Runtime actions (edge triggered, on the raw inputs) ----
  const Mask pressed = raw & ~prev_raw_;
  auto edge = [&](Target t) { return (pressed & tbit(t)) != 0; };
  if (edge(Target::ToggleMouseAim)) {
    aim_enabled_ = !aim_enabled_;
    rs_.reset();
    core_log("[map] mouse aim %s\r\n", aim_enabled_ ? "ON" : "OFF");
  }
  float sens = rs_.sensitivity();
  if (edge(Target::SensUp))    sens *= p_.sens_step;
  if (edge(Target::SensDown))  sens /= p_.sens_step;
  if (edge(Target::SensReset)) sens = p_.aim.sensitivity;
  if (edge(Target::SensUp) || edge(Target::SensDown) || edge(Target::SensReset)) {
    rs_.set_sensitivity(fminf(fmaxf(sens, p_.sens_min), p_.sens_max));
    core_log("[map] sensitivity %.2f\r\n", (double)rs_.sensitivity());
  }

  // ---- 5. Toggle / Turbo ----
  const Mask active =
      apply_behaviour(raw, ~(LAYER_TARGETS | ACTION_TARGETS), now_ms) | (raw & ACTION_TARGETS) |
      layer_out;
  prev_raw_ = raw;
  out_ = active;
  auto on = [&](Target t) { return (active & tbit(t)) != 0; };

  XInputReport r;

  // ---- 6. Digital buttons ----
  for (uint8_t t = 0; t < cfg::TARGET_COUNT; t++)
    if (active & (Mask(1) << t)) r.buttons |= button_bit(static_cast<Target>(t));

  // ---- 7. Triggers ----
  r.lt = on(Target::LT) ? p_.trigger_value : 0;
  r.rt = on(Target::RT) ? p_.trigger_value : 0;

  // ---- 8. Left stick: WASD with SOCD cleaning, circular diagonals, walk ----
  int32_t lx = left_axis(on(Target::LsLeft), on(Target::LsRight), prev_l_, prev_r_, last_x_);
  int32_t ly = left_axis(on(Target::LsDown), on(Target::LsUp),    prev_d_, prev_u_, last_y_);
  float scale = clamp01(p_.ls_full_tilt);
  if (on(Target::Walk)) scale *= clamp01(p_.walk_scale);
  if (p_.circular_diagonals && lx != 0 && ly != 0) scale *= INV_SQRT2;
  r.lx = clamp_axis((int32_t)lrintf(lx * scale));
  r.ly = clamp_axis((int32_t)lrintf(ly * scale));

  // ---- 9. Right stick: mouse translation + optional digital camera keys ----
  // The translator runs every tick even with no motion so decay is on time.
  if (aim_enabled_ && in.mice > 0) {
    rs_.update(in.mouse_dx, in.mouse_dy, dt_s);
  } else {
    rs_.reset();
  }
  const int32_t key_defl = (int32_t)lrintf(clamp01(p_.rs_key_deflection) * 32767.0f);
  int32_t rx = rs_.x(), ry = rs_.y();
  if (on(Target::RsLeft))  rx -= key_defl;
  if (on(Target::RsRight)) rx += key_defl;
  if (on(Target::RsUp))    ry += key_defl;
  if (on(Target::RsDown))  ry -= key_defl;
  r.rx = clamp_axis(rx);
  r.ry = clamp_axis(ry);

  return r;
}
