#!/usr/bin/env python3
"""Bake the Blender level export (tools/export_level_rooms.py, v2 JSON) into src/demo/walk/level_data.c for the game loop.

  python tools/level_bake.py LEVEL.json [src/demo/walk/level_data.c] [--flat]
  python tools/level_bake.py [- [src/demo/walk/level_data.c]] [--flat]      (- or nothing: the export named by LEVEL_EXPORT in config/config.local)

With tools/level_lights.cfg present each vertex gets two light parts (tools/level_ao.c, built and run here with the host gcc: lamps and shadow
rays from the pinned sh4der-pvr; needs numpy: call it as plain python): A, the ambient part, and Lh, half the lamp part. The occlusion is baked by
the game at start (src/demo/walk/game_ao.c) against the box occluders written here, and mixed as  A x look(ao) + Lh x (1 + ao).
--flat keeps the export's plain tones (A = the tone, Lh = 0, no occlusion).

Output (const, read-only, in the ELF): room table (index = export order), plan rects for the room id, wall segments for collision (only those that
start below head height), open-portal edges for visibility, the mesh (vertices, their light parts, faces with plane for CPU back-face cull), the
occluder boxes and the occlusion settings; one RAM array, lv_col, the colours game_ao.c writes.

A wall face whose back lies inside another room (plan rect), where that room has no face of its own over the spot, is copied mirrored into
that room: a face is drawn from its front only, so without the copy the room would see a hole there (seal_walls).

Occluder boxes: every face that lines up with an axis is a slab 0.01 m thick behind it; the faces of one plane (axis, coordinate, facing side) are
covered by rectangles on their own coordinates (a cell is taken when the faces, clipped to it, cover at least half of it), stepped at
LEVEL_BOX_STEP (default 0.05 m) inside a face with a slanted edge; the wedge areas left over are printed. A sloped face becomes stair treads
behind it, no tread more than one step from the face. Rooms named by the cfg key  roof_open  give no box for their roof (normal z < -0.7, or wholly
above 3.9 m).
Deterministic: no timestamps, no paths. The level is our own Blender work (not disc data), so the generated file may be committed.
"""
import json, os, sys, math, re

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from level_tex import TILES, HEIGHTS, TILE_HEIGHT, tile_id      # texture ids and heights: the packer's lists
from level_tiles import panel_tile                              # which wall tile a panel takes
import level_sky                                                # the yard's puddle outlines and the wet floor's tone

HEAD = 1.8                     # a wall segment blocks movement only if it starts below this (lintels above doors do not)
# Plan rects for the room id: the exporter's room_of() boxes (tools/export_level_rooms.py), tested in this order, first hit wins.
RECTS = {"R01": (-10, 19, 10, 30), "R02": (-21, 1, -13, 10), "R03": (13, -1, 21, 10), "R04": (-3, -11, -1, -7), "R05": (1, -17, 3, -13),
         "J06": (-1, -1, 1, 1), "C07": (-1, 1, 1, 19), "C08": (-1, -21, 1, -1), "C09": (-21, -1, -1, 1), "C10": (1, -1, 13, 1)}
TAGS = ["concrete", "plaster", "wood", "carpet", "tile", "metal", "water"]   # surface tag = index; the table the engine gets for AL_EV_STEP / AL_EV_IMPACT
ORDER = ["R01", "R02", "R03", "R04", "R05", "J06", "C07", "C08", "C09", "C10"]

def run_level_ao(np, pos, nrm, mid, base, tri, cfg, drop=None):
    """Host C tool tools/level_ao.c (pinned sh4der-pvr raytri.h), built here with the host gcc and run on a scratch file: V x 6 bytes (A rgb, Lh rgb).
    drop: the name of a lamp to leave out (a copy of the cfg without its line, in the working folder)."""
    import subprocess, shutil, cfg as cfgmod
    here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
    pin = os.environ.get("SH4DER") or os.path.join(root, "third_party", "sh4der-pvr")
    scratch = cfgmod.need(cfgmod.load(), "SCRATCH_DIR")           # a folder on the scratch drive: never the system TEMP (no bake output on C:)
    if scratch.startswith("<") or not os.path.isabs(scratch):      # a copied example config must not create a folder inside the repo
        raise SystemExit("SCRATCH_DIR must be an absolute folder (config/config.local), got: " + scratch)
    tmp = os.path.join(scratch, "level_ao"); os.makedirs(tmp, exist_ok=True)
    exe = os.path.join(tmp, "level_ao.exe" if os.name == "nt" else "level_ao")
    cc = [os.environ.get("HOST_CC", "gcc"), "-std=gnu11", "-O2", "-I" + os.path.join(root, "third_party", "sh4zam", "include"), "-I" + os.path.join(pin, "include"),
          os.path.join(here, "level_ao.c"), "-o", exe, "-lm"]
    env = dict(os.environ); g = shutil.which(cc[0])
    env["TMP"] = env["TEMP"] = env["TMPDIR"] = tmp                 # the compiler's own temp files stay here too
    if g: env["PATH"] = os.path.dirname(g) + os.pathsep + env.get("PATH", "")      # a MinGW gcc loads its own DLLs only when its folder is first: else cc1 dies with no message
    r = subprocess.run(cc, capture_output=True, text=True, env=env)
    if r.returncode: raise SystemExit("level_ao build failed (%d): %s%s" % (r.returncode, r.stdout, r.stderr))
    inp = os.path.join(tmp, "in.bin"); outp = os.path.join(tmp, "out.bin")
    if drop:
        kept = [ln for ln in open(cfg, encoding="utf-8-sig") if ln.split("#")[0].split()[:1] != ["lamp"] or ln.split("#")[0].split()[-1] != drop]
        cfg = os.path.join(tmp, "lights_without_%s.cfg" % drop)
        with open(cfg, "w", encoding="utf-8", newline="\n") as f:
            f.writelines(kept)
    with open(inp, "wb") as f:
        f.write(np.array([len(pos), len(tri)], np.uint32).tobytes())
        f.write(np.hstack([pos, nrm, mid, base]).astype(np.float32).tobytes()); f.write(tri.astype(np.float32).tobytes())
    r = subprocess.run([exe, inp, cfg, outp], capture_output=True, env=env)      # bytes: a text decode that fails in the reader thread leaves stderr None
    err = (r.stderr or b"").decode("utf-8", "replace").strip()
    if r.returncode: raise SystemExit("level_ao failed (%d): %s" % (r.returncode, err or "no message"))
    print("light parts baked (C): " + (r.stdout or b"").decode("utf-8", "replace").strip())
    return np.frombuffer(open(outp, "rb").read(), np.uint8).reshape(-1, 6).copy()      # the working folder stays (small, rewritten every run): deleted by hand only

SLAB = 0.01          # metres: an occluder box's thickness behind its face (under the 0.02 m the game's rays start off a surface)
STEP = float(os.environ.get("LEVEL_BOX_STEP", "0.05"))   # metres: the stair step along a slanted edge, and the most a stair tread lies behind its sloped face
GRID = STEP
TREAD = STEP
LOOKS = {1.0: 0, 2.0: 1, 4.0: 2}      # ao_strength -> SH4DER_AOLOOK_PLAIN / STRONG / DEEP (the share, squared, to the fourth)

