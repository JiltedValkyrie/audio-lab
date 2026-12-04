#!/usr/bin/env python3
"""Bake the first-person pistol into src/demo/walk/gun_data.c.

  python tools/gun_model.py [third_party/katam4ri] [src/demo/walk/gun_data.c]

The shape is KATAM4RI's rs_model_p365 (demo/proto/recoil_scene.h of the pinned clone, third_party/katam4ri): 8 boxes, read from that file as it is.
Own, from the look mock v2: the pose, the scale, the colours and the light weights.
  pose    model origin held at (0.185, 0.40, -0.225) m from the eye (x right, y forward, z up), scale 1.2, turned 5 deg in toward the middle, muzzle up 3 deg;
          the kick lifts it 9 deg more and moves it 3.5 cm back and 1 cm up (pose 1). The runtime blends pose 0 and pose 1 by the kick amount.
  colour  rs_shade's three lights per face (key, ambient 0xaab4c4 x 0.55, rim x 0.12), gain GAIN; steel 0x3c4248, sights 0xff6a2b x 0.55 unlit.
  faces   only the faces that look toward the eye in pose 0 or pose 1 are kept (about half of the 48).
  reload  the slide's and the magazine base's quad runs, and their moves in view space at rest: magazine MAG_DROP_M down the grip, slide SLIDE_BACK_M back;
          the magazine base takes the grip's material x MAG_LIGHT (one step lighter, not the page's black).
Deterministic (no randomness, no paths in the output). Plain python, no numpy.
"""
import math, os, re, sys

GAIN = 1.4                                   # mock v2: 1.4, not the page's 2.2
SCALE = 1.2
HOLD = (0.185, 0.40, -0.225)                 # view space, the model's origin
KICK_BACK, KICK_UP = 0.035, 0.010            # metres at kick 1: toward the eye, up
YAW_IN, PITCH_UP, KICK_DEG = -5.0, -3.0, -9.0
STEEL_NEUTRAL = 0x3c4248
SIGHT_DIM = 0.55
REAR_SIGHT = (0.006, 0.004, 0.006)           # mock v2's smaller rear sight (the page has 0.010 x 0.005 x 0.008)
SLIDE_BOX, MAG_BOX = 0, 5                    # rs_model_p365 boxes: slide, magazine base (the reload moves them)
MAG_DROP_M = 0.14                            # reload: the magazine falls this far down the grip, view metres (just out of frame, lifted)
MAG_LIGHT = 1.3                              # the magazine base: the grip's material one step lighter, so it reads against the floor
SLIDE_BACK_M = 0.020                         # empty: the slide locks back this far

def vsub(a, b): return [a[i] - b[i] for i in range(3)]
def dot(a, b): return sum(a[i] * b[i] for i in range(3))
def mat_vec(m, v): return [dot(m[r], v) for r in range(3)]
def mat_mul(a, b): return [[sum(a[r][k] * b[k][c] for k in range(3)) for c in range(3)] for r in range(3)]
def rot_x(a): c, s = math.cos(a), math.sin(a); return [[1, 0, 0], [0, c, -s], [0, s, c]]
def rot_y(a): c, s = math.cos(a), math.sin(a); return [[c, 0, s], [0, 1, 0], [-s, 0, c]]
def to_view(p): return [p[0], p[2], p[1]]    # model (x, y up, z muzzle) -> view (x right, y forward, z up)

def read_pinned(root):
    text = open(os.path.join(root, "demo", "proto", "recoil_scene.h"), encoding="utf-8").read()
    mats = re.search(r"rs_mat_rgb\[RS_MAT_COUNT\] = \{([^}]*)\}", text).group(1)
    rgb = [int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{6})", mats)]
    names = re.search(r"enum \{ (RS_MAT_STEEL[^}]*)\}", text).group(1)
    ids = {n.strip(): i for i, n in enumerate(names.split(",")) if n.strip().startswith("RS_MAT_") and n.strip() != "RS_MAT_COUNT"}
    body = text[text.index("rs_model_p365[]"):]
    body = body[:body.index("};")]
    prims = []                                   # rs_prim_t { kind, mat, a, b, c, x, y, z, rx }
    num = r"([-\d.]+)f?"
    for m in re.finditer(r"\{ RS_BOX, (RS_MAT_\w+),\s*" + r",\s*".join([num] * 7) + r"\s*\}", body):
        prims.append((m.group(1), [float(m.group(i)) for i in range(2, 9)]))
    if len(prims) != 8:
        raise SystemExit("gun_model: expected 8 boxes in rs_model_p365, found %d" % len(prims))
    return prims, rgb, ids

