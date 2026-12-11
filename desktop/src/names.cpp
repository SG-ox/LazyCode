#include "names.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace names {
namespace {

std::string lower(const std::string& s) {
  std::string r = s;
  for (auto& c : r) c = (char)tolower((unsigned char)c);
  // Spaces, dashes and underscores are ignored: "Left Shift" == "left_shift".
  std::string out;
  for (char c : r)
    if (c != ' ' && c != '_' && c != '-') out += c;
  return out;
}

struct KeyName { uint8_t usage; const char* name; };

// First entry for a usage is its canonical name; later ones are aliases.
const KeyName KEYS[] = {
  {key::ENTER, "Enter"}, {key::ESCAPE, "Escape"}, {key::BACKSPACE, "Backspace"},
  {key::TAB, "Tab"}, {key::SPACE, "Space"}, {key::MINUS, "Minus"}, {key::EQUAL, "Equal"},
  {key::BRACKET_LEFT, "LeftBracket"}, {key::BRACKET_RIGHT, "RightBracket"},
  {key::BACKSLASH, "Backslash"}, {key::EUROPE_1, "NonUSHash"}, {key::SEMICOLON, "Semicolon"},
  {key::APOSTROPHE, "Apostrophe"}, {key::GRAVE, "Grave"}, {key::COMMA, "Comma"},
  {key::PERIOD, "Period"}, {key::SLASH, "Slash"}, {key::CAPS_LOCK, "CapsLock"},
  {key::PRINT_SCREEN, "PrintScreen"}, {key::SCROLL_LOCK, "ScrollLock"}, {key::PAUSE, "Pause"},
  {key::INSERT, "Insert"}, {key::HOME, "Home"}, {key::PAGE_UP, "PageUp"},
  {key::DELETE_KEY, "Delete"}, {key::END, "End"}, {key::PAGE_DOWN, "PageDown"},
  {key::ARROW_RIGHT, "Right"}, {key::ARROW_LEFT, "Left"}, {key::ARROW_DOWN, "Down"},
  {key::ARROW_UP, "Up"}, {key::NUM_LOCK, "NumLock"}, {key::KEYPAD_DIVIDE, "NumpadDivide"},
  {key::KEYPAD_MULTIPLY, "NumpadMultiply"}, {key::KEYPAD_SUBTRACT, "NumpadMinus"},
  {key::KEYPAD_ADD, "NumpadPlus"}, {key::KEYPAD_ENTER, "NumpadEnter"},
  {key::KEYPAD_1, "Numpad1"}, {key::KEYPAD_2, "Numpad2"}, {key::KEYPAD_3, "Numpad3"},
  {key::KEYPAD_4, "Numpad4"}, {key::KEYPAD_5, "Numpad5"}, {key::KEYPAD_6, "Numpad6"},
  {key::KEYPAD_7, "Numpad7"}, {key::KEYPAD_8, "Numpad8"}, {key::KEYPAD_9, "Numpad9"},
  {key::KEYPAD_0, "Numpad0"}, {key::KEYPAD_DECIMAL, "NumpadPeriod"},
  {key::EUROPE_2, "NonUSBackslash"}, {key::APPLICATION, "Menu"},
  {key::CONTROL_LEFT, "LeftCtrl"}, {key::SHIFT_LEFT, "LeftShift"}, {key::ALT_LEFT, "LeftAlt"},
  {key::GUI_LEFT, "LeftWin"}, {key::CONTROL_RIGHT, "RightCtrl"},
  {key::SHIFT_RIGHT, "RightShift"}, {key::ALT_RIGHT, "RightAlt"}, {key::GUI_RIGHT, "RightWin"},
  // Aliases
  {key::ENTER, "Return"}, {key::ESCAPE, "Esc"}, {key::DELETE_KEY, "Del"},
  {key::INSERT, "Ins"}, {key::PAGE_UP, "PgUp"}, {key::PAGE_DOWN, "PgDn"},
  {key::ARROW_RIGHT, "ArrowRight"}, {key::ARROW_LEFT, "ArrowLeft"},
  {key::ARROW_DOWN, "ArrowDown"}, {key::ARROW_UP, "ArrowUp"},
  {key::CONTROL_LEFT, "Ctrl"}, {key::CONTROL_LEFT, "LCtrl"}, {key::SHIFT_LEFT, "Shift"},
  {key::SHIFT_LEFT, "LShift"}, {key::ALT_LEFT, "Alt"}, {key::ALT_LEFT, "LAlt"},
  {key::GUI_LEFT, "Win"}, {key::GUI_LEFT, "LWin"}, {key::CONTROL_RIGHT, "RCtrl"},
  {key::SHIFT_RIGHT, "RShift"}, {key::ALT_RIGHT, "RAlt"}, {key::ALT_RIGHT, "AltGr"},
  {key::GUI_RIGHT, "RWin"}, {key::GRAVE, "Tilde"}, {key::GRAVE, "Backtick"},
  {key::APOSTROPHE, "Quote"}, {key::EQUAL, "Equals"}, {key::EQUAL, "Plus"},
  {key::KEYPAD_DECIMAL, "NumpadDecimal"}, {key::KEYPAD_SUBTRACT, "NumpadSubtract"},
  {key::KEYPAD_ADD, "NumpadAdd"}, {key::APPLICATION, "Application"},
};

// Letters, digits and F-keys are generated.
char g_letter[26][2];
char g_digit[10][2];
char g_fkey[24][8];

void init_tables() {
  for (int i = 0; i < 26; i++) { g_letter[i][0] = (char)('A' + i); g_letter[i][1] = 0; }
  for (int i = 0; i < 10; i++) { g_digit[i][0] = (char)('0' + i); g_digit[i][1] = 0; }
  for (int i = 0; i < 24; i++) snprintf(g_fkey[i], sizeof(g_fkey[i]), "F%d", (i + 1) % 100);
}

void init() {
  static const bool done = (init_tables(), true);  // thread-safe one-time init
  (void)done;
}

struct TargetName { cfg::Target t; const char* id; const char* label; };

const TargetName TARGETS[] = {
  {cfg::Target::None, "None", "Nothing"},
  {cfg::Target::A, "A", "A"},
  {cfg::Target::B, "B", "B"},
  {cfg::Target::X, "X", "X"},
  {cfg::Target::Y, "Y", "Y"},
  {cfg::Target::LB, "LB", "Left bumper"},
  {cfg::Target::RB, "RB", "Right bumper"},
  {cfg::Target::Start, "Start", "Menu (Start)"},
  {cfg::Target::Back, "Back", "View (Back)"},
  {cfg::Target::Guide, "Guide", "Guide"},
  {cfg::Target::L3, "L3", "Left stick click"},
  {cfg::Target::R3, "R3", "Right stick click"},
  {cfg::Target::DpadUp, "DpadUp", "D-pad up"},
  {cfg::Target::DpadDown, "DpadDown", "D-pad down"},
  {cfg::Target::DpadLeft, "DpadLeft", "D-pad left"},
  {cfg::Target::DpadRight, "DpadRight", "D-pad right"},
  {cfg::Target::LT, "LT", "Left trigger"},
  {cfg::Target::RT, "RT", "Right trigger"},
  {cfg::Target::LsUp, "LsUp", "Left stick up"},
  {cfg::Target::LsDown, "LsDown", "Left stick down"},
  {cfg::Target::LsLeft, "LsLeft", "Left stick left"},
  {cfg::Target::LsRight, "LsRight", "Left stick right"},
  {cfg::Target::RsUp, "RsUp", "Right stick up"},
  {cfg::Target::RsDown, "RsDown", "Right stick down"},
  {cfg::Target::RsLeft, "RsLeft", "Right stick left"},
  {cfg::Target::RsRight, "RsRight", "Right stick right"},
  {cfg::Target::Walk, "Walk", "Walk (half tilt)"},
  {cfg::Target::ToggleMouseAim, "ToggleMouseAim", "Mouse aim on/off"},
  {cfg::Target::SensUp, "SensUp", "Sensitivity +"},
  {cfg::Target::SensDown, "SensDown", "Sensitivity -"},
  {cfg::Target::SensReset, "SensReset", "Sensitivity reset"},
  {cfg::Target::Layer2, "Layer2", "Layer 2 (hold)"},
  {cfg::Target::Layer3, "Layer3", "Layer 3 (hold)"},
};
static_assert(sizeof(TARGETS) / sizeof(TARGETS[0]) == cfg::TARGET_COUNT,
              "every target needs a name");

}  // namespace

