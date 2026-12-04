#!/usr/bin/env python3
"""Night sky and skyline round the open yard (room R03): static geometry and one window tile, made here, no asset in git. Host only, plain python.

    python tools/level_sky.py <out dir>

Writes build output, never committed:
  sky_windows.ppm  64 x 64 RGB (P6), the towers' face: one texel = one window bay (TU m wide, TV m tall). Row 0 is v = 0 (the bottom), column 0 is u = 0.
                   Odd rows are always dark (the floor slab). Columns 0-15 nearly dark, 16-39 normal, 40-63 well lit. POINT sampled, UV repeat.
  sky_mesh.txt     text, metres, level axes (x east, y north, z up), colours 0..255:
                     bg R G B                 the top band of the sky: the frame's background colour, no vertices
                     flat N                   N quads, each one line: 4 x (x y z R G B). Untextured, Gouraud, opaque.
                     tex N                    N quads, each one line: 4 x (x y z u v). u v in tile repeats (may pass 1). Texture x white, opaque.
                     tri N                    N triangles (the stars), each one line: 3 x (x y z) then R G B. Untextured, flat, opaque.
                   A quad's vertices are in strip order: bottom left, bottom right, top left, top right, seen from the yard.
  sky_puddles.txt  text, the yard's puddles for the planar reflection:
                     wet S K R G B            the wet floor inside an outline: floor colour x S, then K of the way to R G B
                     layer G T A M D P        the reflection layer: gain G on the Fresnel share, grey tint T (0..255), largest alpha A, the picture
                                              stretched M times down the puddle, ripple strips D metres wide along the flow, every other one P texels aside
                     rim I S                  the soft rim: full wet inside I of the way from the centre to a corner; at the corner S of the way back
                                              to the dry floor's colour
                     puddle NAME N CX CY D x y ...   one puddle: N outer corners on the floor z = 0, anticlockwise seen from above, its centre,
                                              and its depth D (the wet darkening is scaled by D). Not convex: fill it as a fan from the centre.
Everything is world-fixed and never changes: draw it when the yard is in view, after the level.
The same bytes every run: the choices come from a fixed integer hash, no random module, no clock.
"""
import math
import os
import sys

CX, CY = 17.0, 4.5              # middle of the yard's floor
EYE_Z = 1.6                     # elevations are measured from here
TU, TV = 1.2, 1.4               # one texel of the window tile, metres
N = 64
R_SKY, R_STAR, R_FAR = 110.0, 100.0, 90.0
R_NEAR = (42.0, 50.0, 58.0)
SEG = 16                        # sides of the sky rings
C_LOW, C_MID, C_TOP = (16, 20, 41), (8, 16, 33), (8, 12, 24)       # sky bands, each on the RGB565 grid
C_FAR, C_NEAR = (8, 12, 16), (8, 8, 8)
EL_BAND = (12.5, 15.5, 30.5, 33.5)                                 # low band up to [0], blend to [1], middle band to [2], blend to [3], above: bg
WIN_LAMP, WIN_LEVEL = (255, 200, 140), (0.22, 0.30, 0.58)                # tungsten lamp colour; dim, mid, bright share of it
WIN_BRIGHT = 0.045                                                 # share of single windows at the bright level
STAR_COUNT, STAR_SIDE = 40, 0.27
NEAR_W = (7.2, 9.6, 12.0, 14.4)                                    # whole bays
NEAR_EL = (16, 24, 38, 20, 46, 28, 34, 18, 42, 26)                 # elevation of a tower's top, degrees
FAR_W = (18.0, 24.0, 30.0, 38.0)
FAR_H = (18.0, 24.0, 30.0, 21.0, 34.0, 27.0, 16.0, 37.0)
BULK_Z0, BULK_Z1 = 4.0, 8.0
# The yard's puddles on the floor z = 0, with open yard behind them, so the skyline lands in them. Irregular shapes: name, centre x y, mean radius (m), stretch along x, corners, depth (scale on the wet floor's darkness),
# seed. A shape is a ring of corners at uneven distances round its centre, so every straight line from the centre leaves it once: a fan of triangles
# from the centre fills it.
PUDDLE_SHAPES = (("entry", 15.50, 0.15, 0.80, 1.25, 14, 1.00, 71),)
# The flood over the yard's north-east: a fixed outline (x y, anticlockwise from above) against the north wall (y 9.98), the west wall (x 13.02) and
# the east wall (x 20.98), its waterline broken in and out; star-shaped about FLOOD_CENTRE. Its soft rim: each corner moved FLOOD_RIM_M toward the
# centre (at most 0.8 of the way) is full wet.
FLOOD_OUTLINE = ((13.02, 9.98), (13.02, 8.05), (13.60, 7.65), (15.17, 7.76), (15.68, 7.02), (16.92, 6.10), (17.10, 4.70), (18.30, 4.70),
                 (19.22, 3.55), (20.60, 2.98), (20.98, 2.30), (20.98, 9.98))
