# Exporter: level rooms for the runtime and the acoustics bake.
#   blender -b <level_stage5_...>.blend --python export_level_rooms.py -- <output.json>
# READ-ONLY on the .blend (bmesh copies, nothing saved). Deterministic: no timestamps, no absolute paths in the output, sorted keys, 4-decimal rounding.
# Room cut = plan-box heuristic (room_of), floor/wall/ceiling class by normal, ceilings assigned to a room by ray down to the floor (same as stage 4).
# Output keys: meta, materials, rooms[] (bounds, floor_heights, volume, areas, open_top + open_top_area_m2 + open_top_plane [a, b, c] of z = a x + b y + c,
#   mesh = flat-colour panels), floor_faces[] (footstep tags),
#   walls_2d[] (collision segments), portals[], doors[], adjacency[], lights[].
import bpy, bmesh, json, math, os, sys
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
assert len(argv) == 1, "usage: ... -- <output.json>"
OUT = argv[0]
R4 = lambda x: round(float(x), 4)

NAMES = {"R01": ("hall", "hall"), "R02": ("room W", "room"), "R03": ("room E", "room"), "R04": ("alcove", "alcove"), "R05": ("closet", "closet"),
         "J06": ("junction", "corridor"), "C07": ("corridor N", "corridor"), "C08": ("corridor S", "corridor"),
         "C09": ("corridor W", "corridor"), "C10": ("corridor E", "corridor")}
def room_of(x, y):
    if y >= 19 and abs(x) <= 10: return "R01"
    if x <= -13 and y >= 1: return "R02"
    if x >= 13 and y >= -1: return "R03"
    if -3 <= x <= -1 and -11 <= y <= -7: return "R04"
    if 1 <= x <= 3 and -17 <= y <= -13: return "R05"
    if abs(x) <= 1 and abs(y) <= 1: return "J06"
    if abs(x) <= 1 and y > 1: return "C07"
    if abs(x) <= 1 and y < -1: return "C08"
    if x < -1 and abs(y) <= 1: return "C09"
    if x > 1 and abs(y) <= 1: return "C10"
    return "??"

lv = [o for o in bpy.data.objects if o.type == "MESH" and o.name not in ("PORTALS", "DOORS")][0]
assert lv.mode == "OBJECT"
me = lv.data
mats = [{"name": m.name, "rgb": [int(x) for x in m.get("rgb", [128, 128, 128])], "acoustic": m.get("acoustic", "plaster")} for m in me.materials]
bm = bmesh.new(); bm.from_mesh(me); bm.transform(lv.matrix_world); bm.normal_update()
tree = BVHTree.FromBMesh(bm)

def cls_room(f):
    c = f.calc_center_median(); n = f.normal
    if n.z > 0.7: return "floor", room_of(c.x, c.y)
    if n.z < -0.7:
        votes = {}
        for p in [c] + [v.co.copy() for v in f.verts][:4]:
            hit = tree.ray_cast(p - Vector((0, 0, 0.02)), Vector((0, 0, -1)))
            if hit[0] is not None:
                k = room_of(hit[0].x, hit[0].y); votes[k] = votes.get(k, 0) + 1
        return "ceiling", (max(sorted(votes), key=votes.get) if votes else room_of(c.x, c.y))
    return "wall", room_of(c.x, c.y)

rooms = {k: dict(id=k, name=NAMES[k][0], type=NAMES[k][1], bounds=None, floor_heights=set(), area=dict(floor=0.0, wall=0.0, ceiling=0.0), volume=0.0,
                 verts=[], cols=[], faces=[], open=[], raw=[]) for k in NAMES}
