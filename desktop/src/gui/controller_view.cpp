#include "controller_view.h"

#include <math.h>
#include <string.h>
#include <vector>

#include "controller_art.h"
#include "theme.h"

namespace view {
namespace {

using Poly = std::vector<ImVec2>;

// Flattens one closed Bezier path (controller_art.h layout) in art space.
Poly flatten(const float* d, size_t n) {
  Poly out;
  ImVec2 p0(d[0], d[1]);
  out.push_back(p0);
  for (size_t i = 2; i + 6 <= n; i += 6) {
    const ImVec2 c1(d[i], d[i + 1]), c2(d[i + 2], d[i + 3]), p(d[i + 4], d[i + 5]);
    const int steps = 14;
    for (int k = 1; k <= steps; k++) {
      const float t = (float)k / steps, u = 1.0f - t;
      const float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, e = t * t * t;
      out.push_back(ImVec2(a * p0.x + b * c1.x + c * c2.x + e * p.x,
                           a * p0.y + b * c1.y + c * c2.y + e * p.y));
    }
    p0 = p;
  }
  // Closed: drop the last point when it repeats the first (the fill needs that).
  if (out.size() > 2) {
    const ImVec2 f = out.front(), l = out.back();
    if (fabsf(f.x - l.x) < 0.01f && fabsf(f.y - l.y) < 0.01f) out.pop_back();
  }
  // Remove consecutive duplicates.
  Poly clean;
  for (const ImVec2& q : out)
    if (clean.empty() || fabsf(clean.back().x - q.x) > 0.001f || fabsf(clean.back().y - q.y) > 0.001f)
      clean.push_back(q);
  return clean;
}

#define SHAPE(name) flatten(art::name, sizeof(art::name) / sizeof(float))

struct Shapes {
  Poly body, lb, rb, lt, rt, back_body, back_lt, back_rt, back_panel, paddle[4];
  Shapes()
      : body(SHAPE(BODY)), lb(SHAPE(LB)), rb(SHAPE(RB)), lt(SHAPE(LT)), rt(SHAPE(RT)),
        back_body(SHAPE(BACK_BODY)), back_lt(SHAPE(BACK_LT)), back_rt(SHAPE(BACK_RT)),
        back_panel(SHAPE(BACK_PANEL)) {
    paddle[0] = SHAPE(PADDLE_P1);
    paddle[1] = SHAPE(PADDLE_P2);
    paddle[2] = SHAPE(PADDLE_P3);
    paddle[3] = SHAPE(PADDLE_P4);
  }
};
const Shapes& shapes() {
  static const Shapes s;
  return s;
}

// Colours of the white controller
constexpr ImU32 BODY_FILL = IM_COL32(0xec, 0xee, 0xf1, 255);
constexpr ImU32 BODY_EDGE = IM_COL32(0xa9, 0xae, 0xb6, 255);
constexpr ImU32 PART_FILL = IM_COL32(0xdc, 0xdf, 0xe4, 255);
constexpr ImU32 TRIG_FILL = IM_COL32(0xcf, 0xd3, 0xd9, 255);
constexpr ImU32 WELL      = IM_COL32(0xc6, 0xcb, 0xd2, 255);
constexpr ImU32 DARK      = IM_COL32(0x1d, 0x1f, 0x23, 255);
constexpr ImU32 DARK_RING = IM_COL32(0x3a, 0x3e, 0x45, 255);
constexpr ImU32 ACCENT    = IM_COL32(0x7c, 0xc0, 0xff, 255);
constexpr ImU32 ACCENT_D  = IM_COL32(0x2f, 0x8d, 0xe4, 255);  // readable on white

// Ear clipping triangulation of a simple polygon, in art space (indices into p).
// The shapes are static, so the result is cached by address.
std::vector<int> ear_clip(const Poly& p) {
  const int n = (int)p.size();
  std::vector<int> out, v(n);
  if (n < 3) return out;
  float area = 0;
  for (int i = 0, j = n - 1; i < n; j = i++) area += p[j].x * p[i].y - p[i].x * p[j].y;
  for (int i = 0; i < n; i++) v[i] = area > 0 ? i : n - 1 - i;
  auto cross = [](ImVec2 a, ImVec2 b, ImVec2 c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  };
  while (v.size() > 3) {
    const int m = (int)v.size();
    int cut = -1;
    for (int i = 0; i < m && cut < 0; i++) {
      const ImVec2 a = p[v[(i + m - 1) % m]], b = p[v[i]], c = p[v[(i + 1) % m]];
      if (cross(a, b, c) <= 1e-6f) continue;  // reflex or straight
      bool blocked = false;
      for (int j = 0; j < m && !blocked; j++) {
        if (j == i || j == (i + 1) % m || j == (i + m - 1) % m) continue;
        const ImVec2 q = p[v[j]];
        blocked = cross(a, b, q) >= 0 && cross(b, c, q) >= 0 && cross(c, a, q) >= 0;
      }
      if (!blocked) cut = i;
    }
    if (cut < 0) {
      // Only straight or degenerate corners left: drop the flattest one.
      float best = 1e30f;
      for (int i = 0; i < m; i++) {
        const float c = fabsf(cross(p[v[(i + m - 1) % m]], p[v[i]], p[v[(i + 1) % m]]));
        if (c < best) { best = c; cut = i; }
      }
      v.erase(v.begin() + cut);
      continue;
    }
    out.push_back(v[(cut + m - 1) % m]);
    out.push_back(v[cut]);
    out.push_back(v[(cut + 1) % m]);
    v.erase(v.begin() + cut);
  }
  out.insert(out.end(), v.begin(), v.end());
  return out;
}

const std::vector<int>& triangles(const Poly& p) {
  static std::vector<std::pair<const Poly*, std::vector<int>>> cache;
  for (const auto& e : cache)
    if (e.first == &p) return e.second;
  cache.emplace_back(&p, ear_clip(p));
  return cache.back().second;
}

void poly(ImDrawList* dl, const Xform& x, const Poly& p, ImU32 fill, ImU32 edge, float thick,
          ImVec2 offset = ImVec2(0, 0)) {
  static std::vector<ImVec2> pts;
  pts.resize(p.size());
  for (size_t i = 0; i < p.size(); i++) {
    pts[i] = x(p[i].x, p[i].y);
    pts[i].x += offset.x;
    pts[i].y += offset.y;
  }
  if (fill) {
    // Own triangulation, cached per shape: ImGui's concave fill mis-handles the
    // straight runs in these outlines and fills the gap between the grips.
    const std::vector<int>& tri = triangles(p);
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve((int)tri.size(), (int)pts.size());
    const ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
    for (const ImVec2& q : pts) dl->PrimWriteVtx(q, uv, fill);
    for (int i : tri) dl->PrimWriteIdx((ImDrawIdx)(base + i));
  }
  if (edge) dl->AddPolyline(pts.data(), (int)pts.size(), edge, ImDrawFlags_Closed, thick);
}

bool inside(const Poly& p, ImVec2 q) {
  bool in = false;
  for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
    if (((p[i].y > q.y) != (p[j].y > q.y)) &&
        (q.x < (p[j].x - p[i].x) * (q.y - p[i].y) / (p[j].y - p[i].y) + p[i].x))
      in = !in;
  }
  return in;
}

const art::Control* control(const char* id) {
  for (const auto& c : art::CONTROLS)
    if (strcmp(c.id, id) == 0) return &c;
  return nullptr;
}

const char* part_id(Part p) {
  switch (p) {
    case P_LT: return "LT";       case P_RT: return "RT";
    case P_LB: return "LB";       case P_RB: return "RB";
    case P_LS: return "LS";       case P_RS: return "RS";
    case P_DPAD: return "DPAD";   case P_A: return "A";
    case P_B: return "B";         case P_X: return "X";
    case P_Y: return "Y";         case P_GUIDE: return "GUIDE";
    case P_VIEW: return "VIEW";   case P_MENU: return "MENU";
    case P_SHARE: return "SHARE"; default: return "";
  }
}

// Ring drawn around a hovered / selected control.
void focus_ring(ImDrawList* dl, ImVec2 c, float r, bool hovered, bool selected) {
  if (selected) dl->AddCircle(c, r, ACCENT, 0, ui::px(3.0f));
  else if (hovered) dl->AddCircle(c, r, ui::with_alpha(ACCENT, 150), 0, ui::px(2.0f));
}

void draw_stick(ImDrawList* dl, const Xform& x, const art::Control& c, float sx, float sy,
                bool click, bool hovered, bool selected, bool active) {
  const ImVec2 ctr = x(c.x, c.y);
  dl->AddCircleFilled(ctr, (c.r + 4) * x.s, WELL);
  const float travel = 9.0f * x.s;
  const ImVec2 cap(ctr.x + sx * travel, ctr.y - sy * travel);
  dl->AddCircleFilled(ImVec2(cap.x, cap.y + 2 * x.s), (c.r - 6) * x.s, IM_COL32(0, 0, 0, 60));
  dl->AddCircleFilled(cap, (c.r - 6) * x.s, click ? ACCENT_D : DARK);
  dl->AddCircle(cap, (c.r - 14) * x.s, active ? ACCENT : DARK_RING, 0, 3.0f * x.s);
  focus_ring(dl, ctr, (c.r + 8) * x.s, hovered, selected);
}

void draw_dpad(ImDrawList* dl, const Xform& x, const art::Control& c, uint8_t dirs, bool hovered,
               bool selected) {
  const ImVec2 ctr = x(c.x, c.y);
  dl->AddCircleFilled(ctr, (c.r + 2) * x.s, WELL);
  const float a = 11 * x.s, b = 29 * x.s, rr = 4 * x.s;
  dl->AddRectFilled(ImVec2(ctr.x - a, ctr.y - b), ImVec2(ctr.x + a, ctr.y + b), DARK, rr);
  dl->AddRectFilled(ImVec2(ctr.x - b, ctr.y - a), ImVec2(ctr.x + b, ctr.y + a), DARK, rr);
  struct Arm { uint8_t bit; ImVec2 p0, p1; };
  const Arm arms[] = {
    {1, ImVec2(ctr.x - a, ctr.y - b), ImVec2(ctr.x + a, ctr.y - a)},
    {2, ImVec2(ctr.x - a, ctr.y + a), ImVec2(ctr.x + a, ctr.y + b)},
    {4, ImVec2(ctr.x - b, ctr.y - a), ImVec2(ctr.x - a, ctr.y + a)},
    {8, ImVec2(ctr.x + a, ctr.y - a), ImVec2(ctr.x + b, ctr.y + a)},
  };
  for (const Arm& arm : arms)
    if (dirs & arm.bit) dl->AddRectFilled(arm.p0, arm.p1, ACCENT, rr);
  dl->AddCircleFilled(ctr, 5 * x.s, IM_COL32(0x2c, 0x2f, 0x35, 255));
  focus_ring(dl, ctr, (c.r + 7) * x.s, hovered, selected);
}

void draw_face(ImDrawList* dl, const Xform& x, const art::Control& c, bool hovered, bool selected,
               bool active) {
  const ImVec2 ctr = x(c.x, c.y);
  ImU32 letter = IM_COL32(0x3f, 0xae, 0x49, 255);
  if (c.id[0] == 'B') letter = IM_COL32(0xe0, 0x38, 0x3e, 255);
  if (c.id[0] == 'X') letter = IM_COL32(0x3b, 0x80, 0xdc, 255);
  if (c.id[0] == 'Y') letter = IM_COL32(0xf2, 0xb6, 0x32, 255);
  dl->AddCircleFilled(ImVec2(ctr.x, ctr.y + 2 * x.s), c.r * x.s, IM_COL32(0, 0, 0, 50));
  dl->AddCircleFilled(ctr, c.r * x.s, active ? letter : DARK);
  ImFont* f = ui::fonts.title;
  const float size = 18.0f * x.s;
  const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0, c.id);
  dl->AddText(f, size, ImVec2(ctr.x - ts.x * 0.5f, ctr.y - ts.y * 0.5f), active ? DARK : letter, c.id);
  focus_ring(dl, ctr, (c.r + 5) * x.s, hovered, selected);
}

}  // namespace