def read_ao_cfg(path):
    """The occlusion keys of the light cfg: ao_rays, ao_reach, ao_strength (1, 2 or 4 only), roof_open room ids."""
    s = {"rays": 64, "reach": 2.5, "look": 0, "roof_open": set()}
    for ln in open(path, encoding="utf-8-sig"):      # -sig: a byte order mark before the first key is skipped
        w = ln.split("#")[0].split()
        if not w: continue
        if w[0] == "ao_rays": s["rays"] = int(w[1])
        elif w[0] == "ao_reach": s["reach"] = float(w[1])
        elif w[0] == "ao_strength":
            if float(w[1]) not in LOOKS: raise SystemExit("ao_strength %s: only 1 (plain), 2 (strong) or 4 (deep)" % w[1])
            s["look"] = LOOKS[float(w[1])]
        elif w[0] == "roof_open": s["roof_open"] |= set(w[1:])
    if not (0 < s["rays"] <= 64 and s["reach"] > 0): raise SystemExit("ao_rays 1..64 (game_ao.c GAO_RAYS_MAX), ao_reach above 0")
    return s

FIX_HALF = (0.60, 0.075)    # the flicker lamp's fixture: half length (x) and half width (y) of the lit diffuser, metres
FIX_RIM = 0.04              # the housing round it is this much larger every side
FIX_DROP = (0.010, 0.005)   # diffuser and housing this far under the ceiling
FIX_COLOUR, FIX_CAP = (226, 238, 255), 0.80     # the diffuser: a cool white at 80 %
FIX_LIFT = 8                # the housing: the ceiling's own colour there plus this a channel

def read_flicker(path):
    """The flicker key of the light cfg: (name, x, y, z) of the lamp named by "flicker NAME", or None (the key absent: no flicker, no fixture)."""
    name, lamps = None, {}
    for ln in open(path, encoding="utf-8-sig"):
        w = ln.split("#")[0].split()
        if not w: continue
        if w[0] == "flicker": name = w[1]
        elif w[0] == "lamp" and len(w) >= 9: lamps[w[8]] = tuple(float(x) for x in w[1:4])
    if name is None: return None
    if name not in lamps: raise SystemExit("flicker %s: no lamp of that name in %s" % (name, path))
    return (name,) + lamps[name]

def fixture_faces(lamp, ceil_z):
    """The flicker lamp's fixture on the ceiling over it: [(points, kind)], the housing first, then the diffuser; kind "lift" or "lamp". Facing down."""
    out = []
    for kind, rim, drop in (("lift", FIX_RIM, FIX_DROP[1]), ("lamp", 0.0, FIX_DROP[0])):
        hx, hy, z = FIX_HALF[0] + rim, FIX_HALF[1] + rim, ceil_z - drop
        x, y = lamp[1], lamp[2]
        out.append(([(x - hx, y - hy, z), (x - hx, y + hy, z), (x + hx, y + hy, z), (x + hx, y - hy, z)], kind))
    return out

def _area(P):
    return abs(sum(P[i][0] * P[(i + 1) % len(P)][1] - P[(i + 1) % len(P)][0] * P[i][1] for i in range(len(P)))) / 2

def _clip2(P, x0, x1, y0, y1):
    """The 2D polygon P cut to the rectangle (Sutherland-Hodgman, four edges)."""
    for ax, lim, up in ((0, x0, True), (0, x1, False), (1, y0, True), (1, y1, False)):
        out = []
        for i in range(len(P)):
            p, q = P[i], P[(i + 1) % len(P)]
            kp = p[ax] >= lim if up else p[ax] <= lim
            kq = q[ax] >= lim if up else q[ax] <= lim
            if kp: out.append(p)
            if kp != kq:
                t = (lim - p[ax]) / (q[ax] - p[ax]); out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
        P = out
        if len(P) < 3: return []
    return P

def _cover(P2, xs, ys):
    """Rectangles (x0, x1, y0, y1) over the grid cells that the polygons cover at least half of (each polygon clipped to the cell, areas
    summed), greedy: a run along x, then grown along y. Also returns the area left uncovered and the area covered too much (m2)."""
    cells, under, over = set(), 0.0, 0.0
    bb = [(min(q[0] for q in P), max(q[0] for q in P), min(q[1] for q in P), max(q[1] for q in P)) for P in P2]
    for i in range(len(xs) - 1):
        for j in range(len(ys) - 1):
            x0, x1, y0, y1 = xs[i], xs[i + 1], ys[j], ys[j + 1]
            ca = (x1 - x0) * (y1 - y0)
            cov = sum(_area(_clip2(P, x0, x1, y0, y1)) for P, b in zip(P2, bb) if b[0] < x1 and b[1] > x0 and b[2] < y1 and b[3] > y0)
            if cov >= 0.5 * ca:
                cells.add((i, j)); over += ca - min(cov, ca)
            else:
                under += cov
    out = []
    while cells:
        i, j = min(cells); i1 = i
        while (i1 + 1, j) in cells: i1 += 1
        j1 = j
        while all((x, j1 + 1) in cells for x in range(i, i1 + 1)): j1 += 1
        for x in range(i, i1 + 1):
            for y in range(j, j1 + 1): cells.discard((x, y))
        out.append((xs[i], xs[i1 + 1], ys[j], ys[j1 + 1]))
    return out, under, over

def _slanted(P):
    """True when the 2D polygon has an edge along neither axis."""
    return any(abs(P[i][0] - P[(i + 1) % len(P)][0]) > 1e-6 and abs(P[i][1] - P[(i + 1) % len(P)][1]) > 1e-6 for i in range(len(P)))

def _clip(P, a, lo, hi):
    """The 3D polygon P cut to lo <= P[a] <= hi (two Sutherland-Hodgman passes)."""
    for lim, keep in ((lo, lambda q: q[a] >= lo), (hi, lambda q: q[a] <= hi)):
        out = []
        for i in range(len(P)):
            p, q = P[i], P[(i + 1) % len(P)]
            if keep(p): out.append(p)
            if keep(p) != keep(q):
                t = (lim - p[a]) / (q[a] - p[a]); out.append([p[k] + t * (q[k] - p[k]) for k in range(3)])
        P = out
        if not P: break
    return P

