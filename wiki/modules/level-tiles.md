---
title: Level detail tiles and the per-panel wall detail (level_tiles)
tags: [module, walk-demo, graphics, pvr, tool]
updated: 2026-12-04
sources: [tools/level_tiles.py; tools/level_bake.py (UV rule); host mock renders with the tool's own tiles]
---
# Level detail tiles and the per-panel wall detail (level_tiles)

**What you will learn:** which tiles the walk level uses, how wear, run marks and repairs are placed without a visible repeat, what it costs, and the numbers behind each mark.
**For:** anyone baking the level, packing its textures, or changing how worn the walls look.

`tools/level_tiles.py` makes every level texture from numbers: nine grey 64 x 64 colour tiles and six height tiles (the sixth, height_tile, gives the small tiles of room E grout grooves for the flash relief). A tile multiplies the baked vertex colour, so tone and light stay the bake's and a tile only adds surface. Run `python tools/level_tiles.py <out dir>`; the output is build output and is the same bytes on every run.

## The tiles

| File | What it shows | Repeat |
|---|---|---|
| `tile_wall.pgm` | cast concrete panel: soft mottle, a joint on the tile's edges, four tie holes | 2 m |
| `tile_floor.pgm` | floor slab: mottle, sawn joints on the edges | 2 m |
| `tile_tile.pgm` | 0.3 m tiles with grout | 0.6 m |
| `height_wall.pgm` | the wall panel's height for the muzzle-flash relief: chamfered joint (4 texels, 12 cm, either side), dished tie holes (3 texels radius) | 2 m |
| `tile_wall_base.pgm` | the wall tile with a wear band along the bottom | 2 m |
| `tile_wall_streak.pgm` | the wall tile with three run marks from the top edge | 2 m |
| `tile_wall_repair.pgm` | the base tile with a plaster repair | 2 m |
| `tile_wall_repair_b.pgm` | the base tile with a second repair: another size, another height, the lip on the other side | 2 m |
| `tile_floor_lane.pgm` | the floor tile with a worn lane on its u edge | 2 m |

Row 0 of a file is v = 0 (the bottom of a wall panel), column 0 is u = 0.

## Detail without a repeat

The wall tile repeats every 2 m along the wall and up it. A wear band drawn into that tile would show again at 2 m height, and a repair would show on every panel. The level's walls are already cut into 2 m panels, one face each, so the bake gives each panel its own tile:

| Mark | How it is placed | Numbers |
|---|---|---|
| Base wear band | every panel that stands on the floor takes `tile_wall_base` | 36 cm high, up to 7 % darker, soft over its top 12 cm |
| Run marks | one upper panel in three takes `tile_wall_streak` | three marks, up to 11 %, 7.7 % and 10 % darker at the top, gone 0.6 m above the panel's foot |
| Plaster repair | one floor panel in eight takes a repair tile (about one in 16 m of wall), either of two shapes | `tile_wall_repair`: 0.6 x 0.42 m, 1.3 to 1.7 m up, lip on the lower and left sides. `tile_wall_repair_b`: 0.42 x 0.51 m, 1.0 to 1.5 m up, lip on the lower and right sides. Both 5 % lighter, lip 8 % darker, the top corner away from the lip notched |
| Floor lane | corridor floors take `tile_floor_lane`, u across the corridor | 0.5 m wide on the corridor's centre line, up to 6 % darker |
| Hall stain | the two top-centre panels of the hall's far wall take `tile_wall_streak`, and their top corners are baked 7 % darker | vertex colour and an existing tile: no texture of its own |
| Door jamb, threshold | flat untextured quads 10 cm wide, 1 cm off the surface, 8 % darker than the wall or floor | jambs at the 4 m openings only; a threshold at every opening |

`panel_tile(axis, plane, cu, cv)` in the tool is the rule: it hashes the panel's place and returns the tile name, so the bake and any preview agree. Measured over 5,616 panel places (2,808 on the floor row) the rule gives 12.1 % repairs on the floor row (129 of the first shape, 210 of the second) and 33 % streak panels above.

## Relief of the detail tiles

Four detail tiles have a height tile of their own, so their marks stand out in the muzzle flash. `tile_wall_streak` has none: a run mark is a stain and takes `height_wall.pgm`.

| File | What the relief is | Dial in the tool | Value |
|---|---|---|---|
| `height_wall_base.pgm` | the wall's joint and tie holes, and a worn, pitted foot that rises back to the face over 8 rows | `H_WEAR_DEPTH`, `H_WEAR_PIT`, `H_WEAR_FADE` | 0.21 and 0.14 of the joint's depth, 8 rows |
| `height_wall_repair.pgm`, `height_wall_repair_b.pgm` | the patch standing out of the wall with a rounded edge 3 texels wide | `H_PATCH_PROUD`, `H_PATCH_BEVEL` | 0.10, 3 |
| `height_floor_lane.pgm` | sawn joints on the tile's edges (3 texels of slope) and the lane as a very shallow hollow | `H_LANE_DEPTH`, `H_FLOOR_CHAMFER` | 0.08, 3 |

A height of 255 is the plain face. A repair cannot rise above 255, so in the two repair tiles the face is written lower by `H_PATCH_PROUD` and the patch returns to 255. The 4 texels along every edge of a repair tile (`H_RIM`) are left exactly as in `height_wall_base.pgm`, and the face sinks over the next 6 (`H_RIM_FALL`): every wall height tile has the same rim, so two panels with different tiles meet without a step in the relief. A panel lowered right up to its edge has a shallower joint slope than its neighbour and shows a step along the shared edge.

The tool holds two sets of the four depths. `RELIEF_LOUD = True` is the set in use: wear 0.30, pits 0.20, patch 0.25 (the repair face is then 191), lane 0.30. The values in the table are the quieter set, kept one line away (`RELIEF_LOUD = False`). The shapes (soft pits, rounded patch edge, joint slopes) are the same in both.

Why the quieter depths were drawn first: joints are the wall's structure and wear is quieter than structure, so every wear mark is a fraction of the joint's depth. A patch that stands 0.25 out with a hard edge reads as a metal plate in the flash; at 0.10 with a rounded edge it reads as plaster. The worn foot's pits come from two sizes of soft noise: blocks of equal depth read as a dashed line along its top. The floor lane is worn, not cut: at 0.30 it read as a groove. Relief comes from slopes, not from the level, and every tile's edge is a joint at depth 0, so a lowered panel meets its neighbours without a step.

Raising a dial makes that mark stronger in the flash; it does not change the lit look, which comes from the colour tiles alone.

## Cost

| Item | Value | Status |
|---|---|---|
| Texture memory, 5 added tiles | 5 x 8,192 B = 40,960 B (RGB565, no mip levels); all level tiles 65,536 B, plus 16,384 B of relief maps | FACT (format size) |
| TA vertex data for the tiles | 0 B: the same faces, another texture | FACT |
| Polygon headers | one more 32 B header for each added texture in view, at most 160 B | ESTIMATE |
| Jamb and threshold quads | 128 B each; about 11 in the level, at most 5 in one view (640 B) | ESTIMATE, settles when the bake emits them |
| Height tiles, 4 added | 4 x 4,096 B of source bytes; the texture memory of the relief maps made from them is the relief module's figure (16,384 B for one height tile today) | FACT for the source bytes; the maps' total settles when the loader takes them |
| Work per frame | none | FACT |
| Sound memory | 0 | FACT |

## Why these numbers

- **8 % and 11 %.** Band, lane, jambs and the repair's lip stay within 8 % of the surface tone. Run marks go to 11 %: at 8 % they could not be seen in the cool corridor light in host renders.
- **The repair says "patched" by its lip and its corner.** A rectangle that is only lighter reads as a plate on the wall, and a dark line all round reads as a drawn outline. A patch has a lip where the new plaster stands proud, so only the lower and left sides are darker; the other two sit flush. The notched corner breaks the rectangle. The patch itself stays within 5 %.
- **Two repair shapes, few repairs.** One tile puts every repair at the same height and size, so two in one view read as a stamp. The second shape differs in size, height and lip side. One floor panel in eight keeps a corridor bare. Two repairs of the same shape can still share a view; the rule makes that uncommon, not impossible.
- **Neither repair sits at switch height with a plate's shape.** The first is wide and high (1.3 to 1.7 m), the second narrow and tall (1.0 to 1.5 m).
- **No jambs at the 8 m hall opening.** A strip that tall frames nothing and reads as a line on the wall. The threshold stays: it marks the crossing on the floor.
- **Grey only.** The level has one warm accent, the hall door. No mark adds colour, and none is brighter than the plain tile's lightest texel.

## Claims

| Claim | Status | Evidence | Source |
|---|---|---|---|
| Two runs give the same bytes for all nine files | MEASURED | md5 equal over two host runs | tools/level_tiles.py |
| The four older tiles are unchanged by the added ones | MEASURED | md5 equal before and after | tools/level_tiles.py |
| Run marks and repairs are visible at 11 % | OBSERVED | host renders with the tool's tiles, three views | - |
| The marks read on a television | OPEN | settles with a capture of the corridor and the hall | - |
| The sink inside a repair panel's rim reads as part of the joint's lip, not as a second line beside the joint | OPEN | judged quiet enough on a host still; settles with a capture of a repair panel's joint at the flash | - |
| A repair in the flash reads as plaster, not as a metal plate (hard bright rim with a dark far side) | OPEN | settles with a capture of a repair at the flash; if it reads as a plate, `H_PATCH_PROUD` goes back to 0.10 and nothing else changes | - |
