#include "widgets.h"

#include <stdarg.h>
#include <stdio.h>
#include "imgui_internal.h"
#include "theme.h"

namespace ui {

// -----------------------------------------------------------------------------
void begin_card(const char* id, const char* title, const char* subtitle, float width) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, v4(col::card));
  ImGui::PushStyleColor(ImGuiCol_Border, v4(col::border));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(12));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(18), px(16)));
  ImGui::BeginChild(id, ImVec2(width, 0),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                        ImGuiChildFlags_AlwaysUseWindowPadding);
  if (title && *title) {
    ImGui::PushFont(fonts.heading);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
  }
  if (subtitle && *subtitle) {
    ImGui::PushStyleColor(ImGuiCol_Text, v4(col::muted));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(subtitle);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
  }
  if ((title && *title) || (subtitle && *subtitle)) ImGui::Dummy(ImVec2(0, px(4)));
}

void end_card() {
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
}

// -----------------------------------------------------------------------------
void help(const char* text) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float r = px(7.5f);
  const float h = ImGui::GetFrameHeight();
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##help", ImVec2(r * 2 + px(2), h));
  const ImVec2 c(p.x + r + px(1), p.y + h * 0.5f);
  const bool hovered = ImGui::IsItemHovered();
  dl->AddCircle(c, r, hovered ? col::muted : col::faint, 0, px(1.2f));
  ImGui::PushFont(fonts.caption);
  const ImVec2 ts = ImGui::CalcTextSize("?");
  dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), hovered ? col::text : col::muted, "?");
  ImGui::PopFont();
  if (hovered) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12), px(10)));
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(px(320));
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
    ImGui::PopStyleVar();
  }
}

void muted(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  ImGui::PushStyleColor(ImGuiCol_Text, v4(col::muted));
  ImGui::TextWrappedV(fmt, ap);
  ImGui::PopStyleColor();
  va_end(ap);
}

void faint(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  ImGui::PushStyleColor(ImGuiCol_Text, v4(col::faint));
  ImGui::TextWrappedV(fmt, ap);
  ImGui::PopStyleColor();
  va_end(ap);
}

void section_label(const char* text) {
  ImGui::Dummy(ImVec2(0, px(2)));
  ImGui::PushFont(fonts.caption);
  ImGui::PushStyleColor(ImGuiCol_Text, v4(col::faint));
  ImGui::TextUnformatted(text);
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

// -----------------------------------------------------------------------------
void row_label(const char* label, const char* help_text, float label_width) {
  const float avail = ImGui::GetContentRegionAvail().x;
  const float lw = label_width > 0 ? px(label_width) : avail * 0.42f;
  const float x0 = ImGui::GetCursorPosX();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  if (help_text) {
    ImGui::SameLine(0, px(6));
    help(help_text);
  }
  ImGui::SameLine(x0 + lw);
  ImGui::SetNextItemWidth(-FLT_MIN);
}

void same_line_if_fits(const char* next_label) {
  const ImGuiStyle& st = ImGui::GetStyle();
  const float w = ImGui::CalcTextSize(next_label, nullptr, true).x + st.FramePadding.x * 2.0f;
  ImGui::SameLine();
  if (ImGui::GetContentRegionAvail().x < w) ImGui::NewLine();
}

bool slider_row(const char* label, const char* help_text, float* v, float min, float max,
                const char* fmt, float label_width) {
  ImGui::PushID(label);
  row_label(label, help_text, label_width);
  const bool changed = ImGui::SliderFloat("##v", v, min, max, fmt, ImGuiSliderFlags_AlwaysClamp);
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    ImGui::SetTooltip("Ctrl+click to type a value");
  ImGui::PopID();
  return changed;
}

bool slider_int_row(const char* label, const char* help_text, int* v, int min, int max,
                    const char* fmt, float label_width) {
  ImGui::PushID(label);
  row_label(label, help_text, label_width);
  const bool changed = ImGui::SliderInt("##v", v, min, max, fmt, ImGuiSliderFlags_AlwaysClamp);
  ImGui::PopID();
  return changed;
}

bool toggle_row(const char* label, const char* help_text, bool* v, float label_width) {
  ImGui::PushID(label);
  row_label(label, help_text, label_width);
  const bool changed = toggle("##t", v);
  ImGui::PopID();
  return changed;
}

bool segmented_row(const char* label, const char* help_text, int* current,
                   std::initializer_list<const char*> items, float label_width) {
  ImGui::PushID(label);
  row_label(label, help_text, label_width);
  const bool changed = segmented("##s", current, items, ImGui::GetContentRegionAvail().x);
  ImGui::PopID();
  return changed;
}

// -----------------------------------------------------------------------------
bool toggle(const char* id, bool* v) {
  const float h = ImGui::GetFrameHeight() * 0.78f;
  const float w = h * 1.85f;
  const float y_off = (ImGui::GetFrameHeight() - h) * 0.5f;
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, ImVec2(w, ImGui::GetFrameHeight()));
  bool changed = false;
  if (ImGui::IsItemClicked()) {
    *v = !*v;
    changed = true;
  }
  const bool hovered = ImGui::IsItemHovered();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  p.y += y_off;
  const ImU32 track = *v ? col::accent : (hovered ? col::border_hi : col::border);
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), track, h * 0.5f);
  const float r = h * 0.5f - px(3);
  const float cx = *v ? p.x + w - h * 0.5f : p.x + h * 0.5f;
  dl->AddCircleFilled(ImVec2(cx, p.y + h * 0.5f), r, *v ? col::on_accent : col::muted);
  return changed;
}