def level_boxes(polys):
    """Occluder boxes (lo xyz, hi xyz) from (points, normal) faces: slabs behind axis faces, stair treads behind sloped ones."""
    planes, boxes, nstair = {}, [], 0
    for p, n in polys:
        k = max(range(3), key=lambda i: abs(n[i]))
        if abs(n[k]) > 0.999:
            planes.setdefault((k, round(sum(q[k] for q in p) / len(p), 4), n[k] > 0), []).append(p)
            continue
        a = max((i for i in range(3) if i != k), key=lambda i: abs(n[i]))       # the slope runs along a
        lo_a, hi_a = min(q[a] for q in p), max(q[a] for q in p)
        steps = max(1, math.ceil((hi_a - lo_a) * abs(n[a] / n[k]) / TREAD))
        for s in range(steps):
            piece = _clip([list(q) for q in p], a, lo_a + (hi_a - lo_a) * s / steps, lo_a + (hi_a - lo_a) * (s + 1) / steps)
            if len(piece) < 3: continue
            lo = [min(q[i] for q in piece) for i in range(3)]; hi = [max(q[i] for q in piece) for i in range(3)]
            if n[k] > 0: lo[k], hi[k] = lo[k] - SLAB, lo[k]
            else: lo[k], hi[k] = hi[k], hi[k] + SLAB
            boxes.append((lo, hi)); nstair += 1
    wedge = []
    for (k, c, pos), P3 in sorted(planes.items()):
        o = [i for i in range(3) if i != k]
        P2 = [[(q[o[0]], q[o[1]]) for q in P] for P in P3]
        xs = sorted(set(round(q[0], 4) for P in P2 for q in P)); ys = sorted(set(round(q[1], 4) for P in P2 for q in P))
        rects, under, over = _cover(P2, xs, ys)
        if under + over > 1e-6:      # a slanted edge: step it at GRID inside the polygons that have one
            for P in P2:
                if not _slanted(P): continue
                bx0, bx1 = min(q[0] for q in P), max(q[0] for q in P); by0, by1 = min(q[1] for q in P), max(q[1] for q in P)
                xs = sorted(set(xs) | {round(bx0 + GRID * i, 4) for i in range(int((bx1 - bx0) / GRID) + 1)})
                ys = sorted(set(ys) | {round(by0 + GRID * i, 4) for i in range(int((by1 - by0) / GRID) + 1)})
            rects, under, over = _cover(P2, xs, ys)
            wedge.append(("xyz"[k], c, "+" if pos else "-", under, over))
        for x0, x1, y0, y1 in rects:
            lo, hi = [0.0] * 3, [0.0] * 3
            lo[o[0]], hi[o[0]], lo[o[1]], hi[o[1]] = x0, x1, y0, y1
            lo[k], hi[k] = (c - SLAB, c) if pos else (c, c + SLAB)
            boxes.append((lo, hi))
    print("occluder boxes %d (%d stair treads, step %g m) from %d faces" % (len(boxes), nstair, STEP, len(polys)))
    for ax, c, sd, under, over in wedge:
        print("  plane %s = %g (%s): slanted edge stepped, wedge left uncovered %.4f m2, covered too much %.4f m2" % (ax, c, sd, under, over))
    return boxes

REPEAT_M = {"tile": 0.6}      # metres a texture repeat (tools/level_tiles.py); every other tile 2 m
LANE_ROOMS = {"C07": False, "C08": False, "C09": True, "C10": True}     # corridor floors with the worn lane; True: u runs along y (lane across x)
STAIN = ("R01", 1, 30.0, (-2.0, 2.0), (6.0, 8.0), 0.93)    # hall stain: room, axis, plane, x range, z range of the panels, top-corner colour scale

def face_tex(matname, n, p, room):
    """Tile name (None = untextured) and the vertices' texture coordinates (int, 8.8 fixed, one tile = 256). Material 'tile' takes the 0.6 m
    tile on every surface of its room but the ceiling; a floor (normal z > 0.7) the floor tile, the worn lane in the corridors; a concrete or
    plaster wall the tile level_tiles.panel_tile picks for its 2 m panel, any other wall the plain wall tile; a ceiling none. Box projection in
    world metres: the face's dominant normal axis picks the plane (z: x,y, swapped in the lane rooms that run along x; x: y,z; y: x,z),
    uv = metres / repeat; row 0 of the tile is v = 0. A whole number of tiles is taken off each face so the numbers stay small."""
    if n[2] < -0.7 or min(q[2] for q in p) > 3.9:
        return None, [(0, 0)] * len(p)      # a ceiling, or any face wholly above 3.9 m (the sloped roof of room E): flat, one rule for the level
    ax = max(range(3), key=lambda k: abs(n[k]))
    a, b = {2: (0, 1), 0: (1, 2), 1: (0, 2)}[ax]
    if matname == "tile":
        name = "tile"
    elif n[2] > 0.7:
        name = "floor"
        if room in LANE_ROOMS:
            name = "floor_lane"
            if LANE_ROOMS[room]:
                a, b = b, a
    else:
        name = "wall"
    r = REPEAT_M.get(name, 2.0)
    us = [q[a] / r for q in p]; vs = [q[b] / r for q in p]
    if name == "wall" and ("concrete" in matname or "plaster" in matname):
        plane = int(round(sum(q[ax] for q in p) / len(p)))
        cu = int(math.floor(sum(us) / len(us))); cv = int(math.floor(sum(vs) / len(vs)))
        name = panel_tile(ax, plane, cu, cv)
        s_room, s_ax, s_plane, s_x, s_z = STAIN[:5]
        c = [sum(q[k] for q in p) / len(p) for k in range(3)]
        if room == s_room and ax == s_ax and abs(c[ax] - s_plane) < 1e-3 and s_x[0] < c[0] < s_x[1] and s_z[0] < c[2] < s_z[1]:
            name = "wall_streak"
    ou, ov = math.floor(min(us)), math.floor(min(vs))
    return name, [(int(round((u - ou) * 256)), int(round((v - ov) * 256))) for u, v in zip(us, vs)]

PANEL_M = 2.0       # a wall panel: one tile repeat (REPEAT_M default), the grid panel_tile picks a tile for
PUDDLE_MAX = 16     # corners an outline may have: lv_puddle_t's size (level_data.h LV_PUDDLE_MAX)

def clip_axis(p, cols, k, c, keep_low):
    """Sutherland-Hodgman clip of a convex polygon p (with vertex colours cols) to coordinate k <= c (keep_low) or >= c.
    Returns the kept polygon and its colours; new corners on the line take interpolated colours (rounded)."""
    def inside(q):
        return q[k] <= c + 1e-6 if keep_low else q[k] >= c - 1e-6
    op, oc = [], []
    for i in range(len(p)):
        a, b = p[i], p[(i + 1) % len(p)]
        ca, cb = cols[i], cols[(i + 1) % len(p)]
        if inside(a):
            op.append(a)
            oc.append(ca)
        if inside(a) != inside(b):
            t = (c - a[k]) / (b[k] - a[k])
            q = [a[j] + (b[j] - a[j]) * t for j in range(3)]
            q[k] = c
            op.append(q)
            oc.append([int(round(ca[j] + (cb[j] - ca[j]) * t)) for j in range(3)])
    return op, oc

def panel_lines(q, k):
    """The PANEL_M lines of coordinate k strictly inside polygon q."""
    lo, hi = min(v[k] for v in q), max(v[k] for v in q)
    return [PANEL_M * i for i in range(int(math.floor(lo / PANEL_M)) + 1, int(math.ceil(hi / PANEL_M)))
            if lo + 1e-4 < PANEL_M * i < hi - 1e-4]

def cell_tiles(q, cols, axes, tile_of):
    """The set of tiles of the panels polygon q covers: q cut at every panel line of both axes, tile_of on each piece."""
    pieces = [(q, cols)]
    for k in axes:
        out = []
        for a, ac in pieces:
            for c in panel_lines(a, k):
                low, lowc = clip_axis(a, ac, k, c, True)
                if len(low) >= 3:
                    out.append((low, lowc))
                a, ac = clip_axis(a, ac, k, c, False)
            if len(a) >= 3:
                out.append((a, ac))
        pieces = out
    return {tile_of(a) for a, _ in pieces}

