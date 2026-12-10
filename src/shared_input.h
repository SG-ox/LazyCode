// =============================================================================
//  shared_input.h : thread-safe hand-off of input state from Core 1 (USB host)
//  to Core 0 (translation + XInput device).
//
//  Design
//  ------
//  * Level state (key bitmap, mouse buttons, device counts) is simply
//    overwritten by Core 1 with the latest value.
//  * Mouse motion and wheel are ACCUMULATED by Core 1 and drained by Core 0.
//    A plain double buffer would lose counts when Core 1 writes twice between
//    two Core 0 reads, so accumulators are the only correct choice for
//    relative devices.
//  * Both are guarded by one RP2040 hardware spin lock (critical_section_t).
//    Every critical section is a handful of word copies (well under 1 us), so
//    neither the PIO USB host timing on Core 1 nor the 1 kHz tick on Core 0
//    is disturbed.
// =============================================================================
#pragma once

#include <stdint.h>

constexpr int KEY_BITMAP_WORDS = 8;  // 256 HID keyboard usages

struct InputSnapshot {
  uint32_t keys[KEY_BITMAP_WORDS];  // bit n = HID usage n is held (0xE0..0xE7 = modifiers)
  uint8_t  mouse_buttons;           // bit0 L, bit1 R, bit2 M, bit3 back, bit4 forward ...
  int32_t  mouse_dx;                // counts accumulated since the previous take()
  int32_t  mouse_dy;
  int32_t  wheel;                   // detents since the previous take(), + = away from user
  uint8_t  keyboards;               // currently mounted keyboard devices
  uint8_t  mice;                    // currently mounted mouse devices
  uint8_t  usb_devices;             // all mounted devices on the host port (incl. hubs)
  uint32_t reports;                 // total HID reports processed (activity counter)

  bool key(uint8_t usage) const {
    return (keys[usage >> 5] >> (usage & 31)) & 1u;
  }
};

namespace shared_input {

// Call once on Core 0 before Core 1 starts using it. Core 1 waits on ready().
void init();
bool ready();

// ---- Core 1 (producer) ----
void set_keys(const uint32_t keys[KEY_BITMAP_WORDS]);
void set_mouse_buttons(uint8_t buttons);
void add_mouse_motion(int32_t dx, int32_t dy, int32_t wheel);
void set_device_counts(uint8_t keyboards, uint8_t mice, uint8_t usb_devices);
void clear_motion();  // drop pending motion (used when the last mouse unplugs)

// ---- Core 0 (consumer) ----
// Copies the full state into `out` and resets the motion accumulators.
void take(InputSnapshot& out);

}  // namespace shared_input