def shade(rgb, n):
    key = (0.4682929, 0.7492686, 0.4682929); rim = (-0.5656854, 0.4242641, -0.7071068)
    kd = min(max(dot(n, key), 0.0), 1.0); rd = min(max(dot(n, rim), 0.0), 1.0) * 0.12
    l = (0.55 * 170 / 255 + kd + rd, 0.55 * 180 / 255 + kd + rd * 140 / 255, 0.55 * 196 / 255 + kd + rd * 82 / 255)
    ch = [(rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255]
    return [int(min(max(ch[i] * l[i] * GAIN, 0.0), 255.0)) for i in range(3)]

def pose(kick):
    return mat_mul(rot_y(math.radians(YAW_IN)), rot_x(math.radians(PITCH_UP + KICK_DEG * kick))), (HOLD[0], HOLD[1] - KICK_BACK * kick, HOLD[2] + KICK_UP * kick)

def faces(prims, rgbs, ids, kick):
    M, hold = pose(kick)
    out = []
    for pi, (mat, (a, b, c, x, y, z, rx)) in enumerate(prims):
        if mat == "RS_MAT_SIGHT" and pi == 7: a, b, c = REAR_SIGHT
        R = rot_x(-rx); ctr = [x, y, z]; hs = [a / 2, b / 2, c / 2]
        for ax in range(3):
            for sgn in (-1, 1):
                n = [0.0] * 3; n[ax] = sgn; u = [0.0] * 3; u[(ax + 1) % 3] = 1.0; v = [0.0] * 3; v[(ax + 2) % 3] = 1.0
                cs = []
                for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    local = [n[i] * hs[i] + su * u[i] * hs[i] + sv * v[i] * hs[i] for i in range(3)]
                    cs.append([ctr[i] + mat_vec(R, local)[i] for i in range(3)])
                nm = mat_vec(M, mat_vec(R, n))
                pv = []
                for p in cs:
                    q = to_view(mat_vec(M, [p[i] * SCALE for i in range(3)]))
                    pv.append([q[i] + hold[i] for i in range(3)])
                out.append((pi, ax, sgn, mat, nm, pv, dot(to_view(nm), pv[0]) < 0.0))
    return out

def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "third_party", "katam4ri")
    dest = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "demo", "walk", "gun_data.c")
    prims, rgbs, ids = read_pinned(root)
    f0 = faces(prims, rgbs, ids, 0.0); f1 = faces(prims, rgbs, ids, 1.0)
    keep = [i for i in range(len(f0)) if f0[i][6] or f1[i][6]]
    vis0 = sum(1 for i in range(len(f0)) if f0[i][6]); vis1 = sum(1 for i in range(len(f1)) if f1[i][6])
    L = ["/* GENERATED by tools/gun_model.py from KATAM4RI's rs_model_p365 (third_party/katam4ri, pinned in THIRD_PARTY_NOTICES). Do not edit. */",
         '#include "gun_data.h"',
         "",
         "/* %d faces kept of 48 (%d look toward the eye at rest, %d at full kick); view space metres from the eye: x right, y forward, z up. p0 at rest, p1 at full kick. */" % (len(keep), vis0, vis1),
         "const gun_quad_t gun_quad[%d] = {" % len(keep)]
    for i in keep:
        pi, ax, sgn, mat, nm, pv0, _ = f0[i]
        pv1 = f1[i][5]
        if mat == "RS_MAT_SIGHT":
            rgb = rgbs[ids["RS_MAT_SIGHT"]]; col = [int(((rgb >> 16) & 255) * SIGHT_DIM), int(((rgb >> 8) & 255) * SIGHT_DIM), int((rgb & 255) * SIGHT_DIM)]
        elif pi == MAG_BOX:
            col = [min(int(c * MAG_LIGHT), 255) for c in shade(rgbs[ids["RS_MAT_POLY"]], nm)]
        else:
            rgb = STEEL_NEUTRAL if mat == "RS_MAT_STEEL" else rgbs[ids[mat]]
            col = shade(rgb, nm)
        argb = 0xFF000000 | (col[0] << 16) | (col[1] << 8) | col[2]
        flat = lambda pv: ", ".join("{ %s }" % ", ".join("%.5f" % v for v in p) for p in pv)
        L.append("    { { %s }, { %s }, 0x%08xu }," % (flat(pv0), flat(pv1), argb))
    L.append("};")
    L.append("const int gun_quad_count = %d;" % len(keep))
    def span(box):
        idx = [n for n, i in enumerate(keep) if f0[i][0] == box]
        if not idx or idx != list(range(idx[0], idx[-1] + 1)):
            raise SystemExit("gun_model: box %d quads not in one run" % box)
        return idx[0], len(idx)
    M0 = pose(0.0)[0]
    def axis_view(local, rx, dist):
        q = to_view(mat_vec(M0, mat_vec(rot_x(-rx), local)))
        return [q[i] * dist for i in range(3)]
    L.append("/* the reload's moving parts: first quad and count of the slide and the magazine base */")
    L.append("const int gun_slide_q[2] = { %d, %d };" % span(SLIDE_BOX))
    L.append("const int gun_mag_q[2] = { %d, %d };" % span(MAG_BOX))
    L.append("/* their moves, view space metres: the magazine out down the grip, the slide locked back */")
    L.append("const float gun_mag_drop[3] = { %.5f, %.5f, %.5f };" % tuple(axis_view([0.0, -1.0, 0.0], prims[MAG_BOX][1][6], MAG_DROP_M)))
    L.append("const float gun_slide_back[3] = { %.5f, %.5f, %.5f };" % tuple(axis_view([0.0, 0.0, -1.0], prims[SLIDE_BOX][1][6], SLIDE_BACK_M)))
    m0 = pose(0.0); m1 = pose(1.0)
    mz = [0.0, 0.090, 0.148]                         # the P365's muzzle in the model (the slide's front, rs_model_p365 slide: y 0.090, z 0.074 + 0.148 / 2)
    mz[2] = 0.074 + 0.148 / 2
    def view_of(pm):
        M, hold = pm
        q = to_view(mat_vec(M, [mz[i] * SCALE for i in range(3)]))
        return [q[i] + hold[i] for i in range(3)]
    L.append("/* the muzzle (the slide's front), view space, at rest and at full kick */")
    L.append("const float gun_muzzle0[3] = { %.5f, %.5f, %.5f };" % tuple(view_of(m0)))
    L.append("const float gun_muzzle1[3] = { %.5f, %.5f, %.5f };" % tuple(view_of(m1)))
    open(dest, "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")
    print("gun: %d quads (%d rest, %d kick of 48 faces), %d B const" % (len(keep), vis0, vis1, len(keep) * (24 * 4 + 4)))

main()