def split_panels(matname, n, p, cols, tile_of):
    """A concrete or plaster wall face cut at PANEL_M lines of its two texture axes (face_tex: x faces y and z, y faces x and z)
    only where the panels on the two sides take different tiles (tile_of: a piece's tile), so each piece shows one tile and
    panels of the same tile stay one piece. Any other face comes back whole. Returns [(points, colours)], 3 or 4 corners each."""
    if n[2] < -0.7 or n[2] > 0.7 or not ("concrete" in matname or "plaster" in matname):
        return [(p, cols)]
    ax = max(range(3), key=lambda k: abs(n[k]))
    axes = [j for j in range(3) if j != ax]

    def rec(q, qc):
        if len(cell_tiles(q, qc, axes, tile_of)) < 2:
            return [(q, qc)]
        best = None
        for k in axes:
            for c in panel_lines(q, k):
                low = clip_axis(q, qc, k, c, True)
                high = clip_axis(q, qc, k, c, False)
                if len(low[0]) < 3 or len(high[0]) < 3:
                    continue
                score = (len(cell_tiles(*low, axes, tile_of)) == 1) + (len(cell_tiles(*high, axes, tile_of)) == 1)
                if best is None or score > best[0]:
                    best = (score, low, high)
        if best is None:
            return [(q, qc)]
        return rec(*best[1]) + rec(*best[2])

    return [f for piece in rec(p, cols) for f in fan_quads(*piece)]

def fan_quads(p, cols):
    """A convex polygon as a fan of quads and at most one triangle from its first corner (lv_face_t holds 3 or 4 corners).
    Returns [(points, colours)], the polygon itself when it has 3 or 4 corners."""
    out = []
    k = 1
    while k < len(p) - 1:
        j = min(k + 2, len(p) - 1)
        ids = [0] + list(range(k, j + 1))
        out.append(([p[i] for i in ids], [cols[i] for i in ids]))
        k = j
    return out

def strip_tris(n):
    """The triangles game_view.c draws a face of n corners as: its zig-zag order 0, 1, n-1, 2, n-2, ... taken three at a time."""
    order = [0]
    i = 1
    j = n - 1
    while len(order) < n:
        order.append(i)
        i += 1
        if len(order) < n:
            order.append(j)
            j -= 1
    return [order[k:k + 3] for k in range(n - 2)]

def old_blend(p, q):
    """Point q on polygon p as the face drew it whole: [(corner, weight)] of the drawn triangle that holds q, weights summing to 255."""
    for t in strip_tris(len(p)):
        a, b, c = (p[k] for k in t)
        v0 = [b[j] - a[j] for j in range(3)]
        v1 = [c[j] - a[j] for j in range(3)]
        v2 = [q[j] - a[j] for j in range(3)]
        dot = lambda x, y: sum(x[j] * y[j] for j in range(3))
        d00, d01, d11, d20, d21 = dot(v0, v0), dot(v0, v1), dot(v1, v1), dot(v2, v0), dot(v2, v1)
        den = d00 * d11 - d01 * d01
        if abs(den) < 1e-12:
            continue
        l1 = (d11 * d20 - d01 * d21) / den
        l2 = (d00 * d21 - d01 * d20) / den
        ls = [1.0 - l1 - l2, l1, l2]
        if min(ls) < -1e-6:
            continue
        ls = [max(0.0, x) for x in ls]
        w = [int(math.floor(x * 255 / sum(ls))) for x in ls]
        for k in sorted(range(3), key=lambda k: w[k] - ls[k] * 255 / sum(ls))[:255 - sum(w)]:
            w[k] += 1                                   # largest remainders take the rounding, so the weights sum to 255
        return list(zip(t, w))
    raise SystemExit("a cut point %s lies outside the face it was cut from" % (q,))

PUDDLE_LIFT = 0.01  # metres a puddle patch lies above the floor: the patch draws over the floor by depth alone

def puddle_faces(centre, outer, inner):
    """The patch of one puddle (level_sky.puddle_rings), PUDDLE_LIFT above the floor, anticlockwise from above: fan triangles from the centre to
    the inner ring (wet in full) and band quads from the inner ring to the outer (wet easing to half at the outline, a soft edge). Returns
    [(points, strengths)], a strength 0..255 a corner: 255 full wet, the outer ring 255 x (1 - RIM_SHARE)."""
    z, n = PUDDLE_LIFT, len(outer)
    full = 255
    rim = int(round(255 * (1.0 - level_sky.RIM_SHARE)))
    c = (centre[0], centre[1], z)
    fan, band = [], []
    for k in range(n):
        i0, i1 = (*inner[k], z), (*inner[(k + 1) % n], z)
        o0, o1 = (*outer[k], z), (*outer[(k + 1) % n], z)
        fan.append(([c, i0, i1], [full, full, full]))
        band.append(([i0, o0, o1, i1], [full, rim, rim, full]))
    return fan + band

def plan_holds(p, q):
    """Whether convex polygon p (either turn) holds plan point q (x y only, edges included)."""
    s = [(p[(i + 1) % len(p)][0] - p[i][0]) * (q[1] - p[i][1]) - (p[(i + 1) % len(p)][1] - p[i][1]) * (q[0] - p[i][0]) for i in range(len(p))]
    return min(s) >= -1e-9 or max(s) <= 1e-9
def stain_scale(room, n, p):
    """Colour scale of each vertex for the hall stain: STAIN's scale on the top corners of its panels, 1 elsewhere."""
    s_room, s_ax, s_plane, s_x, s_z, k = STAIN
    c = [sum(q[j] for q in p) / len(p) for j in range(3)]
    ax = max(range(3), key=lambda j: abs(n[j]))
    if not (room == s_room and ax == s_ax and abs(c[ax] - s_plane) < 1e-3 and s_x[0] < c[0] < s_x[1] and s_z[0] < c[2] < s_z[1]):
        return [1.0] * len(p)
    top = max(q[2] for q in p)
    return [k if abs(q[2] - top) < 1e-3 else 1.0 for q in p]

JAMB_W, JAMB_OFF, JAMB_SCALE = 0.10, 0.01, 0.92     # door jamb strip: width and distance off the wall (metres), colour scale of the wall
JAMBS = [("C08", "R05"), ("C10", "R03")]            # the 4 m openings that take jambs, both rooms, both ends
THRESHOLDS = [("C07", "R01"), ("C08", "R05"), ("C10", "R03")]   # openings that take a threshold, drawn by the first room

def opening(d, rooms, idx, pair):
    """The opening between two rooms: axis ('x' when the opening lies in a plane x = c), plane c, span (lo, hi) and height (as the edge table)."""
    e = next(e for e in d["adjacency"] if set(e["rooms"]) == set(pair))
    fe = e["floor_edges"]
    xs = [q[0] for s in fe for q in s]; ys = [q[1] for s in fe for q in s]
    h = min(rooms[idx[pair[0]]]["bounds_max"][2], rooms[idx[pair[1]]]["bounds_max"][2])
    if e["portal_id"] is not None:
        h = [q["height"] for q in d["portals"] if q["id"] == e["portal_id"]][0]
    if min(xs) == max(xs):
        return "x", xs[0], (min(ys), max(ys)), h
    return "y", ys[0], (min(xs), max(xs)), h

