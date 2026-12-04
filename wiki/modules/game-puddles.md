---
title: Puddles in the yard (wet floor, water tag)
tags: [module, walk-demo, sh4, graphics, audio, tool]
updated: 2026-12-04
sources: [tools/level_sky.py (PUDDLES, WET_*); tools/level_bake.py; src/demo/walk/game_ao.c; src/demo/walk/game_move.c; src/demo/walk/level_data.h]
---
# Puddles in the yard (wet floor, water tag)

**What you will learn:** where the yard's puddles come from, how the bake cuts the floor for them, how the wet tone and the water step work, what they cost, and what comes next (the reflection).
**For:** anyone moving a puddle, changing the wet look, or adding the reflection layer.

Three puddles lie on the yard floor (room R03). This first stage draws each as a dark, cool wet patch and makes a step inside it a water step. The planar reflection (a mirror pass into a small texture and a translucent layer) comes later, after the sky backdrop is drawn.

## Where the numbers come from

`tools/level_sky.py` owns the puddles: `PUDDLES` (name and convex outline, anticlockwise from above, metres, on the floor z = 0) and the wet tone `WET_SCALE`, `WET_TINT_SHARE`, `WET_TINT`. It also writes them to `sky_puddles.txt` with the reflection layer's dials. `level_bake.py` imports the module, so the bake and the text file come from the same numbers.

| Puddle | Corners | Plan |
|---|---|---|
| entry | 6 | x 14.5 to 16.5, y -0.6 to 0.9 |
| east | 8 | x 18.4 to 20.0, y 5.6 to 7.4 |
| corner | 7 | x 18.4 to 20.3, y -1.0 to 0.5 |

## The bake

- **Room:** a puddle belongs to the room whose plan rect holds its middle (R03 for all three).
- **Cut:** each floor face (normal up, at z 0) of that room is cut by each outline it meets, one half-plane clip per outline edge (`puddle_cut`): the part outside an edge is a dry piece, what is left after every edge is the wet piece. A face the outline misses stays whole; a face wholly inside is wet whole. Pieces go to 3 or 4 corners (`fan_quads`). Export v5c: 6 floor faces into 39 pieces.
- **Smooth floor:** a new corner of a cut floor face is a cut point, as on the panel walls: it casts no occlusion rays and takes the whole face's blend (`lv_blend`, see [occlusion](game-ao.md)). The dry floor keeps its old shade: new dry points against the old fill max 2.3 a channel, mean 0.74 (MEASURED, host).
- **Occluders:** a cut floor face gives its whole face as the occluder, once, not its pieces; slanted cuts would only add stepped boxes. Boxes stay 582.
- **Tables:** `lv_wet_vert` (the wet pieces' vertices, 43), `lv_wet` (the tone), `lv_puddle` (the outlines, at most `LV_PUDDLE_MAX` 8 corners, with their room).

## At start and while walking

- **Wet tone:** after the occlusion bake and the cut-point blend, `wet_floor` in `game_ao.c` sets each wet vertex to its colour x 0.62, then 45 % of the way to (25, 32, 58). The patch keeps the baked light under it, and the storm flash scales it with the floor.
- **Water step:** `gm_floor_tag` returns `LV_TAG_WATER` when the point lies inside an outline of its room (every edge's cross product 0 or more). The audio thread already plays the splash layer on that tag (walk-audio.md). Host check: the three puddle middles give tag 6; points 5 cm outside an outline and the open yard give the floor's own tag.

## Cost

| Item | Value | Status |
|---|---|---|
| Vertices, faces | +118 vertices (3,889 to 4,007), +33 faces (1,093 to 1,126) | FACT (bake) |
| ELF text | +5,516 B: level_data.o +4,970 (vertices 1,888, vertex lights 708, faces 660, cut-point blends 116 x 12 = 1,392, wet list 88, outlines 3 x 72 = 216, tone and counts), game_ao.o +316, game_move.o and alignment +230 | MEASURED (sh-elf-size, KOS build) |
| bss | +480 B (`lv_col` 118 x 4, alignment) | MEASURED |
| Occlusion bake | 3,326,080 box tests (+576), boxes 582 | MEASURED (host) |
| TA | the cut floor's extra pieces only, a yard frame up to about +2 KB | ESTIMATE |
| VRAM, sound RAM | 0 | FACT |
| CPU | 43 vertices once at start; a step: 21 edge tests at most | FACT (code) |

## Next

| Stage | What | Status |
|---|---|---|
| Sky backdrop | loader and draw of `tools/level_sky.py` output; the reflection needs it | OPEN |
| Mirror pass and layer | `sh4der_pl4nar`: 128 x 64 RGB565 target (16,384 B VRAM), yard walls, towers, far ring, own-building quads and the barrel mirrored; layer per puddle with Fresnel alpha, 0.20 m ripple strips across the view, smear 2.5 on v, triangles cut at depth ratio 1.25 | OPEN |
| Boot | the patches and the splash step on hardware | OPEN |

## See also

- [Night sky and skyline](level-sky.md)
- [Occlusion baked at start](game-ao.md)
- [Walk audio](walk-audio.md)
- [Storm over the yard](game-storm.md)
