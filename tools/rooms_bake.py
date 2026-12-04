"""Bake room reverb presets from a level's room table (host only, no engine change).

Reads the room export of the level (rooms, areas, volumes, portals; the path is an argument, never committed) and prints, per room:
Eyring and Sabine RT60 at 500 Hz and 4 kHz, the comb damping that matches the 4 kHz decay, the delay class, the wet send step, and the host-model RT
measured on the baked preset (the same step-loop model as tools/knockgen.py). A room where the model and Eyring disagree by more than 15 % is flagged.
Writes build/rooms_baked.json: per room preset id, class, send step, COEF (44 words) and MADRS (14 words) for the existing 44-step program.

Status of the inputs (read this before trusting a number):
 - Geometry: ESTIMATE from the export (its own note says the room cut is a plan-box heuristic).
 - Materials: PLACEHOLDER. The export has no material per face yet (level stage 4); every room is given a bare shell (rough concrete walls, plaster ceiling,
   smooth concrete floor) unless the room carries a "materials" object {floor, wall, ceiling}. Absorption values: wiki/research/room-acoustics-sources.md, REPORTED.
 - Openings: only portals in the export count. Doorways without a portal (corridor ends, the alcove side, the junction) are not in it, so a room with such an opening
   shows a longer RT than it will have; the table says so per room. Portals with an unknown state count as closed.
Usage:  python tools/rooms_bake.py --rooms PATH [--no-model] [--out FILE]   (default output build/rooms_baked.json)
"""
import json, math, os, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import knockgen as k

C = 343.0
FS = k.FS
# absorption at 500 Hz and 4 kHz (wiki/research/room-acoustics-sources.md section 1, REPORTED; origin of each row OPEN).
# Marks from that page: concrete_rough 4 kHz value DISPUTED between sources; plaster is the library's hard-surface average, plaster-only value OPEN; metal has no row (OPEN);
# carpet_soft is the 10 mm soft carpet row (thickness of the level's carpet unknown, OPEN); the open-doorway value 1.0 is a convention (textbook source OPEN).
ALPHA = {
    "concrete_smooth": (0.02, 0.05), "concrete_rough": (0.03, 0.07), "plaster": (0.03, 0.05), "tile": (0.01, 0.02),
    "glass": (0.03, 0.02), "wood_panel": (0.10, 0.07), "wood_floor": (0.06, 0.06), "carpet_thin": (0.08, 0.40),
    "carpet_thick": (0.62, 0.88), "carpet_soft": (0.21, 0.37), "curtain": (0.51, 0.76), "door_wood": (0.06, 0.10), "open": (1.0, 1.0),
}
AIR_4K = 4.1e-3        # energy attenuation 1/m at 4 kHz, 20 C, 50 to 70 % humidity (REPORTED, same page); 500 Hz taken as 0 (OPEN)
DEFAULT_SHELL = dict(floor="concrete_smooth", wall="concrete_rough", ceiling="plaster")      # PLACEHOLDER until stage 4

# delay classes: comb delays in words at 44,100 Hz, all-pass delays, predelay words. A room maps to the nearest class by mean free path; rooms of one class differ in COEF only.
CLASSES = {
    "small":  dict(comb=[229, 271, 313, 359],     ap=[113, 79],  pre=1),
    "medium": dict(comb=[1051, 1277, 1531, 1823], ap=[225, 341], pre=1),
    "large":  dict(comb=[1559, 1873, 2237, 2699], ap=[341, 556], pre=441),
}
RT_MAX = 8.0           # s: the host model is checked up to about 6 s; longer is clamped and flagged (the coefficients themselves reach far beyond: 13 bit gain steps of 1/4096)
# DESIGN CAP, not physical: in the b3 listening test a long rear-heavy tail sat "on top of me, very long", so these rooms are baked shorter than their Eyring value.
# Only RT is capped (the 4 kHz decay keeps its ratio to the 500 Hz one); the delay class (volume based) is unchanged, and the wet send is set from the design RT,
# so the wet level follows the shorter decay instead of jumping. All other rooms are uncapped.
DESIGN_CAP = {"R01": 2.5}
R_REF = 1.5            # m, listener-to-source distance the wet send is set for (working value)
Q_SRC = 1.0            # source directivity factor for the critical distance (working value)


