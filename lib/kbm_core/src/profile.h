// =============================================================================
//  profile.h : everything the translation engine can be told, as ONE runtime
//  value (cfg::Profile). Shared by the Windows desktop app and the firmware.
//
//    desktop  : profiles are JSON files edited in the app (or by hand) and
//               loaded / reloaded at runtime (desktop/src/profile_io.cpp)
//    firmware : uses cfg::default_profile() (default_profile.cpp)
//
//  Platform-specific settings live in desktop/src/app_settings.h and
//  src/config.h (firmware).
// =============================================================================
#pragma once

#include <stdint.h>
#include "hid_usage.h"

namespace cfg {

// -----------------------------------------------------------------------------
//  Mapping targets: what an input can drive
// -----------------------------------------------------------------------------
enum class Target : uint8_t {
  None,
  // Face / shoulder / system buttons
  A, B, X, Y, LB, RB, Start, Back, Guide, L3, R3,
  DpadUp, DpadDown, DpadLeft, DpadRight,
  // Analog triggers (digital source -> Profile::trigger_value)
  LT, RT,
  // Left stick directions (WASD)
  LsUp, LsDown, LsLeft, LsRight,
  // Right stick directions (digital camera keys, added on top of the mouse)
  RsUp, RsDown, RsLeft, RsRight,
  // Modifiers / runtime actions
  Walk,            // hold: left stick magnitude * walk_scale
  ToggleMouseAim,  // press: pause / resume mouse -> right stick
  SensUp,          // press: sensitivity * sens_step
  SensDown,        // press: sensitivity / sens_step
  SensReset,       // press: sensitivity back to aim.sensitivity
  Layer2,          // hold: bindings of layer 2 replace the base layer
  Layer3,          // hold: bindings of layer 3 replace the base layer
  Count
};
constexpr uint8_t TARGET_COUNT = static_cast<uint8_t>(Target::Count);

// What a target does with its input.
enum class Behaviour : uint8_t {
  Normal,  // held while the input is held
  Toggle,  // press once: on, press again: off
  Turbo,   // repeats at turbo_hz while the input is held
};

// -----------------------------------------------------------------------------
//  Inputs: a key, a mouse button or a wheel direction
// -----------------------------------------------------------------------------
enum class Source : uint8_t { None, Key, Mouse, WheelUp, WheelDown };

// Mouse button numbers (Input::code for Source::Mouse).
constexpr uint8_t MOUSE_LEFT = 0, MOUSE_RIGHT = 1, MOUSE_MIDDLE = 2,
                  MOUSE_BACK = 3, MOUSE_FORWARD = 4, MOUSE_BUTTONS = 5;

struct Input {
  Source  source = Source::None;
  uint8_t code = 0;  // HID keyboard usage (Key) or mouse button number (Mouse)

  constexpr bool valid() const { return source != Source::None; }
  constexpr bool operator==(const Input& o) const { return source == o.source && code == o.code; }
  constexpr bool operator!=(const Input& o) const { return !(*this == o); }
};
constexpr Input key_input(uint8_t usage) { return Input{Source::Key, usage}; }
constexpr Input mouse_input(uint8_t button) { return Input{Source::Mouse, button}; }

// -----------------------------------------------------------------------------
//  Bindings: input -> one or more targets
// -----------------------------------------------------------------------------
enum class MacroMode : uint8_t {
  Together,  // all targets held together while the input is held
  Sequence,  // on press: tap each target in order (macro_press_ms / macro_gap_ms)
};

constexpr uint8_t MAX_TARGETS_PER_BINDING = 4;
constexpr uint8_t MAX_BINDINGS = 128;
constexpr uint8_t PADDLE_COUNT = 4;

struct Binding {
  Input     input;
  Target    targets[MAX_TARGETS_PER_BINDING] = {};
  uint8_t   target_count = 0;
  MacroMode mode = MacroMode::Together;
  uint8_t   layer = 1;   // 1 = base layer, 2 / 3 = only while Layer2 / Layer3 is held
  uint8_t   paddle = 0;  // 0 = ordinary binding, 1..4 = back paddle P1..P4 (GUI grouping)
  uint16_t  gap_ms = 0;  // Sequence only: pause between taps; 0 = the profile's macro_gap_ms

  bool add_target(Target t) {
    if (target_count >= MAX_TARGETS_PER_BINDING || t == Target::None) return false;
    targets[target_count++] = t;
    return true;
  }
};

// -----------------------------------------------------------------------------
//  Mouse -> right stick tuning (see stick_translator.cpp for the maths)
// -----------------------------------------------------------------------------
enum class Socd : uint8_t {
  Neutral,        // A+D held -> X = 0 (clean opposite-cardinal cancellation)
  LastInputWins,  // A held, then D pressed -> D wins until released
};

enum class DeadzoneShape : uint8_t { Radial, Axial };

struct StickTuning {
  // Mouse speed (counts per second, after sensitivity) that maps to 100 %
  // stick deflection BEFORE the curve. Lower = faster camera.
  // Example: 1600 DPI mouse, 5000 cps = 3.1 inches/second for full turn.
  float full_scale_cps = 5000.0f;

