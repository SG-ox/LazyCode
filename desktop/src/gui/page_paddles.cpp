// Back paddles: P1..P4, each a key that presses one or more buttons.
#include <math.h>
#include <string.h>

#include "app.h"
#include "bindings.h"
#include "controller_view.h"
#include "theme.h"
#include "widgets.h"

namespace gui {
namespace {

int find_paddle(const cfg::Profile& p, int n) {
  for (int i = 0; i < p.binding_count; i++)
    if (p.bindings[i].paddle == n) return i;
  return -1;
}

// Paddle binding, created on demand (key-less until a key is learned).
cfg::Binding* paddle_binding(App& app, int n, bool create) {
  cfg::Profile& p = app.doc.p;
  int i = find_paddle(p, n);
  if (i < 0 && create) {
    if (p.binding_count >= cfg::MAX_BINDINGS) {
      app.notify("The profile is full.");
      return nullptr;
    }
    i = p.binding_count++;
    p.bindings[i] = cfg::Binding{};
    p.bindings[i].paddle = (uint8_t)n;
  }
  return i < 0 ? nullptr : &p.bindings[i];
}

void paddle_card(App& app, int n, bool highlight) {
  cfg::Profile& p = app.doc.p;
  char id[16], title[16];
  snprintf(id, sizeof(id), "pad%d", n);
  snprintf(title, sizeof(title), "P%d", n);
  if (highlight) ImGui::PushStyleColor(ImGuiCol_Border, ui::v4(ui::col::accent));
  ui::begin_card(id, nullptr, nullptr);
  if (highlight) ImGui::PopStyleColor();

  ImGui::PushFont(ui::fonts.heading);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  ImGui::SameLine(0, ui::px(12));
  std::string& name = app.doc.paddle_names[n - 1];
  char buf[64];
  snprintf(buf, sizeof(buf), "%s", name.c_str());
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::InputTextWithHint("##name", "Name it, e.g. Jump", buf, sizeof(buf))) {
    name = buf;
    app.changed();
  }
  ImGui::Dummy(ImVec2(0, ui::px(2)));

  cfg::Binding* b = paddle_binding(app, n, false);
  const float lw = 90.0f;

  // Key
  ui::row_label("Key", "The key or mouse button that works as this paddle.", lw);
  char learn_id[16];
  snprintf(learn_id, sizeof(learn_id), "paddle%d", n);
  if (app.learning(learn_id)) {
    app.learn_box(learn_id, ImGui::GetContentRegionAvail().x);
  } else {
    if (b && b->input.valid()) {
      const std::string label = input_label(b->input);
      const std::string also = also_bound(p, b->input, b->layer, cfg::Target::None);
      const int r = ui::chip("key", label.c_str(), true, false, false);
      if (r == 2) {
        b->input = cfg::Input{};
        app.changed();
      }
      if (ImGui::IsItemHovered() && !also.empty()) ImGui::SetTooltip("This key also drives: %s", also.c_str());
      ImGui::SameLine();
    }
    if (ui::ghost_button(b && b->input.valid() ? "Change" : "Set key")) {
      app.start_learn(learn_id, [&app, n](const cfg::Input& in) {
        if (cfg::Binding* pb = paddle_binding(app, n, true)) {
          pb->input = in;
          app.changed();
        }
      });
    }
  }

  // Buttons
  ui::row_label("Presses", "The controller buttons this paddle presses (up to 4).", lw);
  {
    cfg::Binding tmp;
    cfg::Binding& tb = b ? *b : tmp;
    ImGui::BeginGroup();
    if (targets_editor(app, tb)) {
      if (!b) {
        if (cfg::Binding* nb = paddle_binding(app, n, true)) {
          const uint8_t pn = nb->paddle;
          *nb = tb;
          nb->paddle = pn;
        }
      }
      app.changed();
    }
    ImGui::EndGroup();
    b = paddle_binding(app, n, false);
  }

  if (b) {
    int mode = (int)b->mode;
    if (ui::segmented_row("Mode", "Together: all buttons are held while the paddle is held.\n"
                          "Sequence: one press taps the buttons one after another (timing on Sticks & aim).",
                          &mode, {"Together", "Sequence"}, lw)) {
      b->mode = (cfg::MacroMode)mode;
      app.changed();
    }
    if (b->mode == cfg::MacroMode::Sequence) {
      int gap = b->gap_ms;
      if (ui::slider_int_row("Gap", "Pause between the taps. Raise it for menus, which need time to open. "
                             "0 = the default from Sticks & aim.", &gap, 0, 1000,
                             gap ? "%d ms" : "default", lw)) {
        b->gap_ms = (uint16_t)gap;
        app.changed();
      }
    }
    int layer = b->layer - 1;
    if (ui::segmented_row("Layer", "Base: always. Layer 2 / 3: only while that layer's key is held.", &layer,
                          {"Base", "Layer 2", "Layer 3"}, lw)) {
      b->layer = (uint8_t)(layer + 1);
      app.changed();
    }
    if (ui::link_button("Clear this paddle")) {
      p.remove((uint8_t)find_paddle(p, n));
      app.doc.paddle_names[n - 1].clear();
      app.changed();
    }
  } else {
    ui::faint("Not set up yet.");
  }
  ui::end_card();
}

}  // namespace

