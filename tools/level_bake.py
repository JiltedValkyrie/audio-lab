#!/usr/bin/env python3
"""Bake the Blender level export (tools/export_level_rooms.py, v2 JSON) into src/demo/walk/level_data.c for the game loop.

  python tools/level_bake.py LEVEL.json [src/demo/walk/level_data.c] [--flat]

With tools/level_lights.cfg present the vertex colours are lit (tools/level_ao.c, built and run here with the host gcc: AO and shadow rays from the pinned sh4der-pvr; needs numpy: call it as plain python); --flat keeps the export's plain tones.

Output (const, read-only, in the ELF): room table (index = export order), plan rects for the room id, wall segments for collision (only those that
start below head height), open-portal edges for visibility, and the mesh (vertices with packed colour, faces with plane for CPU back-face cull).
Deterministic: no timestamps, no paths. The level is our own Blender work (not disc data), so the generated file may be committed.
"""
import json, os, sys, math

HEAD = 1.8                      # a wall segment blocks movement only if it starts below this (lintels above doors do not)
# Plan rects for the room id: the exporter's room_of() boxes (tools/export_level_rooms.py), tested in this order, first hit wins.
RECTS = {"R01": (-10, 19, 10, 30), "R02": (-21, 1, -13, 10), "R03": (13, -1, 21, 10), "R04": (-3, -11, -1, -7), "R05": (1, -17, 3, -13),
         "J06": (-1, -1, 1, 1), "C07": (-1, 1, 1, 19), "C08": (-1, -21, 1, -1), "C09": (-21, -1, -1, 1), "C10": (1, -1, 13, 1)}
TAGS = ["concrete", "plaster", "wood", "carpet", "tile", "metal"]   # surface tag = index; the table Senior gets for AL_EV_STEP / AL_EV_IMPACT
ORDER = ["R01", "R02", "R03", "R04", "R05", "J06", "C07", "C08", "C09", "C10"]

def run_level_ao(np, pos, nrm, mid, base, tri, cfg):
    """Host C tool tools/level_ao.c (pinned sh4der-pvr ao_bake_core.h + raytri.h), built here with the host gcc and run on a scratch file."""
    import subprocess, shutil, cfg as cfgmod
    here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
    pin = os.environ.get("SH4DER") or os.path.join(root, "third_party", "sh4der-pvr")
    scratch = cfgmod.need(cfgmod.load(), "SCRATCH_DIR")           # a folder on the owner's scratch drive: never the system TEMP (no bake output on C:)
    if scratch.startswith("<") or not os.path.isabs(scratch):      # a copied example config must not create a folder inside the repo
        raise SystemExit("SCRATCH_DIR must be an absolute folder (config/config.local), got: " + scratch)
    tmp = os.path.join(scratch, "level_ao"); os.makedirs(tmp, exist_ok=True)
    exe = os.path.join(tmp, "level_ao.exe" if os.name == "nt" else "level_ao")
    cc = [os.environ.get("HOST_CC", "gcc"), "-std=gnu11", "-O2", "-I" + os.path.join(root, "third_party", "sh4zam", "include"), "-I" + os.path.join(pin, "include"), "-I" + os.path.join(pin, "tools"),
          os.path.join(here, "level_ao.c"), "-o", exe, "-lm"]
    env = dict(os.environ); g = shutil.which(cc[0])
    env["TMP"] = env["TEMP"] = env["TMPDIR"] = tmp                 # the compiler's own temp files stay here too
    if g: env["PATH"] = os.path.dirname(g) + os.pathsep + env.get("PATH", "")      # a MinGW gcc loads its own DLLs only when its folder is first: else cc1 dies with no message
    r = subprocess.run(cc, capture_output=True, text=True, env=env)
    if r.returncode: raise SystemExit("level_ao build failed (%d): %s%s" % (r.returncode, r.stdout, r.stderr))
    inp = os.path.join(tmp, "in.bin"); outp = os.path.join(tmp, "out.bin")
    with open(inp, "wb") as f:
        f.write(np.array([len(pos), len(tri)], np.uint32).tobytes())
        f.write(np.hstack([pos, nrm, mid, base]).astype(np.float32).tobytes()); f.write(tri.astype(np.float32).tobytes())
    r = subprocess.run([exe, inp, cfg, outp], capture_output=True, text=True, env=env)
    if r.returncode: raise SystemExit("level_ao failed: " + r.stderr)
    print("light baked (C, pinned core): " + r.stdout.strip())
    return np.frombuffer(open(outp, "rb").read(), np.uint8).reshape(-1, 3).copy()      # the working folder stays (small, rewritten every run): only the owner deletes

REPEAT_M = {1: 2.0, 2: 2.0, 3: 0.6}      # metres a texture repeat: wall tile, floor tile, room E's tile (tools/level_tiles.py)

