// =============================================================================
//  xinput_device.h : software Xbox 360 (XInput) controller on the native
//  USB-C device port, implemented as a custom TinyUSB class driver.
//
//  How it plugs into Adafruit TinyUSB
//  ----------------------------------
//  1. XInputInterface derives from Adafruit_USBD_Interface. When it is added
//     with TinyUSBDevice.addInterface(), it allocates an interface number and
//     one IN + one OUT endpoint and writes the Xbox 360 interface descriptor
//     (class 0xFF, subclass 0x5D, protocol 0x01) into the configuration.
//  2. usbd_app_driver_get_cb() (weak in TinyUSB) is overridden to register an
//     application class driver. App drivers are probed BEFORE the built-in
//     vendor driver, so our open() claims the 0xFF/0x5D/0x01 interface.
//  3. The default CDC serial interface is removed so Windows sees exactly one
//     XInput pad and binds xusb22.sys with no driver install.
// =============================================================================
#pragma once

#include <stdint.h>

// The 20-byte XInput input report, byte-for-byte what xusb22.sys expects.
struct __attribute__((packed)) XInputReport {
  uint8_t  msg_type = 0x00;   // 0x00 = input report
  uint8_t  msg_len  = 0x14;   // 20 bytes
  uint16_t buttons  = 0;      // XINPUT_GAMEPAD_* bit field (see XBTN below)
  uint8_t  lt = 0, rt = 0;    // 0..255
  int16_t  lx = 0, ly = 0;    // -32768..32767, +Y = up
  int16_t  rx = 0, ry = 0;
  uint8_t  reserved[6] = {};

  bool operator==(const XInputReport& o) const;
  bool operator!=(const XInputReport& o) const { return !(*this == o); }
};
static_assert(sizeof(XInputReport) == 20, "XInput report must be 20 bytes");

// wButtons bits (identical to XINPUT_GAMEPAD_* in XInput.h; Guide is 0x0400)
namespace XBTN {
constexpr uint16_t DPAD_UP    = 0x0001;
constexpr uint16_t DPAD_DOWN  = 0x0002;
constexpr uint16_t DPAD_LEFT  = 0x0004;
constexpr uint16_t DPAD_RIGHT = 0x0008;
constexpr uint16_t START      = 0x0010;
constexpr uint16_t BACK       = 0x0020;
constexpr uint16_t L3         = 0x0040;
constexpr uint16_t R3         = 0x0080;
constexpr uint16_t LB         = 0x0100;
constexpr uint16_t RB         = 0x0200;
constexpr uint16_t GUIDE      = 0x0400;
constexpr uint16_t A          = 0x1000;
constexpr uint16_t B          = 0x2000;
constexpr uint16_t X          = 0x4000;
constexpr uint16_t Y          = 0x8000;
}  // namespace XBTN

namespace xinput {

// Core 0, from setup(): replaces the default USB configuration with a single
// XInput interface and re-enumerates.
void begin();

// True once the PC has configured the device and it is not suspended.
bool ready();

// Queue a report on the IN endpoint. Returns false if the endpoint is still
// busy with the previous report (try again next loop) or the device is not
// ready. Never blocks.
bool send(const XInputReport& r);

// Wake a suspended PC (if it allowed remote wakeup).
void wake_host();

// Last rumble request from the game (0..255 each), and LED ring pattern.
uint8_t rumble_large();
uint8_t rumble_small();
uint8_t led_pattern();

}  // namespace xinput