// -----------------------------------------------------------------------------
const char* key_name(uint8_t usage) {
  init();
  if (usage >= key::A && usage <= key::Z) return g_letter[usage - key::A];
  if (usage >= key::DIGIT_1 && usage <= key::DIGIT_9) return g_digit[usage - key::DIGIT_1 + 1];
  if (usage == key::DIGIT_0) return g_digit[0];
  if (usage >= key::F1 && usage <= key::F12) return g_fkey[usage - key::F1];
  if (usage >= key::F13 && usage <= key::F24) return g_fkey[12 + usage - key::F13];
  for (const auto& k : KEYS)
    if (k.usage == usage) return k.name;
  return nullptr;
}

bool parse_key(const std::string& name, uint8_t& usage) {
  const std::string n = lower(name);
  if (n.empty()) return false;
  if (n.size() == 1 && n[0] >= 'a' && n[0] <= 'z') { usage = (uint8_t)(key::A + n[0] - 'a'); return true; }
  if (n.size() == 1 && n[0] >= '1' && n[0] <= '9') { usage = (uint8_t)(key::DIGIT_1 + n[0] - '1'); return true; }
  if (n == "0") { usage = key::DIGIT_0; return true; }
  if (n[0] == 'f' && n.size() <= 3 && isdigit((unsigned char)n[1]) &&
      (n.size() == 2 || isdigit((unsigned char)n[2]))) {
    const int f = atoi(n.c_str() + 1);
    if (f >= 1 && f <= 12) { usage = (uint8_t)(key::F1 + f - 1); return true; }
    if (f >= 13 && f <= 24) { usage = (uint8_t)(key::F13 + f - 13); return true; }
    return false;
  }
  for (const auto& k : KEYS)
    if (lower(k.name) == n) { usage = k.usage; return true; }
  return false;
}

