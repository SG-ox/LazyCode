// =============================================================================
//  hid_report_parser.h : minimal HID report-descriptor parser.
//
//  Why not boot protocol?
//  Boot protocol mice report dx/dy as 8-bit values (-127..127). A 1000 Hz
//  gaming mouse at high DPI easily exceeds that per poll, so motion would be
//  clipped exactly when you flick. In REPORT protocol, mice send 12- or 16-bit
//  deltas, keyboards may send NKRO bitmaps, and fields sit at device-specific
//  bit offsets. This parser extracts just the fields the bridge needs.
//
//  Boot protocol is still used as a fallback for any boot-capable interface
//  whose descriptor we cannot make sense of.
// =============================================================================
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace hid {

struct Field {
  uint16_t bit_offset = 0;  // offset inside the report payload (after the report ID byte)
  uint8_t  bit_size   = 0;  // 0 = field not present
  bool     is_signed  = false;
  bool present() const { return bit_size != 0; }
};

constexpr int MAX_MOUSE_BUTTONS = 8;

struct MouseLayout {
  bool     valid = false;
  uint8_t  report_id = 0;
  uint8_t  button_count = 0;
  uint16_t button_bit[MAX_MOUSE_BUTTONS] = {};  // 1-bit fields, button 1..N
  Field    x, y, wheel;
};

struct KeyboardLayout {
  bool    valid = false;
  uint8_t report_id = 0;

  // Variable 1-bit fields: modifiers (0xE0..0xE7) and NKRO bitmaps.
  struct BitRange { uint16_t bit_offset; uint8_t first_usage; uint16_t count; };
  static constexpr int MAX_RANGES = 6;
  BitRange ranges[MAX_RANGES] = {};
  uint8_t  range_count = 0;

  // Array fields: the classic 6KRO "list of pressed key codes".
  struct ArrayField { uint16_t bit_offset; uint8_t bit_size; uint8_t count; uint8_t usage_min; };
  static constexpr int MAX_ARRAYS = 2;
  ArrayField arrays[MAX_ARRAYS] = {};
  uint8_t    array_count = 0;
};

// Everything the bridge cares about inside one HID interface.
struct InterfaceLayout {
  bool uses_report_ids = false;
  static constexpr int MAX_MICE = 2;
  static constexpr int MAX_KEYBOARDS = 2;
  MouseLayout    mice[MAX_MICE];
  KeyboardLayout keyboards[MAX_KEYBOARDS];
  uint8_t mouse_count = 0;
  uint8_t keyboard_count = 0;

  bool has_mouse() const { return mouse_count > 0; }
  bool has_keyboard() const { return keyboard_count > 0; }
};

// Parse a report descriptor. Returns true if at least one mouse or keyboard
// report layout was found.
bool parse_report_descriptor(const uint8_t* desc, size_t len, InterfaceLayout& out);

// Fixed layouts for boot protocol (HID 1.11 appendix B).
void make_boot_keyboard(InterfaceLayout& out);
void make_boot_mouse(InterfaceLayout& out);

// Read a little-endian bit field from a report payload. Returns 0 when the
// field lies (partly) outside the received data.
int32_t read_field(const uint8_t* data, size_t len, const Field& f);
bool    read_bit(const uint8_t* data, size_t len, uint16_t bit_offset);
uint32_t read_bits(const uint8_t* data, size_t len, uint16_t bit_offset, uint8_t bit_size);

}  // namespace hid
