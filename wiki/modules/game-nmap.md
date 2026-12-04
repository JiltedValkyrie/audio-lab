---
title: Muzzle-flash relief on walls and floors (game_nmap)
tags: [module, walk-demo, sh4, pvr, graphics, lighting]
updated: 2026-12-04
sources: [src/demo/walk/game_nmap.c/.h; src/demo/walk/game_view.c add_cell; src/demo/walk/game_render.c; third_party/sh4der-pvr/include/sh4der_normalmap.h; host stills and sweeps]
---
# Muzzle-flash relief on walls and floors (game_nmap)

**What you will learn:** how the wall panels, the corridor floors and the small tiles get relief when the pistol fires, how six heights share the palette, which way the maps' axes run, why the half vector is taken at every corner, how the highlight cap works, and what it costs.
**For:** anyone changing a height tile, the relief look values, or the cell drawing.

## Method

SH4DER-PVR's highlight-power-2 method with two grey terms, N.x N.z and N.y N.z. Each term has a + and a - copy (four weighted maps, half grey = 0). A lit face whose tile has a height becomes a cell: a flat level (opaque, grey), the grey maps added (translucent, ONE x ONE), then its own tile with DESTCOLOR. A flat texel stays the picture; a slope facing the half vector H of the eye and the muzzle goes up to twice it.

## Axes

- u runs along the face's texture u, v along its texture v, as `tools/level_bake.py face_tex` lays them (wall: v = z, row 0 of a tile = v 0, the bottom of a panel; floor: u = x, v = y, swapped in the lane rooms C09 and C10).
- `game_view.c face_frame_` takes the world directions of +u and +v from the texture coordinates of the face's first three vertices and snaps them to the nearest axis, so the swapped lane floors get the right frame without a table.
- `sh4der_normalmap_from_height` gives Nx = -dh/du but Ny = +dh/dv (image rows). The surface normal's v part is therefore -Ny on every face. `gn_point_weights` takes the minus sign once, as a constant.
- No per-face handedness flip. The weights are dot products of H with world axes, so a mirrored frame needs no flip. The earlier per-face `frame_flip` sign lit the +x and -x walls from opposite sides.

## Heights and palette banks

- **Six heights** in HEIGHT.BIN, `tools/level_tex.py HEIGHTS` order: wall, wall_base, wall_repair, wall_repair_b, floor_lane, tile. `TILE_HEIGHT` maps a tile to its height (wall_streak uses wall); the bake writes `lv_tex_height[]`, -1 for a tile without relief (floor, the 2 m slab). `game_render.c` refuses the maps when `lv_height_count` is not `GN_HEIGHTS`.
- **Two stored maps a height**, N.x N.z and N.y N.z as `0.5 + 0.5 x`. The - copy is the same texture read through an inverted palette bank (index i reads grey 255 - i). Against a stored - map, `round(a) + round(255 - a)` is 255 except on an exact half, so the - copy differs by at most 1 LSB (COMPUTED).
- **Four palette banks** (8-bit, 256 entries each, RGB565 like `sh4der_normalmap_grey_palette`): + , -, soft +, soft -. The soft banks keep `GN_SOFT_DARK` (0.5) of the darkening below the flat grey and leave the bright half as it is. Palette RAM, no video memory.
- **All four banks are used** (4 x 256 entries, the whole 8-bit palette RAM): no bank is left for a HUD font or any other paletted texture; one needs a bank freed first.
- **One header a height and map** (20) and **one apply header a tile with a height** (6); a frame sends only the ones its cells use.
- **Maps are built one height at a time** at load: height 4,096 + two grey maps 8,192 + the 16-bit normal map 8,192 + the decoded normals 12,288 = 32,768 B temporary, freed after the upload.

## Dials a height

`game_nmap.c gn_dial[]`: relief depth (texels), gain on `GN_GAIN`, soft (dark side through the soft banks), white (hold under white, 0 = none).

| Height | relief | gain | soft | white |
|---|---|---|---|---|
| wall, wall_base, wall_repair, wall_repair_b | 3.0 | 1.0 | 0 | 0 |
| floor_lane | 3.0 | 0.6 | 1 | 0 |
| tile | 3.0 | 1.0 | 0 | 0.85 |

