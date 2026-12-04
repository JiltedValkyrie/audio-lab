---
title: Level occlusion baked at start (game_ao)
tags: [module, walk-demo, sh4, graphics, lighting, tool]
updated: 2026-12-04
sources: [src/demo/walk/game_ao.c/.h; tools/level_bake.py; tools/level_ao.c; third_party/sh4der-pvr/include/sh4der_aobake.h and sh4der_aolook.h; host checks against the earlier triangle bake]
---
# Level occlusion baked at start (game_ao)

**What you will learn:** how the walk level's corner darkening is made at start on the SH-4, what the build step prepares for it, what it costs, how close it is to the earlier PC bake, and why each choice was made.
**For:** anyone changing the level, its light, or the occlusion look.

The level's vertex colours are made in two halves. The PC bake (`tools/level_bake.py` with `tools/level_ao.c`) lights every vertex with the lamps and their shadows and stores two light parts. The SH-4 then casts the occlusion rays itself, once, before the first frame (`gao_bake` in `src/demo/walk/game_ao.c`), and mixes the parts into the colours the view draws.

## The colour of a vertex

    colour = A x look(a) + Lh x (1 + a)

| Term | What it is | Where it is made |
|---|---|---|
| A | base tone x gain x ambient (the part the occlusion darkens), 0..255 a channel | PC, `level_ao.c` |
| Lh | half the lamp and sky light: base x gain x 0.5 x (sum of lamps n.l (1 - d / range)^2, shadowed, + sky x the share of 64 cosine-weighted rays that leave the level) | PC, `level_ao.c`, shadow and sky rays with `sh4der_raytri.h` |
| a | open share at the vertex, 0 closed .. 1 open: `sh4der_aobake_open(byte, 0)` | SH-4 at start, `sh4der_aobake_bytes` |
| look | `sh4der_aolook_share`: PLAIN (a), STRONG (a squared), DEEP (a to the fourth) | cfg key `ao_strength` 1, 2 or 4 |

This is the same formula as the earlier one-step PC bake (`amb x ao^s + lamps x (0.5 + 0.5 ao)`), split so that only `a` is needed at start. Storing two bytes a channel instead of one final byte rounds twice: up to 1 step a channel.

## What the build writes (level_data.c)

| Table | Content | Size |
|---|---|---|
| `lv_vert` | position and texture coordinates (no colour) | 16 B a vertex |
| `lv_vlit` | A rgb, Lh rgb | 6 B a vertex |
| `lv_box` | occluder boxes, low and high corner, metres | 24 B a box |
| `lv_ao` | on, rays, reach, look | 16 B |
| `lv_col` | RAM: the colours `gao_bake` writes | 4 B a vertex |

`tools/level_lights.cfg` key `sky R G B` (0 = none): the open sky's light, added to the lamp part by the share of the sky a vertex sees. The level is closed except the yard's open top, so only the yard and the spots that look into it get it: 494 of 4,007 vertices change, Lh up by at most 5 / 7 / 13 (mean 2.4 / 3.1 / 6.1) a channel, none clips; the bake takes about 2 s more on a PC, the game nothing (MEASURED, host bake). Key `ceil_share PREFIX K`: a ceiling vertex (normal z < -0.7) takes K of the light of each lamp whose name starts with PREFIX. The cfg has `ceil_share cor 0.5`: the six corridor lamps (corS_a, corS_b, corN, corW_a, corW_b, corE; not the junction) light their ceilings at half, so the pool reads on the floor and the ceiling stays quiet over the lamp. Against the bake without it: 368 of 4,071 vertices change, Lh down by at most 30 a channel, A and every other table the same; ELF size the same (MEASURED, bake diff and sh-elf-size). Remove the line for full ceiling light. Keys for the occlusion: `ao_rays` (1..64), `ao_reach` (metres), `ao_strength` (1, 2 or 4 only; others are refused), `roof_open ROOM ...` (a room whose roof gives no box). `LEVEL_BOX_STEP` (environment, default 0.05 m) sets the stair step.

The cfg may start with a UTF-8 byte order mark (an editor or PowerShell `Set-Content -Encoding utf8` writes one): `level_ao.c` and `level_bake.py` both skip it. A `level_ao` that fails stops the bake with its exit code and message (`level_ao failed (2): level_ao: unknown key ...`); its output is read as bytes, so a message that does not decode cannot hide the reason.

`level_ao.c` does all its maths through SH4ZAM (`shz_sqrtf`, `shz_sincosf`, `shz_floorf`, `shz_fabsf`, `shz_dot6f`, `shz_vec3_cross`), served on the PC by SH4ZAM's software back end. That back end's `shz_sincosf`, floor, abs, dot and cross give the same bits as the C library; `shz_sqrtf` is x times 1 / sqrt(x), up to 1 ulp off. The baked tables are the same bytes as with the C library (MEASURED, bake diff of `level_data.c` with the repo cfg and with the `flicker corE` cfg, and of the `level_ao` output on the same input): 3 of 4,079 vertices see one sky ray of 64 change (a ray that grazes an edge), and one ray is worth at most 0.17 of a byte step (base 82 x gain 1.47 x 0.5 x sky 0.18 / 64), under the rounding. A later level or cfg can move a byte by 1 that way.