def nearest_colour(r, want_floor, at):
    """The export colour of the room's floor (or wall) vertex nearest to the point at."""
    best, col = 1e30, (128, 128, 128)
    cx = [(r["bounds_min"][k] + r["bounds_max"][k]) / 2 for k in range(3)]
    for f in r["mesh"]["faces"]:
        p, n = face_normal(r, f, cx)
        if (n[2] > 0.7) != want_floor or n[2] < -0.7:
            continue
        for k, q in enumerate(p):
            dd = sum((q[j] - at[j]) ** 2 for j in range(3))
            if dd < best:
                best, col = dd, r["mesh"]["colors"][f["v"] + k]
    return col

def door_detail(d, rooms, idx):
    """The jamb and threshold quads: {room id: [(points, normal, colours)]}, untextured, light parts baked like any face, no occluder."""
    out = {}
    def add(room, pts, n, base, scale):
        col = [int(round(c * scale)) for c in base]
        out.setdefault(room, []).append((pts, n, [col] * len(pts)))
    for pair in JAMBS:
        ax, c, (lo, hi), h = opening(d, rooms, idx, pair)
        for room in pair:
            rm = rooms[idx[room]]
            side = -1.0 if (rm["bounds_min"][0 if ax == "x" else 1] + rm["bounds_max"][0 if ax == "x" else 1]) / 2 < c else 1.0
            off = c + side * JAMB_OFF
            for s0, s1 in ((lo - JAMB_W, lo), (hi, hi + JAMB_W)):
                if ax == "x":
                    pts = [(off, s0, 0.0), (off, s1, 0.0), (off, s1, h), (off, s0, h)]
                    n = [side, 0.0, 0.0]
                else:
                    pts = [(s0, off, 0.0), (s1, off, 0.0), (s1, off, h), (s0, off, h)]
                    n = [0.0, side, 0.0]
                mid = [sum(q[j] for q in pts) / 4 for j in range(3)]
                add(room, pts, n, nearest_colour(rm, False, mid), JAMB_SCALE)
    for pair in THRESHOLDS:
        ax, c, (lo, hi), h = opening(d, rooms, idx, pair)
        room = pair[0]; z = JAMB_OFF
        if ax == "x":
            pts = [(c - JAMB_W / 2, lo, z), (c + JAMB_W / 2, lo, z), (c + JAMB_W / 2, hi, z), (c - JAMB_W / 2, hi, z)]
        else:
            pts = [(lo, c - JAMB_W / 2, z), (hi, c - JAMB_W / 2, z), (hi, c + JAMB_W / 2, z), (lo, c + JAMB_W / 2, z)]
        mid = [sum(q[j] for q in pts) / 4 for j in range(3)]
        add(room, pts, [0.0, 0.0, 1.0], nearest_colour(rooms[idx[room]], True, mid), JAMB_SCALE)
    return out

def check_enums(path):
    """Fail the bake when level_data.h's LV_TEX_* or LV_TAG_* enum does not follow level_tex.py TILES or TAGS."""
    src = open(path, encoding="utf-8").read()
    tex = re.findall(r"LV_TEX_(\w+)", src[src.index("LV_TEX_NONE"):src.index("LV_TEX_COUNT") + 12])
    assert tex == ["NONE"] + [t.upper() for t in TILES] + ["COUNT"], "level_data.h LV_TEX_* does not follow level_tex.py TILES: %s" % tex
    tag = re.findall(r"LV_TAG_(\w+)", src[src.index("LV_TAG_CONCRETE"):src.index("};", src.index("LV_TAG_CONCRETE"))])
    assert tag == [t.upper() for t in TAGS], "level_data.h LV_TAG_* does not follow TAGS: %s" % tag

def face_normal(r, f, cx):
    """The face's points and its unit Newell normal, turned inward: floors up, ceilings down, walls toward the room middle cx."""
    p = [r["mesh"]["vertices"][i] for i in range(f["v"], f["v"] + f["n"])]
    n = [0.0, 0.0, 0.0]
    for i in range(len(p)):
        x0, y0, z0 = p[i]; x1, y1, z1 = p[(i + 1) % len(p)]
        n[0] += (y0 - y1) * (z0 + z1); n[1] += (z0 - z1) * (x0 + x1); n[2] += (x0 - x1) * (y0 + y1)
    ln = math.sqrt(sum(c * c for c in n)) or 1.0
    n = [c / ln for c in n]
    if f["class"] == "floor":
        if n[2] < 0: n = [-c for c in n]
    elif f["class"] == "ceiling":
        if n[2] > 0: n = [-c for c in n]
    elif sum((cx[k] - p[0][k]) * n[k] for k in range(3)) < 0:
        n = [-c for c in n]
    return p, n

def seal_walls(rooms):
    """Walls seen from the wrong side: a wall face whose back lies in another room's plan rect, where that room has no face of its own
    facing back over the same spot, would show a hole from that room (a face is drawn from its front only). Returns {room id: [(points,
    normal, colours, material)]}: a mirrored copy of each such face for the room behind it."""
    def room_at(x, y):
        return next((k for k in ORDER if RECTS[k][0] < x < RECTS[k][2] and RECTS[k][1] < y < RECTS[k][3]), None)
    mid = lambda r: [(r["bounds_min"][k] + r["bounds_max"][k]) / 2 for k in range(3)]
    allf = [(r, f) + face_normal(r, f, mid(r)) for r in rooms for f in r["mesh"]["faces"]]
    out = {}
    for r, f, p, n in allf:
        if abs(n[2]) > 0.1: continue
        c = [sum(q[k] for q in p) / len(p) for k in range(3)]
        other = room_at(c[0] - n[0] * 0.05, c[1] - n[1] * 0.05)
        if other is None or other == r["id"]: continue
        covered = any(r2["id"] == other and abs(n2[0] + n[0]) < 1e-3 and abs(n2[1] + n[1]) < 1e-3 and
                      all(min(q[k] for q in p2) - 1e-3 <= c[k] <= max(q[k] for q in p2) + 1e-3 for k in range(3)) for r2, f2, p2, n2 in allf)
        if not covered:
            ids = list(range(f["v"], f["v"] + f["n"]))
            out.setdefault(other, []).append((p[::-1], [-x for x in n], [r["mesh"]["colors"][i] for i in ids][::-1], f["mat"]))
    return out

