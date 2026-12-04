---
title: Level occlusion baked at start (game_ao)
tags: [module, walk-demo, sh4, graphics, lighting, tool]
updated: 2026-12-04
sources: [src/demo/walk/game_ao.c/.h; tools/level_bake.py; tools/level_ao.c; third_party/sh4der-pvr/include/sh4der_aobake.h and sh4der_aolook.h; host checks against the earlier triangle bake]
---
# Level occlusion baked at start (game_ao)

**What you will learn:** how the walk level's corner darkening is made on the console when the game starts, what the build step prepares for it, what it costs, how close it is to the earlier PC bake, and why each choice was made.
**For:** anyone changing the level, its light, or the occlusion look.

The level's vertex colours are made in two halves. The PC bake (`tools/level_bake.py` with `tools/level_ao.c`) lights every vertex with the lamps and their shadows and stores two light parts. The console then casts the occlusion rays itself, once, before the first frame (`gao_bake` in `src/demo/walk/game_ao.c`), and mixes the parts into the colours the view draws.

## The colour of a vertex

    colour = A x look(a) + Lh x (1 + a)

| Term | What it is | Where it is made |
|---|---|---|
| A | base tone x gain x ambient (the part the occlusion darkens), 0..255 a channel | PC, `level_ao.c` |
| Lh | half the lamp light: base x gain x 0.5 x sum of lamps n.l (1 - d / range)^2, shadowed | PC, `level_ao.c`, shadow rays with `sh4der_raytri.h` |
| a | open share at the vertex, 0 closed .. 1 open: `sh4der_aobake_open(byte, 0)` | console, `sh4der_aobake_bytes` |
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

`tools/level_lights.cfg` keys for the occlusion: `ao_rays` (1..64), `ao_reach` (metres), `ao_strength` (1, 2 or 4 only; others are refused), `roof_open ROOM ...` (a room whose roof gives no box). `LEVEL_BOX_STEP` (environment, default 0.05 m) sets the stair step.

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

## Walls seen from behind

A face is drawn from its front only. Where a wall face's back lies inside another room and that room has no face of its own over the spot, the other room would see a hole. `seal_walls` in `level_bake.py` adds a mirrored copy of such a face to that room. In the level up to export v5c this is 2 faces: room R05's wall at x = 1, y -15..-13, which closed a 2 m gap in corridor C08's east wall next to the closet door (seen on the right from the spawn point). That gap was in the level data from export v4 on, so images b7 and b8 show it too.

## Numbers

| Item | Value | Status |
|---|---|---|
| Vertices (export v5c) | 3,213 | FACT |
| Boxes (export v5c) | 601: 337 slabs, 264 stair treads | MEASURED (bake output) |
| Box tests | 3,328,704 (64 rays x boxes in reach, all vertices) | MEASURED (host) |
| Most boxes in reach of one point | 225, none over the 256 cap | MEASURED (host) |
| Time on a PC | 30 ms | MEASURED (host, not the SH-4) |
| Time on the SH-4 | printed once at boot: `AO: <verts> verts <boxes> boxes <tests> box tests <ms> ms ...` | OPEN until a boot |
| Wedges left (export v4 and v5c) | x -1 0.045 / 0.043 m2, x 1 0.054 / 0.051, x 21 0.016 / 0.015, y 10 0.013 / 0.014 (uncovered / covered too much) | MEASURED (bake output) |
| Colour change from the 0.05 m step | max 9 a channel, mean 0.04, 55 of 3,736 vertices change at all, against the same method at a 0.01 m step (2,780 boxes); a finer step of the same method, not a ground truth | MEASURED (host, export v4) |
| Against the earlier triangle bake | outside R03 max 10 a channel, mean 0.50, worst at C07 (+-1, 7, 4); R03 max 76 at the corners of the roof the export no longer has | MEASURED (host, export v4, PLAIN) |
| RAM | bss: `lv_col` 4 B a vertex + gather list 6,144 B + rays 768 B | FACT |
| VRAM, sound RAM, TA | 0 | FACT |

## Why it is built this way

- **At start, not on the PC:** the occlusion is the console's own work from the level geometry, so a level change needs no PC ray bake, and the look curve can change without a rebake of the bytes.
- **Lamps on the PC:** lamp shadows test every triangle; on the SH-4 that would be tens of millions of tests and the triangle table in RAM. The lamps do not move, so their light is fixed at build time.
- **Boxes, gathered:** boxes are what the library tests exactly; testing only the boxes in reach cuts the tests by about 10 times against all boxes.
- **0.05 m step:** a finer step (0.01 m) gives 4.6 times the boxes and 4 times the tests (14,993,408) for a change of at most 9 a channel at 55 vertices.

## See also

- [Level detail tiles](level-tiles.md)
- [Tuning decisions](tuning-decisions.md)
