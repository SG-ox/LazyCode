// =============================================================================
//  names.h : human-readable names for keys, mouse inputs and controller
//  targets. Used by the profile files (JSON) and the GUI.
//
//  Key names follow the PHYSICAL key position on a US keyboard ("Semicolon" is
//  the key right of L, whatever your Windows layout prints on it).
// =============================================================================
#pragma once

#include <stdint.h>
#include <string>
#include "profile.h"

namespace names {

// HID keyboard usage <-> name ("W", "Space", "LeftShift", "F12", "Numpad5").
// key_name returns nullptr for unknown codes.
const char* key_name(uint8_t usage);
bool parse_key(const std::string& name, uint8_t& usage);

// Any input: keys, "MouseLeft", "MouseRight", "MouseMiddle", "Mouse4",
// "Mouse5", "WheelUp", "WheelDown". Returns "" for Source::None.
std::string input_name(const cfg::Input& in);
bool parse_input(const std::string& name, cfg::Input& in);

// Target <-> stable id used in files ("A", "LsUp", "ToggleMouseAim").
const char* target_id(cfg::Target t);
bool parse_target(const std::string& id, cfg::Target& t);
// Friendly label for the GUI ("Left stick up", "Sensitivity +").
const char* target_label(cfg::Target t);

const char* behaviour_id(cfg::Behaviour b);
bool parse_behaviour(const std::string& id, cfg::Behaviour& b);

const char* socd_id(cfg::Socd s);
bool parse_socd(const std::string& id, cfg::Socd& s);

const char* shape_id(cfg::DeadzoneShape s);
bool parse_shape(const std::string& id, cfg::DeadzoneShape& s);

const char* mode_id(cfg::MacroMode m);
bool parse_mode(const std::string& id, cfg::MacroMode& m);

}  // namespace names