void page_paddles(App& app) {
  static int focus = -1;
  page_header("Back paddles", "Four extra buttons, like an Elite controller. Each one is a key that presses one or more buttons.");

  // Back of the controller
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float w = ImGui::GetContentRegionAvail().x;
  const float h = ui::px(300);
  const view::Xform xf = view::fit(ImVec2(origin.x + w * 0.2f, origin.y), ImVec2(w * 0.6f, h));
  ImGui::InvisibleButton("##back", ImVec2(w, h));
  const bool hovered = ImGui::IsItemHovered();
  const int hit = hovered ? view::hit_back(xf, ImGui::GetMousePos()) : -1;
  if (hit >= 0) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsItemClicked()) focus = hit;
  }

  view::BackState st;
  if (hit >= 0) st.hover = (uint8_t)(1u << hit);
  if (focus >= 0) st.selected = (uint8_t)(1u << focus);
  for (int n = 1; n <= 4; n++) {  // light up while all its buttons are active
    const int i = find_paddle(app.doc.p, n);
    if (i < 0) continue;
    const cfg::Binding& b = app.doc.p.bindings[i];
    bool all = b.target_count > 0;
    for (uint8_t k = 0; k < b.target_count; k++) all = all && (app.live.active & (1ull << (uint8_t)b.targets[k]));
    if (all) st.active |= (uint8_t)(1u << (n - 1));
  }
  ImDrawList* dl = ImGui::GetWindowDrawList();
  view::draw_back(dl, xf, st);

  // Labels beside the paddles: P1/P2 on the left of the picture, P3/P4 on the right
  for (int i = 0; i < 4; i++) {
    const ImVec2 a = view::paddle_anchor(xf, i);
    const bool left = i < 2;
    const std::string& nm = app.doc.paddle_names[i];
    const int bi = find_paddle(app.doc.p, i + 1);
    std::string key = bi >= 0 && app.doc.p.bindings[bi].input.valid() ? input_label(app.doc.p.bindings[bi].input) : "no key";
    char text[96];
    snprintf(text, sizeof(text), "P%d  %s", i + 1, nm.empty() ? "" : nm.c_str());
    const float tx = left ? origin.x + w * 0.2f - ui::px(10) : origin.x + w * 0.8f + ui::px(10);
    ImGui::PushFont(ui::fonts.semibold);
    const ImVec2 ts = ImGui::CalcTextSize(text);
    ImGui::PopFont();
    ImGui::PushFont(ui::fonts.caption);
    const ImVec2 ks = ImGui::CalcTextSize(key.c_str());
    ImGui::PopFont();
    const float bw = fmaxf(ts.x, ks.x);
    const float bx = left ? tx - bw : tx;
    const ImU32 lc = (focus == i || hit == i) ? ui::col::accent : ui::col::border_hi;
    dl->AddLine(ImVec2(left ? tx + ui::px(6) : tx - ui::px(6), a.y), a, lc, ui::px(1.2f));
    dl->AddText(ui::fonts.semibold, ui::fonts.semibold->FontSize, ImVec2(bx, a.y - ts.y), ui::col::text, text);
    dl->AddText(ui::fonts.caption, ui::fonts.caption->FontSize, ImVec2(bx, a.y + ui::px(1)), ui::col::muted, key.c_str());
  }

  ImGui::Dummy(ImVec2(0, ui::px(8)));
  ImGui::BeginDisabled(!app.editing_allowed());
  if (ImGui::BeginTable("paddles", 2, ImGuiTableFlags_SizingStretchSame)) {
    for (int n = 1; n <= 4; n++) {
      if ((n - 1) % 2 == 0) ImGui::TableNextRow();
      ImGui::TableSetColumnIndex((n - 1) % 2);
      ImGui::PushID(n);
      paddle_card(app, n, focus == n - 1);
      ImGui::PopID();
      ImGui::Dummy(ImVec2(0, ui::px(4)));
    }
    ImGui::EndTable();
  }
  ImGui::EndDisabled();
  ui::faint("Tip: mouse side buttons (Mouse 4 / Mouse 5) make good paddles. A key used by a paddle still does "
            "its normal job too, unless you remove that binding.");
}

}  // namespace gui
