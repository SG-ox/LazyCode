// =============================================================================
//  config.h : every user-tunable setting for the HID -> XInput bridge.
//
//  Edit this file, rebuild, flash. Nothing else needs to change for normal
//  re-mapping or aim tuning.
// =============================================================================
#pragma once

#include <stdint.h>
#include "class/hid/hid.h"   // HID_KEY_* usage constants from TinyUSB

namespace cfg {

// -----------------------------------------------------------------------------
//  Hardware (Adafruit Feather RP2040 with USB Type A Host, product #5723)
//  These come from the arduino-pico board variant; listed here for reference.
// -----------------------------------------------------------------------------
constexpr uint8_t PIN_HOST_DP   = 16;  // PIN_USB_HOST_DP : USB-A D+
constexpr uint8_t PIN_HOST_DM   = 17;  // PIN_USB_HOST_DM : USB-A D- (must be D+ + 1)
constexpr uint8_t PIN_HOST_5V   = 18;  // PIN_5V_EN       : USB-A VBUS switch, HIGH = on
constexpr uint8_t PIN_PIXEL     = 21;  // PIN_NEOPIXEL    : WS2812 data
constexpr uint8_t PIN_PIXEL_PWR = 20;  // NEOPIXEL_POWER  : WS2812 power, HIGH = on

// -----------------------------------------------------------------------------
//  USB device identity (what Windows sees on the USB-C port)
// -----------------------------------------------------------------------------
// The Xbox 360 wired controller VID/PID gets the in-box xusb22.sys driver with
// no install, and every XInput title recognises it. The interface itself is
// class 0xFF / subclass 0x5D / protocol 0x01, which is what xusb22 binds to.
constexpr uint16_t DEV_VID          = 0x045E;
constexpr uint16_t DEV_PID          = 0x028E;
constexpr uint16_t DEV_BCD          = 0x0114;
constexpr const char* DEV_MANUFACTURER = "LazyCode";
constexpr const char* DEV_PRODUCT  = "KBM XInput Bridge";
constexpr uint16_t DEV_MAX_POWER_MA = 500;   // powers the hub + keyboard + mouse

// XInput IN endpoint polling interval in ms. 1 = 1000 Hz reports to the PC.
constexpr uint8_t XINPUT_IN_INTERVAL_MS  = 1;
constexpr uint8_t XINPUT_OUT_INTERVAL_MS = 8;

// -----------------------------------------------------------------------------
//  Timing
// -----------------------------------------------------------------------------
constexpr uint32_t TRANSLATE_TICK_US = 1000;  // Core 0 translation rate (1 kHz)
constexpr uint32_t LED_UPDATE_MS     = 20;

// Debug log on Serial1 (TX = GPIO0, 115200 8N1). USB CDC is intentionally
// disabled so the PC sees a pure, single-interface Xbox 360 pad.
constexpr bool DEBUG_UART = true;

// -----------------------------------------------------------------------------
//  Status LED colours (R, G, B), 0..255 before brightness scaling
// -----------------------------------------------------------------------------
constexpr uint8_t LED_BRIGHTNESS = 40;  // 0..255 global scale; the pixel is bright
struct Rgb { uint8_t r, g, b; };
constexpr Rgb LED_NO_DEVICES = {255,   0,   0};  // red    : nothing on the host port
constexpr Rgb LED_PARTIAL    = {255, 160,   0};  // yellow : hub only, or only KB / only mouse
constexpr Rgb LED_READY      = {  0, 255,   0};  // green  : keyboard AND mouse active
constexpr Rgb LED_AIM_PAUSED = {160,   0, 255};  // purple : mouse-aim toggled off
// While the PC has not configured the XInput device, the colour blinks at 2 Hz.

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
  {HID_KEY_W, Target::LsUp},
  {HID_KEY_S, Target::LsDown},
  {HID_KEY_A, Target::LsLeft},
  {HID_KEY_D, Target::LsRight},
  {HID_KEY_ALT_LEFT, Target::Walk},          // half tilt / walk

  // Face buttons
  {HID_KEY_SPACE,        Target::A},         // jump / confirm
  {HID_KEY_CONTROL_LEFT, Target::B},         // crouch / back
  {HID_KEY_C,            Target::B},
  {HID_KEY_R,            Target::X},         // reload / interact
  {HID_KEY_E,            Target::X},
  {HID_KEY_F,            Target::Y},         // swap / use
  {HID_KEY_BACKSPACE,    Target::B},         // menu back

  // Shoulders / triggers
  {HID_KEY_Q,     Target::LB},
  {HID_KEY_G,     Target::RB},
  {HID_KEY_Z,     Target::LT},
  {HID_KEY_X,     Target::RT},

  // Stick clicks
  {HID_KEY_SHIFT_LEFT, Target::L3},          // sprint
  {HID_KEY_V,          Target::R3},          // melee

  // System
  {HID_KEY_ESCAPE, Target::Start},
  {HID_KEY_ENTER,  Target::Start},
  {HID_KEY_TAB,    Target::Back},
  {HID_KEY_M,      Target::Back},
  {HID_KEY_HOME,   Target::Guide},

  // D-pad
  {HID_KEY_ARROW_UP,    Target::DpadUp},
  {HID_KEY_ARROW_DOWN,  Target::DpadDown},
  {HID_KEY_ARROW_LEFT,  Target::DpadLeft},
  {HID_KEY_ARROW_RIGHT, Target::DpadRight},
  {HID_KEY_1, Target::DpadUp},
  {HID_KEY_2, Target::DpadRight},
  {HID_KEY_3, Target::DpadDown},
  {HID_KEY_4, Target::DpadLeft},

  // Digital right stick (menus, map panning, games that ignore small input)
  {HID_KEY_I, Target::RsUp},
  {HID_KEY_K, Target::RsDown},
  {HID_KEY_J, Target::RsLeft},
  {HID_KEY_L, Target::RsRight},

  // Runtime controls
  {HID_KEY_F8,          Target::ToggleMouseAim},
  {HID_KEY_PAGE_UP,     Target::SensUp},
  {HID_KEY_PAGE_DOWN,   Target::SensDown},
  {HID_KEY_END,         Target::SensReset},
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