def eyring(V, S, a, m):
    return 0.161 * V / (-S * math.log(1.0 - min(a, 0.999)) + 4.0 * m * V)


def sabine(V, S, a, m):
    return 0.161 * V / (a * S + 4.0 * m * V)


def solve_damping(rt500, rt4k, D):
    """comb loop gain g at DC from RT 500 Hz (with the model's RT_TRIM), pass gain at 4 kHz g * (1 - d) / |1 - d e^-jw|; find d that gives RT 4 kHz."""
    g = 10 ** (-3.0 * D / (FS * rt500 * k.RT_TRIM))
    lg = math.log(g)
    ratio = max(rt4k / rt500, 0.02)
    if ratio >= 1.0:
        return 0.05
    target = lg * (1.0 / ratio - 1.0)            # ln H(d) wanted, negative
    w = 2 * math.pi * 4000.0 / FS
    lo, hi = 0.0, 0.92
    for _ in range(60):
        d = (lo + hi) / 2
        h = (1 - d) / math.sqrt(1 - 2 * d * math.cos(w) + d * d)
        if math.log(h) > target:
            lo = d
        else:
            hi = d
    return max(0.05, min(0.9, (lo + hi) / 2))


def model_rt_and_wet(p):
    """host-model RT60 (the run_checks method) and wet energy of an impulse of unit amplitude into the feed at send step 15, relative to its dry energy at C."""
    coef, madrs, _ = k.preset_data(p)
    d = k.Dsp(k.program(), coef, madrs)
    n = int(FS * min(8.0, p["rt"] * 1.3 + 0.3))
    env = []
    ew = 0.0
    amp = 31000
    for i in range(n):
        if i == 0:
            d.mixs[k.BUS_FEED] = amp << 4
        d.sample()
        env.append(d.ef[1])
        ew += d.ef[0] ** 2 + d.ef[1] ** 2
    win = int(FS * 0.025)
    e = [10 * math.log10(sum(v * v for v in env[j:j + win]) / win + 1e-9) for j in range(0, n - win, win)]
    top = max(e)
    pts = [(j * win / FS, v - top) for j, v in enumerate(e) if -30 < v - top < -4 and j * win / FS > 0.02 and v > 0]
    rt = None
    if len(pts) > 3:
        mx = sum(x for x, _ in pts) / len(pts); my = sum(y for _, y in pts) / len(pts)
        sl = sum((x - mx) * (y - my) for x, y in pts) / max(1e-9, sum((x - mx) ** 2 for x, _ in pts))
        rt = -60.0 / sl if sl < 0 else None
    return rt, ew / float(amp * amp)          # dry at C: both channels 0.707 A, energy A^2