// -----------------------------------------------------------------------------
Xform fit(ImVec2 pos, ImVec2 size) {
  Xform x;
  x.s = fminf(size.x / art::WIDTH, size.y / art::HEIGHT);
  if (x.s < 0.05f) x.s = 0.05f;
  x.origin = ImVec2(pos.x + (size.x - art::WIDTH * x.s) * 0.5f,
                    pos.y + (size.y - art::HEIGHT * x.s) * 0.5f);
  return x;
}

void draw_front(ImDrawList* dl, const Xform& x, const FrontState& st) {
  const Shapes& sh = shapes();
  auto hov = [&](Part p) { return (st.hover & bit(p)) != 0; };
  auto sel = [&](Part p) { return (st.selected & bit(p)) != 0; };
  auto act = [&](Part p) { return (st.active & bit(p)) != 0; };
  const float edge = 1.6f * x.s;

  // Triggers and bumpers sit behind the body.
  struct Back { const Poly* p; Part part; ImU32 fill; };
  const Back backs[] = {{&sh.lt, P_LT, TRIG_FILL}, {&sh.rt, P_RT, TRIG_FILL},
                        {&sh.lb, P_LB, PART_FILL}, {&sh.rb, P_RB, PART_FILL}};
  for (const Back& b : backs) {
    const ImU32 fill = act(b.part) ? ACCENT : b.fill;
    const ImU32 line = sel(b.part) ? ACCENT : (hov(b.part) ? ACCENT_D : BODY_EDGE);
    poly(dl, x, *b.p, fill, line, sel(b.part) || hov(b.part) ? 3.0f * x.s : edge);
  }

  // Body with a soft drop shadow
  poly(dl, x, sh.body, IM_COL32(0, 0, 0, 70), 0, 0, ImVec2(0, 7 * x.s));
  poly(dl, x, sh.body, BODY_FILL, BODY_EDGE, 2.0f * x.s);

  for (const auto& c : art::CONTROLS) {
    const ImVec2 ctr = x(c.x, c.y);
    switch (c.kind) {
      case art::Kind::Stick: {
        const bool left = c.id[0] == 'L';
        const Part p = left ? P_LS : P_RS;
        const float sx = left ? st.ls_x : st.rs_x, sy = left ? st.ls_y : st.rs_y;
        draw_stick(dl, x, c, sx, sy, left ? st.l3 : st.r3, hov(p), sel(p),
                   act(p) || fabsf(sx) + fabsf(sy) > 0.01f);
        break;
      }
      case art::Kind::Dpad:
        draw_dpad(dl, x, c, st.dpad, hov(P_DPAD), sel(P_DPAD));
        break;
      case art::Kind::Face: {
        const Part p = c.id[0] == 'A' ? P_A : c.id[0] == 'B' ? P_B : c.id[0] == 'X' ? P_X : P_Y;
        draw_face(dl, x, c, hov(p), sel(p), act(p));
        break;
      }
      case art::Kind::Guide:
        dl->AddCircleFilled(ctr, c.r * x.s, act(P_GUIDE) ? ACCENT : IM_COL32(0xdf, 0xe2, 0xe6, 255));
        dl->AddCircle(ctr, c.r * x.s, BODY_EDGE, 0, 2.0f * x.s);
        dl->AddCircle(ctr, (c.r - 8) * x.s, act(P_GUIDE) ? DARK : IM_COL32(0x8a, 0x90, 0x99, 255), 0,
                      2.5f * x.s);
        focus_ring(dl, ctr, (c.r + 5) * x.s, hov(P_GUIDE), sel(P_GUIDE));
        break;
      case art::Kind::Small: {
        const Part p = strcmp(c.id, "VIEW") == 0 ? P_VIEW : P_MENU;
        dl->AddCircleFilled(ctr, c.r * x.s, act(p) ? ACCENT_D : DARK);
        const ImU32 g = IM_COL32(0xc8, 0xcc, 0xd2, 255);
        const float k = 4.0f * x.s;
        if (p == P_VIEW) {  // two overlapping squares
          dl->AddRect(ImVec2(ctr.x - k, ctr.y - k * 0.6f), ImVec2(ctr.x + k * 0.4f, ctr.y + k * 0.8f), g, 0, 0, x.s);
          dl->AddRect(ImVec2(ctr.x - k * 0.4f, ctr.y - k), ImVec2(ctr.x + k, ctr.y + k * 0.4f), g, 0, 0, x.s);
        } else {  // three lines
          for (int i = -1; i <= 1; i++)
            dl->AddLine(ImVec2(ctr.x - k, ctr.y + i * k * 0.6f), ImVec2(ctr.x + k, ctr.y + i * k * 0.6f), g, x.s * 1.2f);
        }
        focus_ring(dl, ctr, (c.r + 5) * x.s, hov(p), sel(p));
        break;
      }
      case art::Kind::Share: {
        const ImU32 f = st.dim_share ? IM_COL32(0x9a, 0x9f, 0xa7, 255) : DARK;
        dl->AddRectFilled(ImVec2(ctr.x - 10 * x.s, ctr.y - 6 * x.s), ImVec2(ctr.x + 10 * x.s, ctr.y + 6 * x.s), f, 4 * x.s);
        break;
      }
      default:
        break;
    }
  }
}

