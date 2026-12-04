---
title: Puddles in the yard (wet patches, water tag)
tags: [module, walk-demo, sh4, graphics, audio, tool]
updated: 2026-12-04
sources: [tools/level_sky.py (puddle_rings, RIM_*, WET_*); tools/level_bake.py; src/demo/walk/game_ao.c; src/demo/walk/game_move.c; src/demo/walk/level_data.h]
---
# Puddles in the yard (wet patches, water tag)

**What you will learn:** where the yard's puddles come from, how the bake builds their patches, how the wet tone, the soft rim and the water step work, what they cost, and what comes next (the reflection).
**For:** anyone moving a puddle, changing the wet look, or adding the reflection layer.

Two puddles lie on the yard floor (room R03). Each is a thin patch over the floor: the floor's own tile and light under a cool, dark wet tone, so the tile joints stay visible. The tone eases from full in the middle to half strength at the outline, so the rim is one step lighter than the core and the outline itself is a soft edge against the dry tile, by design. A step inside one is a water step. The planar reflection (a mirror pass into a small texture and a translucent layer) comes later.

## Where the numbers come from

`tools/level_sky.py` owns the puddles: `puddle_rings()` gives each puddle's name, centre, depth and two rings of corners (outer, and inner at `RIM_INNER` 0.72 of the way from the centre), plus the wet tone `WET_SCALE`, `WET_TINT_SHARE`, `WET_TINT` and the rim `RIM_SHARE`. It also writes them to `sky_puddles.txt` with the reflection layer's dials. `level_bake.py` imports the module, so the bake and the text file come from the same numbers.

| Puddle | Corners | Centre | Depth | Plan |
|---|---|---|---|---|
| entry | 14 | 15.50, 0.15 | 1.00 | x 14.77 to 16.26, y -0.66 to 0.97 |
| east | 12 | 19.30, 6.60 | 0.88 | x 18.84 to 19.77, y 6.11 to 7.03 |

An outline is irregular and not convex, but every straight line from the centre leaves it once (star-shaped), so a fan of triangles from the centre fills it.

## The bake

- **Room:** a puddle belongs to the room whose plan rect holds its centre (R03 for both).
- **Patch:** `puddle_faces` makes fan triangles from the centre to the inner ring (full strength) and band quads from the inner ring to the outer (full to half strength), `PUDDLE_LIFT` 0.01 m above the floor, normal up. The floor under it stays whole: the patch is drawn over it and wins by depth.
- **Tile:** a patch face takes the material of the floor face under the puddle's centre, and `face_tex` gives it the same world-planar texture coordinates as the floor, so its joints lie exactly on the floor's.
- **Light:** a patch vertex casts no occlusion rays. It takes the colour the floor face under it drew at that spot, the blend of three of that face's corners (`lv_blend`, the same table as the panel walls' cut points; see [occlusion](game-ao.md)).
- **Not an occluder:** the patch gives no box. Boxes stay 582. The patch triangles go to the light tool with the rest of the level, but every other vertex's light parts come out the same as without them (MEASURED: all 3,889 other vertices equal in position, texture coordinates and light parts).
- **Tables:** `lv_wet_vert` (each patch vertex with its puddle and strength: 255 in the middle, 128 on the outer ring), `lv_wet` (the tone at depth 1), `lv_puddle` (room, centre, depth and the outer corners, at most `LV_PUDDLE_MAX` 16).

## At start and while walking

- **Wet tone:** after the occlusion bake and the blend, `wet_floor` in `game_ao.c` makes each patch vertex wet: colour x (1 - depth x 0.38), then depth x 45 % of the way to (25, 32, 58), and of that only the vertex's strength. The outer ring is at half strength (`RIM_SHARE` 0.50): there is no ring at 0 beyond it, so the wet tone ends at the outline at half its full step, a soft edge rather than a fade to dry, by design. The storm flash scales the patch with the floor.
- **Water step:** `gm_floor_tag` returns `LV_TAG_WATER` when the point lies in a triangle of a puddle's fan (centre, corner k, corner k + 1). The audio thread plays the splash layer on that tag (walk-audio.md).

## Checks

| Check | Result | Status |
|---|---|---|
| Patch against floor by depth, float 1/w | 182,061 overlapping pixels (eye 1.6, 1.0 and 0.5 m, patch 2 to 30 m away, pitch 0 to -0.6): the floor never wins; the patch's smallest lead is 0.63 % of 1/w (lift / eye height, the same at every distance; float steps are about 1e-7) | MEASURED (host, float32) |
| Water tag | against an even-odd crossing test of each outline on a 1 cm grid: entry 0 of 31,280 points differ, east 1 of 12,768 (a point on an edge); the old corner spot is the floor's own tag | MEASURED (host) |
| Stills | four yard views: soft rim, joints visible, no new cracks | OBSERVED (host render) |

## Cost

| Item | Value | Status |
|---|---|---|
| Vertices, faces | 4,071 vertices, 1,145 faces (the floor whole again: 3,889 and 1,093 without puddles; +182 vertices and +52 faces for the patches) | FACT (bake) |
| ELF text | 407,832 B: +3,460 B against the cut floor of the first stage (patch vertices own their corners: 182 x (16 + 6) B, blends 182 x 12 B, wet list 182 x 4 B, outlines 2 x 148 B; the cut pieces gone) | MEASURED (sh-elf-size, KOS build) |
| bss | +256 B (`lv_col` 64 more vertices) | MEASURED |
| Occlusion bake | 3,339 vertices cast rays, 3,325,504 box tests (576 fewer than the cut floor), boxes 582 | MEASURED (host) |
| TA | the patches: 182 vertices x 32 B = 5,824 B with both in view, sent as loose triangles and quads | FACT (count) |
| VRAM, sound RAM | 0 | FACT |
| CPU | 182 vertices once at start; a step: 26 triangle tests at most | FACT (code) |

## Checks on the first boot

| Check | What to look for | Status |
|---|---|---|
| Depth shimmer at range | walk the yard and look at both puddles from near (1 m) out to the far end of the yard, standing and looking low: the patch must hold steady over the floor at the 1 cm lift, no flicker or floor showing through in strips | OPEN |
| Rim | the outline reads as a soft edge, one step lighter than the core, joints visible through it | OPEN |
| Water step | a step inside either puddle plays the splash layer; a step just outside does not | OPEN |
| Storm flash | the patches lift with the floor on a strike, no seam at the outline | OPEN |

## Next

| Stage | What | Status |
|---|---|---|
| Mirror pass and layer | `sh4der_pl4nar`: 128 x 64 RGB565 target (16,384 B VRAM), yard walls, towers, far ring, own-building quads and the barrel mirrored; layer per puddle with Fresnel alpha, ripple strips 0.20 m deep across the view with every other one 1 texel aside, smear 4.0 on v (the layer dials in `sky_puddles.txt`), triangles cut at depth ratio 1.25 | OPEN |
| Patch as joined strips | about 2.8 KB TA instead of 5.8 KB, if the yard's TA gets tight | OPEN |
| Boot | the patches and the splash step on hardware | OPEN |

## See also

- [Night sky and skyline](level-sky.md)
- [Occlusion baked at start](game-ao.md)
- [Walk audio](walk-audio.md)
- [Storm over the yard](game-storm.md)