def bake(rooms, portals, model):
    by_room = {}
    for pt in portals:
        for r in (pt["room_a"], pt["room_b"]):
            by_room.setdefault(r, []).append(pt)
    out = []
    for room in rooms:
        rid, V = room["id"], room["volume_m3"]
        mats = dict(DEFAULT_SHELL)
        mats.update(room.get("materials", {}))
        placeholder = "materials" not in room
        flags = list(room.get("flags", []))
        if placeholder:
            flags.append("materials PLACEHOLDER")
        areas = dict(floor=room["floor_area_m2"], wall=room["wall_area_m2"], ceiling=room["ceiling_area_m2"])
        surf = [(areas[s], ALPHA[mats[s]]) for s in ("floor", "wall", "ceiling")]
        open_a = 0.0
        door_a = 0.0
        for pt in by_room.get(rid, []):
            if pt.get("transom_area_m2"):
                surf.append((pt["transom_area_m2"], ALPHA[mats["wall"]]))
            if pt["door_state"] == "open":
                open_a += pt["opening_area_m2"]
            else:
                door_a += pt["opening_area_m2"]
        if open_a:
            surf.append((open_a, ALPHA["open"]))
        if door_a:
            surf.append((door_a, ALPHA["door_wood"]))
        S = sum(a for a, _ in surf)
        if areas["wall"] <= 0 or S <= 0:
            out.append(dict(id=rid, name=room["name"], skip="no walls: an open space, no reverb room of its own"))
            continue
        a5 = sum(a * al[0] for a, al in surf) / S
        a4 = sum(a * al[1] for a, al in surf) / S
        rt5 = eyring(V, S, a5, 0.0)
        rt5_raw = rt5
        if rt5 > RT_MAX:
            rt5 = RT_MAX
            flags.append("RT CLAMPED from %.1f s to %.1f s" % (rt5_raw, RT_MAX))
        rt4 = eyring(V, S, a4, AIR_4K)
        sab5 = sabine(V, S, a5, 0.0)
        L = 4.0 * V / S
        words = FS * L / C
        cls = min(CLASSES, key=lambda c: abs(sum(CLASSES[c]["comb"]) / 4.0 - words))
        cl = CLASSES[cls]
        Dm = sum(cl["comb"]) / 4.0
        rt_phys = rt5
        rt5 = min(rt5, DESIGN_CAP.get(rid, rt5))
        if rt5 < rt_phys:
            rt4 = rt4 * rt5 / rt_phys
            flags.append("DESIGN CAP, not physical: RT %.2f s -> %.2f s" % (rt_phys, rt5))
        d = solve_damping(rt5, rt4, Dm)
        p = dict(name=rid, rt=rt5, pre=cl["pre"], comb=cl["comb"], d=d, ap=cl["ap"], tail=0.9, gin=0.9)
        dc = 0.057 * math.sqrt(Q_SRC * V / rt5)
        want_db = 10 * math.log10((R_REF / dc) ** 2)
        mrt, w15 = (None, None)
        if model:
            mrt, w15 = model_rt_and_wet(p)
        else:
            w15 = None
        send = None
        if w15:
            w15_db = 10 * math.log10(w15)
            raw = 15 - int(round((w15_db - want_db) / 3.0))
            send = max(1, min(15, raw))
            if raw > 15:
                flags.append("send at the limit (15): the physical wet level needs %d steps more, so this room is drier than its geometry says" % (raw - 15))
        if a5 > 0.2:
            flags.append("mean absorption above 0.2: Eyring only, small-room doubt")
        if by_room.get(rid) is None:
            flags.append("no portal in the export: closed box, RT is an upper bound")
        else:
            flags.append("other doorways may be missing from the export: RT is an upper bound")
        if mrt and abs(mrt - rt5) / rt5 > 0.15:
            flags.append("MODEL %.2f s vs Eyring %.2f s: more than 15 %%" % (mrt, rt5))
        coef, madrs, wordsused = k.preset_data(p)
        out.append(dict(id=rid, name=room["name"], type=room["type"], V=V, S=round(S, 1), a500=round(a5, 3), a4k=round(a4, 3),
                        rt500_eyring=round(rt_phys, 2), rt_design=round(rt5, 2), rt500_sabine=round(sab5, 2), rt4k=round(rt4, 2), damping=round(d, 3), cls=cls,
                        free_path_m=round(L, 2), crit_dist_m=round(dc, 2), want_wet_dry_db=round(want_db, 1), send=send,
                        model_rt=(round(mrt, 2) if mrt else None), flags=flags, coef=coef, madrs=madrs, ring_words=wordsused))
    return out


# Level export v2 (Blender export, "adjacency" key): materials by acoustic tag per room, openings as floor-edge widths.
TAG_FLOOR = dict(concrete="concrete_smooth", plaster="plaster", wood="wood_floor", carpet="carpet_soft", tile="tile", metal="concrete_smooth")
TAG_WALL = dict(concrete="concrete_rough", plaster="plaster", wood="wood_panel", carpet="carpet_soft", tile="tile", metal="concrete_smooth")


