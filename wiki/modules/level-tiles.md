---
title: Level detail tiles and the per-panel wall detail (level_tiles)
tags: [module, walk-demo, graphics, pvr, tool]
updated: 2026-12-04
sources: [tools/level_tiles.py; tools/level_bake.py (UV rule); host mock renders with the tool's own tiles]
---
# Level detail tiles and the per-panel wall detail (level_tiles)

**What you will learn:** which tiles the walk level uses, how wear, run marks and repairs are placed without a visible repeat, what it costs, and the numbers behind each mark.
**For:** anyone baking the level, packing its textures, or changing how worn the walls look.

`tools/level_tiles.py` makes every level texture from numbers: nine grey 64 x 64 tiles. A tile multiplies the baked vertex colour, so tone and light stay the bake's and a tile only adds surface. Run `python tools/level_tiles.py <out dir>`; the output is build output and is the same bytes on every run.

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

The detail carries no relief: `height_wall.pgm` is the same for every wall panel, so a repair or a band stays flat in the muzzle flash.

## Cost

| Item | Value | Status |
|---|---|---|
| Texture memory, 5 added tiles | 5 x 8,192 B = 40,960 B (RGB565, no mip levels); all level tiles 65,536 B, plus 16,384 B of relief maps | FACT (format size) |
| TA vertex data for the tiles | 0 B: the same faces, another texture | FACT |
| Polygon headers | one more 32 B header for each added texture in view, at most 160 B | ESTIMATE |
| Jamb and threshold quads | 128 B each; about 11 in the level, at most 5 in one view (640 B) | ESTIMATE, settles when the bake emits them |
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
