#include "stick_translator.h"

#include <math.h>

namespace {

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Fraction of the remaining distance an exponential filter with time constant
// `tau_s` covers in `dt_s`. tau = 0 means "jump immediately".
inline float ema_alpha(float dt_s, float tau_s) {
  return tau_s <= 0.0f ? 1.0f : 1.0f - expf(-dt_s / tau_s);
}

inline int16_t to_axis(float v) {
  // XInput axes are asymmetric (-32768..32767). Scale by 32767 so +1 and -1
  // are mirror images, then clamp.
  float s = clampf(v, -1.0f, 1.0f) * 32767.0f;
  return (int16_t)lrintf(s);
}

// Anti-deadzone + turn cap for one magnitude in 0..1.
//   0            -> 0               (rest stays exactly at rest)
//   (0, 1]       -> [dz, cap]       linearly
inline float remap(float m, float dz, float cap) {
  if (m <= 0.0f) return 0.0f;
  return dz + (cap - dz) * m;
}

}  // namespace

StickTranslator::StickTranslator(const cfg::StickTuning& tuning) { set_tuning(tuning, false); }

void StickTranslator::reset() {
  vx_ = vy_ = 0.0f;
  held_vx_ = held_vy_ = 0.0f;
  since_motion_s_ = 1.0f;  // long ago: the next report starts fresh
  stopped_ = true;
  hist_n_ = 0;
  hold_gap_s_ = 0.0f;
  out_x_ = out_y_ = 0;
}

void StickTranslator::set_tuning(const cfg::StickTuning& t, bool keep_sensitivity) {
  const float s = t_.sensitivity;
  t_ = t;
  if (keep_sensitivity) t_.sensitivity = s;
  set_sensitivity(t_.sensitivity);
  if (t_.full_scale_cps < 1.0f) t_.full_scale_cps = 1.0f;
}

void StickTranslator::set_sensitivity(float s) {
  t_.sensitivity = clampf(s, 0.01f, 100.0f);
}

