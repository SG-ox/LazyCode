// =============================================================================
//  bindings.h : helpers to read and edit the profile's bindings from the GUI.
// =============================================================================
#pragma once

#include <string>
#include <vector>
#include "app.h"

namespace gui {

// Friendly text for an input: "Left click", "Wheel up", "Left Shift", "F12".
std::string input_label(const cfg::Input& in);

// Simple bindings (one input -> this one target, "together", not a paddle)
// of `target` in `layer`, as indices into profile.bindings.
std::vector<int> simple_bindings(const cfg::Profile& p, cfg::Target target, uint8_t layer);

// "Space · C · Backspace" (or "Not set").
std::string inputs_summary(const cfg::Profile& p, cfg::Target target, uint8_t layer, size_t max = 3);

// Other targets the same input drives in that layer (for "also: ..." hints).
std::string also_bound(const cfg::Profile& p, const cfg::Input& in, uint8_t layer, cfg::Target except);

bool add_simple(App& app, const cfg::Input& in, cfg::Target target, uint8_t layer);
void remove_binding(App& app, int index);

// One editable row: label, input chips with x, "+ Add" (or the learn box).
// With `behaviour`, a Normal / Toggle / Turbo selector follows.
void binding_row(App& app, cfg::Target target, uint8_t layer, const char* label,
                 bool behaviour = false, float label_width = 150.0f);

}  // namespace gui

namespace gui {
// Menu of every controller target; returns true when one was picked. Call
// between ImGui::BeginPopup / EndPopup or as the body of a combo.
bool target_menu(cfg::Target* picked, bool include_special = true);
}  // namespace gui

namespace gui {
// Chips for each target of a binding (x removes one) plus "+ Button" menu.
// Returns true when the binding changed.
bool targets_editor(App& app, cfg::Binding& b);
}  // namespace gui
