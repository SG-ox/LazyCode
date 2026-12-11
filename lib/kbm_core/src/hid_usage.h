// =============================================================================
//  hid_usage.h : USB HID keyboard usage IDs (HID Usage Tables, page 0x07).
//
//  Both builds speak this one key language:
//    * firmware : the USB keyboard reports these codes directly
//    * desktop  : Windows scan codes are converted to these codes
//  so KEY_MAP in mapping_config.h works unchanged on PC and on the board.
//  Codes name PHYSICAL key positions (US layout names), independent of the
//  layout selected in Windows. WASD stays WASD on QWERTZ / Romanian layouts.
// =============================================================================
#pragma once

#include <stdint.h>

namespace key {

constexpr uint8_t A = 0x04, B = 0x05, C = 0x06, D = 0x07, E = 0x08, F = 0x09,
                  G = 0x0A, H = 0x0B, I = 0x0C, J = 0x0D, K = 0x0E, L = 0x0F,
                  M = 0x10, N = 0x11, O = 0x12, P = 0x13, Q = 0x14, R = 0x15,
                  S = 0x16, T = 0x17, U = 0x18, V = 0x19, W = 0x1A, X = 0x1B,
                  Y = 0x1C, Z = 0x1D;

constexpr uint8_t DIGIT_1 = 0x1E, DIGIT_2 = 0x1F, DIGIT_3 = 0x20, DIGIT_4 = 0x21,
                  DIGIT_5 = 0x22, DIGIT_6 = 0x23, DIGIT_7 = 0x24, DIGIT_8 = 0x25,
                  DIGIT_9 = 0x26, DIGIT_0 = 0x27;

constexpr uint8_t ENTER = 0x28, ESCAPE = 0x29, BACKSPACE = 0x2A, TAB = 0x2B,
                  SPACE = 0x2C, MINUS = 0x2D, EQUAL = 0x2E, BRACKET_LEFT = 0x2F,
                  BRACKET_RIGHT = 0x30, BACKSLASH = 0x31, EUROPE_1 = 0x32,
                  SEMICOLON = 0x33, APOSTROPHE = 0x34, GRAVE = 0x35, COMMA = 0x36,
                  PERIOD = 0x37, SLASH = 0x38, CAPS_LOCK = 0x39;

constexpr uint8_t F1 = 0x3A, F2 = 0x3B, F3 = 0x3C, F4 = 0x3D, F5 = 0x3E, F6 = 0x3F,
                  F7 = 0x40, F8 = 0x41, F9 = 0x42, F10 = 0x43, F11 = 0x44, F12 = 0x45;

constexpr uint8_t PRINT_SCREEN = 0x46, SCROLL_LOCK = 0x47, PAUSE = 0x48,
                  INSERT = 0x49, HOME = 0x4A, PAGE_UP = 0x4B, DELETE_KEY = 0x4C,
                  END = 0x4D, PAGE_DOWN = 0x4E, ARROW_RIGHT = 0x4F, ARROW_LEFT = 0x50,
                  ARROW_DOWN = 0x51, ARROW_UP = 0x52;

constexpr uint8_t NUM_LOCK = 0x53, KEYPAD_DIVIDE = 0x54, KEYPAD_MULTIPLY = 0x55,
                  KEYPAD_SUBTRACT = 0x56, KEYPAD_ADD = 0x57, KEYPAD_ENTER = 0x58,
                  KEYPAD_1 = 0x59, KEYPAD_2 = 0x5A, KEYPAD_3 = 0x5B, KEYPAD_4 = 0x5C,
                  KEYPAD_5 = 0x5D, KEYPAD_6 = 0x5E, KEYPAD_7 = 0x5F, KEYPAD_8 = 0x60,
                  KEYPAD_9 = 0x61, KEYPAD_0 = 0x62, KEYPAD_DECIMAL = 0x63;

constexpr uint8_t EUROPE_2 = 0x64, APPLICATION = 0x65;

constexpr uint8_t F13 = 0x68, F14 = 0x69, F15 = 0x6A, F16 = 0x6B, F17 = 0x6C,
                  F18 = 0x6D, F19 = 0x6E, F20 = 0x6F, F21 = 0x70, F22 = 0x71,
                  F23 = 0x72, F24 = 0x73;

constexpr uint8_t CONTROL_LEFT = 0xE0, SHIFT_LEFT = 0xE1, ALT_LEFT = 0xE2, GUI_LEFT = 0xE3,
                  CONTROL_RIGHT = 0xE4, SHIFT_RIGHT = 0xE5, ALT_RIGHT = 0xE6, GUI_RIGHT = 0xE7;

}  // namespace key
