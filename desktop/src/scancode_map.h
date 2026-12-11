// =============================================================================
//  scancode_map.h : Windows keyboard scan code -> USB HID usage.
//
//  Scan codes identify the PHYSICAL key, so mappings are layout independent
//  (WASD is WASD on US, Romanian, QWERTZ ... layouts). The HID usage is the
//  same code the firmware receives from a USB keyboard, which is why the
//  shared KEY_MAP works on both.
// =============================================================================
#pragma once

#include <stdint.h>

// scan_code / extended / vk come straight from KBDLLHOOKSTRUCT.
// Returns 0 for keys that have no mapping (or fake keys Windows injects).
uint8_t scancode_to_hid(uint32_t scan_code, bool extended, uint32_t vk);
