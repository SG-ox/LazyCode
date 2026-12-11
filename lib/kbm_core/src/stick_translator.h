// =============================================================================
//  stick_translator.h : relative mouse motion -> absolute right-stick deflection.
//
//  A mouse reports DISPLACEMENT (counts moved since the last report), while a
//  controller camera is RATE controlled (stick deflection = turn speed). The
//  translator therefore estimates mouse VELOCITY and maps it to deflection:
//
//      counts --> interval-aware velocity, averaged over the latest reports
//             --> stop detection
//             --> smoothing --> normalise --> zero snap --> curve
//             --> anti-deadzone + turn cap --> int16 stick axes
//
//  Each stage is explained in stick_translator.cpp.
// =============================================================================
#pragma once

#include <stdint.h>
#include "profile.h"

class StickTranslator {
 public:
  explicit StickTranslator(const cfg::StickTuning& tuning = cfg::StickTuning{});

  // Feed the counts accumulated over the last `dt_s` seconds and get the new
  // stick position. Call at a fixed rate (1 kHz), including when dx = dy = 0,
  // so smoothing and decay run on time, not on report arrival.
  void update(int32_t dx, int32_t dy, float dt_s);

  int16_t x() const { return out_x_; }  // + = right
  int16_t y() const { return out_y_; }  // + = up (XInput convention)

  void  reset();
  // New tuning, keeping the motion state (live edits while the mouse moves).
  // The current runtime sensitivity is kept unless keep_sensitivity is false.
  void  set_tuning(const cfg::StickTuning& t, bool keep_sensitivity = true);
  void  set_sensitivity(float s);
  float sensitivity() const { return t_.sensitivity; }
  const cfg::StickTuning& tuning() const { return t_; }

 private:
  cfg::StickTuning t_;
  float vx_ = 0.0f, vy_ = 0.0f;            // smoothed velocity, counts/s
  float held_vx_ = 0.0f, held_vy_ = 0.0f;  // velocity of the latest report, counts/s
  float since_motion_s_ = 1.0f;            // time since the last tick with motion
  // Recent ticks that carried motion, newest last (for average_ms).
  static constexpr int HISTORY = 64;
  static constexpr float RESUME_WINDOW_S = 0.016f;  // a pause up to this long may be late delivery
  struct Motion { float gap_s; int32_t dx, dy; };  // gap_s: time since the previous motion tick
  Motion hist_[HISTORY];
  int hist_n_ = 0, hist_head_ = 0;
  float hold_gap_s_ = 0.0f;                // recent spacing of reports in this movement
  float interval_s_ = 0.008f;              // learned mouse report interval (starts at 125 Hz)
  bool  stopped_ = true;
  int16_t out_x_ = 0, out_y_ = 0;
};