bool segmented(const char* id, int* current, std::initializer_list<const char*> items, float width) {
  ImGui::PushID(id);
  const int n = (int)items.size();
  const float pad = px(14);
  float natural = 0;
  for (const char* it : items) natural += ImGui::CalcTextSize(it).x + pad * 2;
  const float w = width > 0 ? width : natural;
  const float h = ImGui::GetFrameHeight();
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), col::raised, px(7));
  bool changed = false;
  float x = p.x;
  int i = 0;
  for (const char* it : items) {
    const float iw = width > 0 ? w / n : ImGui::CalcTextSize(it).x + pad * 2;
    ImGui::SetCursorScreenPos(ImVec2(x, p.y));
    ImGui::PushID(i);
    ImGui::InvisibleButton("##seg", ImVec2(iw, h));
    if (ImGui::IsItemClicked() && *current != i) {
      *current = i;
      changed = true;
    }
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    const bool sel = (*current == i);
    if (sel)
      dl->AddRectFilled(ImVec2(x + px(2), p.y + px(2)), ImVec2(x + iw - px(2), p.y + h - px(2)),
                        col::accent, px(5));
    else if (hovered)
      dl->AddRectFilled(ImVec2(x + px(2), p.y + px(2)), ImVec2(x + iw - px(2), p.y + h - px(2)),
                        col::hover, px(5));
    const ImVec2 ts = ImGui::CalcTextSize(it);
    dl->AddText(ImVec2(x + (iw - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f),
                sel ? col::on_accent : (hovered ? col::text : col::muted), it);
    x += iw;
    i++;
  }
  ImGui::SetCursorScreenPos(p);
  ImGui::Dummy(ImVec2(w, h));
  ImGui::PopID();
  return changed;
}

// -----------------------------------------------------------------------------
int chip(const char* id, const char* text, bool removable, bool highlight, bool warning) {
  ImGui::PushID(id);
  ImGui::PushFont(fonts.semibold);
  const ImVec2 ts = ImGui::CalcTextSize(text);
  const float h = ImGui::GetFrameHeight();
  const float padx = px(10);
  const float xw = removable ? px(20) : 0.0f;
  const float w = ts.x + padx * 2 + xw;
  ImVec2 p = ImGui::GetCursorScreenPos();
  int result = 0;

  ImGui::InvisibleButton("##body", ImVec2(w - xw, h));
  const bool body_hovered = ImGui::IsItemHovered();
  if (ImGui::IsItemClicked()) result = 1;
  bool x_hovered = false;
  if (removable) {
    ImGui::SameLine(0, 0);
    ImGui::InvisibleButton("##x", ImVec2(xw, h));
    x_hovered = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) result = 2;
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImU32 fill = highlight ? col::accent_soft : (body_hovered || x_hovered ? col::hover : col::raised);
  const ImU32 edge = warning ? col::warn : (highlight ? col::accent_mid : col::border_hi);
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), fill, px(7));
  dl->AddRect(p, ImVec2(p.x + w, p.y + h), edge, px(7), 0, px(1));
  dl->AddText(ImVec2(p.x + padx, p.y + (h - ts.y) * 0.5f), col::text, text);
  if (removable) {
    const ImVec2 c(p.x + w - xw * 0.5f - px(3), p.y + h * 0.5f);
    const float s = px(3.5f);
    const ImU32 xc = x_hovered ? col::danger : col::faint;
    dl->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), xc, px(1.6f));
    dl->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), xc, px(1.6f));
  }
  ImGui::PopFont();
  ImGui::PopID();
  return result;
}

// -----------------------------------------------------------------------------
bool accent_button(const char* label, const ImVec2& size) {
  ImGui::PushStyleColor(ImGuiCol_Button, v4(col::accent));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(IM_COL32(0x9b, 0xcf, 0xff, 255)));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, v4(IM_COL32(0x5f, 0xa9, 0xf0, 255)));
  ImGui::PushStyleColor(ImGuiCol_Text, v4(col::on_accent));
  ImGui::PushFont(fonts.semibold);
  const bool r = ImGui::Button(label, size);
  ImGui::PopFont();
  ImGui::PopStyleColor(4);
  return r;
}

bool ghost_button(const char* label, const ImVec2& size) {
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, px(1));
  ImGui::PushStyleColor(ImGuiCol_Border, v4(col::border_hi));
  const bool r = ImGui::Button(label, size);
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar();
  return r;
}

bool danger_button(const char* label, const ImVec2& size) {
  ImGui::PushStyleColor(ImGuiCol_Button, v4(IM_COL32(0x5a, 0x24, 0x27, 255)));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(IM_COL32(0x7a, 0x2c, 0x30, 255)));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, v4(IM_COL32(0x95, 0x33, 0x38, 255)));
  const bool r = ImGui::Button(label, size);
  ImGui::PopStyleColor(3);
  return r;
}

bool link_button(const char* label) {
  ImGui::PushStyleColor(ImGuiCol_Text, v4(col::accent));
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::TextUnformatted(label);
  const bool hovered = ImGui::IsItemHovered();
  const bool clicked = ImGui::IsItemClicked();
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImVec2 sz = ImGui::GetItemRectSize();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + sz.y), ImVec2(p.x + sz.x, p.y + sz.y),
                                        col::accent, px(1));
  }
  ImGui::PopStyleColor();
  return clicked;
}

void status_dot(ImU32 color, const char* text) {
  const float h = ImGui::GetTextLineHeight();
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + px(4), p.y + h * 0.5f + px(1)), px(4), color);
  ImGui::Dummy(ImVec2(px(10), h));
  ImGui::SameLine(0, px(6));
  ImGui::TextUnformatted(text);
}

}  // namespace ui
