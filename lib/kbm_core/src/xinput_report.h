// =============================================================================
//  xinput_report.h : the Xbox 360 controller state.
//
//  The layout is byte-for-byte the 20-byte USB input report of a wired Xbox
//  360 pad (what the firmware sends). The desktop app copies the same fields
//  into ViGEm's XUSB_REPORT, which uses identical button bits and ranges.
// =============================================================================
#pragma once

#include <stdint.h>
#include <string.h>

#pragma pack(push, 1)
struct XInputReport {
  uint8_t  msg_type = 0x00;   // 0x00 = input report
  uint8_t  msg_len  = 0x14;   // 20 bytes
  uint16_t buttons  = 0;      // XINPUT_GAMEPAD_* bit field (see XBTN below)
  uint8_t  lt = 0, rt = 0;    // 0..255
  int16_t  lx = 0, ly = 0;    // -32768..32767, +Y = up
  int16_t  rx = 0, ry = 0;
  uint8_t  reserved[6] = {};

  bool operator==(const XInputReport& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
  bool operator!=(const XInputReport& o) const { return !(*this == o); }
};
#pragma pack(pop)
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
