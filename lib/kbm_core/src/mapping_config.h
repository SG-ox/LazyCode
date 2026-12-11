// =============================================================================
//  mapping_config.h : key / mouse mapping and aim tuning, SHARED by the
//  Windows desktop app and the RP2040 firmware.
//
//  Tune it on the PC with the desktop app, then build the firmware with the
//  exact same file: both run the same translation code (kbm_core).
//  Platform-specific settings live in desktop/src/app_config.h and
//  src/config.h (firmware).
// =============================================================================
#pragma once

#include <stdint.h>
#include "hid_usage.h"

namespace cfg {

// -----------------------------------------------------------------------------
//  Left stick (WASD)
// -----------------------------------------------------------------------------
enum class Socd : uint8_t {
  Neutral,        // A+D held -> X = 0 (clean opposite-cardinal cancellation)
  LastInputWins,  // A held, then D pressed -> D wins until released
};
constexpr Socd  LS_SOCD_MODE          = Socd::Neutral;
constexpr float LS_WALK_SCALE         = 0.50f;  // stick magnitude while Walk is held
// true : diagonals are normalised onto the unit circle (like a real gate).
// false: diagonals are full (32767, 32767), i.e. a square gate.
constexpr bool  LS_CIRCULAR_DIAGONALS = true;

// -----------------------------------------------------------------------------
//  Mouse -> Right stick translation (see stick_translator.cpp for the maths)
// -----------------------------------------------------------------------------
enum class DeadzoneShape : uint8_t { Radial, Axial };

struct StickTuning {
  // Mouse speed (counts per second, after sensitivity) that maps to 100 %
  // stick deflection BEFORE the curve. Lower = faster camera.
  // Example: 1600 DPI mouse, 5000 cps = 3.1 inches/second for full turn.
  float full_scale_cps;

  float sensitivity;        // overall multiplier (runtime adjustable with hotkeys)
  float y_ratio;            // Y sensitivity relative to X (1.0 = same)
  bool  invert_y;

  // Inner deadzone compensation ("anti-deadzone"): any non-zero motion jumps
  // straight to this fraction of full deflection, so micro movements are not
  // eaten by the game's own stick deadzone. Set it to the game's deadzone,
  // typically 0.15 .. 0.30. 0 disables it.
  float anti_deadzone;
  DeadzoneShape deadzone_shape;  // match the game: most modern titles are Radial

  // Max turn cap: largest deflection we ever output (0..1). Lower it if the
  // game's max turn speed is too fast at full stick.
  float max_deflection;

  // Response curve: out = in ^ exponent on the 0..1 magnitude.
  //   1.0 = linear, <1.0 = more responsive to small motions, >1.0 = finer aim.
  float curve_exponent;

  // Velocity smoothing time constant (ms): a light exponential moving average
  // applied after the interval-aware velocity estimate (see
  // stick_translator.cpp). It hides USB-frame / tick phase jitter. 0 = off.
  float smoothing_ms;

  // When no motion arrives for max(stop_timeout_ms, stop_timeout_reports x
  // the measured mouse report interval), the hand has stopped. The stick then
  // decays with stop_decay_ms (0 = instant) and snaps to exactly 0.
  // The interval term keeps slow (125 Hz) mice from stuttering between reports
  // while letting 1000 Hz mice stop within a few milliseconds.
  float stop_timeout_ms;
  float stop_timeout_reports;
  float stop_decay_ms;