// -----------------------------------------------------------------------------
namespace {
const char* const MOUSE_NAMES[cfg::MOUSE_BUTTONS] = {"MouseLeft", "MouseRight", "MouseMiddle",
                                                     "Mouse4", "Mouse5"};
}

std::string input_name(const cfg::Input& in) {
  switch (in.source) {
    case cfg::Source::Key: {
      const char* n = key_name(in.code);
      if (n) return n;
      char buf[16];
      snprintf(buf, sizeof(buf), "Key0x%02X", in.code);
      return buf;
    }
    case cfg::Source::Mouse:
      return in.code < cfg::MOUSE_BUTTONS ? MOUSE_NAMES[in.code] : "Mouse?";
    case cfg::Source::WheelUp:   return "WheelUp";
    case cfg::Source::WheelDown: return "WheelDown";
    default:                     return "";
  }
}

bool parse_input(const std::string& name, cfg::Input& in) {
  const std::string n = lower(name);
  for (uint8_t i = 0; i < cfg::MOUSE_BUTTONS; i++)
    if (n == lower(MOUSE_NAMES[i])) { in = cfg::mouse_input(i); return true; }
  struct Alias { const char* n; uint8_t b; };
  static const Alias MOUSE_ALIASES[] = {
    {"mouse1", cfg::MOUSE_LEFT}, {"lmb", cfg::MOUSE_LEFT}, {"mouse2", cfg::MOUSE_RIGHT},
    {"rmb", cfg::MOUSE_RIGHT}, {"mouse3", cfg::MOUSE_MIDDLE}, {"mmb", cfg::MOUSE_MIDDLE},
    {"mouseback", cfg::MOUSE_BACK}, {"mouseforward", cfg::MOUSE_FORWARD},
  };
  for (const auto& a : MOUSE_ALIASES)
    if (n == a.n) { in = cfg::mouse_input(a.b); return true; }
  if (n == "wheelup") { in = cfg::Input{cfg::Source::WheelUp, 0}; return true; }
  if (n == "wheeldown") { in = cfg::Input{cfg::Source::WheelDown, 0}; return true; }
  if (n.size() == 7 && n.compare(0, 5, "key0x") == 0) {
    in = cfg::key_input((uint8_t)strtoul(n.c_str() + 5, nullptr, 16));
    return in.code != 0;
  }
  uint8_t usage = 0;
  if (!parse_key(name, usage)) return false;
  in = cfg::key_input(usage);
  return true;
}