def main(a):
    flat = "--flat" in a
    a = [x for x in a if x != "--flat"] + (["--flat"] if flat else [])
    pos_args = [x for x in a if x != "--flat"]
    if len(pos_args) not in (1, 2, 3):
        sys.exit(__doc__)
    src = pos_args[1] if len(pos_args) > 1 and pos_args[1] != "-" else None
    if src is None:
        import cfg as cfgmod
        src = cfgmod.need(cfgmod.load(), "LEVEL_EXPORT")             # the level export the committed level_data.c is baked from
    d = json.load(open(src, encoding="utf-8"))
    out = pos_args[2] if len(pos_args) == 3 else "src/demo/walk/level_data.c"
    rooms = d["rooms"]; idx = {r["id"]: i for i, r in enumerate(rooms)}
    L = []
    w = L.append
    w("/* GENERATED by tools/level_bake.py from the level export (%s). Do not edit. */" % d["meta"]["source"])
    w('#include "level_data.h"')
    w("const int lv_room_count = %d;" % len(rooms))
    w("const lv_room_t lv_room[%d] = {" % len(rooms))
    verts, faces, rinfo, uvs, occl = [], [], [], [], []
    lights = os.environ.get("LEVEL_LIGHTS") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "level_lights.cfg")   # LEVEL_LIGHTS: a trial cfg elsewhere
    lit_on = os.path.exists(lights) and "--flat" not in a
    ao = read_ao_cfg(lights) if lit_on else {"rays": 64, "reach": 2.5, "look": 0, "roof_open": set()}
    check_enums(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "demo", "walk", "level_data.h"))
    sealed = seal_walls(rooms)
    print("walls sealed from behind: %d faces (%s)" % (sum(len(v) for v in sealed.values()), ", ".join("%s %d" % (k, len(v)) for k, v in sorted(sealed.items())) or "none"))
    detail = door_detail(d, rooms, idx)
    print("door jambs and thresholds: %d quads (%s)" % (sum(len(v) for v in detail.values()), ", ".join("%s %d" % (k, len(v)) for k, v in sorted(detail.items()))))
    used = {}
    nsplit = [0, 0]
    parents, cuts, wet_verts, puddles, patch_blend = [], [], [], [], []
    flick = read_flicker(lights) if lit_on else None
    fix_blend, fixtures, no_ray = [], [], set()
    room_puddles = {}
    for name, centre, depth, outer, inner in level_sky.puddle_rings():     # the yard's puddles (tools/level_sky.py): each in the room holding its centre
        cx_, cy_ = centre
        rid = [k for k in ORDER if RECTS[k][0] <= cx_ <= RECTS[k][2] and RECTS[k][1] <= cy_ <= RECTS[k][3]][0]
        assert len(outer) <= PUDDLE_MAX, "puddle %s: %d corners, lv_puddle_t holds %d" % (name, len(outer), PUDDLE_MAX)
        room_puddles.setdefault(rid, []).append((len(puddles), centre, outer, inner))
        puddles.append((name, idx[rid], centre, depth, outer))
    for r in rooms:
        m = r["mesh"]; v0 = len(verts); f0 = len(faces)
        cx = [(r["bounds_min"][k] + r["bounds_max"][k]) / 2 for k in range(3)]
        own = []
        for f in m["faces"]:
            p, n = face_normal(r, f, cx)
            own.append((p, n, [m["colors"][i] for i in range(f["v"], f["v"] + f["n"])], f["mat"]))
        whole, floors, ceilings = [], [], []
        for p, n, cols, mat in own + sealed.get(r["id"], []):      # its own faces, then the mirrored walls it sees from behind
            mname = d["materials"][mat]["name"]
            parts_ = split_panels(mname, n, p, cols, lambda q, mname=mname, n=n, rid=r["id"]: face_tex(mname, n, q, rid)[0])
            if len(parts_) > 1:
                nsplit[0] += 1
                nsplit[1] += len(parts_)
            par = None
            if len(parts_) > 1:
                par = {"p": p, "corner": {}}
                parents.append(par)
            whole += [(q, n, qc, mat, par) for q, qc in parts_]
        for p, n, cols, mat, par in whole:
            if par is not None:         # a piece of a cut face: its corners at the face's own corners keep their colour, the rest blend them
                for k, q in enumerate(p):
                    key = tuple(round(x, 4) for x in q)
                    own = [i for i, c in enumerate(par["p"]) if tuple(round(x, 4) for x in c) == key]
                    if own:
                        par["corner"].setdefault(own[0], len(verts) + k)
                    else:
                        cuts.append((len(verts) + k, par, q))
            dd = -sum(n[k] * p[0][k] for k in range(3))
            name, uv = face_tex(d["materials"][mat]["name"], n, p, r["id"])
            tex = tile_id(name) if name else 0
            used[name] = used.get(name, 0) + 1
            for k, (c, s) in enumerate(zip(cols, stain_scale(r["id"], n, p))):
                c = [int(round(x * s)) for x in c]
                verts.append((p[k], 0xFF000000 | (c[0] << 16) | (c[1] << 8) | c[2]))
                uvs.append(uv[k])
            assert 3 <= len(p) <= 4, "room %s: a face with %d corners; lv_face_t and game_view.c take 3 or 4" % (r["id"], len(p))
            faces.append((len(verts) - len(p) - v0, len(p), n, dd, tex))
            if n[2] > 0.7 and max(abs(q[2]) for q in p) < 0.05:
                floors.append((p, len(verts) - len(p), mat, cols))
            if n[2] < -0.7:
                ceilings.append((p, len(verts) - len(p)))
            if not (r["id"] in ao["roof_open"] and (n[2] < -0.7 or min(q[2] for q in p) > 3.9)):
                occl.append((p, n))
        for pi, centre, outer, inner in room_puddles.get(r["id"], []):     # puddle patches: over the floor, not occluders
            under = [f for f in floors if plan_holds(f[0], centre)]
            assert under, "puddle %s: no floor face under its centre" % puddles[pi][0]
            mat = under[0][2]
            for p, strength in puddle_faces(centre, outer, inner):
                name, uv = face_tex(d["materials"][mat]["name"], (0.0, 0.0, 1.0), p, r["id"])
                for k, q in enumerate(p):
                    fl = [f for f in floors if plan_holds(f[0], q)]
                    assert fl, "puddle %s: corner %s over no floor face" % (puddles[pi][0], q)
                    fp, fv, _, fc = fl[0]
                    bw = old_blend(fp, (q[0], q[1], fp[0][2]))
                    gi = len(verts)
                    patch_blend.append((gi, [(fv + c, w) for c, w in bw]))
                    wet_verts.append((gi, pi, strength[k]))
                    verts.append((q, 0xFF000000 | (fc[0][0] << 16) | (fc[0][1] << 8) | fc[0][2]))
                    uvs.append(uv[k])
                used[name] = used.get(name, 0) + 1
                faces.append((len(verts) - len(p) - v0, len(p), (0.0, 0.0, 1.0), -PUDDLE_LIFT, tile_id(name)))
        for p, n, cols in detail.get(r["id"], []):                  # jambs and thresholds: untextured, not occluders
            dd = -sum(n[k] * p[0][k] for k in range(3))
            for k, c in enumerate(cols):
                verts.append((p[k], 0xFF000000 | (c[0] << 16) | (c[1] << 8) | c[2]))
                uvs.append((0, 0))
            faces.append((len(verts) - len(p) - v0, len(p), n, dd, 0))
        if flick and RECTS[r["id"]][0] <= flick[1] <= RECTS[r["id"]][2] and RECTS[r["id"]][1] <= flick[2] <= RECTS[r["id"]][3]:
            above = [c for c in ceilings if plan_holds(c[0], flick[1:3])]       # the flicker lamp's fixture: on the ceiling over it, not an occluder, no lamp ray
            assert above, "flicker %s: no ceiling face over the lamp in room %s" % (flick[0], r["id"])
            cp, cv = above[0]
            for p, kind in fixture_faces(flick, cp[0][2]):
                for q in p:
                    gi = len(verts)
                    if kind == "lift":     # the lamp sits on a vertex row: each corner blends from the ceiling face that holds it
                        hp, hv = next((c for c in ceilings if plan_holds(c[0], q[:2])), (cp, cv))
                        fix_blend.append((gi, [(hv + c, w) for c, w in old_blend(hp, (q[0], q[1], hp[0][2]))]))
                        fixtures.append((gi, (FIX_LIFT,) * 3, 0))
                    else:
                        fixtures.append((gi, tuple(int(round(c * FIX_CAP)) for c in FIX_COLOUR), 1))
                    verts.append((q, 0xFF000000 | (FIX_COLOUR[0] << 16) | (FIX_COLOUR[1] << 8) | FIX_COLOUR[2]))
                    uvs.append((0, 0))
                no_ray.add(len(faces))
                faces.append((len(verts) - len(p) - v0, len(p), (0.0, 0.0, -1.0), p[0][2], 0))
        rinfo.append((v0, len(verts) - v0, f0, len(faces) - f0))
    print("panel walls cut at the %g m lines: %d faces into %d pieces" % (PANEL_M, nsplit[0], nsplit[1]))
    print("puddle patches: %d puddles, %d vertices over the floor" % (len(puddles), len(wet_verts)))
    blend = list(patch_blend) + fix_blend
    for gi, par, q in cuts:
        bw = old_blend(par["p"], q)
        assert all(w == 0 or c in par["corner"] for c, w in bw), "a cut face corner has no piece vertex"
        blend.append((gi, [(par["corner"].get(c, gi), w) for c, w in bw]))
    blend.sort()
    print("cut points that take the whole face's blend: %d" % len(blend))
    print("faces by tile: %s" %", ".join("%s %d" % (k or "none", v) for k, v in sorted(used.items(), key=lambda kv: str(kv[0]))))
    boxes = level_boxes(occl) if lit_on else []
    flick_rows = []
    parts = [((v[1] >> 16) & 255, (v[1] >> 8) & 255, v[1] & 255, 0, 0, 0) for v in verts]      # --flat: the tone as A, no lamp part
    if lit_on:      # the light parts per vertex (tools/level_ao.c); the occlusion is the game's, at start
        import numpy as np
        nrm = np.zeros((len(verts), 3)); mid = np.zeros((len(verts), 3)); tr = []
        for ri, r in enumerate(rooms):
            fi0, fn = rinfo[ri][2], rinfo[ri][3]
            for fi in range(fi0, fi0 + fn):
                rel, cnt, nn, dd, _ = faces[fi]; g = rinfo[ri][0] + rel
                nrm[g:g + cnt] = nn
                pp = [verts[g + k][0] for k in range(cnt)]
                mid[g:g + cnt] = np.mean(pp, axis=0)
                if fi in no_ray:        # the fixture casts no shadow of the lamp under it
                    continue
                for k in range(1, cnt - 1):
                    tr.append([pp[0], pp[k], pp[k + 1]])
        pos = np.array([v[0] for v in verts]); base = np.array([[(v[1] >> 16) & 255, (v[1] >> 8) & 255, v[1] & 255] for v in verts], float)
        lit = run_level_ao(np, pos, nrm, mid, base, np.array(tr, np.float32), lights)
        parts = [tuple(int(x) for x in lit[k]) for k in range(len(verts))]
        if flick:       # the flicker lamp's own share of Lh: a second run without it
            off = run_level_ao(np, pos, nrm, mid, base, np.array(tr, np.float32), lights, drop=flick[0])
            dl = {k: tuple(max(0, int(lit[k][3 + c]) - int(off[k][3 + c])) for c in range(3)) for k in range(len(verts))}
            fixed = {gi for gi, _, _ in fixtures}
            blended = {gi: [c for c, w in bw if w] for gi, bw in blend}
            listed = {k for k in range(len(verts)) if k not in blended and k not in fixed and any(dl[k])}
            grown = True
            while grown:        # a blend point follows its corners: listed when any corner is
                grown = False
                for gi, cs in blended.items():
                    if gi not in listed and gi not in fixed and any(c in listed for c in cs):
                        listed.add(gi)
                        grown = True
            flick_rows = [(k, (0, 0, 0) if k in blended else dl[k]) for k in sorted(listed)]
            print("flicker %s: %d vertices follow it (%d own, %d blended), Lh share max %d; fixture %d vertices" % (
                flick[0], len(flick_rows), sum(1 for k in listed if k not in blended), sum(1 for k in listed if k in blended),
                max(max(d_) for _, d_ in flick_rows), len(fixtures)))
    segs, sfirst = [], []
    for r in rooms:
        sfirst.append(len(segs))
        for s in d["walls_2d"]:
            if s["room"] == r["id"] and s["z0"] < HEAD:
                segs.append(s)
    sfirst.append(len(segs))
    for i, r in enumerate(rooms):
        rc = RECTS[r["id"]]
        w("    { %s, {%g,%g,%g}, {%g,%g,%g}, {%g,%g,%g,%g}, %d, %d, %d, %d, %d, %d }," % (
            json.dumps(r["id"]), *r["bounds_min"], *r["bounds_max"], *map(float, rc), rinfo[i][0], rinfo[i][1], rinfo[i][2], rinfo[i][3], sfirst[i], sfirst[i + 1] - sfirst[i]))
    w("};")
    w("const uint8_t lv_room_order[%d] = { %s };   /* plan test order: first hit wins */" % (len(ORDER), ", ".join(str(idx[k]) for k in ORDER)))
    w("const int lv_seg_count = %d;" % len(segs))
    w("const lv_seg_t lv_seg[%d] = {" % len(segs))
    for s in segs:
        w("    { %g, %g, %g, %g, %d }," % (s["p0"][0], s["p0"][1], s["p1"][0], s["p1"][1], TAGS.index(s["tag"])))
    w("};")
    fl = sorted((idx[f["room"]], f["center"][0], f["center"][1], TAGS.index(f["tag"])) for f in d["floor_faces"])
    w("const int lv_floor_count = %d;" % len(fl))
    w("const lv_floor_t lv_floor[%d] = {   /* floor face centres for the footstep tag: nearest in the same room */" % len(fl))
    for r_, x_, y_, t_ in fl:
        w("    { %g, %g, %d, %d }," % (x_, y_, r_, t_))
    w("};")
    adj = d["adjacency"]
    openp = {p["id"]: p["door_state"] == "open" for p in d["portals"]}
    w("const int lv_edge_count = %d;" % len(adj))
    w("const lv_edge_t lv_edge[%d] = {   /* room pair, opening span x0 y0 x1 y1 and height (lower of the two rooms, or the door), door portal id (-1 = open floor connection), 1 = open at start */" % len(adj))
    for e in adj:
        fe = e["floor_edges"]
        xs = [p[0] for x in fe for p in x]; ys = [p[1] for x in fe for p in x]
        # The runtime treats every opening as a vertical rectangle from z = 0 (all floors are z = 0 in export v2) up to h, on an axis-aligned floor span.
        assert min(xs) == max(xs) or min(ys) == max(ys), "edge %s-%s is not axis-aligned: the span would not be a straight opening" % tuple(e["rooms"])
        assert all(fh == 0.0 for r_ in rooms for fh in r_["floor_heights"]), "a floor is not at z = 0: the opening bottom assumption fails"
        pid = e["portal_id"] if e["portal_id"] is not None else -1
        h = min(rooms[idx[e["rooms"][0]]]["bounds_max"][2], rooms[idx[e["rooms"][1]]]["bounds_max"][2])
        if pid >= 0: h = [p["height"] for p in d["portals"] if p["id"] == pid][0]
        w("    { %d, %d, %g, %g, %g, %g, %g, %d, %d }," % (idx[e["rooms"][0]], idx[e["rooms"][1]], min(xs), min(ys), max(xs), max(ys), h, pid, 1 if pid < 0 or openp.get(pid, True) else 0))
    w("};")
    w("const int lv_vert_count = %d;" % len(verts))
    w("const lv_vert_t lv_vert[%d] = {" % len(verts))
    for ((x, y, z), c), (u, v) in zip(verts, uvs):
        w("    { %g, %g, %g, %d, %d }," % (x, y, z, u, v))
    w("};")
    w("const lv_vlit_t lv_vlit[%d] = {   /* per vertex: A (ambient part, darkened by the occlusion) r g b, Lh (half the lamp part) r g b */" % len(verts))
    for k in range(0, len(parts), 4):
        w("    " + " ".join("{ {%d,%d,%d}, {%d,%d,%d} }," % p for p in parts[k:k + 4]))
    w("};")
    w("uint32_t lv_col[%d];   /* RAM: the vertex colours, written by game_ao.c at start */" % len(verts))
    w("const int lv_blend_count = %d;" % len(blend))
    w("const lv_blend_t lv_blend[%d] = {   /* cut points of panel walls, by vertex: the vertex, then three corners of its face and weights (sum 255) */" % max(1, len(blend)))
    for gi, bw in blend:
        w("    { %d, {%d,%d,%d}, {%d,%d,%d} }," % (gi, *[c for c, _ in bw], *[x for _, x in bw]))
    if not blend:
        w("    { 0, {0,0,0}, {0,0,0} },")
    w("};")
    w("const lv_wet_t lv_wet = { %.2ff, %.2ff, {%d,%d,%d} };   /* the wet floor at depth 1: colour x scale, then share of the way to the tint */"
      % ((level_sky.WET_SCALE, level_sky.WET_TINT_SHARE) + tuple(level_sky.WET_TINT)))
    hd = math.radians(level_sky.FLOW_HEADING_DEG)
    w("const lv_layer_t lv_layer = { %.2ff, %.1ff, %d, %.2ff, %.1ff, %.2ff, %d, %.2ff, {%.6ff, %.6ff}, %.2ff };   /* the reflection layer: patch lift,"
      " gain, tint, alpha cap, smear, ripple strip width, ripple texels, alpha share at the outline, flow heading (x, y), flow speed */"
      % (PUDDLE_LIFT, level_sky.LAYER_GAIN, level_sky.LAYER_TINT, level_sky.LAYER_ALPHA_MAX, level_sky.LAYER_SMEAR, level_sky.RIPPLE_M,
         level_sky.RIPPLE_TEXELS, level_sky.RIM_SHARE, math.sin(hd), math.cos(hd), level_sky.FLOW_SPEED_MPS))
    w("const int lv_wet_count = %d;" % len(wet_verts))
    w("const lv_wet_vert_t lv_wet_vert[%d] = {   /* puddle patch vertices: vertex, puddle, strength (255 full wet) */" % max(1, len(wet_verts)))
    for k in range(0, max(1, len(wet_verts)), 6):
        w("    " + " ".join("{ %d, %d, %d }," % e for e in (wet_verts[k:k + 6] or [(0, 0, 0)])))
    w("};")
    w("const int lv_puddle_count = %d;" % len(puddles))
    w("const lv_puddle_t lv_puddle[%d] = {   /* puddles: room, corner count, centre, depth, outline x y anticlockwise from above, star-shaped about the centre */" % max(1, len(puddles)))
    for name, ri, centre, depth, outer in puddles:
        pts = list(outer) + [(0.0, 0.0)] * (PUDDLE_MAX - len(outer))
        w("    { %d, %d, {%g,%g}, %.2ff, { %s } },   /* %s */" % (ri, len(outer), centre[0], centre[1], depth, ", ".join("{%g,%g}" % (round(q[0], 4), round(q[1], 4)) for q in pts), name))
    if not puddles:
        w("    { 0, 0, {0,0}, 0.0f, { {0,0} } },")
    w("};")
    w("const int lv_flick_count = %d;" % len(flick_rows))
    w("const lv_flick_t lv_flick[%d] = {   /* vertices that follow the flicker lamp, by vertex: its share of Lh (0 for a blend point) */" % max(1, len(flick_rows)))
    for k in range(0, max(1, len(flick_rows)), 6):
        w("    " + " ".join("{ %d, {%d,%d,%d} }," % (v, *d_) for v, d_ in (flick_rows[k:k + 6] or [(0, (0, 0, 0))])))
    w("};")
    w("uint8_t lv_flick_d[%d][3];   /* RAM: each listed vertex's colour step from the lamp on to off, written at start */" % max(1, len(flick_rows)))
    w("const int lv_fixture_count = %d;" % len(fixtures))
    w("const lv_fixture_t lv_fixture[%d] = {   /* the flicker lamp's fixture: vertex, colour, 1 = the diffuser (colour x lamp level), 0 = the housing (added) */" % max(1, len(fixtures)))
    for gi, rgb, lamp in (fixtures or [(0, (0, 0, 0), 0)]):
        w("    { %d, {%d,%d,%d}, %d }," % (gi, *rgb, lamp))
    w("};")
    w("const int lv_box_count = %d;" % len(boxes))
    w("const lv_box_t lv_box[%d] = {   /* occluder boxes for the start-up occlusion bake: low corner, high corner (metres) */" % max(1, len(boxes)))
    for lo, hi in boxes:
        w("    { {%g,%g,%g}, {%g,%g,%g} }," % (*[round(x, 4) for x in lo], *[round(x, 4) for x in hi]))
    if not boxes:
        w("    { {0,0,0}, {0,0,0} },")
    w("};")
    w("const lv_ao_t lv_ao = { %d, %d, %.4ff, %d };   /* occlusion on, rays a point, reach (metres), look (0 plain, 1 strong, 2 deep) */" % (1 if lit_on else 0, ao["rays"], ao["reach"], ao["look"]))
    w("const int lv_face_count = %d;" % len(faces))
    w("const lv_face_t lv_face[%d] = {   /* first vertex (room-relative), count, texture (LV_TEX_*, 0 none), plane normal xyz and d (inward) */" % len(faces))
    for v, n, nn, dd, tex in faces:
        w("    { %d, %d, %d, %.5f, %.5f, %.5f, %.4f }," % (v, n, tex, *nn, dd))
    w("};")
    w("const int lv_height_count = %d;   /* heights in HEIGHT.BIN: %s */" % (len(HEIGHTS), ", ".join(HEIGHTS)))
    th = [HEIGHTS.index(TILE_HEIGHT[t]) if t in TILE_HEIGHT else -1 for t in TILES]
    w("const int8_t lv_tex_height[%d] = { -1, %s };   /* texture id -> height in HEIGHT.BIN, -1 = no relief */" % (len(TILES) + 1, ", ".join(str(x) for x in th)))
    open(out, "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")
    print("rooms %d segs %d (of %d) edges %d verts %d faces %d" % (len(rooms), len(segs), len(d["walls_2d"]), len(adj), len(verts), len(faces)))

main(sys.argv)