Part hit_front(const Xform& x, ImVec2 mouse) {
  const ImVec2 q = x.to_art(mouse);
  for (int p = P_LS; p < P_COUNT; p++) {
    if (p == P_SHARE) continue;
    const art::Control* c = control(part_id((Part)p));
    if (!c) continue;
    const float dx = q.x - c->x, dy = q.y - c->y, r = c->r + 6;
    if (dx * dx + dy * dy <= r * r) return (Part)p;
  }
  const Shapes& sh = shapes();
  if (inside(sh.lb, q)) return P_LB;
  if (inside(sh.rb, q)) return P_RB;
  if (inside(sh.lt, q)) return P_LT;
  if (inside(sh.rt, q)) return P_RT;
  return P_NONE;
}

ImVec2 anchor(const Xform& x, Part p) {
  const art::Control* c = control(part_id(p));
  return c ? x(c->x, c->y) : x(art::WIDTH / 2, art::HEIGHT / 2);
}

ImVec2 anchor_toward(const Xform& x, Part p, ImVec2 from) {
  const art::Control* c = control(part_id(p));
  const ImVec2 ctr = anchor(x, p);
  if (!c || c->r <= 0) return ctr;
  const float dx = from.x - ctr.x, dy = from.y - ctr.y, d = sqrtf(dx * dx + dy * dy);
  if (d < 1.0f) return ctr;
  const float r = (c->r + 4.0f) * x.s;
  return ImVec2(ctr.x + dx / d * r, ctr.y + dy / d * r);
}

