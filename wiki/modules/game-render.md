---
title: Level drawing on the PVR (game_render)
tags: [module, walk-demo, pvr, graphics]
updated: 2026-12-04
sources: [src/demo/walk/game_render.c, src/demo/walk/game_render.h, src/demo/walk/game_app.c]
---
# Level drawing on the PVR (game_render)

**What you will learn:** how a game_view frame reaches the PVR, which headers and textures it uses, the list order, and the cost.
**For:** anyone adding a render pass (for example a render-to-texture layer) or changing the level's textures.

`gr_init` once after `pvr_init` loads the level tiles, the relief maps and the night sky (`SKY.BIN`, see [level-sky.md](level-sky.md)) into video memory and compiles the headers. When a puddle is in view, `gr_mirror` first draws the mirrored view into the reflection target in a scene of its own (see [puddles](game-puddles.md)). `gr_draw` once a frame runs the whole scene: wait ready, begin; opaque list (the level by texture, the sky strips, the normal map cells' flat level, then the pistol); translucent list (the normal map passes, the puddles' reflection layer, then the additive effects); finish. `gr_nm_stats` gives the last scene's normal map cells, draws, TA bytes and the CPU ms of the whole submit.

## Rules

| Part | Rule | Status |
|---|---|---|
| Headers | opaque coloured (culling off: back faces are culled on the CPU and clipped polygons keep any winding); additive translucent for tracer, sparks and flash (SRCALPHA × ONE, tested against the level, no depth write); one opaque textured header a tile; the normal map's grey adds (ONE × ONE) and a DESTCOLOR pass a tile with a height | FACT (code) |
| Tiles | TILES.BIN, the tiles in LV_TEX order (tools/level_tex.py at disc build); each 64 × 64 16-bit twiddled, 8,192 B, no mip levels, bilinear, no bias. Missing or short: the level draws untextured | FACT (code) |
| Relief maps | HEIGHT.BIN, one 64 × 64 byte height a relief height, row 0 = v 0 (the panel bottom), the same rows as the picture; each height makes its grey maps (game_nmap.c) and a header a map; the minus copies go through the inverted palette banks. Anything missing: no normal map, the level stays as the textures draw it | FACT (code) |
| DESTCOLOR | as a destination factor the hardware's "other colour" is the source colour: picture × level + level × picture | FACT (code) |
| Header settings | the normal map headers copy SH4DER-PVR's torch walk demo (demo/torchwalk_ab.c ab_header / ab_header_apply2) | FACT (code) |
| Order | the translucent list is drawn in the order sent: game_app.c starts the PVR with autosort off, because the normal map's passes must keep their order | FACT (code) |
| Pistol | after the level in the opaque list; its own depth keys put it above | FACT (code) |
| Reflection | `gr_mirror` builds the view mirrored in the water plane into the same frame buffer (the frame's own build comes after), scales it to the 128 x 64 target and sends the level strips untextured (vertex colour x the tile's mean colour, worked out at load) and the sky strips (no rings, no stars) in an opaque list of a render-to-texture scene; the layer header is SH4DER-PVR's (`sh4der_pl4nar_layer_header`: bilinear, clamped, texel x vertex colour, vertex alpha, depth greater-or-equal, no depth write, blended) | FACT (code) |
| Clear colour | 8, 8, 8 | FACT (code) |

## Cost

| Item | Value | Status |
|---|---|---|
| Headers | 32 B each | FACT |
| VRAM | 8 colour tiles 65,536 B (no mips) + 5 heights x 2 grey maps 40,960 B, as [the VRAM ledger](../hardware/ledger-vram.md); the load prints VRAM free before and after | ESTIMATE (count from the code; tile count grows with LV_TEX) |
| TA | 32 B a header + 32 B a vertex; corridor view worst about 40 KB, hall alone about 20 KB | MEASURED on the host by game_view |
| The style pass of game_render.c and game_render.h (header, docs, braces, one statement and one declaration a line, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `pvr_poly_cxt_col` / `pvr_poly_cxt_txr` + `pvr_poly_compile` (headers), `pvr_prim` (headers), `pvr_dr_target` / `pvr_dr_commit` (store-queue direct render) for vertices, `pvr_mem_malloc` + `pvr_txr_load` for textures, `pvr_set_pal_entry` for the grey banks; the normal map cells through `sh4der_normalmap_send_header` / `send_fan` (pinned SH4DER-PVR); the reflection target through `sh4der_pl4nar_target_init` (`pvr_mem_malloc`), `sh4der_pl4nar_target_begin` (`pvr_scene_begin_rtt`, built with `SH4DER_PL4NAR_HAVE_RTT`) and `sh4der_pl4nar_target_end` (`pvr_scene_finish` through `sh4der_pvrx_scene_finish`).

## Related

- [Muzzle-flash relief on the walls](game-nmap.md)
- [Ledger: video memory](../hardware/ledger-vram.md)
- [Pistol and shot](game-gun.md)