# A door portal's open area: True = width x the door leaf's top (doors[] part 'leaf', bounds_max z), the mesh hole above it is a fixed transom (ASSUMPTION, level author's,
# to be confirmed); False = the full mesh hole (opening_area_m2). Table value, not a constant of the room.
DOOR_OPEN_TO_LEAF = True


def load_v2(d):
    """rooms with materials {floor, wall, ceiling}, and portals. floor tag = dominant floor face tag by area; wall tag = dominant wall segment tag by area;
    ceiling = the floor tag (stage 4 describes floor and ceiling as one material per room; ASSUMPTION). Open floor connections become open portals,
    area = floor-edge width x the lower room height. Door portals come from the portals list (exact areas). carpet has no thickness in the export: carpet_soft (OPEN)."""
    rooms, flags = [], {}
    ht = {r["id"]: r["bounds_max"][2] - r["bounds_min"][2] for r in d["rooms"]}
    for r in d["rooms"]:
        fl, wl = {}, {}
        for f in d["floor_faces"]:
            if f["room"] == r["id"]:
                fl[f["tag"]] = fl.get(f["tag"], 0.0) + f["area"]
        for w in d["walls_2d"]:
            if w["room"] == r["id"]:
                ln = math.hypot(w["p1"][0] - w["p0"][0], w["p1"][1] - w["p0"][1]) * (w["z1"] - w["z0"])
                wl[w["tag"]] = wl.get(w["tag"], 0.0) + ln
        ft = max(fl, key=fl.get) if fl else "concrete"
        wt = max(wl, key=wl.get) if wl else ft
        rflags = ["ceiling = floor tag (ASSUMPTION: the export has no ceiling tag)"]
        if any(f["room"] == r["id"] and f["tag"] == "metal" for f in d["floor_faces"]) or any(w["room"] == r["id"] and w["tag"] == "metal" for w in d["walls_2d"]):
            rflags.append("metal: stand-in (concrete values), OPEN: no metal row in the absorption table")
        if "carpet" in (ft, wt):
            rflags.append("carpet: thickness unknown, soft 10 mm row used (OPEN)")
        if any(a["kind"] == "open_floor_connection" and r["id"] in a["rooms"] for a in d["adjacency"]):
            rflags.append("open-connection area = floor edge x lower room height (ESTIMATE)")
        vol, ceil_a, ceil_m = r["volume_m3"], r["area_m2"]["ceiling"], TAG_FLOOR[ft]
        if r.get("open_top"):                                          # open top from the export: its open area and its volume closed by the top plane
            ceil_a, ceil_m = r["open_top_area_m2"], "open"
            rflags.append("open top: ceiling = open (alpha 1.0), %.1f m2, volume %.1f m3 closed by the export's top plane" % (ceil_a, vol))
        elif ceil_a <= 0.0 and r["area_m2"]["wall"] > 0.0:            # an older export with no open_top field: the sky is an opening the size of the floor
            ceil_a, ceil_m = r["area_m2"]["floor"], "open"
            top = {}                                                   # a virtual lid at the wall tops: per plan segment, its highest z (rows are stacked in z bands)
            for w in d["walls_2d"]:
                if w["room"] == r["id"]:
                    key = tuple(sorted((tuple(round(v, 3) for v in w["p0"][:2]), tuple(round(v, 3) for v in w["p1"][:2]))))
                    top[key] = max(top.get(key, 0.0), w["z1"])
            run = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in top)
            if vol <= 0.0 and run > 0.0:                               # an open mesh has no volume: floor area x length-weighted wall top
                vol = r["area_m2"]["floor"] * sum(math.hypot(b[0] - a[0], b[1] - a[1]) * z for (a, b), z in top.items()) / run
            rflags.append("open top: ceiling = open (alpha 1.0) over the floor area %.1f m2, volume %.1f m3 = floor x mean wall top, a virtual lid (ESTIMATE)" % (ceil_a, vol))
        rr = dict(id=r["id"], flags=rflags, name=r["name"], type=r["type"], volume_m3=vol, floor_area_m2=r["area_m2"]["floor"],
                  wall_area_m2=r["area_m2"]["wall"], ceiling_area_m2=ceil_a,
                  materials=dict(floor=TAG_FLOOR[ft], wall=TAG_WALL[wt], ceiling=ceil_m))
        rooms.append(rr)
    leaf_top = {x["portal_id"]: x["bounds_max"][2] for x in d.get("doors", []) if x.get("part") == "leaf"}
    portals = []
    for p in d["portals"]:
        area = p["opening_area_m2"]                              # the hole in the mesh: full height
        transom = 0.0
        if DOOR_OPEN_TO_LEAF and ("open_area_m2" in p or p["id"] in leaf_top):
            # v3 export carries open_area_m2 (one source of truth); v2: width x the leaf top from doors[]
            area = p["open_area_m2"] if "open_area_m2" in p else p["width"] * (min(leaf_top[p["id"]], p["z_range"][1]) - p["z_range"][0])
            transom = p["opening_area_m2"] - area                # the rest of the hole: no mesh wall there, counted as wall of both rooms in bake()
            for rr in rooms:
                if rr["id"] in (p["room_a"], p["room_b"]):
                    rr["flags"].append("door %d open area %.1f m2, transom %.1f m2 as wall (ASSUMPTION: fixed transom above the leaf; full-height opening would be %.1f m2)" % (p["id"], area, transom, p["opening_area_m2"]))
        portals.append(dict(room_a=p["room_a"], room_b=p["room_b"], door_state=p["door_state"], opening_area_m2=area, transom_area_m2=transom))
    for a in d["adjacency"]:
        if a["kind"] == "open_floor_connection":
            h = min(ht[a["rooms"][0]], ht[a["rooms"][1]])
            portals.append(dict(room_a=a["rooms"][0], room_b=a["rooms"][1], door_state="open", opening_area_m2=a["floor_edge_length_m"] * h))
    return rooms, portals