FLOOD_CENTRE, FLOOD_DEPTH, FLOOD_RIM_M = (19.70, 9.20), 1.00, 0.40
RIM_INNER, RIM_SHARE = 0.72, 0.50                                  # the soft rim: full wet inside this share of the radius; at the edge this share of the way back to the dry floor
WET_SCALE, WET_TINT_SHARE, WET_TINT = 0.62, 0.45, (25, 32, 58)     # the wet floor: floor colour x scale, then this share of the way to the tint
LAYER_GAIN, LAYER_TINT, LAYER_ALPHA_MAX = 8.0, 140, 0.60           # the reflection layer: gain on the Fresnel share, grey tint 0..255, largest alpha
LAYER_SMEAR = 4.0                                                  # the mirrored picture is stretched this many times down the puddle
RIPPLE_M, RIPPLE_TEXELS = 0.40, 1                                  # strips this wide along the flow; every other strip looks up this many texels aside
FLOW_HEADING_DEG = 30                                              # rain flow heading on the plan, degrees: 0 toward +y (north), positive toward +x (east)
FLOW_SPEED_MPS = 0.25                                              # the ripple strips move along the heading this fast, metres a second

def _hash(x, y, seed):
    h = (x * 374761393 + y * 668265263 + seed * 2246822519) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65536.0

class Seq:
    """A fixed sequence of numbers 0..1: the same for the same seed."""
    def __init__(self, seed):
        self.seed = seed; self.i = 0
    def f(self):
        self.i += 1
        return _hash(self.i, 0, self.seed)
    def pick(self, items):
        return items[int(self.f() * len(items))]

def _snap565(rgb):
    """The nearest colour an RGB565 texel holds, as 0..255."""
    r, g, b = (int(round(c * m / 255.0)) for c, m in zip(rgb, (31, 63, 31)))
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))

WIN = tuple(_snap565(tuple(c * k for c in WIN_LAMP)) for k in WIN_LEVEL)

def window_tile():
    """The 64 x 64 tile as rows of RGB tuples, row 0 = bottom."""
    s = Seq(41)
    t = [[C_NEAR] * N for _ in range(N)]
    for row in range(0, N, 2):
        on = s.f() < 0.78                                          # whole floors dark between
        for z0, z1, dens in ((0, 16, 0.04), (16, 40, 0.24), (40, 64, 0.33)):
            if not (on or (dens < 0.1 and s.f() < 0.3)):
                continue
            x = z0
            while x < z1:
                if s.f() < dens * (0.5 + s.f()):
                    run = 1 if s.f() < 0.8 else 2                  # a run of 2 is a strip window
                    a, b = s.f(), s.f()
                    lv = 2 if (run == 1 and a < WIN_BRIGHT) else (1 if b < 0.35 else 0)
                    for k in range(x, min(x + run, z1)):
                        t[row][k] = WIN[lv]
                    x += run + 1
                else:
                    x += 1
    return t

def _top(radius, el_deg):
    return EYE_Z + radius * math.tan(math.radians(el_deg))

def towers():
    """Rectangles of the skyline: (azimuth rad, radius, s0, s1, z0, z1, layer, tex). s runs along the face, metres from its middle.
    layer "far" | "near"; tex = (u0, v0) texel offset into the window tile, or None for a plain face."""
    out = []
    s = Seq(42); az = 0.0; last = -1
    while az < 2 * math.pi - 0.05:                                 # far ring: closed, no height twice in a row
        w = s.pick(FAR_W); k = int(s.f() * len(FAR_H))
        if k == last:
            k = (k + 1) % len(FAR_H)
        last = k; h = FAR_H[k]; da = w / R_FAR
        out.append((az + da / 2, R_FAR, -w / 2 - 0.5, w / 2 + 0.5, -4.0, h, "far", None))
        if s.f() < 0.35:
            out.append((az + da / 2, R_FAR, -w / 2 + w * 0.15, -w / 2 + w * 0.55, h, h + 5.0, "far", None))
        az += da
    s = Seq(43); az = 0.0; last = -1; n = 0
    while az < 356.0:                                              # near towers: gaps between, no top twice in a row
        w = s.pick(NEAR_W); r = s.pick(R_NEAR); k = int(s.f() * len(NEAR_EL))
        if k == last:
            k = (k + 1) % len(NEAR_EL)
        last = k
        h = 2 * TV * round(_top(r, NEAR_EL[k]) / (2 * TV))         # the top ends on a whole floor
        da = math.degrees(w / r); a = math.radians(az + da / 2)
        zone = (40, 64) if NEAR_EL[k] >= 34 else ((0, 16) if n % 4 == 2 else (16, 40))      # the tall ones well lit, 1 in 4 of the rest nearly dark
        nu = int(round(w / TU))
        tex = (zone[0] + int(s.f() * (zone[1] - zone[0] - nu + 1)), 2 * int(s.f() * 32))
        out.append((a, r, -w / 2, w / 2, -4.0, h, "near", tex)); n += 1
        extra = int(s.f() * 6)
        if extra == 1:
            out.append((a, r, -w / 2, -w / 2 + w * 0.5, h, h + 4.8, "near", None))          # step
        elif extra == 2:
            out.append((a, r, w * 0.1, w * 0.1 + 2.4, h, h + 2.4, "near", None))            # water tank
        elif extra == 3:
            out.append((a, r, -w * 0.2, -w * 0.2 + 0.22, h, h + 6.0, "near", None))         # antenna
        az += da + s.pick((1.5, 3.0, 5.0))
    return out