- The small tile at the wall's gain, not soft: the look wants the small tiles' relief pronounced and each grout line read as a groove, lit on the side toward the flash and dark on the other. Soft halved the dark side (across one line, host, looking down: +33 on the lit side, -18 on the other), so every line read as a bright double band. Soft 0: +32 / -35.
- **White hold (tile):** a corner's sum is held so that its lit colour (baked + muzzle, brightest channel) x (1 + sum) stays under 0.85 of full white, and never over `GN_CAP`. Near the flash, where the tile is already bright, the relief fades; away from it the dial is as before. Both sides scale together, so the groove keeps its shape. Host, looking down at the worst pose: relief pixels above the flat tile and at or over 210 (0.85 x 0.97 tile white x 255): 33 without the hold, 2 with it. Wall heights have white 0: their stills are byte-identical with and without the hold (C08 and R01 views).
- The floor lane at 0.6: the sawn joints flash as a bar across the corridor at the wall's strength (look review).
- Soft on the floor: the dark side of a joint stays mid-dark. Worst case the level is `0.5 - 0.5 x 0.5 x 0.85` = 0.29, a texel at 0.58 of the picture; without it 0.075, a texel at 0.15 (COMPUTED, at the cap).
- `GN_FLOOR_FULL 1` (game_nmap.h) gives every height the wall's relief, gain and soft: one line to switch. The tile keeps its white hold (0.85) in both tables, so the lip stays under white either way.
- Each map is normalised by its own largest slope, which is the tile-edge joint (the grout line on the small tile) in all six heights, so the same gain gives the same joint strength across them.

## H at every corner

The weights come from H at each corner, not at the face centre.

- **Why:** the 4 m walls are split at the 2 m joint. With H at the face centre, the lower face (centre 1 m) and the upper face (centre 3 m) saw the muzzle on opposite sides. They took opposite map copies, so the joint lit as a symmetric groove, and coplanar faces stepped at their shared edge.
- **Now:** corners at the same place give the same bytes, so a shared edge cannot step.
- **Sign changes:** where a term changes sign inside a face, both copies are drawn. Each gets its positive part per corner, and only on the cells where that happens.

## Cap

`GN_CAP` holds the highlight at a corner: the sum of the four weights x strength there is at most `GN_CAP`, so the brightest texel is at most 1 + `GN_CAP` times the lit picture. It is applied per corner, so it cannot step at an edge either. At `GN_GAIN` 1.5 no corner reaches it; at 4.5 it acts near the muzzle.

**Not done on the walls: a cap under white** (the small tile has one, the white dial above). Near a bright wall (the hall, baked up to 205 a channel) the lit picture is close to white before the relief, so the relief highlight clips into a bright band. Holding each corner under white (the brightest baked colour of the corners on that point plus the flash) removes the band, but it also removes most of the relief there, and a floor under it brings the band back (host, hall view at (-0.25, 18.25): newly clipped pixels 18,555 at the 0.85 cap, 0 under white, 11,993 with a 0.3 floor). The look keeps the band.

## Numbers (host, MEASURED, 2026-12-04)

The sweep covers the whole level: muzzle poses every 0.25 m, 16 yaws, flash 0.02 s after the shot, 146,768 poses.

| | face-centre H (b8, gain 1.5) | corner H, gain 1.5 | corner H, gain 4.5 |
|---|---|---|---|
| Lit frames | 102,175 | 101,231 | 103,125 |
| Cells | 874,964 (max 36 a frame) | 832,805 (max 33) | 880,904 (max 36) |
| Grey passes a cell | 1.99 | 2.42 | 2.48 |
| Relief TA a lit frame, mean | 4,121 B | 4,425 B | 4,655 B |
| Relief TA a lit frame, max | 15,520 B | 14,400 B | 16,448 B |
| Most draws a frame | 144 | 132 | 150 |
| Coplanar shared corners, step over 1 LSB | worst highlight step 0.226 | 0 of 2,753,831 | 0 of 2,934,089 |

### Small tile relief (host, MEASURED, 2026-12-04)

Same sweep (146,768 poses), current level, the six heights of `tools/level_tiles.py` (loud set), dials as above. `height_tile`: full depth on the grout lines of `tile_tile` (every 0.3 m), a smooth slope 2 texels (2 cm) either side.

| | five heights | six heights (tile) |
|---|---|---|
| Lit frames | 103,573 | 126,254 |
| Cells | 1,013,404 (max 44) | 1,449,490 (max 64, dropped 0) |
| Cells on the small tile | 0 | 436,086 |
| Grey passes a cell | 2.48 | 2.43 |
| Relief TA a lit frame, mean | 5,646 B | 6,495 B |
| Relief TA a lit frame, max | 21,696 B | 28,544 B at 64 cells (x 14.00, y 7.50, yaw 3.9270, R03) |
| Most draws a frame | 184 | 245 |
| Most headers a frame | 21 | 21 |

