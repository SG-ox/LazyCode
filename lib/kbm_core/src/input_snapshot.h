// =============================================================================
//  input_snapshot.h : one moment of keyboard + mouse state, as consumed by
//  InputMapper. Filled by the USB host (firmware) or by Windows hooks (desktop).
// =============================================================================
#pragma once

#include <stdint.h>

constexpr int KEY_BITMAP_WORDS = 8;  // 256 HID keyboard usages

struct InputSnapshot {
  uint32_t keys[KEY_BITMAP_WORDS];  // bit n = HID usage n is held (0xE0..0xE7 = modifiers)
  uint8_t  mouse_buttons;           // bit0 L, bit1 R, bit2 M, bit3 back, bit4 forward
  int32_t  mouse_dx;                // counts accumulated since the previous snapshot
  int32_t  mouse_dy;
  int32_t  wheel;                   // detents since the previous snapshot, + = away from user
  uint8_t  keyboards;               // keyboards present
  uint8_t  mice;                    // mice present
  uint8_t  usb_devices;             // all devices on the host port (firmware only)
  uint32_t reports;                 // activity counter

  bool key(uint8_t usage) const {
    return (keys[usage >> 5] >> (usage & 31)) & 1u;
  }
  void set_key(uint8_t usage, bool down) {
    const uint32_t m = 1u << (usage & 31);
    if (down) keys[usage >> 5] |= m;
    else      keys[usage >> 5] &= ~m;
  }
};