// -----------------------------------------------------------------------------
void draw_back(ImDrawList* dl, const Xform& x, const BackState& st) {
  const Shapes& sh = shapes();
  poly(dl, x, sh.back_lt, TRIG_FILL, BODY_EDGE, 1.6f * x.s);
  poly(dl, x, sh.back_rt, TRIG_FILL, BODY_EDGE, 1.6f * x.s);
  poly(dl, x, sh.back_body, IM_COL32(0, 0, 0, 70), 0, 0, ImVec2(0, 7 * x.s));
  poly(dl, x, sh.back_body, BODY_FILL, BODY_EDGE, 2.0f * x.s);
  poly(dl, x, sh.back_panel, IM_COL32(0xe3, 0xe6, 0xea, 255), IM_COL32(0xcf, 0xd3, 0xd9, 255), 1.5f * x.s);

  static const char* labels[] = {"P1", "P2", "P3", "P4"};
  for (int i = 0; i < 4; i++) {
    const bool h = st.hover & (1u << i), s = st.selected & (1u << i), a = st.active & (1u << i);
    poly(dl, x, sh.paddle[i], a ? ACCENT : IM_COL32(0x3a, 0x3e, 0x45, 255),
         s ? ACCENT : (h ? ACCENT_D : IM_COL32(0x24, 0x27, 0x2c, 255)), (s || h ? 3.0f : 1.5f) * x.s);
    const ImVec2 c = paddle_anchor(x, i);
    ImFont* f = ui::fonts.semibold;
    const float size = 13.0f * x.s;
    const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0, labels[i]);
    dl->AddText(f, size, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), a ? DARK : IM_COL32(0xe8, 0xea, 0xed, 255), labels[i]);
  }
}

int hit_back(const Xform& x, ImVec2 mouse) {
  const ImVec2 q = x.to_art(mouse);
  const Shapes& sh = shapes();
  for (int i = 0; i < 4; i++)
    if (inside(sh.paddle[i], q)) return i;
  return -1;
}

ImVec2 paddle_anchor(const Xform& x, int i) {
  const Poly& p = shapes().paddle[i & 3];
  ImVec2 c(0, 0);
  for (const ImVec2& q : p) { c.x += q.x; c.y += q.y; }
  c.x /= (float)p.size();
  c.y /= (float)p.size();
  return x(c.x, c.y);
}

}  // namespace view