floor_faces, walls, edge_room = [], [], {}
for f in bm.faces:
    cl, k = cls_room(f)
    assert k != "??"
    r = rooms[k]; a = f.calc_area(); r["area"][cl] += a
    mat = mats[f.material_index]; col = mat["rgb"]
    r["raw"].append((cl, [[R4(v.co.x), R4(v.co.y), R4(v.co.z)] for v in f.verts], f.material_index, col))
    c = f.calc_center_median()
    if cl == "floor":
        r["floor_heights"].add(R4(c.z))
        hit = tree.ray_cast(c + Vector((0, 0, 0.01)), Vector((0, 0, 1)))
        h = (hit[0].z - c.z) if hit[0] is not None else None
        if h is not None: r["volume"] += a * h
        else: r["open"].append((c.x, c.y, c.z, a))
        floor_faces.append({"room": k, "center": [R4(c.x), R4(c.y), R4(c.z)], "area": R4(a), "mat": mat["name"], "tag": mat["acoustic"]})
        for e in f.edges:
            if len(e.link_faces) == 2:
                g = e.link_faces[0] if e.link_faces[1] is f else e.link_faces[1]
                if g.normal.z > 0.7 and f.index < g.index:      # each shared edge once
                    k2 = room_of(*(lambda cc: (cc.x, cc.y))(g.calc_center_median()))
                    if k2 != k and k2 != "??":
                        p0, p1 = e.verts[0].co, e.verts[1].co
                        edge_room.setdefault(tuple(sorted((k, k2))), []).append([[R4(p0.x), R4(p0.y)], [R4(p1.x), R4(p1.y)]])
    if cl == "wall":
        zs = [v.co.z for v in f.verts]; low = [v for v in f.verts if v.co.z <= min(zs) + 1e-4]
        if len(low) >= 2:
            walls.append({"room": k, "p0": [R4(low[0].co.x), R4(low[0].co.y)], "p1": [R4(low[1].co.x), R4(low[1].co.y)], "z0": R4(min(zs)), "z1": R4(max(zs)), "tag": mat["acoustic"]})
    for v in f.verts:
        b = r["bounds"] or [[1e9] * 3, [-1e9] * 3]
        b[0] = [min(b[0][i], v.co[i]) for i in range(3)]; b[1] = [max(b[1][i], v.co[i]) for i in range(3)]; r["bounds"] = b
# A room with no ceiling over part of its floor gets a virtual lid there: the plane z = a x + b y + c fitted (least squares) through the free rim of its
# walls (boundary edges above the floor). The lid closes the volume and is reported as the open area; it is not in the mesh.
for k in sorted(rooms):
    r = rooms[k]; r["lid"] = None; r["lid_area"] = 0.0
    if not r["open"]: continue
    zf = min(r["floor_heights"])
    rim = sorted({(R4(v.co.x), R4(v.co.y), R4(v.co.z)) for e in bm.edges if len(e.link_faces) == 1 for v in e.verts
                  if room_of(v.co.x, v.co.y) == k and v.co.z > zf + 0.5})
    assert len(rim) >= 3, (k, len(rim))
    sol = np.linalg.lstsq(np.array([[x, y, 1.0] for x, y, z in rim]), np.array([z for x, y, z in rim]), rcond=None)[0]
    a_, b_, c_ = (float(s) for s in sol)
    for x, y, z, area in r["open"]:
        h = a_ * x + b_ * y + c_ - z
        assert h > 0, (k, x, y, h)
        r["volume"] += area * h; r["lid_area"] += area * math.sqrt(1.0 + a_ * a_ + b_ * b_)
    r["lid"] = [R4(a_), R4(b_), R4(c_)]
# Stable order, so two exports compare index by index: a room's faces by class, then by their sorted corners (a face keeps its own corner order);
# the floor and wall rows by their content. Blender's face order shifts whenever the mesh upstream changes.
floor_faces.sort(key=lambda x: json.dumps(x, sort_keys=True)); walls.sort(key=lambda x: json.dumps(x, sort_keys=True))
out_rooms = []
for k in sorted(rooms):
    r = rooms[k]
    for cl, corners, mi, col in sorted(r["raw"], key=lambda x: (x[0], sorted(x[1]), x[2])):
        r["faces"].append({"v": len(r["verts"]), "n": len(corners), "mat": mi, "class": cl})
        r["verts"] += corners; r["cols"] += [col] * len(corners)
    out_rooms.append({"id": k, "name": r["name"], "type": r["type"], "bounds_min": [R4(x) for x in r["bounds"][0]], "bounds_max": [R4(x) for x in r["bounds"][1]],
                      "floor_heights": sorted(r["floor_heights"]), "volume_m3": R4(r["volume"]),
                      "open_top": r["lid"] is not None, "open_top_area_m2": R4(r["lid_area"]), "open_top_plane": r["lid"],
                      "area_m2": {a: R4(b) for a, b in r["area"].items()},
                      "mesh": {"vertices": r["verts"], "colors": r["cols"], "faces": r["faces"]}})

