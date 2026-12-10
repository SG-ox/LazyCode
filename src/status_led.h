// =============================================================================
//  status_led.h : onboard WS2812 NeoPixel status indicator.
//
//    red     : no keyboard or mouse on the USB-A port
//    yellow  : something connected, but not both a keyboard AND a mouse
//    green   : keyboard and mouse active
//    purple  : mouse aim paused (F8 by default)
//    blinking: the PC has not configured the XInput device (yet)
//
//  The pixel is driven by a cycle-timed bit-bang instead of PIO: Pico-PIO-USB
//  already occupies most PIO instruction memory on both PIO blocks, and a
//  single 24-bit frame (30 us with interrupts off on Core 0 only) is harmless.
// =============================================================================
#pragma once

#include <stdint.h>

namespace status_led {

void begin();
void update(uint8_t keyboards, uint8_t mice, uint8_t usb_devices,
            bool pc_connected, bool aim_enabled, uint32_t now_ms);

}  // namespace status_led
