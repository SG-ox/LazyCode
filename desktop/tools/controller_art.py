#!/usr/bin/env python3
"""
controller_art.py : the controller drawing used by the kbm2pad GUI.

One source of truth for the shapes, written as cubic Bezier paths in a
640 x 440 box. It produces:
  * desktop/src/gui/controller_art.h  (C++ data drawn with ImGui)
  * an SVG preview (--svg FILE), handy for checking the shapes in a browser

Run after editing:  python3 desktop/tools/controller_art.py
Only original shapes: a generic modern gamepad, no logos.
"""
import argparse, os

W, H = 640, 440
CX = W / 2

def mirror_pt(p):
    return (W - p[0], p[1])

def sym_path(start, segs):
    """Closed symmetric path. `start` is on the centre line (top), `segs` are
    (c1, c2, p) cubic segments for the LEFT half, ending on the centre line
    (bottom). The right half is the mirror image, walked back up."""
    left = [start]
    for c1, c2, p in segs:
        left += [c1, c2, p]
    # walk the mirrored half in reverse: bottom centre -> top centre
    out = list(segs)
    pts = [start] + [q for s in segs for q in s]
    rev = []
    n = len(segs)
    for i in range(n - 1, -1, -1):
        p0 = pts[i * 3]           # segment start (left half)
        c1, c2, p = segs[i]
        rev.append((mirror_pt(c2), mirror_pt(c1), mirror_pt(p0)))
    return {"start": start, "segs": out + rev}

def path(start, segs):
    return {"start": start, "segs": segs}

def mirror_path(pth):
    return {"start": mirror_pt(pth["start"]),
            "segs": [(mirror_pt(a), mirror_pt(b), mirror_pt(c)) for a, b, c in pth["segs"]]}

def line(p0, p1):
    return (p0, p1, p1)

# ---------------------------------------------------------------------------
#  Front view
# ---------------------------------------------------------------------------
BODY = sym_path((CX, 70), [
    ((250, 70), (190, 72), (150, 82)),     # top edge to shoulder
    ((100, 94), (72, 124), (60, 162)),     # shoulder round
    ((44, 214), (24, 296), (30, 350)),     # outer side, grip flares out
    ((34, 396), (70, 426), (110, 416)),    # grip end
    ((148, 406), (168, 372), (188, 338)),  # inner grip
    ((214, 298), (270, 282), (CX, 282)),   # bottom centre
])

# Bumpers wrap the top corners, triggers sit behind them.
LB = path((260, 56), [
    ((198, 56), (132, 62), (94, 94)),
    ((78, 108), (66, 124), (58, 142)),
    ((60, 148), (66, 152), (72, 150)),
    ((96, 108), (144, 84), (260, 74)),
    ((272, 73), (272, 57), (260, 56)),
])
RB = mirror_path(LB)

LT = path((132, 70), [
    ((142, 38), (182, 22), (220, 22)),
    ((246, 22), (258, 36), (260, 58)),
    ((214, 58), (168, 62), (132, 70)),
])
RT = mirror_path(LT)

# Subtle panel line around the face (inner contour), purely decorative.
FACE = sym_path((CX, 92), [
    ((260, 92), (208, 98), (178, 112)),
    ((134, 132), (108, 170), (104, 214)),
    ((102, 252), (130, 286), (182, 286)),
    ((236, 286), (262, 272), (CX, 272)),
])

DPAD_CROSS = None  # drawn procedurally (rounded cross)

# Controls: (id, kind, x, y, r) ; kinds: stick, button, dpad, small, guide
CONTROLS = [
    ("LS",    "stick",  166, 168, 40),
    ("RS",    "stick",  400, 250, 40),
    ("DPAD",  "dpad",   240, 250, 36),
    ("Y",     "face",   474, 132, 17),
    ("B",     "face",   510, 168, 17),
    ("A",     "face",   474, 204, 17),
    ("X",     "face",   438, 168, 17),
    ("GUIDE", "guide",  CX,  118, 21),
    ("VIEW",  "small",  282, 170, 10),
    ("SHARE", "share",  CX,  194, 9),
    ("MENU",  "small",  358, 170, 10),
    ("LB",    "bumper", 150, 76, 0),
    ("RB",    "bumper", 490, 76, 0),
    ("LT",    "trigger", 206, 36, 0),
    ("RT",    "trigger", 434, 36, 0),
]

