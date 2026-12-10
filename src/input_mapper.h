// =============================================================================
//  input_mapper.h : turns one InputSnapshot (keys + mouse) into an XInput report
//  using the tables in config.h. Runs on Core 0 at the 1 kHz translation tick.
// =============================================================================
#pragma once

#include <stdint.h>
#include "config.h"
#include "shared_input.h"
#include "stick_translator.h"
#include "xinput_device.h"

class InputMapper {
 public:
  XInputReport update(const InputSnapshot& in, float dt_s, uint32_t now_ms);

  bool  mouse_aim_enabled() const { return aim_enabled_; }
  float sensitivity() const { return rs_.sensitivity(); }

 private:
  using Mask = uint64_t;  // one bit per cfg::Target
  static constexpr Mask tbit(cfg::Target t) { return Mask(1) << static_cast<uint8_t>(t); }

  struct WheelTap {
    uint8_t  pending = 0;
    bool     pressed = false;
    uint32_t changed_ms = 0;
    void add(int32_t detents);
    bool tick(uint32_t now_ms);  // returns "button held" for this tick
  };

  int16_t left_axis(bool neg, bool pos, bool& prev_neg, bool& prev_pos, int8_t& last);

  StickTranslator rs_;
  bool aim_enabled_ = true;
  Mask prev_active_ = 0;

  // SOCD "last input wins" bookkeeping
  bool   prev_l_ = false, prev_r_ = false, prev_u_ = false, prev_d_ = false;
  int8_t last_x_ = 0, last_y_ = 0;

  WheelTap wheel_up_, wheel_down_;
};
