---
title: Wet wall over the flood (game_wetwall)
tags: [module, walk-demo, sh4, pvr, graphics]
updated: 2026-12-04
sources: [src/demo/walk/game_wetwall.c/.h; src/demo/walk/game_ao.c; src/demo/walk/game_view.c/.h; src/demo/walk/game_render.c; src/demo/walk/game_app.c; tools/wetwall_check.c; Makefile GAME_WETWALL; the library's wet-surface spec, staging (not in this repo or the pinned library); host sweep and stills]
---
# Wet wall over the flood (game_wetwall)

**What you will learn:** which walls turn wet, how the wet look is made (vertex colour at load plus one droplet pass), which pins of the wet surface spec it keeps and which it leaves out, the build switch, and what it costs.
**For:** anyone tuning the wet wall, moving the flood, or checking its cost.

A simple wet wall, in the style of an early-2000s game: the yard walls the flood touches are darker and cooler, more at the foot, and one small texture of beads and runs slides slowly down them. Status: CODED, host checked; NOT RUN on a console.

## Which walls

`gww_init` reads the level, nothing is hand-placed. For each puddle (`lv_puddle`), every upright face of the puddle's room (|nz| < 0.1) whose plane holds an edge of the puddle's outline (both corners within 0.05 m, `GWW_ON_WALL`) gives that wall the outline's span along it. A face on that plane is wet when its run along the wall meets the span widened by the taper (0.5 m, `GWW_TAPER_M`).

Yard flood today: N 8 faces (y = 10), E 8 (x = 21), W 4 (x = 13), 80 vertices. E is 8, not 10: the two faces at y -1..1 lie past the span (2.30..9.98) and its taper. W is 4, not 2: the taper takes the face at y 5.50..7.75 too, so the wet tone reaches 0 on a vertex the dry face shares in place; without it the W wall showed a step at y 7.75.

## The look

- **Film, in the vertex colour (no fill):** at load, after the occlusion bake and the puddle tone (`gao_bake`, `gao_recolour` call `gww_darken` after `wet_floor`), each wet vertex's `lv_col` goes x 0.72 (x 0.52 at the foot, fading out by 1.0 m), then 12 % of the way to a cool tint (38, 50, 68), all by its weight: wetness x span weight. Grey 128 comes out 0.742 of dry mid wall, 0.601 at the foot (tools/wetwall_check.c).
- **Foot:** a vertex gradient, not own rows: the wall faces have vertices at z 0 and 1.04 m, so the foot darkening runs from the floor up to the first row. No extra vertices. The soft foot band rows of mock6 are left out.
- **Droplets, one pass:** every wet face drawn is sent again into its own strips (`wet_emit_` in game_view.c): the same corners, projection and depth, its own texture place (u along the wall, v down, both / droplet scale, less the scroll offsets) and colour (lit wall colour x 2 x a cool tint (0.86, 0.93, 1.00); alpha = weight x the distance fade). A strip whose corners are all alpha 0 is left out. Faces turned into relief cells by the muzzle flash send their droplet strip too.
- **Texture:** 128 x 128 ARGB4444 twiddled, made at boot (`gww_make_texture`, fixed seed): 48 beads in three sizes (60 / 30 / 10 %), each a dark rim, mid body and a bright spot up left, and 5 runs (a thin dark trail clearer at its top, a bead at its foot). Texel grey 0.5 x the vertex colour's 2 = the wall. 64 x 64 was also tried: at one repeat a 0.6 m the beads fall under a texel and read as grime streaks; 128 reads as beads. `GWW_TEX_SIDE` is the one number.
- **Flash:** no glints. The darker, cooler wall carries the flash: the droplet colour follows the lit colour, so beads brighten with the muzzle light, torch and lightning.

## Pins (the library's wet-surface spec, staging: Wet layer)

| Pin | Value | Note |
|---|---|---|
| Wetness | 0.8 | darkening and droplet weight |
| Scroll X, Y | 0, 0.02 m/s | Y slides down; offsets kept as a fraction of a repeat, stepped by the frame time |
| Droplet Scale | 0.6 m | one texture repeat |
| Fade Distance, Range | 45 / 10 m, Wet layer override 12 / 4 m | `gww_fade_overrides`; distance 0 = no fade; ground distance through sh4der_distfade.h |

Not built in this version: specular, reflection (sky sheen), light vector, condensation mask, foot band rows and their pins, grid, passes. A 64 x 32 sky table for the sheen was prototyped and is not used.

Departure from the library's wet-surface spec (staging): textures have no mip levels for the demo (the spec has mipped textures). The droplet texture is bilinear with no mips; far walls fade out by 12 m, and the yard's walls are never farther than that.

## Shared colours: safe

The wall's colours are read by other passes, so sharing was checked (tools/wetwall_check.c 1): none of the 80 wet vertices is a cut point or a blend corner (`lv_blend`), a lamp vertex (`lv_flick`), a puddle vertex (`lv_wet_vert`) or a vertex of another face. Relief cells take their colour from the same lit corner colours, so they show the darker wall too. The reflection reads `lv_col`, so the mirrored walls are wet as well. A second full recolour gives the same `lv_col` (the darkening does not stack).

## Draw order and KOS path

TR list, autosort off (`pvr_params.autosort_disabled`, presort): after the relief grey and apply passes, before the barrels' scorch, the puddle layer, the torch, the echo rings and the effects. Header `pvr_poly_cxt_txr` (`PVR_LIST_TR_POLY`, `PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED`, bilinear), `PVR_TXRENV_MODULATEALPHA`, blend SRCALPHA / INVSRCALPHA, depth compare `PVR_DEPTHCMP_GEQUAL`, no depth write, fog off, cull none; texture upload `pvr_mem_malloc` + `pvr_txr_load` once in `gr_init`; vertices through the store queues (`pvr_dr_target` / `pvr_dr_commit`). Offset colour unused.

Coplanar order (OWED on hardware): the droplet strips have the exact depth of the wall under them (same corners, same projection), and GEQUAL with presort draws them over it. DERIVED, NOT RUN: watch for z-fight speckle on a console; the fallback is a tiny depth step toward the eye.

## Build switch

`make GAME_WETWALL=1` (default 0). OFF: game_ao.o, game_view.o, game_render.o, game_app.o identical to HEAD (debug info stripped, the Makefile flags, 2026-12-04); nothing in src/core.

## Cost (GAME_WETWALL=1)

| Item | Bytes / time | Status |
|---|---|---|
| Text | +5,688 B: game_wetwall.o 4,384, game_view.o +516, game_render.o +496, game_app.o +272, game_ao.o +20 | MEASURED (sh-elf-size, objects) |
| Data / bss | +4 B / +4,400 B: droplet strips 128 x 24 B + 32 x 2 B in the view frame, wet faces 32 x 36 B, header and statics | MEASURED (objects) |
| Heap at load | 32,768 B for the texture build, freed after upload | COMPUTED |
| VRAM | 32,768 B (128 x 128 ARGB4444); 8,192 B at 64 x 64 | FACT (format size) |
| Sound RAM | 0 | FACT |
| Vertices / TA | at most 20 strips, 81 vertices, 2,624 B (15,120 yard views); caps 128 / 32, none dropped | MEASURED (host sweep) |
| Fill, droplet pass | p50 83,339 px, p90 238,555 px, worst 307,200 px (a wall filling the screen) = 0.83 / 2.39 / 3.07 ms at 0.10 ms per 10,000 px | MEASURED px (host sweep); ESTIMATE ms (upper bound rate) |
| Film | 0 fill, 0 vertices: load-time colour only | FACT |

Host stills (dry, wet 128, wet 64; views s, n, b and a muzzle flash): the look folder of the flood work, `wetwall_simple_sheet.png`, `wetwall_simple_crop_s.png`, `_crop_n.png`.
