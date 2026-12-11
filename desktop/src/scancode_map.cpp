#include "scancode_map.h"

#include "hid_usage.h"

namespace {

// Scan code set 1 "make" codes without the E0 prefix -> HID usage.
const uint8_t kNormal[0x80] = {
  /* 0x00 */ 0, key::ESCAPE, key::DIGIT_1, key::DIGIT_2, key::DIGIT_3, key::DIGIT_4,
             key::DIGIT_5, key::DIGIT_6,
  /* 0x08 */ key::DIGIT_7, key::DIGIT_8, key::DIGIT_9, key::DIGIT_0, key::MINUS, key::EQUAL,
             key::BACKSPACE, key::TAB,
  /* 0x10 */ key::Q, key::W, key::E, key::R, key::T, key::Y, key::U, key::I,
  /* 0x18 */ key::O, key::P, key::BRACKET_LEFT, key::BRACKET_RIGHT, key::ENTER,
             key::CONTROL_LEFT, key::A, key::S,
  /* 0x20 */ key::D, key::F, key::G, key::H, key::J, key::K, key::L, key::SEMICOLON,
  /* 0x28 */ key::APOSTROPHE, key::GRAVE, key::SHIFT_LEFT, key::BACKSLASH, key::Z, key::X,
             key::C, key::V,
  /* 0x30 */ key::B, key::N, key::M, key::COMMA, key::PERIOD, key::SLASH, key::SHIFT_RIGHT,
             key::KEYPAD_MULTIPLY,
  /* 0x38 */ key::ALT_LEFT, key::SPACE, key::CAPS_LOCK, key::F1, key::F2, key::F3, key::F4,
             key::F5,
  /* 0x40 */ key::F6, key::F7, key::F8, key::F9, key::F10, key::NUM_LOCK, key::SCROLL_LOCK,
             key::KEYPAD_7,
  /* 0x48 */ key::KEYPAD_8, key::KEYPAD_9, key::KEYPAD_SUBTRACT, key::KEYPAD_4, key::KEYPAD_5,
             key::KEYPAD_6, key::KEYPAD_ADD, key::KEYPAD_1,
  /* 0x50 */ key::KEYPAD_2, key::KEYPAD_3, key::KEYPAD_0, key::KEYPAD_DECIMAL, 0, 0,
             key::EUROPE_2 /* ISO key left of Z */, key::F11,
  /* 0x58 */ key::F12, 0, 0, 0, 0, 0, 0, 0,
  /* 0x60 */ 0, 0, 0, 0, key::F13, key::F14, key::F15, key::F16,
  /* 0x68 */ key::F17, key::F18, key::F19, key::F20, key::F21, key::F22, key::F23, 0,
  /* 0x70 */ 0, 0, 0, 0, 0, 0, key::F24, 0,
  /* 0x78 */ 0, 0, 0, 0, 0, 0, 0, 0,
};

// Scan codes with the E0 (extended) prefix.
uint8_t extended_to_hid(uint32_t sc) {
  switch (sc) {
    case 0x1C: return key::KEYPAD_ENTER;
    case 0x1D: return key::CONTROL_RIGHT;
    case 0x35: return key::KEYPAD_DIVIDE;
    case 0x37: return key::PRINT_SCREEN;
    case 0x38: return key::ALT_RIGHT;
    case 0x45: return key::NUM_LOCK;
    case 0x47: return key::HOME;
    case 0x48: return key::ARROW_UP;
    case 0x49: return key::PAGE_UP;
    case 0x4B: return key::ARROW_LEFT;
    case 0x4D: return key::ARROW_RIGHT;
    case 0x4F: return key::END;
    case 0x50: return key::ARROW_DOWN;
    case 0x51: return key::PAGE_DOWN;
    case 0x52: return key::INSERT;
    case 0x53: return key::DELETE_KEY;
    case 0x5B: return key::GUI_LEFT;
    case 0x5C: return key::GUI_RIGHT;
    case 0x5D: return key::APPLICATION;
    default:   return 0;  // includes E0 2A / E0 36 "fake shifts"
  }
}

constexpr uint32_t VK_PAUSE_ = 0x13;
constexpr uint32_t VK_NUMLOCK_ = 0x90;
constexpr uint32_t VK_SNAPSHOT_ = 0x2C;

}  // namespace

uint8_t scancode_to_hid(uint32_t sc, bool extended, uint32_t vk) {
  // Keys whose scan codes are ambiguous in low-level hooks.
  if (vk == VK_PAUSE_) return key::PAUSE;
  if (vk == VK_NUMLOCK_) return key::NUM_LOCK;
  if (vk == VK_SNAPSHOT_) return key::PRINT_SCREEN;

  // AltGr (Romanian, German, ... layouts) makes Windows inject a fake Left
  // Ctrl with scan code 0x21D. Values above 0xFF are never real keys.
  if (sc > 0xFF) return 0;

  if (extended) return extended_to_hid(sc);
  return sc < 0x80 ? kNormal[sc] : 0;
}