# ---------------------------------------------------------------------------
#  Back view (for the paddles page): outline seen from behind, triggers on top
# ---------------------------------------------------------------------------
BACK_BODY = BODY
BACK_LT = path((96, 110), [
    ((96, 60), (130, 30), (176, 26)),
    ((218, 22), (238, 40), (240, 70)),
    ((200, 72), (140, 86), (96, 110)),
])
BACK_RT = mirror_path(BACK_LT)
# Battery door / grip panel, decorative
BACK_PANEL = sym_path((CX, 150), [
    ((280, 150), (250, 154), (238, 166)),
    ((226, 180), (226, 236), (238, 252)),
    ((250, 266), (280, 270), (CX, 270)),
])

def paddle(cx, cy, w, h, tilt):
    """Elongated paddle centred at (cx, cy), leaning by `tilt` (dx at top)."""
    t = tilt
    return path((cx - w / 2 + t, cy - h / 2), [
        ((cx - w / 2 + t - 2, cy - h / 2 - 14), (cx + w / 2 + t + 2, cy - h / 2 - 14), (cx + w / 2 + t, cy - h / 2)),
        ((cx + w / 2 + t / 2, cy), (cx + w / 2, cy + h / 4), (cx + w / 2 - t, cy + h / 2)),
        ((cx + w / 2 - t + 2, cy + h / 2 + 14), (cx - w / 2 - t - 2, cy + h / 2 + 14), (cx - w / 2 - t, cy + h / 2)),
        ((cx - w / 2, cy + h / 4), (cx - w / 2 + t / 2, cy), (cx - w / 2 + t, cy - h / 2)),
    ])

# Seen from the back: the player's right hand is on the LEFT of the picture.
# Elite numbering: P1 upper right, P2 lower right, P3 upper left, P4 lower left
# (player's view), so P1/P2 are drawn on the left here.
PADDLES = [
    ("P1", paddle(208, 222, 30, 52, 7)),
    ("P2", paddle(160, 300, 30, 52, 9)),
    ("P3", mirror_path(paddle(208, 222, 30, 52, 7))),
    ("P4", mirror_path(paddle(160, 300, 30, 52, 9))),
]

SHAPES_FRONT = [("BODY", BODY), ("LB", LB), ("RB", RB), ("LT", LT), ("RT", RT)]
SHAPES_BACK = [("BACK_BODY", BACK_BODY), ("BACK_LT", BACK_LT), ("BACK_RT", BACK_RT),
               ("BACK_PANEL", BACK_PANEL)] + PADDLES

# ---------------------------------------------------------------------------
def svg_d(p):
    s = "M%g,%g" % p["start"]
    for c1, c2, q in p["segs"]:
        s += " C%g,%g %g,%g %g,%g" % (c1 + c2 + q)
    return s + " Z"