- **Map scale (largest slope):** tile 0.481 / 0.481.
- **TA at the cap is not measured:** 28,544 B is the worst frame found, at 64 cells. The bound is the code's per-cell worst x 80 ([VRAM ledger](../hardware/ledger-vram.md), 93,216 B).
- **Soft 0 and the white hold:** cells and TA the same (max 64 cells, mean 6,494 B, max 28,544 B; grey passes 3,517,401 against 3,517,718, a few corners held to 0).
- **Before the map existed** the count was taken with the floor_lane map standing in: max 61 cells, TA max 26,592 B. The real map lights a few more corners.
- **The floor slab** (2 m, 65 faces) stays flat. With a height it adds lit frames and mean TA (8,111 B mean with a stand-in map) but not the worst frame.
- **Host still:** R03 at the worst pose, level view and looking down, flash 0.02 s, before and after: the grout lines read as grooves with a lit lip on the floor; the walls change little at this distance.

### Five heights, floor cells (host, MEASURED, 2026-12-04)

Same sweep, 8 tiles, the five heights of `tools/level_tiles.py` (loud set), dials as above.

| | walls only, gain 4.5 | five heights + floor_lane |
|---|---|---|
| Lit frames | 103,125 | 103,534 |
| Cells | 880,904 (max 36) | 933,754 (max 40, dropped 0) |
| Grey passes a cell | 2.48 | 2.49 |
| Relief TA a lit frame, mean | 4,655 B | 5,123 B |
| Relief TA a lit frame, max | 16,448 B | 19,200 B (x 12.50, y 0.00, yaw 1.5708, C10) |
| Most draws a frame | 150 | 168 |
| Most headers a frame | 6 | 21 |