## Occluder boxes

`sh4der_aobake.h` tests rays against spheres, boxes and a ground plane only, so the level is turned into boxes at build time:

- **Faces along an axis:** a slab 0.01 m thick behind each face (thinner than the 0.02 m a ray starts off a surface, so no sample point starts inside the slab of the wall next to it). The faces of one plane (axis, coordinate, facing side) are covered by rectangles on the faces' own coordinates; a cell is taken when the faces, clipped to it, cover at least half of it.
- **Slanted edges:** a rectangle cannot follow a slanted edge, so the cover is exact to the step, not exact: inside a face that has one, the grid is stepped at 0.05 m and a wedge is left; the bake prints its area per plane (the residual).
- **Sloped faces:** stair treads behind the face, one step apart along the slope.
- **No ground plane, no axis swap:** the floors at z 0 are a few boxes, and the ray frame is built from the normal, so the level's z-up axes are used as they are.

## Sample point, gather, second try

- The sample point is 5 cm from the vertex toward its face middle (at most half the way): a vertex in a corner lies in the plane of the neighbouring wall. `level_ao.c` uses the same point for the lamp rays.
- Only the boxes within reach + push (2.52 m) of the point are tested: they are copied into a list of at most 256 (`GAO_NEAR_MAX`); the stats count a point with more.
- A point that comes out closed (byte 0: it started inside a box, for example a roof face whose normal points into a wall) is baked once more from 0.3 of the way to the face middle.

## Cut points of panel walls

`level_bake.py` cuts concrete and plaster walls at the 2 m panel lines where the tile changes (see [Normal map](game-nmap.md)). A corner of a piece that is not a corner of the whole face is a cut point (550 in export v5c). A cut point casts no rays: after the bake, `blend_cuts` gives it the colour the whole face drew at that spot, the blend of three of the face's corners.

- **The table:** `lv_blend` in `level_data.c`, one entry per cut point, sorted by vertex: the vertex, three corner vertices, three weights summing to 255. The weights are the point's place in the triangle that `game_view.c` draws the whole face with (its zig-zag order 0, 1, n-1, 2, ...: a quad is drawn split along its 1-3 diagonal), so the blend is the old fill, not a new shade.
- **The corners** keep their own sample. One corner sits in one piece, so its sample point moves toward that piece's middle: the corners change by at most 8 a channel.
- **Why:** the first cut sampled every cut point on its own. That gave each panel its own darkening, and at the panel lines the shade changed slope; with the bright top band of C07 it read as banding. A smooth wall reads better than a panel-wise one, so a cut point keeps the old blend.
- **Seams:** the pieces of one face give a shared cut point the same recipe, so the same colour. Where two whole faces meet on a plane each blends its own corners, as two faces did before the cut.

## Colour pass again (gao_recolour)

`gao_bake(st, bytes)` can hand back the occlusion byte of every vertex (`bytes`, `lv_vert_count` bytes; NULL: not kept). `gao_recolour(bytes, less, n)` then redoes the colour pass from those bytes without new rays: every vertex that casts its own light, then the cut-point blends, then the wet floor. With a list (`lv_flick_t`, sorted by vertex) it takes each listed vertex's Lh share off first; with NULL it gives the colours `gao_bake` made. The flickering lamp uses it twice at start to find its colour steps ([Flickering corridor lamp](game-flick.md)).

## Walls seen from behind

A face is drawn from its front only. Where a wall face's back lies inside another room and that room has no face of its own over the spot, the other room would see a hole. `seal_walls` in `level_bake.py` adds a mirrored copy of such a face to that room. In the level up to export v5c this is 2 faces: room R05's wall at x = 1, y -15..-13, which closed a 2 m gap in corridor C08's east wall next to the closet door (seen on the right from the spawn point). That gap was in the level data from export v4 on, so images b7 and b8 show it too.

## Numbers

