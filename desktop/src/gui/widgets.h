// =============================================================================
//  widgets.h : the GUI's building blocks (cards, setting rows, switches,
//  segmented buttons, key chips).
// =============================================================================
#pragma once

#include <initializer_list>
#include "imgui.h"

namespace ui {

// Card: rounded panel with a title and optional subtitle. Always pair with end_card().
void begin_card(const char* id, const char* title, const char* subtitle = nullptr,
                float width = 0.0f);
void end_card();

// Small muted "?" that shows `text` on hover.
void help(const char* text);

// Text helpers
void muted(const char* fmt, ...);
void faint(const char* fmt, ...);
void section_label(const char* text);  // small caps-like label above a group

// Setting rows: label (+ help) on the left, control on the right.
// `label_width` is in unscaled pixels; 0 = 42 % of the row.
void row_label(const char* label, const char* help_text, float label_width = 0.0f);
bool slider_row(const char* label, const char* help_text, float* v, float min, float max,
                const char* fmt = "%.2f", float label_width = 0.0f);
bool slider_int_row(const char* label, const char* help_text, int* v, int min, int max,
                    const char* fmt = "%d", float label_width = 0.0f);
bool toggle_row(const char* label, const char* help_text, bool* v, float label_width = 0.0f);
bool segmented_row(const char* label, const char* help_text, int* current,
                   std::initializer_list<const char*> items, float label_width = 0.0f);

// On/off switch.
bool toggle(const char* id, bool* v);

// Row of mutually exclusive buttons. width 0 = fit to the labels.
bool segmented(const char* id, int* current, std::initializer_list<const char*> items,
               float width = 0.0f);

// Pill showing a key / mouse input. Returns 1 when the pill is clicked, 2 when
// its x is clicked.
int chip(const char* id, const char* text, bool removable, bool highlight = false,
         bool warning = false);

// Buttons
// SameLine() if a button with this label still fits on the line, else a new line.
void same_line_if_fits(const char* next_label);
bool accent_button(const char* label, const ImVec2& size = ImVec2(0, 0));
bool ghost_button(const char* label, const ImVec2& size = ImVec2(0, 0));
bool link_button(const char* label);
bool danger_button(const char* label, const ImVec2& size = ImVec2(0, 0));

// Small coloured status dot followed by text, on the current line.
void status_dot(ImU32 color, const char* text);

}  // namespace ui