- **Edge step at shared corners of coplanar cells** (level = flat + grey x map at the corner's uv, height tiles of level_tiles.py with the rim fix, in this commit): same height 1,820,979 corners, none over 1 grey. Across heights 1,177,954 corners: wall_repair against wall / wall_base 0 over 1 grey (was 22,301; rim fix in level_tiles.py, in this commit); wall_repair_b 5,929 over 1 grey, 3,177 over 4, worst 33.0. Cause: the bake, not the tile: 228 wall faces cross a 2 m panel line and take their tile from the face centre, so one panel shows two tiles. Fix (split the faces at the panel lines in tools/level_bake.py) has its own review. Open.
- **Walls cut at the panel lines** (tools/level_bake.py split_panels, 2026-12-04): a wall face over a 2 m panel line is cut there only where the panels on the two sides take different tiles; 127 faces -> 280 pieces, level 940 -> 1,093 faces, 3,257 -> 3,889 vertices; face area per room unchanged. Edge step after it: same height 2,003,545 corners, cross height 980,361, none over 1 grey (worst 0.61). Relief TA a lit frame mean 5,646 B, max 21,696 B, max 44 cells, 184 draws. Level view vertices worst 1,127 -> 1,475, strips worst 321 -> 405 (MEASURED, host).
- **ELF text of the split:** +23,304 B (371,524 -> 394,828; clean export of 32afebf against the same plus the split, MEASURED sh-elf-size). Source, level_data.o +23,112 B: vertices +632 x 16 B = 10,112, vertex lights (lv_vlit) +632 x 6 B = 3,792, faces +153 x 20 B = 3,060, occluder boxes -19 x 24 B = -456 (601 -> 582), cut-point blends (lv_blend, [occlusion](game-ao.md)) 550 x 12 B = 6,600 and its count 4; game_ao.o +292 B (the blend), game_view.o -44 B, alignment -56 B.
- **Cells by tile:** wall 472,765, wall_base 231,156, wall_streak 132,811, wall_repair 24,702, wall_repair_b 19,538, floor_lane 52,782.
- **Map scale (largest slope):** wall 0.496 / 0.496, wall_base 0.502 / 0.496, wall_repair 0.484 / 0.484, wall_repair_b 0.484 / 0.484, floor_lane 0.495 / 0.502.
- **Floor, ON / OFF:** corridor views at pitch -0.35 and -0.9 (C07-C10), the darkest floor pixel 0.78 of the picture with the soft banks, 0.71 at the wall's dial; no pixel under 0.5 in either.
- **Cell size:** 184 B (corner bytes, tex and height), 80 cells = 14,720 B.
- **CPU:** one half vector per corner instead of per face (ESTIMATE).
- **VRAM:** six heights x 2 grey maps x 4,096 B = 49,152 B (five heights: 40,960 B) (8-bit twiddled; the four palette banks are palette RAM, not VRAM). Walls only it was 4 maps, 16,384 B.
- **RAM at load:** temporary peak of the maps 32,768 B, one height at a time (walls only: 40,960 B). The tile load before it holds TILES.BIN, 65,536 B, and frees it first. Resident 0.
- **Cell cap:** `GV_NM_CELLS` 80 = the worst lit cells of a frame, 64 (six heights, walls cut at the panel lines; 146,768-pose sweep), x 1.25. Five heights: 55 (worst 44).
- **bss of the demo ELF:** 109,932 B with `GV_NM_CELLS` 55 and `GV_MAX_VERTS` 2,048 (MEASURED, sh-elf-size, KOS build 2026-12-04). The small tile's height: bss +4,768 B (cells +25 x 184 = 4,600, grey headers 4 x 32 = 128, map pointers 8, map scale 8, alignment 24), text +44 B (game_nmap.o +12, the dial row; game_render.o +24; game_view.o +16; link -8). Soft 0 and the white hold: text +152 B more (game_nmap.o +24, the white column; game_view.o +120; link +8), bss 0 (default build text 424,296 B) (MEASURED, sh-elf-size, objects against HEAD, default build 133,324 -> 138,092 B bss).
- **Draws:** a cell costs the flat level, one grey pass a map it uses (two, three or four), and the picture.
- **Joint, ON minus OFF:** measured 0-125 mm either side of the 2 m joint, 1 m from the wall, gain 1.5. Above the joint +3.9 / +3.8 grey and below it -3.7 / -4.0, on the +x / -x wall. The same side is lit on both walls: the muzzle is below the joint, so the chamfer facing down lights.
- **Strength:** corner H gives about a third of the b8 relief at gain 1.5, because the face-centre H overstated it. Gain 4.5 gives the same overall strength as b8: mean |ON - OFF| 5.3 / 4.2 against 5.0 / 3.9. At gain 4.5 the joint bands are +11.5 / -12.4 and +11.2 / -12.6 grey.

## The view frame (game_view.h)

The strips and the cells live in one `gv_frame_t`, built once a frame by `gv_build`.

- **RAM:** strip vertices 2,048 x 24 B = 49,152 B + strip lengths 1,024 B + strip textures 512 B = 50,688 B; cells 80 x 184 B = 14,720 B (COMPUTED from the types).
- **Vertex cap:** `GV_MAX_VERTS` 2,048 = the worst view of the whole level, 1,475 vertices (walls cut at the panel lines; host sweep, 293,536 views: 0.25 m, 16 yaws, pitch 0 and -0.35), x 1.25 = 1,844, rounded up to 256. Worst strips 405, under `GV_MAX_STRIPS` 512 by the same rule (506) (MEASURED on host).
- **Cap rule:** every per-frame cap is the worst measured on the whole-level host sweep x 1.25, rounded up; a change to the level or the cells re-runs the sweep and the cap follows.
- **ELF code:** about 1.5 KB (ESTIMATE).
- **CPU:** about 0.4 ms a frame with the hall in view, one FTRV a vertex (ESTIMATE).

## Checks on the first boot

| Check | What to look for | Status |
|---|---|---|
| T-junction hairline at the panel lines | a cut wall meets an uncut neighbour along a 2 m line, so a corner of one sits on the other's edge: look for a one-pixel line or sparkle along those lines, near and at a grazing angle (C07 west wall under the dip, R01 hall). Corners on another face's edge: 118 in the level, 31 before the cut (C07 17, C08 29, C09 10, C10 14, R01 30, R03 5, R05 13). Host check, MEASURED: a renderer of `game_view.c` output built with the host gcc (pixel-centre coverage, depth test, no anti-aliasing) counts a crack pixel as an undrawn pixel with drawn pixels on both sides in its row or column. 0 crack pixels at four C07 views (eye x, y, yaw, pitch in rad: 0.6, 10.2, 1.571, -0.45 at the west wall base (-1, 10, 0); 0.3, 6.5, 0.35, -0.30; 0.5, 13.5, 2.6, -0.35; -0.4, 10.0, 1.571, -0.9), before and after the cut. The host is exact to the float and the PVR is not, so only a boot settles it | OPEN |
| Boot line `nmap: grey maps 12 x 4096 B` and six `nmap: height` lines | the six heights load, VRAM free after them | OPEN |

## Look values

`GN_RELIEF`, `GN_GAIN` and `GN_CAP` are look values; see [tuning-decisions.md](tuning-decisions.md) TD-28 to TD-30.