// -----------------------------------------------------------------------------
const char* target_id(cfg::Target t) {
  const auto i = static_cast<uint8_t>(t);
  return i < cfg::TARGET_COUNT ? TARGETS[i].id : "None";
}

const char* target_label(cfg::Target t) {
  const auto i = static_cast<uint8_t>(t);
  return i < cfg::TARGET_COUNT ? TARGETS[i].label : "Nothing";
}

bool parse_target(const std::string& id, cfg::Target& t) {
  const std::string n = lower(id);
  for (const auto& e : TARGETS)
    if (lower(e.id) == n) { t = e.t; return true; }
  // A few friendly aliases
  struct Alias { const char* n; cfg::Target t; };
  static const Alias ALIASES[] = {
    {"menu", cfg::Target::Start}, {"view", cfg::Target::Back}, {"select", cfg::Target::Back},
    {"home", cfg::Target::Guide}, {"xbox", cfg::Target::Guide}, {"up", cfg::Target::DpadUp},
    {"down", cfg::Target::DpadDown}, {"left", cfg::Target::DpadLeft},
    {"right", cfg::Target::DpadRight},
  };
  for (const auto& a : ALIASES)
    if (n == a.n) { t = a.t; return true; }
  return false;
}

// -----------------------------------------------------------------------------
#define ENUM_NAMES(fn_id, fn_parse, Type, ...)                       \
  namespace {                                                        \
  const struct { Type v; const char* id; } fn_id##_TABLE[] = {__VA_ARGS__}; \
  }                                                                  \
  const char* fn_id(Type v) {                                        \
    for (const auto& e : fn_id##_TABLE)                              \
      if (e.v == v) return e.id;                                     \
    return fn_id##_TABLE[0].id;                                      \
  }                                                                  \
  bool fn_parse(const std::string& id, Type& v) {                    \
    const std::string n = lower(id);                                 \
    for (const auto& e : fn_id##_TABLE)                              \
      if (lower(e.id) == n) { v = e.v; return true; }                \
    return false;                                                    \
  }

ENUM_NAMES(behaviour_id, parse_behaviour, cfg::Behaviour,
           {cfg::Behaviour::Normal, "normal"}, {cfg::Behaviour::Toggle, "toggle"},
           {cfg::Behaviour::Turbo, "turbo"})
ENUM_NAMES(socd_id, parse_socd, cfg::Socd,
           {cfg::Socd::Neutral, "neutral"}, {cfg::Socd::LastInputWins, "last_input_wins"})
ENUM_NAMES(shape_id, parse_shape, cfg::DeadzoneShape,
           {cfg::DeadzoneShape::Radial, "radial"}, {cfg::DeadzoneShape::Axial, "axial"})
ENUM_NAMES(mode_id, parse_mode, cfg::MacroMode,
           {cfg::MacroMode::Together, "together"}, {cfg::MacroMode::Sequence, "sequence"})

#undef ENUM_NAMES

}  // namespace names
