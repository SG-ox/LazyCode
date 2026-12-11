#include "bindings.h"

#include <ctype.h>
#include <initializer_list>
#include <string>
#include "names.h"
#include "theme.h"
#include "widgets.h"

namespace gui {

std::string input_label(const cfg::Input& in) {
  switch (in.source) {
    case cfg::Source::Mouse:
      switch (in.code) {
        case cfg::MOUSE_LEFT: return "Left click";
        case cfg::MOUSE_RIGHT: return "Right click";
        case cfg::MOUSE_MIDDLE: return "Middle click";
        case cfg::MOUSE_BACK: return "Mouse 4";
        case cfg::MOUSE_FORWARD: return "Mouse 5";
        default: return "Mouse ?";
      }
    case cfg::Source::WheelUp: return "Wheel up";
    case cfg::Source::WheelDown: return "Wheel down";
    case cfg::Source::Key: {
      const std::string n = names::input_name(in);
      std::string out;
      for (size_t i = 0; i < n.size(); i++) {
        const char c = n[i];
        if (i > 0 && islower((unsigned char)n[i - 1]) && (isupper((unsigned char)c) || isdigit((unsigned char)c)))
          out += ' ';
        out += c;
      }
      return out;
    }
    default: return "";
  }
}

std::vector<int> simple_bindings(const cfg::Profile& p, cfg::Target target, uint8_t layer) {
  std::vector<int> out;
  for (int i = 0; i < p.binding_count; i++) {
    const cfg::Binding& b = p.bindings[i];
    if (b.paddle || b.layer != layer || b.target_count != 1 || b.targets[0] != target) continue;
    if (b.mode != cfg::MacroMode::Together) continue;
    out.push_back(i);
  }
  return out;
}

std::string inputs_summary(const cfg::Profile& p, cfg::Target target, uint8_t layer, size_t max) {
  const auto idx = simple_bindings(p, target, layer);
  if (idx.empty()) return "Not set";
  std::string s;
  for (size_t i = 0; i < idx.size() && i < max; i++) {
    if (i) s += "  \xC2\xB7  ";  // middle dot
    s += input_label(p.bindings[idx[i]].input);
  }
  if (idx.size() > max) s += "  +" + std::to_string(idx.size() - max);
  return s;
}

std::string also_bound(const cfg::Profile& p, const cfg::Input& in, uint8_t layer, cfg::Target except) {
  std::string s;
  for (int i = 0; i < p.binding_count; i++) {
    const cfg::Binding& b = p.bindings[i];
    if (b.input != in || b.layer != layer) continue;
    for (uint8_t k = 0; k < b.target_count; k++) {
      if (b.targets[k] == except && !b.paddle) continue;
      if (!s.empty()) s += ", ";
      s += b.paddle ? ("paddle P" + std::to_string(b.paddle)) : names::target_label(b.targets[k]);
    }
  }
  return s;
}

bool add_simple(App& app, const cfg::Input& in, cfg::Target target, uint8_t layer) {
  cfg::Profile& p = app.doc.p;
  for (int i : simple_bindings(p, target, layer))
    if (p.bindings[i].input == in) return false;  // already there
  if (!p.add(in, target, layer)) {
    app.notify("The profile is full (" + std::to_string(cfg::MAX_BINDINGS) + " bindings).");
    return false;
  }
  app.changed();
  const std::string also = also_bound(p, in, layer, target);
  if (!also.empty()) app.notify(input_label(in) + " also drives: " + also + ". Both will happen together.", 5.0);
  return true;
}

void remove_binding(App& app, int index) {
  app.doc.p.remove((uint8_t)index);
  app.changed();
}

void binding_row(App& app, cfg::Target target, uint8_t layer, const char* label, bool behaviour,
                 float label_width) {
  cfg::Profile& p = app.doc.p;
  ImGui::PushID((int)target);
  ImGui::PushID(layer);
  const float x0 = ImGui::GetCursorPosX();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::SameLine(x0 + ui::px(label_width));

  const float right_edge = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
  const auto idx = simple_bindings(p, target, layer);
  int remove = -1;
  for (size_t i = 0; i < idx.size(); i++) {
    const cfg::Binding& b = p.bindings[idx[i]];
    const std::string text = input_label(b.input);
    const std::string also = also_bound(p, b.input, layer, target);
    ImGui::PushID((int)i);
    // wrap to the next line when the chip does not fit
    const float w = ImGui::CalcTextSize(text.c_str()).x + ui::px(44);
    if (i > 0) {
      ImGui::SameLine();
      if (ImGui::GetCursorPosX() + w > right_edge) {
        ImGui::NewLine();
        ImGui::SetCursorPosX(x0 + ui::px(label_width));
      }
    }
    if (ui::chip("c", text.c_str(), app.editing_allowed(), false, !also.empty()) == 2) remove = idx[i];
    if (!also.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("Also drives: %s", also.c_str());
    ImGui::PopID();
  }

  char id[48];
  snprintf(id, sizeof(id), "bind:%d:%d", (int)target, (int)layer);
  if (!idx.empty()) {
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < ui::px(app.learning(id) ? 260.0f : 70.0f)) {
      ImGui::NewLine();
      ImGui::SetCursorPosX(x0 + ui::px(label_width));
    }
  }
  if (app.learning(id)) {
    app.learn_box(id, ImGui::GetContentRegionAvail().x);
  } else {
    ImGui::BeginDisabled(!app.editing_allowed());
    if (ui::ghost_button("+ Add")) {
      app.start_learn(id, [&app, target, layer](const cfg::Input& in) { add_simple(app, in, target, layer); });
    }
    ImGui::EndDisabled();
  }

  if (behaviour) {
    int b = (int)p.behaviour[(uint8_t)target];
    ImGui::SetCursorPosX(x0 + ui::px(label_width));
    ImGui::BeginDisabled(!app.editing_allowed());
    if (ui::segmented("beh", &b, {"Normal", "Toggle", "Turbo"})) {
      p.behaviour[(uint8_t)target] = (cfg::Behaviour)b;
      app.changed();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ui::help("Normal: held while the key is held.\nToggle: press once to hold, press again to let go.\n"
             "Turbo: repeats while the key is held (speed on the Sticks & aim page).");
  }

  if (remove >= 0) remove_binding(app, remove);
  ImGui::PopID();
  ImGui::PopID();
}

}  // namespace gui

namespace gui {
bool target_menu(cfg::Target* picked, bool include_special) {
  using T = cfg::Target;
  struct Group { const char* name; std::initializer_list<T> items; };
  const Group groups[] = {
    {"Buttons", {T::A, T::B, T::X, T::Y, T::LB, T::RB, T::LT, T::RT, T::L3, T::R3, T::Start, T::Back, T::Guide}},
    {"D-pad", {T::DpadUp, T::DpadDown, T::DpadLeft, T::DpadRight}},
    {"Left stick", {T::LsUp, T::LsDown, T::LsLeft, T::LsRight, T::Walk}},
    {"Right stick", {T::RsUp, T::RsDown, T::RsLeft, T::RsRight}},
    {"App", {T::ToggleMouseAim, T::SensUp, T::SensDown, T::SensReset, T::Layer2, T::Layer3}},
  };
  bool done = false;
  for (const Group& g : groups) {
    if (!include_special && std::string(g.name) == "App") continue;
    ui::section_label(g.name);
    for (T t : g.items) {
      if (ImGui::Selectable(names::target_label(t))) {
        *picked = t;
        done = true;
      }
    }
  }
  return done;
}
}  // namespace gui

namespace gui {
bool targets_editor(App& app, cfg::Binding& b) {
  bool changed = false;
  int remove = -1;
  const float x0 = ImGui::GetCursorPosX();
  const float right = x0 + ImGui::GetContentRegionAvail().x;
  for (uint8_t k = 0; k < b.target_count; k++) {
    ImGui::PushID(k);
    const char* label = names::target_label(b.targets[k]);
    if (k > 0) {
      ImGui::SameLine();
      if (b.mode == cfg::MacroMode::Sequence) {
        ui::faint(">");
        ImGui::SameLine();
      }
      if (ImGui::GetCursorPosX() + ImGui::CalcTextSize(label).x + ui::px(44) > right) {
        ImGui::NewLine();
        ImGui::SetCursorPosX(x0);
      }
    }
    if (ui::chip("t", label, app.editing_allowed()) == 2) remove = k;
    ImGui::PopID();
  }
  if (remove >= 0) {
    for (uint8_t k = (uint8_t)remove; k + 1 < b.target_count; k++) b.targets[k] = b.targets[k + 1];
    b.target_count--;
    changed = true;
  }
  if (b.target_count < cfg::MAX_TARGETS_PER_BINDING) {
    if (b.target_count) ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < ui::px(90)) {
      ImGui::NewLine();
      ImGui::SetCursorPosX(x0);
    }
    if (ui::ghost_button("+ Button")) ImGui::OpenPopup("pick_target");
    ImGui::SetNextWindowSizeConstraints(ImVec2(ui::px(200), 0), ImVec2(ui::px(260), ui::px(420)));
    if (ImGui::BeginPopup("pick_target")) {
      cfg::Target t;
      if (target_menu(&t)) {
        b.add_target(t);
        changed = true;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
  }
  return changed;
}
}  // namespace gui