def face_tex(matname, n, p):
    """Texture id and the vertices' texture coordinates (int, 8.8 fixed, one tile = 256). Rules from Cortana's set B: material 'tile' takes the 0.6 m tile on every
    surface of its room but the ceiling; otherwise a floor (normal z > 0.7) the floor tile, a wall the wall tile, a ceiling none. Box projection in world metres: the face's dominant
    normal axis picks the plane (z: x,y; x: y,z; y: x,z), uv = metres / repeat; row 0 of the tile is v = 0. A whole number of tiles is taken off each face so the numbers stay small."""
    if n[2] < -0.7 or min(q[2] for q in p) > 3.9: tex = 0     # a ceiling, or any face wholly above 3.9 m (the sloped roof of room E): flat, one rule for the level
    elif matname == "tile": tex = 3
    elif n[2] > 0.7: tex = 2
    else: tex = 1
    if tex == 0:
        return 0, [(0, 0)] * len(p)
    ax = max(range(3), key=lambda k: abs(n[k]))
    a, b = {2: (0, 1), 0: (1, 2), 1: (0, 2)}[ax]
    r = REPEAT_M[tex]
    us = [q[a] / r for q in p]; vs = [q[b] / r for q in p]
    ou, ov = math.floor(min(us)), math.floor(min(vs))
    return tex, [(int(round((u - ou) * 256)), int(round((v - ov) * 256))) for u, v in zip(us, vs)]

def main(a):
    flat = "--flat" in a
    a = [x for x in a if x != "--flat"] + (["--flat"] if flat else [])
    pos_args = [x for x in a if x != "--flat"]
    if len(pos_args) not in (2, 3):
        sys.exit(__doc__)
    d = json.load(open(pos_args[1], encoding="utf-8"))
    out = pos_args[2] if len(pos_args) == 3 else "src/demo/walk/level_data.c"
    rooms = d["rooms"]; idx = {r["id"]: i for i, r in enumerate(rooms)}
    L = []
    w = L.append
    w("/* GENERATED by tools/level_bake.py from the level export (%s). Do not edit. */" % d["meta"]["source"])
    w('#include "level_data.h"')
    w("const int lv_room_count = %d;" % len(rooms))
    w("const lv_room_t lv_room[%d] = {" % len(rooms))
    verts, faces, rinfo, uvs = [], [], [], []
    for r in rooms:
        m = r["mesh"]; v0 = len(verts); f0 = len(faces)
        cx = [(r["bounds_min"][k] + r["bounds_max"][k]) / 2 for k in range(3)]
        for f in m["faces"]:
            ids = list(range(f["v"], f["v"] + f["n"]))
            p = [m["vertices"][i] for i in ids]
            # Newell normal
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
            dd = -sum(n[k] * p[0][k] for k in range(3))
            base = len(verts) - v0
            tex, uv = face_tex(d["materials"][f["mat"]]["name"], n, p)
            for k, i in enumerate(ids):
                c = m["colors"][i]
                verts.append((m["vertices"][i], 0xFF000000 | (c[0] << 16) | (c[1] << 8) | c[2]))
                uvs.append(uv[k])
            faces.append((len(verts) - f["n"] - v0, f["n"], n, dd, tex))
        rinfo.append((v0, len(verts) - v0, f0, len(faces) - f0))
    lights = os.environ.get("LEVEL_LIGHTS") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "level_lights.cfg")   # LEVEL_LIGHTS: a trial cfg elsewhere
    if os.path.exists(lights) and "--flat" not in a:      # step 1 of the level look: light and AO baked into the vertex colours (tools/level_ao.c)
        import numpy as np
        nrm = np.zeros((len(verts), 3)); mid = np.zeros((len(verts), 3)); tr = []
        for ri, r in enumerate(rooms):
            fi0, fn = rinfo[ri][2], rinfo[ri][3]
            for fi in range(fi0, fi0 + fn):
                rel, cnt, nn, dd, _ = faces[fi]; g = rinfo[ri][0] + rel
                nrm[g:g + cnt] = nn
                pp = [verts[g + k][0] for k in range(cnt)]
                mid[g:g + cnt] = np.mean(pp, axis=0)
                for k in range(1, cnt - 1):
                    tr.append([pp[0], pp[k], pp[k + 1]])
        pos = np.array([v[0] for v in verts]); base = np.array([[(v[1] >> 16) & 255, (v[1] >> 8) & 255, v[1] & 255] for v in verts], float)
        lit = run_level_ao(np, pos, nrm, mid, base, np.array(tr, np.float32), lights)
        verts = [(verts[k][0], 0xFF000000 | (int(lit[k][0]) << 16) | (int(lit[k][1]) << 8) | int(lit[k][2])) for k in range(len(verts))]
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
        w("    { %g, %g, %g, 0x%08xu, %d, %d }," % (x, y, z, c, u, v))
    w("};")
    w("const int lv_face_count = %d;" % len(faces))
    w("const lv_face_t lv_face[%d] = {   /* first vertex (room-relative), count, texture (0 none, 1 wall, 2 floor, 3 tile), plane normal xyz and d (inward) */" % len(faces))
    for v, n, nn, dd, tex in faces:
        w("    { %d, %d, %d, %.5f, %.5f, %.5f, %.4f }," % (v, n, tex, *nn, dd))
    w("};")
    open(out, "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")
    print("rooms %d segs %d (of %d) edges %d verts %d faces %d" % (len(rooms), len(segs), len(d["walls_2d"]), len(adj), len(verts), len(faces)))

main(sys.argv)
