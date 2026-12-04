---
title: First-person view build (game_view)
tags: [module, walk-demo, sh4, graphics]
updated: 2026-12-04
sources: [src/demo/walk/game_view.c, src/demo/walk/game_view.h, src/demo/walk/game_render.c]
---
# First-person view build (game_view)

**What you will learn:** how the walk demo turns the baked level into screen strips each frame: room and face culling, the portal rectangles, the near-plane clip, the muzzle light and the sky flash, and where the normal map cells come from.
**For:** anyone changing the camera, the culling, the lighting of a shot or a strike, or the frame's caps.

Pure maths on SH4ZAM, no PVR, so it also builds on a PC (SH4ZAM's portable C path). `gv_build` runs once a frame with the player state, the muzzle light and the sky flash (either may be NULL); [game_render](game-render.md) draws the result: the strips into the opaque list, one header a texture, and the cells. `gv_sky_mesh` sets the night sky backdrop once ([level-sky](level-sky.md)).

## Rules

| Part | Rule | Status |
|---|---|---|
| Projection | 640 x 480, focal 417 px = 75 degrees horizontal; x = 320 + focal x / z, y = 240 - focal y / z; z of a vertex = 1 / depth (PVR depth) | FACT (code) |
| Near plane | `GV_NEAR` 0.15 m; faces crossing it are clipped, faces wholly behind it dropped | FACT (code) |
| Side planes | `GV_TANX` 0.80, slightly wider than the 75 degree view (tan 37.5 = 0.77 = 320 / 417); `GV_TANY` 0.60 (240 / 417 = 0.575). A face wholly outside one side plane is dropped (`faces_side`) | FACT (code) |
| View matrix | column-major: camera x = right . (p - eye), y = up . (p - eye), z = forward . (p - eye); eye = feet + `GM_EYE`; loaded once into XMTRX | FACT (code) |
| Portal narrowing | a screen rectangle a room, grown through open edges up to 4 passes: the player's room sees the whole screen; a neighbour sees the screen box of the opening between them, clipped by the rectangle of the room it is entered from. An opening with a corner behind the near plane passes the rectangle on whole. A face whose screen box misses its room's rectangle is dropped | FACT (code) |
| Room skip | a room behind the near plane is skipped whole: forward . (box centre - eye) + the sum of the box half-extents (at least the radius: conservative) < `GV_NEAR` | FACT (code) |
| Back faces | face plane . eye + d <= 0: dropped (`faces_back`) | FACT (code) |
| Vertex colour | baked once at start by game_ao.c (`lv_col`); texture coordinates 8.8 fixed / 256 = repeats of the tile | FACT (code) |
| Muzzle light | a point light, no ray: the muzzle's room whole, rooms through an open edge x `GV_LIGHT_NEAR` 0.4, nothing further. Added to the baked colour: 255 x k x (1 - d / R)^2 x n.l with the face normal, R = `GV_LIGHT_R` 8 m, colour warm (1.00, 0.72, 0.38), each channel held to 255. k = peak x decay, peak `GV_LIGHT_PEAK` 1.6 (game_gun.h GG_LAMP_PEAK is this) | FACT (code) |
| Normal map cells | while the light is on and the maps are in video memory: faces of the muzzle's own room whose tile has a height (`lv_tex_height`), within `GV_LIGHT_R`, become cells, not strips; game_render.c draws a cell as a flat level (opaque), the grey passes, then its tile. Each corner takes its own strength and map weights, their sum held to GN_CAP at that corner; the flat level is half less half the passes' greys. A cell's vertices are the face's in order round the edge, 24 B each, the layout of `sh4der_normalmap_vert_t` (x, y, z = 1 / depth, u, v, argb = the lit picture colour). See [game-nmap](game-nmap.md) | FACT (code) |
| Sky flash | of a lightning strike ([game-storm](game-storm.md)): the open-top room whole, rooms through its open edges x `GV_SKY_NEAR` 0.2. Each channel x (1 + `GV_SKY_GAIN` 0.6 x k x share x tint), share 1 on a floor down to `GV_SKY_WALL` 0.5 upright, tint a cool grey-white (0.94, 0.96, 1.00); never lifted past 217 (0.85 x 255) by the flash. Scaling keeps the dark of joints and patches dark | FACT (code) |
| Sky strips | when the mesh is set and the open-top room is in view: flat and textured quads (strip order bottom left, bottom right, top left, top right, walked round the edge as 0, 1, 3, 2) and star triangles, culled to that room's portal rectangle, clipped at the near plane | FACT (code) |
| Strip order | convex polygons as one strip each, zig-zag 0, 1, n-1, 2, ... | FACT (code) |

## Cost

| Item | Value | Status |
|---|---|---|
| `gv_vert_t` | 24 B | FACT (struct size) |
| Caps | 2,048 strip vertices, 512 strips, 55 cells, 256 sky vertices, 64 sky strips a frame; over a cap the polygon is dropped and counted (`dropped`, `cells_dropped`, `sky_dropped`) | FACT (code) |
| RAM, sizes and timing | see [game-nmap](game-nmap.md) | |
| The style pass of game_view.c and game_view.h (header, docs, braces, one statement and one declaration a line, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: none (pure maths, SH4ZAM: `shz_xmtrx_load_4x4`, `shz_xmtrx_transform_vec4`, `shz_sincosf`, `shz_invf_fsrra`, `shz_inv_sqrtf_fsrra`, `shz_dot6f`, `shz_mag_sqr3f`, `shz_lerpf`, `shz_fminf` / `shz_fmaxf`).

## Related

- [Level drawing on the PVR](game-render.md)
- [Muzzle-flash relief on the walls](game-nmap.md)
- [Movement and collision](game-move.md)
- [Storm over the yard](game-storm.md)
