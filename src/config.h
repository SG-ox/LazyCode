// =============================================================================
//  config.h : firmware-only settings (pins, USB identity, LED, timing).
//
//  Key mapping and mouse-aim tuning are shared with the desktop app: the
//  firmware uses the built-in profile in lib/kbm_core/src/default_profile.cpp.
// =============================================================================
#pragma once

#include <stdint.h>
#include "profile.h"  // shared mapping + aim tuning types (lib/kbm_core)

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

}  // namespace cfg