def stars():
    """Stars as (unit direction from the yard's middle, RGB): the top of the dome only, five loose groups and a few strays."""
    s = Seq(44); out = []
    groups = [(s.f() * 2 * math.pi, math.radians(45 + 35 * s.f())) for _ in range(5)]
    while len(out) < STAR_COUNT:
        if s.f() < 0.7:
            a0, e0 = s.pick(groups)
            a = a0 + (s.f() + s.f() + s.f() - 1.5) * 0.5; e = e0 + (s.f() + s.f() + s.f() - 1.5) * 0.28
        else:
            a = s.f() * 2 * math.pi; e = math.radians(40 + 48 * s.f())
        b = 0.40 if len(out) < 5 else 0.16 + 0.12 * s.f()
        if not math.radians(38) < e < math.radians(88):
            continue
        d = (math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e))
        out.append((d, (int(round(235 * b)), int(round(245 * b)), int(round(255 * b)))))
    return out

def _face(az, radius, s0, s1, z0, z1):
    """Corners of an upright rectangle that faces the yard: bottom left, bottom right, top left, top right, seen from the yard."""
    nx, ny = math.cos(az), math.sin(az)
    px, py = CX + radius * nx, CY + radius * ny
    tx, ty = -ny, nx
    return [(px + tx * s1, py + ty * s1, z0), (px + tx * s0, py + ty * s0, z0), (px + tx * s1, py + ty * s1, z1), (px + tx * s0, py + ty * s0, z1)]

def mesh():
    """All the geometry: (flat quads, textured quads, star triangles)."""
    flat, tex, tri = [], [], []
    z = [-10.0] + [_top(R_SKY, e) for e in EL_BAND]
    col = [(C_LOW, C_LOW), (C_LOW, C_MID), (C_MID, C_MID), (C_MID, C_TOP)]
    for band in range(4):                                          # sky rings: a band, a blend, a band, a blend
        for k in range(SEG):
            a0 = 2 * math.pi * k / SEG; a1 = 2 * math.pi * (k + 1) / SEG
            p = [(CX + R_SKY * math.cos(a), CY + R_SKY * math.sin(a)) for a in (a1, a0)]
            lo, hi = col[band]
            flat.append([(p[0][0], p[0][1], z[band]) + lo, (p[1][0], p[1][1], z[band]) + lo,
                         (p[0][0], p[0][1], z[band + 1]) + hi, (p[1][0], p[1][1], z[band + 1]) + hi])
    for az, radius, s0, s1, z0, z1, layer, tx in towers():
        c = _face(az, radius, s0, s1, z0, z1)
        if tx is None:
            tone = C_FAR if layer == "far" else C_NEAR
            flat.append([v + tone for v in c])
        else:
            u0 = tx[0] / N; u1 = u0 + (s1 - s0) / TU / N           # u runs with s; the corners go s1, s0, s1, s0
            v0 = (z0 / TV + tx[1]) / N; v1 = (z1 / TV + tx[1]) / N
            tex.append([c[0] + (u1, v0), c[1] + (u0, v0), c[2] + (u1, v1), c[3] + (u0, v1)])
    for q in (((10.0, 18.95), (-10.0, 18.95)), ((10.05, 30.0), (10.05, 19.0)), ((1.05, 19.0), (1.05, 1.0))):      # the level's own tall rooms, seen from outside
        (ax, ay), (bx, by) = q
        flat.append([(ax, ay, BULK_Z0) + C_NEAR, (bx, by, BULK_Z0) + C_NEAR, (ax, ay, BULK_Z1) + C_NEAR, (bx, by, BULK_Z1) + C_NEAR])
    for d, rgb in stars():                                         # a small upright triangle that faces the yard
        px, py, pz = CX + R_STAR * d[0], CY + R_STAR * d[1], EYE_Z + R_STAR * d[2]
        h = math.hypot(d[0], d[1]); tx_, ty_ = -d[1] / h, d[0] / h
        ux, uy, uz = -d[2] * d[0] / h, -d[2] * d[1] / h, h
        k = STAR_SIDE
        tri.append(([(px - tx_ * k / 2, py - ty_ * k / 2, pz), (px + tx_ * k / 2, py + ty_ * k / 2, pz), (px + ux * k, py + uy * k, pz + uz * k)], rgb))
    return flat, tex, tri

