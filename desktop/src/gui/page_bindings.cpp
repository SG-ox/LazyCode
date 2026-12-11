// All bindings: every input -> targets row of the profile in one table.
#include <ctype.h>
#include <string>

#include "app.h"
#include "bindings.h"
#include "names.h"
#include "theme.h"
#include "widgets.h"

namespace gui {
namespace {

std::string lower(std::string s) {
  for (auto& c : s) c = (char)tolower((unsigned char)c);
  return s;
}

bool matches(const cfg::Binding& b, const std::string& filter) {
  if (filter.empty()) return true;
  std::string hay = lower(input_label(b.input));
  for (uint8_t k = 0; k < b.target_count; k++) hay += " " + lower(names::target_label(b.targets[k]));
  if (b.paddle) hay += " p" + std::to_string(b.paddle) + " paddle";
  return hay.find(lower(filter)) != std::string::npos;
}

}  // namespace

void page_bindings(App& app) {
  cfg::Profile& p = app.doc.p;
  static char filter[64] = "";
  static cfg::Input new_input;
  static cfg::Target new_target = cfg::Target::A;

  page_header("All bindings", "Every key and mouse input of this profile. Here one key can press several buttons, "
              "play a sequence, or work only in a layer.");

  ImGui::BeginDisabled(!app.editing_allowed());

  // ---- New binding ----
  ui::begin_card("new", "Add a binding", nullptr);
  ui::row_label("Input", nullptr, 80);
  if (app.learning("new_binding")) {
    app.learn_box("new_binding", ImGui::GetContentRegionAvail().x * 0.6f);
  } else {
    if (new_input.valid()) {
      ui::chip("ni", input_label(new_input).c_str(), false);
      ImGui::SameLine();
    }
    if (ui::ghost_button(new_input.valid() ? "Change" : "Press to choose"))
      app.start_learn("new_binding", [](const cfg::Input& in) { new_input = in; });
  }
  ui::row_label("Presses", nullptr, 80);
  ImGui::SetNextItemWidth(ui::px(220));
  if (ImGui::BeginCombo("##nt", names::target_label(new_target))) {
    cfg::Target t;
    if (target_menu(&t)) new_target = t;
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(!new_input.valid());
  if (ui::accent_button("Add")) {
    if (add_simple(app, new_input, new_target, 1)) app.notify("Added. Add more buttons to it in the table below.");
    new_input = cfg::Input{};
  }
  ImGui::EndDisabled();
  ui::end_card();
  ImGui::Dummy(ImVec2(0, ui::px(6)));

  // ---- Table ----
  ImGui::SetNextItemWidth(ui::px(280));
  ImGui::InputTextWithHint("##filter", "Filter, e.g. space or LB", filter, sizeof(filter));
  ImGui::SameLine();
  ui::faint("%d of %d bindings used", p.binding_count, cfg::MAX_BINDINGS);

  int remove = -1;
  bool changed = false;
  const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX |
                                ImGuiTableFlags_SizingFixedFit;
  if (ImGui::BeginTable("all", 5, flags)) {
    ImGui::TableSetupColumn("Input", ImGuiTableColumnFlags_WidthFixed, ui::px(190));
    ImGui::TableSetupColumn("Presses", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Mode", ImGuiTableColumnFlags_WidthFixed, ui::px(120));
    ImGui::TableSetupColumn("Layer", ImGuiTableColumnFlags_WidthFixed, ui::px(100));
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ui::px(36));
    ImGui::TableHeadersRow();

    for (int i = 0; i < p.binding_count; i++) {
      cfg::Binding& b = p.bindings[i];
      if (!matches(b, filter)) continue;
      ImGui::PushID(i);
      ImGui::TableNextRow(0, ImGui::GetFrameHeight() + ui::px(10));

      ImGui::TableSetColumnIndex(0);
      ImGui::Dummy(ImVec2(0, ui::px(1)));
      char lid[24];
      snprintf(lid, sizeof(lid), "row%d", i);
      if (app.learning(lid)) {
        app.learn_box(lid, ImGui::GetContentRegionAvail().x + ui::px(160), "Press...");
      } else {
        const std::string label = b.input.valid() ? input_label(b.input) : "no key";
        if (ui::chip("in", label.c_str(), false) == 1) {
          app.start_learn(lid, [&app, i](const cfg::Input& in) {
            if (i < app.doc.p.binding_count) {
              app.doc.p.bindings[i].input = in;
              app.changed();
            }
          });
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click to change");
        if (b.paddle) {
          ImGui::SameLine();
          ui::faint("P%d", b.paddle);
        }
      }

      ImGui::TableSetColumnIndex(1);
      ImGui::Dummy(ImVec2(0, ui::px(1)));
      changed |= targets_editor(app, b);

      ImGui::TableSetColumnIndex(2);
      ImGui::Dummy(ImVec2(0, ui::px(1)));
      int mode = (int)b.mode;
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::Combo("##mode", &mode, "Together\0Sequence\0")) {
        b.mode = (cfg::MacroMode)mode;
        changed = true;
      }
      if (b.mode == cfg::MacroMode::Sequence) {
        // Per-binding pause between taps; 0 uses the profile's sequence gap.
        int gap = b.gap_ms;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderInt("##gap", &gap, 0, 1000, gap ? "gap %d ms" : "gap: default",
                             ImGuiSliderFlags_AlwaysClamp)) {
          b.gap_ms = (uint16_t)gap;
          changed = true;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
          ImGui::SetTooltip("Pause between the taps of this sequence. Raise it for menus,\n"
                            "which need time to open. Default: Sticks & aim > Sequence gap.");
      }

      ImGui::TableSetColumnIndex(3);
      ImGui::Dummy(ImVec2(0, ui::px(1)));
      int layer = b.layer - 1;
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::Combo("##layer", &layer, "Base\0Layer 2\0Layer 3\0")) {
        b.layer = (uint8_t)(layer + 1);
        changed = true;
      }

      ImGui::TableSetColumnIndex(4);
      ImGui::Dummy(ImVec2(0, ui::px(1)));
      if (ui::ghost_button("x", ImVec2(ui::px(30), 0))) remove = i;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Delete this binding");
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  ImGui::EndDisabled();

  if (remove >= 0) {
    app.cancel_learn();
    remove_binding(app, remove);
  } else if (changed) {
    app.changed();
  }
}

}  // namespace gui
