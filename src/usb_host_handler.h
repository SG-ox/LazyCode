// =============================================================================
//  usb_host_handler.h : Core 1. PIO USB host on the Feather's USB-A port.
//
//  Enumerates a hub plus any number of keyboards / mice behind it (limited by
//  CFG_TUH_DEVICE_MAX = 4 devices incl. the hub, CFG_TUH_HID = 12 interfaces),
//  parses their HID reports and publishes the result via shared_input.
// =============================================================================
#pragma once

namespace usb_host {

// Called from setup1(): powers the USB-A port and starts the PIO host stack.
void begin();

// Called from loop1(): runs tuh_task(). Must be called continuously.
void task();

}  // namespace usb_host