  float sensitivity = 1.0f;  // overall multiplier (runtime adjustable with hotkeys)
  float y_ratio = 1.0f;      // Y sensitivity relative to X (1.0 = same)
  bool  invert_y = false;

  // Inner deadzone compensation ("anti-deadzone"): any non-zero motion jumps
  // straight to this fraction of full deflection, so micro movements are not
  // eaten by the game's own stick deadzone. Set it to the game's deadzone,
  // typically 0.15 .. 0.30. 0 disables it.
  float anti_deadzone = 0.20f;
  DeadzoneShape deadzone_shape = DeadzoneShape::Radial;  // most modern games: Radial

  // Max turn cap: largest deflection we ever output (0..1). Lower it if the
  // game's max turn speed is too fast at full stick.
  float max_deflection = 1.0f;

  // Response curve: out = in ^ exponent on the 0..1 magnitude.
  //   1.0 = linear, <1.0 = more responsive to small motions, >1.0 = finer aim.
  float curve_exponent = 1.0f;

  // Speed is measured over the latest mouse reports covering at least this
  // many ms, instead of the newest report alone. Removes the wobble from
  // whole-count rounding and uneven report delivery. 0 = newest report only.
  float average_ms = 8.0f;

  // Velocity smoothing time constant (ms), applied after the average. 0 = off.
  float smoothing_ms = 2.0f;

  // When no motion arrives for max(stop_timeout_ms, stop_timeout_reports x
  // the measured mouse report interval), the hand has stopped. The stick then
  // decays with stop_decay_ms (0 = instant) and snaps to exactly 0.
  float stop_timeout_ms = 4.0f;
  float stop_timeout_reports = 2.5f;
  float stop_decay_ms = 3.0f;
  // Slow movement sends reports far apart. Up to this long (ms) the stick
  // waits for the next one instead of centring, so micro adjustments do not
  // flick back to centre between counts. 0 = off.
  float slow_hold_ms = 40.0f;

  // Normalised speed below which the output is forced to exactly 0. The
  // larger value applies while stopping, guaranteeing zero drift at rest.
  float zero_snap_moving = 0.002f;
  float zero_snap_stopping = 0.03f;
};

// -----------------------------------------------------------------------------
//  The profile
// -----------------------------------------------------------------------------
struct Profile {
  // Left stick (WASD)
  Socd  socd = Socd::Neutral;
  bool  circular_diagonals = true;  // false = square gate, diagonals (32767, 32767)
  float ls_full_tilt = 1.0f;        // magnitude of a full WASD press (0..1)
  float walk_scale = 0.5f;          // multiplier while Walk is held

  // Right stick
  StickTuning aim;
  float rs_key_deflection = 1.0f;  // RsUp/Down/Left/Right keys (0..1)
  float sens_step = 1.10f;         // multiplier per SensUp / SensDown press
  float sens_min = 0.10f;
  float sens_max = 10.0f;

  // Triggers: value sent while a digital input holds LT / RT
  uint8_t trigger_value = 255;

  // Wheel: each detent becomes one tap of the bound target(s)
  uint16_t wheel_press_ms = 40;    // how long each tap is held
  uint16_t wheel_release_ms = 30;  // gap between queued taps
  uint8_t  wheel_max_queued = 4;   // ignore fast spins beyond this

  // Sequence macros (MacroMode::Sequence)
  uint16_t macro_press_ms = 50;
  uint16_t macro_gap_ms = 50;

  // Toggle / Turbo per target
  Behaviour behaviour[TARGET_COUNT] = {};
  float     turbo_hz = 15.0f;  // presses per second

  Binding bindings[MAX_BINDINGS];
  uint8_t binding_count = 0;

  // Adds a binding; returns nullptr when the table is full.
  Binding* add(Input in, Target t, uint8_t layer = 1) {
    if (binding_count >= MAX_BINDINGS || !in.valid()) return nullptr;
    Binding& b = bindings[binding_count++];
    b = Binding{};
    b.input = in;
    b.layer = layer;
    b.add_target(t);
    return &b;
  }
  void remove(uint8_t index) {
    if (index >= binding_count) return;
    for (uint8_t i = index; i + 1 < binding_count; i++) bindings[i] = bindings[i + 1];
    binding_count--;
  }
};

// The built-in mapping (WASD movement, mouse aim, the table in default_profile.cpp).
const Profile& default_profile();

}  // namespace cfg