def main():
    if "--rooms" not in sys.argv:
        print(__doc__)
        return
    path = sys.argv[sys.argv.index("--rooms") + 1]
    data = json.load(open(path, encoding="utf-8"))
    if "adjacency" in data:
        rooms, portals = load_v2(data)
    else:
        rooms, portals = data["rooms"], data.get("portals", [])
    res = bake(rooms, portals, "--no-model" not in sys.argv)
    print("%-4s %-12s %7s %6s %5s %5s | %6s %6s %6s | %5s %-6s %5s %5s %5s %6s" % ("id", "name", "V m3", "S m2", "a500", "a4k", "Eyr500", "Design", "Eyr4k", "d", "class", "L m", "dc m", "send", "model"))
    for r in res:
        if "skip" in r:
            print("%-4s %-12s skipped: %s" % (r["id"], r["name"], r["skip"]))
            continue
        print("%-4s %-12s %7.0f %6.0f %5.2f %5.2f | %6.2f %6.2f %6.2f | %5.2f %-6s %5.1f %5.1f %5s %6s" % (
            r["id"], r["name"], r["V"], r["S"], r["a500"], r["a4k"], r["rt500_eyring"], r["rt_design"], r["rt4k"], r["damping"], r["cls"],
            r["free_path_m"], r["crit_dist_m"], r["send"] if r["send"] else "-", ("%.2f" % r["model_rt"]) if r["model_rt"] else "-"))
    print("\nflags:")
    for r in res:
        for f in r.get("flags", []) if "skip" not in r else []:
            print("  %s: %s" % (r["id"], f))
    out = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else os.path.join(here, "..", "build", "rooms_baked.json")
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        json.dump(dict(note="baked by tools/rooms_bake.py; see each room's flags for assumptions", rooms=res), f, indent=1)
    print("\nwrote %s" % ("build/rooms_baked.json" if "--out" not in sys.argv else "the --out file"))


if __name__ == "__main__":
    main()
