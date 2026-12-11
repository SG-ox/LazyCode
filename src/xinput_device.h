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

#include "xinput_report.h"  // XInputReport + XBTN bits (lib/kbm_core)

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
