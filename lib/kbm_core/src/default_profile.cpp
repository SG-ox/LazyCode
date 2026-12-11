// =============================================================================
//  default_profile.cpp : the built-in mapping.
//
//  The desktop app writes this out as profiles/Default.json on first start;
//  the firmware uses it directly.
// =============================================================================
#include "profile.h"

namespace cfg {
namespace {

struct KeyRow { uint8_t key; Target target; };
struct MouseRow { uint8_t button; Target target; };

// Several inputs may drive the same target (logical OR).
constexpr KeyRow KEYS[] = {
  // Movement
  {key::W, Target::LsUp},
  {key::S, Target::LsDown},
  {key::A, Target::LsLeft},
  {key::D, Target::LsRight},
  {key::ALT_LEFT, Target::Walk},          // half tilt / walk

  // Face buttons
  {key::SPACE,        Target::A},         // jump / confirm
  {key::CONTROL_LEFT, Target::B},         // crouch / back
  {key::C,            Target::B},
  {key::BACKSPACE,    Target::B},         // menu back
  {key::R,            Target::X},         // reload / interact
  {key::E,            Target::X},
  {key::F,            Target::Y},         // swap / use

  // Shoulders / triggers
  {key::Q, Target::LB},
  {key::G, Target::RB},
  {key::Z, Target::LT},
  {key::X, Target::RT},

  // Stick clicks
  {key::SHIFT_LEFT, Target::L3},          // sprint
  {key::V,          Target::R3},          // melee

  // System
  {key::ESCAPE, Target::Start},
  {key::ENTER,  Target::Start},
  {key::TAB,    Target::Back},
  {key::M,      Target::Back},
  {key::HOME,   Target::Guide},

  // D-pad
  {key::ARROW_UP,    Target::DpadUp},
  {key::ARROW_DOWN,  Target::DpadDown},
  {key::ARROW_LEFT,  Target::DpadLeft},
  {key::ARROW_RIGHT, Target::DpadRight},
  {key::DIGIT_1, Target::DpadUp},
  {key::DIGIT_2, Target::DpadRight},
  {key::DIGIT_3, Target::DpadDown},
  {key::DIGIT_4, Target::DpadLeft},

  // Digital right stick (menus, map panning, games that ignore small input)
  {key::I, Target::RsUp},
  {key::K, Target::RsDown},
  {key::J, Target::RsLeft},
  {key::L, Target::RsRight},

  // Runtime controls
  {key::F8,        Target::ToggleMouseAim},
  {key::PAGE_UP,   Target::SensUp},
  {key::PAGE_DOWN, Target::SensDown},
  {key::END,       Target::SensReset},
};

constexpr MouseRow MOUSE[] = {
  {MOUSE_LEFT,    Target::RT},  // fire
  {MOUSE_RIGHT,   Target::LT},  // aim down sights
  {MOUSE_MIDDLE,  Target::R3},
  {MOUSE_BACK,    Target::LB},
  {MOUSE_FORWARD, Target::RB},
};

Profile make_default() {
  Profile p;
  for (const auto& k : KEYS) p.add(key_input(k.key), k.target);
  for (const auto& m : MOUSE) p.add(mouse_input(m.button), m.target);
  p.add(Input{Source::WheelUp, 0}, Target::Y);           // next weapon
  p.add(Input{Source::WheelDown, 0}, Target::DpadDown);
  return p;
}

}  // namespace

const Profile& default_profile() {
  static const Profile p = make_default();
  return p;
}

}  // namespace cfg
