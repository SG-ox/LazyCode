// Buttons & triggers: the controller with callouts; click to edit.
#include <math.h>
#include <string>
#include <vector>

#include "app.h"
#include "bindings.h"
#include "controller_view.h"
#include "names.h"
#include "theme.h"
#include "widgets.h"

namespace gui {
namespace {

using T = cfg::Target;

struct Slot {
  const char* title;
  view::Part part;
  std::vector<T> targets;
  bool right;
};

const std::vector<Slot>& slots() {
  static const std::vector<Slot> s = {
    {"Left trigger", view::P_LT, {T::LT}, false},
    {"Left bumper", view::P_LB, {T::LB}, false},
    {"Guide", view::P_GUIDE, {T::Guide}, false},
    {"View", view::P_VIEW, {T::Back}, false},
    {"Left stick", view::P_LS, {T::LsUp, T::LsDown, T::LsLeft, T::LsRight, T::Walk}, false},
    {"Left stick click", view::P_LS, {T::L3}, false},
    {"D-pad", view::P_DPAD, {T::DpadUp, T::DpadDown, T::DpadLeft, T::DpadRight}, false},
    {"Right trigger", view::P_RT, {T::RT}, true},
    {"Right bumper", view::P_RB, {T::RB}, true},
    {"Y", view::P_Y, {T::Y}, true},
    {"Menu", view::P_MENU, {T::Start}, true},
    {"B", view::P_B, {T::B}, true},
    {"X", view::P_X, {T::X}, true},
    {"A", view::P_A, {T::A}, true},
    {"Right stick", view::P_RS, {T::RsUp, T::RsDown, T::RsLeft, T::RsRight}, true},
    {"Right stick click", view::P_RS, {T::R3}, true},
  };
  return s;
}

const char* row_label(T t) {
  switch (t) {
    case T::LsUp: case T::RsUp: case T::DpadUp: return "Up";
    case T::LsDown: case T::RsDown: case T::DpadDown: return "Down";
    case T::LsLeft: case T::RsLeft: case T::DpadLeft: return "Left";
    case T::LsRight: case T::RsRight: case T::DpadRight: return "Right";
    case T::Walk: return "Walk (hold)";
    default: return "Keys";
  }
}

bool is_direction(T t) {
  return (t >= T::LsUp && t <= T::RsRight) || (t >= T::DpadUp && t <= T::DpadRight);
}

std::string summary(const cfg::Profile& p, const Slot& s, uint8_t layer) {
  if (s.part == view::P_RS && s.targets.size() > 1) {
    std::string keys;
    for (T t : s.targets) {
      const auto idx = simple_bindings(p, t, layer);
      if (!idx.empty()) keys += (keys.empty() ? "" : " ") + input_label(p.bindings[idx[0]].input);
    }
    return layer == 1 ? (keys.empty() ? "Mouse" : "Mouse + " + keys) : (keys.empty() ? "Not set" : keys);
  }
  if (s.targets.size() > 1) {
    std::string out;
    int set = 0;
    for (T t : s.targets) {
      if (t == T::Walk) continue;
      const auto idx = simple_bindings(p, t, layer);
      out += (out.empty() ? "" : " ");
      if (idx.empty()) out += "-";
      else { out += input_label(p.bindings[idx[0]].input); set++; }
    }
    return set ? out : "Not set";
  }
  return inputs_summary(p, s.targets[0], layer);
}

bool slot_active(const App& app, const Slot& s) {
  for (T t : s.targets)
    if (app.live.active & (1ull << (uint8_t)t)) return true;
  return false;
}

// Callout chip: title + bound inputs. Returns true when clicked.
bool callout(const char* id, const Slot& s, const std::string& text, ImVec2 pos, float w, float h,
             bool highlight, bool active, bool* hovered) {
  ImGui::SetCursorScreenPos(pos);
  ImGui::PushID(id);
  const bool clicked = ImGui::InvisibleButton("##callout", ImVec2(w, h));
  *hovered = ImGui::IsItemHovered();
  ImGui::PopID();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 br(pos.x + w, pos.y + h);
  dl->AddRectFilled(pos, br, highlight || *hovered ? ui::col::hover : ui::col::card, ui::px(10));
  dl->AddRect(pos, br, highlight ? ui::col::accent : (*hovered ? ui::col::border_hi : ui::col::border), ui::px(10), 0,
              highlight ? ui::px(1.5f) : ui::px(1));
  const float pad = ui::px(12);
  ImGui::PushFont(ui::fonts.caption);
  dl->AddText(ImVec2(pos.x + pad, pos.y + ui::px(7)), ui::col::muted, s.title);
  ImGui::PopFont();
  ImGui::PushFont(ui::fonts.semibold);
  const bool unset = text == "Not set";
  ImGui::PushClipRect(pos, ImVec2(br.x - pad, br.y), true);
  dl->AddText(ImVec2(pos.x + pad, pos.y + h - ImGui::GetFontSize() - ui::px(8)),
              unset ? ui::col::faint : ui::col::text, text.c_str());
  ImGui::PopClipRect();
  ImGui::PopFont();
  if (active) dl->AddCircleFilled(ImVec2(br.x - ui::px(12), pos.y + ui::px(13)), ui::px(4), ui::col::accent);
  return clicked;
}

void editor(App& app, const Slot& s) {
  cfg::Profile& p = app.doc.p;
  const uint8_t layer = (uint8_t)app.layer;
  ImGui::PushFont(ui::fonts.heading);
  ImGui::TextUnformatted(s.title);
  ImGui::PopFont();
  if (layer > 1) {
    ImGui::SameLine();
    ui::faint("(layer %d)", layer);
  }
  if (s.part == view::P_RS && s.targets.size() > 1) {
    ui::muted("Mouse movement turns this stick. These keys push it too, which helps in menus.");
  } else if (s.part == view::P_LS && s.targets.size() > 1) {
    ui::muted("Keys push the stick all the way. Walk scales it down while held.");
  } else {
    ui::muted("Any of these keys presses %s.", s.title);
  }
  ImGui::Dummy(ImVec2(0, ui::px(4)));

  for (T t : s.targets) binding_row(app, t, layer, row_label(t), !is_direction(t), 110.0f);

  if (s.part == view::P_LT || s.part == view::P_RT) {
    ImGui::Dummy(ImVec2(0, ui::px(4)));
    int v = p.trigger_value;
    ImGui::BeginDisabled(!app.editing_allowed());
    if (ui::slider_int_row("Pull when pressed", "How far a key pulls the trigger, 1 to 255 (both triggers).", &v, 1, 255,
                           "%d", 150.0f)) {
      p.trigger_value = (uint8_t)v;
      app.changed();
    }
    ImGui::EndDisabled();
  }
  if (s.targets.size() > 1 && (s.part == view::P_LS || s.part == view::P_RS)) {
    ImGui::Dummy(ImVec2(0, ui::px(2)));
    if (ui::link_button(s.part == view::P_LS ? "Walk, diagonals and more: Sticks & aim" : "Mouse aim settings: Sticks & aim")) {
      app.page = PAGE_STICKS;
      ImGui::CloseCurrentPopup();
    }
  }
  ImGui::Dummy(ImVec2(0, ui::px(6)));
  if (ui::accent_button("Done", ImVec2(ui::px(90), 0))) ImGui::CloseCurrentPopup();
}

}  // namespace

// -----------------------------------------------------------------------------
void page_buttons(App& app) {
  static int open_slot = -1;
  static ImVec2 open_at;
  static bool open_right = false;
  static float editor_h = 300.0f;

  const float header_y = ImGui::GetCursorPosY();
  const float content_right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
  page_header("Buttons & triggers", "Click a button, or its label, to choose the keys that press it.");

  // Layer switch, top right
  {
    const float w = ui::px(300);
    const float x = content_right - w;
    const float y = ImGui::GetCursorPosY();
    ImGui::SetCursorPos(ImVec2(x, header_y + ui::px(6)));
    int l = app.layer - 1;
    if (ui::segmented("layer", &l, {"Base", "Layer 2", "Layer 3"}, w)) {
      app.layer = l + 1;
      app.cancel_learn();
    }
    ImGui::SetCursorPosY(y);
  }

  if (app.layer > 1) {
    const T lt = app.layer == 2 ? T::Layer2 : T::Layer3;
    ui::begin_card("layerinfo", nullptr, nullptr);
    char label[48];
    snprintf(label, sizeof(label), "Hold for layer %d", app.layer);
    binding_row(app, lt, 1, label, true, 150.0f);
    ui::faint("While held, keys bound below replace their normal action. Other keys keep working as usual. "
              "Set the behaviour to Toggle to switch layers with a tap.");
    ui::end_card();
    ImGui::Dummy(ImVec2(0, ui::px(4)));
  }

  // ---- Layout ----
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float chip_w = ui::px(196), chip_h = ui::px(52), gap = ui::px(28);
  const float area_h = fmaxf(avail.y - ui::px(8), ui::px(420));
  const ImVec2 art_pos(origin.x + chip_w + gap, origin.y);
  const ImVec2 art_size(avail.x - 2 * (chip_w + gap), area_h);
  const view::Xform xf = view::fit(art_pos, art_size);

  const auto& all = slots();
  std::vector<int> left, right;
  for (int i = 0; i < (int)all.size(); i++) (all[i].right ? right : left).push_back(i);

  // Where each chip goes
  std::vector<ImVec2> chip_pos(all.size());
  auto place = [&](const std::vector<int>& list, float x) {
    const float top = xf.origin.y - ui::px(10);
    const float span = fmaxf(440.0f * xf.s + ui::px(20), (chip_h + ui::px(8)) * list.size());
    const float step = span / list.size();
    for (size_t k = 0; k < list.size(); k++)
      chip_pos[list[k]] = ImVec2(x, top + step * k + (step - chip_h) * 0.5f);
  };
  place(left, origin.x);
  place(right, origin.x + avail.x - chip_w);

  // Hover from the controller drawing
  const bool editing = ImGui::IsPopupOpen("slot_editor");
  const view::Part hover_part = ImGui::IsWindowHovered() && !editing ? view::hit_front(xf, ImGui::GetMousePos()) : view::P_NONE;

  ImDrawList* dl = ImGui::GetWindowDrawList();
  view::FrontState st;
  const XInputReport& r = app.live.report;
  st.ls_x = r.lx / 32767.0f;
  st.ls_y = r.ly / 32767.0f;
  st.rs_x = r.rx / 32767.0f;
  st.rs_y = r.ry / 32767.0f;
  st.dpad = (uint8_t)(((r.buttons & XBTN::DPAD_UP) ? 1 : 0) | ((r.buttons & XBTN::DPAD_DOWN) ? 2 : 0) |
                      ((r.buttons & XBTN::DPAD_LEFT) ? 4 : 0) | ((r.buttons & XBTN::DPAD_RIGHT) ? 8 : 0));
  st.l3 = (r.buttons & XBTN::L3) != 0;
  st.r3 = (r.buttons & XBTN::R3) != 0;
  if (r.lt) st.active |= view::bit(view::P_LT);
  if (r.rt) st.active |= view::bit(view::P_RT);
  struct B { uint16_t b; view::Part p; };
  const B btns[] = {{XBTN::A, view::P_A}, {XBTN::B, view::P_B}, {XBTN::X, view::P_X}, {XBTN::Y, view::P_Y},
                    {XBTN::LB, view::P_LB}, {XBTN::RB, view::P_RB}, {XBTN::GUIDE, view::P_GUIDE},
                    {XBTN::BACK, view::P_VIEW}, {XBTN::START, view::P_MENU}};
  for (const B& b : btns)
    if (r.buttons & b.b) st.active |= view::bit(b.p);

  // Chips first (they define hover too)
  int hovered_slot = -1;
  for (int i = 0; i < (int)all.size(); i++) {
    const Slot& s = all[i];
    const bool part_hover = hover_part != view::P_NONE && s.part == hover_part;
    const bool selected = editing && open_slot == i;
    bool h = false;
    char id[16];
    snprintf(id, sizeof(id), "slot%d", i);
    const std::string text = summary(app.doc.p, s, (uint8_t)app.layer);
    if (callout(id, s, text, chip_pos[i], chip_w, chip_h, selected || part_hover, slot_active(app, s), &h)) {
      open_slot = i;
      open_right = s.right;
      open_at = s.right ? ImVec2(chip_pos[i].x - ui::px(12), chip_pos[i].y + chip_h * 0.5f)
                        : ImVec2(chip_pos[i].x + chip_w + ui::px(12), chip_pos[i].y + chip_h * 0.5f);
      ImGui::OpenPopup("slot_editor");
    }
    if (h) hovered_slot = i;
    if (h || part_hover) st.hover |= view::bit(s.part);
    if (selected) st.selected |= view::bit(s.part);
  }

  // Leader lines: under the controller normally, so the drawing stays clean;
  // the hot one is drawn again on top so its whole path is visible.
  auto is_hot = [&](int i) {
    return hovered_slot == i || (editing && open_slot == i) || (hover_part == all[i].part);
  };
  auto leader = [&](int i, ImVec2& c, ImVec2& elbow, ImVec2& a) {
    const Slot& s = all[i];
    c = ImVec2(s.right ? chip_pos[i].x : chip_pos[i].x + chip_w, chip_pos[i].y + chip_h * 0.5f);
    elbow = ImVec2(s.right ? c.x - ui::px(14) : c.x + ui::px(14), c.y);
    a = view::anchor_toward(xf, s.part, elbow);
  };
  for (int i = 0; i < (int)all.size(); i++) {
    ImVec2 c, elbow, a;
    leader(i, c, elbow, a);
    const ImU32 lc = is_hot(i) ? ui::col::accent : ui::with_alpha(ui::col::border_hi, 200);
    const float w = is_hot(i) ? ui::px(1.8f) : ui::px(1.2f);
    dl->AddLine(c, elbow, lc, w);
    dl->AddLine(elbow, a, lc, w);
  }

  view::draw_front(dl, xf, st);
  for (int i = 0; i < (int)all.size(); i++) {  // dots (and the hot line) on top of the drawing
    ImVec2 c, elbow, a;
    leader(i, c, elbow, a);
    const bool hot = is_hot(i);
    if (hot) {
      dl->AddLine(elbow, a, ui::col::accent, ui::px(1.8f));
      dl->AddCircleFilled(a, ui::px(4.5f), ui::col::accent);
    } else if (view::anchor(xf, all[i].part).x == a.x && view::anchor(xf, all[i].part).y == a.y) {
      // Triggers and bumpers keep a resting dot; round buttons show theirs only when hot.
      dl->AddCircleFilled(a, ui::px(3.0f), ui::with_alpha(ui::col::border_hi, 230));
    }
  }

  // Click on the drawing
  if (hover_part != view::P_NONE) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      for (int i = 0; i < (int)all.size(); i++) {
        if (all[i].part != hover_part) continue;
        open_slot = i;
        open_right = all[i].right;
        const ImVec2 a = view::anchor(xf, hover_part);
        open_at = open_right ? ImVec2(a.x - ui::px(40), a.y) : ImVec2(a.x + ui::px(40), a.y);
        ImGui::OpenPopup("slot_editor");
        break;
      }
    }
  }

  // Editor popover
  if (open_slot >= 0 && open_slot < (int)all.size()) {
    const float w = ui::px(470);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float y = open_at.y - editor_h * 0.5f;
    y = fmaxf(vp->WorkPos.y + ui::px(12), fminf(y, vp->WorkPos.y + vp->WorkSize.y - editor_h - ui::px(12)));
    float x = open_right ? open_at.x - w : open_at.x;
    x = fmaxf(vp->WorkPos.x + ui::px(12), fminf(x, vp->WorkPos.x + vp->WorkSize.x - w - ui::px(12)));
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(20), ui::px(18)));
    if (ImGui::BeginPopup("slot_editor")) {
      editor(app, all[open_slot]);
      editor_h = ImGui::GetWindowHeight();
      ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
  }

  ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + area_h));
  ImGui::Dummy(ImVec2(0, 0));
}

}  // namespace gui