  // Normalised speed below which the output is forced to exactly 0. The
  // larger value applies while stopping, guaranteeing zero drift at rest.
  float zero_snap_moving;
  float zero_snap_stopping;
};

constexpr StickTuning MOUSE_AIM = {
  /* full_scale_cps       */ 5000.0f,
  /* sensitivity          */ 1.0f,
  /* y_ratio              */ 1.0f,
  /* invert_y             */ false,
  /* anti_deadzone        */ 0.20f,
  /* deadzone_shape       */ DeadzoneShape::Radial,
  /* max_deflection       */ 1.0f,
  /* curve_exponent       */ 1.0f,
  /* smoothing_ms         */ 4.0f,
  /* stop_timeout_ms      */ 4.0f,
  /* stop_timeout_reports */ 2.5f,
  /* stop_decay_ms        */ 3.0f,
  /* zero_snap_moving     */ 0.002f,
  /* zero_snap_stopping   */ 0.03f,
};

constexpr float SENS_STEP = 1.10f;   // multiplier per SensUp / SensDown press
constexpr float SENS_MIN  = 0.10f;
constexpr float SENS_MAX  = 10.0f;

// -----------------------------------------------------------------------------
//  Mapping targets
// -----------------------------------------------------------------------------
enum class Target : uint8_t {
  None,
  // Face / shoulder / system buttons
  A, B, X, Y, LB, RB, Start, Back, Guide, L3, R3,
  DpadUp, DpadDown, DpadLeft, DpadRight,
  // Analog triggers (digital source -> TRIGGER_PRESSED_VALUE)
  LT, RT,
  // Left stick directions (WASD)
  LsUp, LsDown, LsLeft, LsRight,
  // Right stick directions (digital camera keys, added on top of the mouse)
  RsUp, RsDown, RsLeft, RsRight,
  // Modifiers / runtime actions
  Walk,            // hold: left stick magnitude * LS_WALK_SCALE
  ToggleMouseAim,  // press: pause / resume mouse -> right stick
  SensUp,          // press: sensitivity * SENS_STEP
  SensDown,        // press: sensitivity / SENS_STEP
  SensReset,       // press: sensitivity back to MOUSE_AIM.sensitivity
};

constexpr uint8_t TRIGGER_PRESSED_VALUE = 255;

struct KeyBinding {
  uint8_t key;     // HID keyboard usage (HID_KEY_*), modifiers are 0xE0..0xE7
  Target  target;
};

// Several keys may drive the same target (logical OR).
// Modifier keys use their usage IDs directly:
//   0xE0 LCtrl, 0xE1 LShift, 0xE2 LAlt, 0xE3 LGUI,
//   0xE4 RCtrl, 0xE5 RShift, 0xE6 RAlt, 0xE7 RGUI
constexpr KeyBinding KEY_MAP[] = {
  // Movement
  {key::W, Target::LsUp},
  {key::S, Target::LsDown},
  {key::A, Target::LsLeft},
  {key::D, Target::LsRight},
  {key::ALT_LEFT, Target::Walk},          // half tilt / walk

  // Face buttons
  {key::SPACE,        Target::A},         // jump / confirm
  {key::CONTROL_LEFT, Target::B},         // crouch / back
  {key::C,            Target::B},
  {key::R,            Target::X},         // reload / interact
  {key::E,            Target::X},
  {key::F,            Target::Y},         // swap / use
  {key::BACKSPACE,    Target::B},         // menu back

  // Shoulders / triggers
  {key::Q,     Target::LB},
  {key::G,     Target::RB},
  {key::Z,     Target::LT},
  {key::X,     Target::RT},

  // Stick clicks
  {key::SHIFT_LEFT, Target::L3},          // sprint
  {key::V,          Target::R3},          // melee

  // System
  {key::ESCAPE, Target::Start},
  {key::ENTER,  Target::Start},
  {key::TAB,    Target::Back},
  {key::M,      Target::Back},
  {key::HOME,   Target::Guide},

  // D-pad
  {key::ARROW_UP,    Target::DpadUp},
  {key::ARROW_DOWN,  Target::DpadDown},
  {key::ARROW_LEFT,  Target::DpadLeft},
  {key::ARROW_RIGHT, Target::DpadRight},
  {key::DIGIT_1, Target::DpadUp},
  {key::DIGIT_2, Target::DpadRight},
  {key::DIGIT_3, Target::DpadDown},
  {key::DIGIT_4, Target::DpadLeft},

  // Digital right stick (menus, map panning, games that ignore small input)
  {key::I, Target::RsUp},
  {key::K, Target::RsDown},
  {key::J, Target::RsLeft},
  {key::L, Target::RsRight},

  // Runtime controls
  {key::F8,          Target::ToggleMouseAim},
  {key::PAGE_UP,     Target::SensUp},
  {key::PAGE_DOWN,   Target::SensDown},
  {key::END,         Target::SensReset},
};

// -----------------------------------------------------------------------------
//  Mouse buttons and wheel
// -----------------------------------------------------------------------------
constexpr uint8_t MOUSE_LEFT    = 0x01;
constexpr uint8_t MOUSE_RIGHT   = 0x02;
constexpr uint8_t MOUSE_MIDDLE  = 0x04;
constexpr uint8_t MOUSE_BACK    = 0x08;  // side button 4
constexpr uint8_t MOUSE_FORWARD = 0x10;  // side button 5

struct MouseBinding {
  uint8_t button_mask;
  Target  target;
};

constexpr MouseBinding MOUSE_MAP[] = {
  {MOUSE_LEFT,    Target::RT},   // fire
  {MOUSE_RIGHT,   Target::LT},   // aim down sights
  {MOUSE_MIDDLE,  Target::R3},
  {MOUSE_BACK,    Target::LB},
  {MOUSE_FORWARD, Target::RB},
};

// Each wheel detent becomes one tap of the target button.
constexpr Target   WHEEL_UP_TARGET   = Target::Y;         // next weapon
constexpr Target   WHEEL_DOWN_TARGET = Target::DpadDown;
constexpr uint32_t WHEEL_PRESS_MS    = 40;  // how long each tap is held
constexpr uint32_t WHEEL_RELEASE_MS  = 30;  // gap between queued taps
constexpr uint8_t  WHEEL_MAX_QUEUED  = 4;   // ignore fast spins beyond this

}  // namespace cfg