# portals / doors
po = bpy.data.objects.get("PORTALS"); do = bpy.data.objects.get("DOORS")
portals = json.loads(po["portal_table"]) if po and "portal_table" in po else []
out_portals = []
for p in portals:
    w = p["hi"] - p["lo"]; h = p["z1"] - p["z0"]
    out_portals.append({"id": p["id"], "room_a": p["room_a"], "room_b": p["room_b"], "door_state": "open" if p["state"] == 0 else "closed",
                        "plane_axis": p["axis"], "plane_coord": p["c"], "range": [p["lo"], p["hi"]], "z_range": [p["z0"], p["z1"]],
                        "width": R4(w), "height": R4(h), "opening_area_m2": R4(w * h), "normal_into": p["room_a"]})
doors = []
if do:
    dm = do.data
    for i, P in enumerate(portals):
        for part, cube in (("leaf", 2 * i), ("transom", 2 * i + 1)):
            if cube * 6 >= len(dm.polygons): continue
            vs = {v for poly in list(dm.polygons)[cube * 6:cube * 6 + 6] for v in poly.vertices}
            co = [do.matrix_world @ dm.vertices[v].co for v in vs]
            doors.append({"portal_id": P["id"], "part": part, "bounds_min": [R4(min(c[a] for c in co)) for a in range(3)], "bounds_max": [R4(max(c[a] for c in co)) for a in range(3)]})
# passable opening per portal = hole below the fixed transom (top of the leaf box); no leaf box -> the whole hole
for p in out_portals:
    leaf = [d for d in doors if d["portal_id"] == p["id"] and d["part"] == "leaf"]
    top = leaf[0]["bounds_max"][2] if leaf else p["z_range"][1]
    p["open_z_range"] = [p["z_range"][0], R4(top)]
    p["open_area_m2"] = R4(p["width"] * (top - p["z_range"][0]))
    p["open_note"] = "ASSUMPTION: transom above the leaf is not confirmed by the owner; if removed, open = z_range / opening_area_m2" if leaf else "no door: open = whole hole"

# adjacency: open floor-connected pairs + door portals
adj = []
door_pairs = {tuple(sorted((p["room_a"], p["room_b"]))): p["id"] for p in portals}
for pair in sorted(set(edge_room) | set(door_pairs)):
    segs = edge_room.get(pair, [])
    length = sum(math.hypot(s[1][0] - s[0][0], s[1][1] - s[0][1]) for s in segs)
    adj.append({"rooms": list(pair), "kind": "door_portal" if pair in door_pairs else "open_floor_connection",
                "portal_id": door_pairs.get(pair), "floor_edge_length_m": R4(length), "floor_edges": segs})
lights = [{"name": o.name, "type": o.data.type, "position": [R4(x) for x in o.matrix_world.translation], "energy": R4(o.data.energy), "color": [R4(x) for x in o.data.color]}
          for o in bpy.data.objects if o.type == "LIGHT"]
res = {"meta": {"units": "metre", "up": "z", "source": os.path.basename(bpy.data.filepath), "faces": len(bm.faces), "rooms": len(out_rooms),
                "room_cut": "plan-box heuristic, confirm with owner; R02/R03 portals pending", "note": "ESTIMATE; vertex colour = material tone, light not baked"},
       "materials": mats, "rooms": out_rooms, "floor_faces": floor_faces, "walls_2d": walls, "portals": out_portals, "doors": doors, "adjacency": adj, "lights": lights}
with open(OUT, "w", encoding="utf-8") as fh:
    json.dump(res, fh, sort_keys=True, separators=(",", ":"))
print("EXPORT DONE", OUT, len(floor_faces), len(walls), len(adj))
