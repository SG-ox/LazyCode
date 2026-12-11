// =============================================================================
//  input_mapper.h : turns one InputSnapshot (keys + mouse) into an XInput report
//  using a cfg::Profile. Platform independent: runs on Core 0 of the RP2040
//  and on the desktop app's 1 kHz worker thread.
// =============================================================================
#pragma once

#include <stdint.h>
#include "input_snapshot.h"
#include "profile.h"
#include "stick_translator.h"
#include "xinput_report.h"

class InputMapper {
 public:
  using Mask = uint64_t;  // one bit per cfg::Target

  InputMapper();
  explicit InputMapper(const cfg::Profile& p);

  // Replace the profile (live edits). Mouse motion state is kept so the
  // camera does not jump; held toggles, sequences and edges start fresh.
  void set_profile(const cfg::Profile& p);
  const cfg::Profile& profile() const { return p_; }

  XInputReport update(const InputSnapshot& in, float dt_s, uint32_t now_ms);

  bool    mouse_aim_enabled() const { return aim_enabled_; }
  void    release_all();  // forget held state (e.g. when capture is paused)
  float   sensitivity() const { return rs_.sensitivity(); }
  uint8_t active_layer() const { return layer_; }
  Mask    active_targets() const { return out_; }  // after Toggle / Turbo

  static constexpr Mask tbit(cfg::Target t) { return Mask(1) << static_cast<uint8_t>(t); }

 private:
  struct WheelTap {
    uint8_t  pending = 0;
    bool     pressed = false;
    uint32_t changed_ms = 0;
    void add(int32_t detents, uint8_t max_queued);
    // "Held" this tick. A new tap waits until `other` (the opposite wheel
    // direction) is released too, so the two are never pressed together.
    bool tick(uint32_t now_ms, uint16_t press_ms, uint16_t release_ms, const WheelTap& other);
  };

  struct Sequence {
    bool     running = false;
    bool     pressed = false;
    uint8_t  step = 0;
    uint32_t changed_ms = 0;
  };

  bool    input_down(const cfg::Input& in, const InputSnapshot& s) const;
  Mask    apply_behaviour(Mask raw, Mask only, uint32_t now_ms);
  int16_t left_axis(bool neg, bool pos, bool& prev_neg, bool& prev_pos, int8_t& last);
  void    reset_bindings();

  cfg::Profile p_;
  StickTranslator rs_;
  bool aim_enabled_ = true;

  // Per binding (index = position in p_.bindings)
  bool     down_[cfg::MAX_BINDINGS] = {};
  uint8_t  overridden_[cfg::MAX_BINDINGS] = {};  // bit n: input re-bound in layer n
  Sequence seq_[cfg::MAX_BINDINGS] = {};

  // Per target
  Mask     prev_raw_ = 0;  // for edges, before Toggle / Turbo
  Mask     latched_ = 0;   // Toggle state
  Mask     out_ = 0;       // what was sent last tick
  uint32_t turbo_start_ms_[cfg::TARGET_COUNT] = {};
  uint8_t  layer_ = 1;

  // SOCD "last input wins" bookkeeping
  bool   prev_l_ = false, prev_r_ = false, prev_u_ = false, prev_d_ = false;
  int8_t last_x_ = 0, last_y_ = 0;

  WheelTap wheel_up_, wheel_down_;
  bool     wheel_up_held_ = false, wheel_down_held_ = false;
};