void StickTranslator::update(int32_t dx, int32_t dy, float dt_s) {
  if (dt_s <= 0.0f) return;

  since_motion_s_ += dt_s;
  const bool moving = (dx != 0 || dy != 0);

  // ---------------------------------------------------------------------------
  // 1. Interval-aware velocity estimate (sample and hold), averaged below.
  //    A mouse report says "moved N counts since my previous report". The
  //    honest velocity is therefore N / (time since the previous report), not
  //    N / tick. Dividing by the gap since the last tick that carried motion
  //    gives a flat, ripple-free velocity for ANY polling rate:
  //      1000 Hz : 2 counts every 1 ms  -> 2000 cps every tick
  //       125 Hz : 16 counts every 8 ms -> 2000 cps, held for 8 ms
  //    The value is held between reports until the next one (or a stop).
  //
  //    The mouse's report interval is learned on the fly: it drops instantly to
  //    the shortest gap seen and creeps up slowly, so it tracks the polling
  //    rate rather than the gaps of very slow hand movement.
  // ---------------------------------------------------------------------------
  if (moving) {
    float gap;
    // A "stop" that lasted only a few ms was most likely late delivery (the
    // PC paused the input thread), not the hand stopping. Then these counts
    // were gathered over the whole pause: spreading them over one poll
    // interval would turn the catch-up into a big flick of the stick.
    const bool short_pause = stopped_ && since_motion_s_ <= RESUME_WINDOW_S;
    if (stopped_ && !short_pause) {
      gap = interval_s_;  // first report after rest: assume one poll interval
    } else if (short_pause) {
      gap = since_motion_s_;
    } else {
      gap = since_motion_s_;
      const float g = clampf(gap, 0.001f, 0.032f);
      interval_s_ = g < interval_s_ ? g : interval_s_ + (g - interval_s_) * 0.1f;
    }
    if (gap < dt_s) gap = dt_s;
    if (stopped_ && !short_pause) hist_n_ = 0;  // never average across a real stop

    // Average over the newest reports that together span average_ms. Each
    // report's counts belong to the time since the report before it, so the
    // sum of counts over the sum of gaps is the true mean speed of that span.
    // Slow movement (one count every 10 ms) still gives a steady speed, fast
    // movement averages away the +/- 1 count rounding of every report.
    hist_[hist_head_] = {gap, dx, dy};
    hist_head_ = (hist_head_ + 1) % HISTORY;
    if (hist_n_ < HISTORY) hist_n_++;
    const float window = t_.average_ms * 0.001f;
    float span = 0.0f, sx = 0.0f, sy = 0.0f;
    for (int i = 0; i < hist_n_; i++) {
      const Motion& m = hist_[(hist_head_ - 1 - i + HISTORY) % HISTORY];
      span += m.gap_s;
      sx += (float)m.dx;
      sy += (float)m.dy;
      if (span >= window) break;
    }
    held_vx_ = sx / span;
    held_vy_ = sy / span;

    // Typical time between reports in this movement (see step 2). A fresh
    // movement starts at half the hold, so a single count still gives a short,
    // steady nudge that a 60 fps game is sure to see.
    const float max_hold = t_.slow_hold_ms * 0.001f;
    if (stopped_ && !short_pause) {
      hold_gap_s_ = max_hold * 0.5f;
    } else {
      const float g = gap < max_hold ? gap : max_hold;
      hold_gap_s_ += (g - hold_gap_s_) * 0.4f;
    }
    since_motion_s_ = 0.0f;
    stopped_ = false;
  } else if (!stopped_) {
    // -------------------------------------------------------------------------
    // 2. Stop detection. No report for several poll intervals (and at least
    //    stop_timeout_ms) means the hand has stopped: drop the held velocity.
    // -------------------------------------------------------------------------
    //    Slow movement (micro adjustments) only sends a report every 10 to
    //    40 ms, so a few ms of silence is no stop: wait about twice the
    //    recent spacing, up to slow_hold_ms, before centring the stick.
    //    Otherwise the stick would flick back to centre between counts.
    float timeout = t_.stop_timeout_reports * interval_s_;
    const float min_timeout = t_.stop_timeout_ms * 0.001f;
    if (timeout < min_timeout) timeout = min_timeout;
    float slow = 3.0f * hold_gap_s_;
    if (slow > t_.slow_hold_ms * 0.001f) slow = t_.slow_hold_ms * 0.001f;
    if (timeout < slow) timeout = slow;
    if (since_motion_s_ >= timeout) {
      held_vx_ = held_vy_ = 0.0f;
      stopped_ = true;
    }
  }

  // ---------------------------------------------------------------------------
  // 3. Smoothing / decay: first-order low-pass toward the held velocity.
  //    alpha is derived from the real dt, so it is tick-rate independent.
  //    While stopped, the (usually shorter) stop_decay_ms constant is used so
  //    the camera halts crisply instead of gliding.
  // ---------------------------------------------------------------------------
  const float tau_ms = stopped_ ? t_.stop_decay_ms : t_.smoothing_ms;
  const float a = ema_alpha(dt_s, tau_ms * 0.001f);
  vx_ += (held_vx_ - vx_) * a;
  vy_ += (held_vy_ - vy_) * a;
  const bool stopping = stopped_;

  // ---------------------------------------------------------------------------
  // 4. Normalise to stick units: 1.0 = the speed that should produce full
  //    deflection. Sensitivity scales both axes, y_ratio only Y. Mouse +Y is
  //    "down", XInput +Y is "up", hence the sign flip (unless inverted).
  // ---------------------------------------------------------------------------
  const float k  = t_.sensitivity / t_.full_scale_cps;
  float nx = vx_ * k;
  float ny = -vy_ * k * t_.y_ratio;
  if (t_.invert_y) ny = -ny;

  // ---------------------------------------------------------------------------
  // 5. Zero snap: below a tiny magnitude the output is forced to exactly 0.
  //    The threshold is larger while stopping so the exponential tail can
  //    never leave the anti-deadzone holding the stick at e.g. 20 % (drift).
  // ---------------------------------------------------------------------------
  const float mag = sqrtf(nx * nx + ny * ny);
  const float snap = stopping ? t_.zero_snap_stopping : t_.zero_snap_moving;
  if (mag < snap) {
    if (stopping) vx_ = vy_ = 0.0f;  // fully settle the filter state too
    out_x_ = out_y_ = 0;
    return;
  }

  const float dz  = clampf(t_.anti_deadzone, 0.0f, 0.99f);
  const float cap = clampf(t_.max_deflection, dz, 1.0f);
  const float e   = t_.curve_exponent > 0.0f ? t_.curve_exponent : 1.0f;

  float ox, oy;
  if (t_.deadzone_shape == cfg::DeadzoneShape::Radial) {
    // -------------------------------------------------------------------------
    // 6a. Radial: work on the vector magnitude, keep the direction exactly.
    //     curve:    c = min(mag, 1) ^ e
    //     remap:    r = dz + (cap - dz) * c
    //     output:   (nx, ny) / mag * r
    //     Because the direction is preserved, diagonal aim is not biased
    //     toward the axes, and slow diagonal movements are boosted out of a
    //     circular in-game deadzone as a whole.
    // -------------------------------------------------------------------------
    const float c = powf(clampf(mag, 0.0f, 1.0f), e);
    const float r = remap(c, dz, cap);
    ox = nx / mag * r;
    oy = ny / mag * r;
  } else {
    // -------------------------------------------------------------------------
    // 6b. Axial: games with a per-axis ("square") deadzone need each axis
    //     pushed out of its own deadzone independently. The curve is applied
    //     per axis as well.
    // -------------------------------------------------------------------------
    auto axis = [&](float v) {
      const float m = fabsf(v);
      if (m < t_.zero_snap_moving) return 0.0f;
      const float c = powf(clampf(m, 0.0f, 1.0f), e);
      return copysignf(remap(c, dz, cap), v);
    };
    ox = axis(nx);
    oy = axis(ny);
  }

  out_x_ = to_axis(ox);
  out_y_ = to_axis(oy);
}