def puddle_rings():
    """The puddles as rings: a list of (name, (cx, cy), depth, outer, inner). outer and inner are lists of (x, y), corner k of one under corner k of
    the other, anticlockwise seen from above. Fill: a fan centre -> inner (full wet), then a band inner -> outer (wet fading to the rim tone)."""
    out = []
    for name, cx, cy, radius, stretch, n, depth, seed in PUDDLE_SHAPES:
        s = Seq(seed)
        lobe = [s.f() for _ in range(4)]                           # a slow wobble (two and three lobes) and a little jitter a corner: no clean polygon
        outer, inner = [], []
        for k in range(n):
            a = 2 * math.pi * k / n
            r = radius * (0.80 + 0.16 * math.sin(2 * a + 6.28 * lobe[0]) * lobe[1] + 0.14 * math.sin(3 * a + 6.28 * lobe[2]) * lobe[3] + 0.16 * s.f())
            ox, oy = r * stretch * math.cos(a), r * math.sin(a)
            outer.append((cx + ox, cy + oy)); inner.append((cx + ox * RIM_INNER, cy + oy * RIM_INNER))
        out.append((name, (cx, cy), depth, outer, inner))
    cx, cy = FLOOD_CENTRE
    inner = []
    for x, y in FLOOD_OUTLINE:
        d = math.hypot(cx - x, cy - y); k = min(FLOOD_RIM_M, 0.8 * d) / d
        inner.append((x + (cx - x) * k, y + (cy - y) * k))
    out.append(("flood", FLOOD_CENTRE, FLOOD_DEPTH, list(FLOOD_OUTLINE), inner))
    return out

def main(a):
    if len(a) != 2:
        raise SystemExit("usage: level_sky.py <out dir>")
    os.makedirs(a[1], exist_ok=True)
    t = window_tile()
    with open(os.path.join(a[1], "sky_windows.ppm"), "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (N, N)); f.write(bytes(c for row in t for px in row for c in px))
    lit = [sum(1 for row in t for px in row if px == w) for w in WIN]
    flat, tex, tri = mesh()
    with open(os.path.join(a[1], "sky_mesh.txt"), "w", newline="\n") as f:
        f.write("bg %d %d %d\n" % C_TOP)
        f.write("flat %d\n" % len(flat))
        for q in flat:
            f.write(" ".join("%.3f %.3f %.3f %d %d %d" % v for v in q) + "\n")
        f.write("tex %d\n" % len(tex))
        for q in tex:
            f.write(" ".join("%.3f %.3f %.3f %.6f %.6f" % v for v in q) + "\n")
        f.write("tri %d\n" % len(tri))
        for p, rgb in tri:
            f.write(" ".join("%.3f %.3f %.3f" % v for v in p) + " %d %d %d\n" % rgb)
    with open(os.path.join(a[1], "sky_puddles.txt"), "w", newline="\n") as f:
        f.write("wet %.2f %.2f %d %d %d\n" % ((WET_SCALE, WET_TINT_SHARE) + WET_TINT))
        f.write("layer %.1f %d %.2f %.1f %.2f %d\n" % (LAYER_GAIN, LAYER_TINT, LAYER_ALPHA_MAX, LAYER_SMEAR, RIPPLE_M, RIPPLE_TEXELS))
        f.write("rim %.2f %.2f\n" % (RIM_INNER, RIM_SHARE))
        for name, centre, depth, outer, inner in puddle_rings():
            f.write("puddle %s %d %.2f %.2f %.2f %s\n" % (name, len(outer), centre[0], centre[1], depth, " ".join("%.3f %.3f" % p for p in outer)))
    nv = 4 * (len(flat) + len(tex)) + 3 * len(tri)
    print("sky_windows.ppm  %d x %d  lit texels dim %d, mid %d, bright %d" % (N, N, lit[0], lit[1], lit[2]))
    print("sky_mesh.txt  flat quads %d, textured quads %d, star triangles %d, vertices %d" % (len(flat), len(tex), len(tri), nv))

if __name__ == "__main__":
    main(sys.argv)