| Item | Value | Status |
|---|---|---|
| Vertices (export v5c, panel walls cut at the 2 m lines) | 3,889 (3,257 before the cut) | FACT |
| Boxes (export v5c) | 582: 318 slabs, 264 stair treads (601 and 337 before the cut: the pieces of a wall plane now merge into fewer rectangles) | MEASURED (bake output) |
| Vertices that cast rays | 3,339; the 550 cut points blend | FACT |
| With the yard puddle patches | 4,071 vertices, 3,339 cast rays, 732 blend: the 550 cut points and the 182 patch vertices, which take the floor's colour under them and then the wet tone ([puddles](game-puddles.md)); 3,325,504 box tests, 582 boxes, PC 26 ms | MEASURED (host, bake) |
| Box tests | 3,325,504 (64 rays x boxes in reach, vertices that cast rays); 3,351,680 before the cut. With every cut point sampled it was 4,260,864 | MEASURED (host) |
| Most boxes in reach of one point | 231, none over the 256 cap | MEASURED (host) |
| Time on a PC | 26 to 27 ms (28 to 29 ms before the cut, 32 to 37 ms with every cut point sampled), two runs each | MEASURED (host, not the SH-4) |
| Time on the SH-4 | printed once at boot: `AO: <verts> verts <boxes> boxes <tests> box tests <ms> ms ...` | OPEN until a boot |
| Wedges left (export v4 and v5c) | x -1 0.045 / 0.043 m2 (0.055 / 0.051 after the panel cut), x 1 0.054 / 0.051, x 21 0.016 / 0.015, y 10 0.013 / 0.014 (uncovered / covered too much) | MEASURED (bake output) |
| Colour change from the 0.05 m step | max 9 a channel, mean 0.04, 55 of 3,736 vertices change at all, against the same method at a 0.01 m step (2,780 boxes); a finer step of the same method, not a ground truth | MEASURED (host, export v4) |
| Against the earlier triangle bake | outside R03 max 10 a channel, mean 0.50, worst at C07 (+-1, 7, 4); R03 max 76 at the corners of the roof the export no longer has | MEASURED (host, export v4, PLAIN) |
| Against the earlier triangle bake, occlusion byte, export v5c | before the cut: mean 0.35, max 33, 1 vertex over 32. After: vertices that cast rays mean 0.37, max 33, 1 over 32; cut points mean 4.20, max 76, 30 over 32 (a blend, not a sample: the triangle bake samples every point, the old fill did not) | MEASURED (host, triangle bake on the same vertices) |
| The cut against the old colours | a vertex at an old spot (same position and face): max 8 a channel, mean 0.07, 175 of 3,339 change (the box set changed). A cut point against the old fill at that spot: max 3, mean 0.79, none over 4 (sampled on its own it was max 36.5, mean 2.95, 88 over 4) | MEASURED (host) |
| Seams at cut points | 187 shared spots: 103 inside one face, colour spread 0; 84 where two whole faces meet, max 12, mean 1.20 (before the cut, faces met with spread up to 20) | MEASURED (host) |
| 565 without dither | the dim ramps band the same before the cut and after the blend: C07 views, green run length mean 14.2 / 14.7 px and 14.9 / 15.5 px, max 207 / 207 px and 222 / 214 px. The game draws with dither on (`vid_set_dithering`) | MEASURED (host, frame cut to 565 by truncation) |
| RAM | bss: `lv_col` 4 B a vertex + gather list 6,144 B + rays 768 B + blend cursor 4 B. Read-only: `lv_blend` 12 B a cut point (6,600 B), the blend code 292 B | FACT (sh-elf-size, sh-elf-nm) |
| VRAM, sound RAM, TA | 0 | FACT |

### How the export v5c numbers were taken

- **Bake on a PC:** `game_ao.c` and the baked `level_data.c` built with the host gcc (SH4ZAM's portable C path), `gao_bake` run once, its stats and the time printed, every vertex's position, colour and occlusion byte written to a file. Run for the level before the cut, with every cut point sampled, and with the blend.
- **Triangle bake:** the earlier one-step PC bake (lamp and occlusion rays against every triangle) run on the vertex file `level_bake.py` writes for `level_ao.c`, so both bakes see the same vertices.
- **Colour compares:** a vertex at an old spot is matched by position and face normal; a cut point is compared with the old face's fill at that spot (same normal, the drawn triangle that holds it, the old corner colours).
- **Stills:** a host renderer of `game_view.c` output (strips, perspective-correct texture, depth test) at four C07 views; the 565 check cuts its frame to 5-6-5 bits.

## Why it is built this way

- **At start, not on the PC:** the occlusion is the SH-4's own work at start from the level geometry, so a level change needs no PC ray bake, and the look curve can change without a rebake of the bytes.
- **Lamps on the PC:** lamp shadows test every triangle; on the SH-4 that would be tens of millions of tests and the triangle table in RAM. The lamps do not move, so their light is fixed at build time.
- **Boxes, gathered:** boxes are what the library tests exactly; testing only the boxes in reach cuts the tests by about 10 times against all boxes.
- **0.05 m step:** a finer step (0.01 m) gives 4.6 times the boxes and 4 times the tests (14,993,408) for a change of at most 9 a channel at 55 vertices.

## See also

- [Level detail tiles](level-tiles.md)
- [Tuning decisions](tuning-decisions.md)