def svg(view):
    body = '#eceef1'
    edge = '#aeb3ba'
    dark = '#1c1e22'
    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d">' % (W, H, W * 2, H * 2),
           '<rect width="100%" height="100%" fill="#17191c"/>']
    if view == "front":
        for n in ("LT", "RT"):
            out.append('<path d="%s" fill="#d5d8dd" stroke="%s" stroke-width="1.5"/>' % (svg_d(dict(SHAPES_FRONT)[n]), edge))
        for n in ("LB", "RB"):
            out.append('<path d="%s" fill="#e1e4e8" stroke="%s" stroke-width="1.5"/>' % (svg_d(dict(SHAPES_FRONT)[n]), edge))
        out.append('<path d="%s" transform="translate(0,6)" fill="#000" opacity="0.35"/>' % svg_d(BODY))
        out.append('<path d="%s" fill="%s" stroke="%s" stroke-width="2"/>' % (svg_d(BODY), body, edge))
        cols = {"A": "#3fae49", "B": "#e0383e", "X": "#2f74d0", "Y": "#f2b632"}
        for cid, kind, x, y, r in CONTROLS:
            if kind == "stick":
                out.append('<circle cx="%g" cy="%g" r="%g" fill="#c9cdd3"/>' % (x, y, r + 4))
                out.append('<circle cx="%g" cy="%g" r="%g" fill="%s"/>' % (x, y, r - 6, dark))
                out.append('<circle cx="%g" cy="%g" r="%g" fill="none" stroke="#3a3e45" stroke-width="3"/>' % (x, y, r - 14))
            elif kind == "dpad":
                out.append('<circle cx="%g" cy="%g" r="%g" fill="#c9cdd3"/>' % (x, y, r + 2))
                a, b = 11, 30
                out.append('<path d="M%g,%g h%g v%g h%g v%g h%g v%g h%g v%g h%g v%g h%g v%g h%g v%g h%g v%g h%g Z" fill="%s"/>' % (
                    x - a, y - b, 2 * a, b - a, b - a, 2 * a, -(b - a), b - a, -2 * a, -(b - a), -(b - a), -2 * a, b - a, 0, 0, 0, 0, 0, 0, dark))
            elif kind == "face":
                out.append('<circle cx="%g" cy="%g" r="%g" fill="%s"/>' % (x, y, r, dark))
                out.append('<text x="%g" y="%g" fill="%s" font-family="Segoe UI,Arial" font-weight="700" font-size="16" text-anchor="middle" dominant-baseline="central">%s</text>' % (x, y + 1, cols[cid], cid))
            elif kind == "guide":
                out.append('<circle cx="%g" cy="%g" r="%g" fill="#dfe2e6" stroke="%s" stroke-width="2"/>' % (x, y, r, edge))
                out.append('<circle cx="%g" cy="%g" r="%g" fill="none" stroke="#8a9099" stroke-width="2.5"/>' % (x, y, r - 8))
            elif kind == "small":
                out.append('<circle cx="%g" cy="%g" r="%g" fill="%s"/>' % (x, y, r, dark))
            elif kind == "share":
                out.append('<rect x="%g" y="%g" width="%g" height="%g" rx="4" fill="%s"/>' % (x - 10, y - 6, 20, 12, dark))
    else:
        for n in ("BACK_LT", "BACK_RT"):
            out.append('<path d="%s" fill="#d5d8dd" stroke="%s" stroke-width="1.5"/>' % (svg_d(dict(SHAPES_BACK)[n]), edge))
        out.append('<path d="%s" transform="translate(0,6)" fill="#000" opacity="0.35"/>' % svg_d(BACK_BODY))
        out.append('<path d="%s" fill="%s" stroke="%s" stroke-width="2"/>' % (svg_d(BACK_BODY), body, edge))
        out.append('<path d="%s" fill="#e3e6ea" stroke="#cfd3d9" stroke-width="1.5"/>' % svg_d(BACK_PANEL))
        for n, p in PADDLES:
            out.append('<path d="%s" fill="#3a3e45" stroke="#24272c" stroke-width="1.5"/>' % svg_d(p))
            x, y = p["start"]
    out.append('</svg>')
    return "\n".join(out)

# ---------------------------------------------------------------------------
def fl(v):
    """C++ float literal: 166 -> 166.0f, 12.5 -> 12.5f"""
    s = "%g" % v
    return (s if "." in s or "e" in s else s + ".0") + "f"

def cpp():
    lines = ["// Generated by desktop/tools/controller_art.py. Do not edit by hand.",
             "// Shapes are closed cubic Bezier paths in a %d x %d box:" % (W, H),
             "//   { start.x, start.y, then per segment c1.x, c1.y, c2.x, c2.y, p.x, p.y }",
             "#pragma once", "", "namespace art {", "",
             "constexpr float WIDTH = %d.0f, HEIGHT = %d.0f;" % (W, H), ""]
    def emit(name, p):
        vals = [p["start"][0], p["start"][1]]
        for c1, c2, q in p["segs"]:
            vals += [c1[0], c1[1], c2[0], c2[1], q[0], q[1]]
        body = ", ".join(fl(v) for v in vals)
        lines.append("constexpr float %s[] = {%s};" % (name, body))
    for n, p in SHAPES_FRONT:
        emit(n, p)
    lines.append("")
    for n, p in SHAPES_BACK:
        emit(n if n.startswith("BACK") else "PADDLE_" + n, p)
    lines.append("")
    lines.append("enum class Kind { Stick, Dpad, Face, Guide, Small, Share, Bumper, Trigger };")
    lines.append("struct Control { const char* id; Kind kind; float x, y, r; };")
    lines.append("constexpr Control CONTROLS[] = {")
    kinds = {"stick": "Stick", "dpad": "Dpad", "face": "Face", "guide": "Guide", "small": "Small",
             "share": "Share", "bumper": "Bumper", "trigger": "Trigger"}
    for cid, kind, x, y, r in CONTROLS:
        lines.append('  {"%s", Kind::%s, %s, %s, %s},' % (cid, kinds[kind], fl(x), fl(y), fl(r)))
    lines.append("};")
    lines += ["", "}  // namespace art", ""]
    return "\n".join(lines)

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--svg", help="write an SVG preview of the front view")
    ap.add_argument("--svg-back", help="write an SVG preview of the back view")
    a = ap.parse_args()
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "src", "gui", "controller_art.h")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, "w").write(cpp())
    if a.svg:
        open(a.svg, "w").write(svg("front"))
    if a.svg_back:
        open(a.svg_back, "w").write(svg("back"))
