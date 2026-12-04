---
title: Ledger: video memory (VRAM) of the walk demo
tags: [hardware, ledger, pvr, vram, walk-demo]
updated: 2026-12-04
sources: [KallistiOS pvr.h pvr_default_params and pvr_buffers.c buffer layout; src/demo/walk/game_app.c pvr_init; game_render.c allocations; tracker rows F-GAME-LOOP, F-GAME-NMAP, F-GAME-SKY]
---
# Ledger: video memory (VRAM) of the walk demo

**What you will learn:** where the 8 MiB of video memory goes in the walk demo, what is left, and the reserve a build must keep.
**For:** anyone adding a texture, a render target or changing `pvr_init`.

1 KB = 1000 B. Retail Dreamcast: 8 MiB = 8,388,608 B.

## Reserve

1,024 KB free minimum after load. A build that leaves less is sent back.

## The PVR's own buffers

`game_app.c` calls `pvr_init` with `pvr_default_params`, autosort off. KOS lays out two buffer sets (one per frame) at the start of each 4 MiB half; texture memory is what is left.

| Item | Per set | Both sets | Status |
|---|---|---|---|
| Vertex buffer (`vertex_buf_size` 512 KiB) | 524,288 B | 1,048,576 B | COMPUTED |
| Object pointer bins: opaque and translucent 16 words a tile, 300 tiles, 3 overflow sets | 153,600 B | 307,200 B | COMPUTED |
| Tile matrix 7,224 B + header 72 B (aligned) | 7,296 B | 14,592 B | COMPUTED |
| Frame buffer 640 x 480 x 2 | 614,400 B | 1,228,800 B | COMPUTED |
| Total before textures | 1,299,584 B | 2,599,168 B | COMPUTED |

Texture pool: 8,388,608 - 2,599,168 = 5,789,440 B (COMPUTED; the boot line `GAME: VRAM free ... at start` measures it, less allocator overhead).

## Vertex buffer use a frame

A scene's vertex data and polygon headers go into one set's vertex buffer (524,288 B). 32 B a vertex, 32 B a header, headers counted.

| Part | Worst, bytes | Status |
|---|---|---|
| Level strips, screen scene (puddle patches in) | 47,232 B: 1,467 of the 2,048-vertex cap, 9 headers | MEASURED (host sweep) |
| Sky, yard views | 6,496 B | MEASURED (host, wiki/modules/level-sky.md) |
| Pistol and shot effects | 4,224 B in the worst screen view | MEASURED (host sweep) |
| Puddle reflection layer | 13,152 B (410 vertices; 13,952 B before the zero-area corners were dropped) | MEASURED (host sweep) |
| Echo rings | 672 B in the worst screen view | MEASURED (host sweep) |
| Barrels (body, scorch, fire) | 9,024 B in the worst screen view (C10; R03 8,960 B), every set of blown barrels, two fires at full size | MEASURED (host sweep, tools/barrel_check.c) |
| Torch | 9,856 B in the worst screen view (306 vertices, 2 headers, the mesh cap); 0 while off | MEASURED (host sweep) |
| Relief cells of the muzzle flash | 93,216 B: `GV_NM_CELLS` 80 cells x `GV_NM_VERTS` 6 corners x 6 fans (flat, up to 4 grey passes, picture) x 32 B = 92,160 B, and 33 headers x 32 B = 1,056 B (flat 1, `GN_HEIGHTS` 6 x `GN_MAPS` 4, 8 tiles). Measured worst 28,544 B at 64 cells (host sweep, 146,768 poses) | COMPUTED (the code's caps); the measured figure is not the bound |
| Mirror target scene (level only, no sky) | 41,600 B | MEASURED (host sweep) |
| Look batch: hands 12,800 B at the 400-triangle limit (10,112 B as modelled), chrome pass 416 B, ceiling light planes 5,376 B for all 14 (384 B each), grain and vignette mesh 3,488 B | 22,080 B | COUNTED (the generators' output and the mesh sizes) |

- The host sweep: every room, eyes on a 0.5 m grid, 16 headings, 3 pitches, standing and crouched: 207,360 views, the puddle layer drawn in 44,146, no view-buffer drop (2026-12-04).
- Worst single screen view found by the sweep (level, pistol, layer, echo, torch together): 72,608 B.
- Sum of the worsts of every screen part, which no single view reaches: 47,232 + 6,496 + 4,224 + 13,152 + 672 + 9,024 + 9,856 + 93,216 = 183,872 B; with the look batch 205,952 B = 39.3 % of one vertex buffer, 318,336 B left (ESTIMATE: an upper bound from parts). The relief bound was 42,848 B before: it counted 4 corners a cell and 55 cells; the code allows 6 corners and the cap is 80 since the small tile's height. With the measured relief worst (28,544 B) in place of the bound: 119,200 B, with the look batch 141,280 B = 26.9 %. The barrels added 9,024 B to each sum.
- The mirror target scene is a scene of its own: 41,600 B = 7.9 % of a vertex buffer. Were it to share a buffer with the screen scene, the bound is 247,552 B = 47.2 %, 276,736 B left.

## Textures

| Item | Bytes | Status |
|---|---|---|
| Level colour tiles, 8 x 64 x 64 RGB565, 8,192 B each, no mip levels | 65,536 B (before the wall detail: 3 tiles, 24,576 B) | FACT (format size) |
| Relief grey maps, 6 heights x 2 maps x 4,096 B (8-bit, the minus copy drawn through an inverted palette bank) | 49,152 B (5 heights 40,960 B; before the palette banks: 1 height x 4 maps, 16,384 B) | FACT |
| Planar reflection target 128 x 64 x 2 (`gr_init`, printed as `mirror: target ...`) | 16,384 B | FACT |
| Sky window tile (SKY.BIN, loaded by `load_sky`) | 8,192 B | FACT |
| Total | 131,072 B | FACT |

Free after all of it: 5,650,176 B (5,658,368 B before the small tile's height, +8,192 B), against the 1,024 KB reserve (COMPUTED). Measured on the first boot that prints the line.

Palette RAM: all four 8-bit banks (4 x 256 entries) hold the relief greys (wiki/modules/game-nmap.md); no bank is free. A new height reads the same four banks: the small tile's height took none.

Main RAM of the view frame: strip vertices 2,048 x 24 B = 49,152 B, relief cells 80 x 184 B = 14,720 B (55 cells before the small tile's height, bss +4,768 B in all, [game-nmap](../modules/game-nmap.md)). Demo ELF bss 109,932 B (MEASURED, sh-elf-size, 2026-12-04): +15,744 B against the palette batch (94,188 B), of which vertex buffer +12,288, cells +920, vertex colours (lv_col) +2,528. Measured on a clean export of 32afebf with and without the split (tools/level_bake.py, level_data.c, level_data.h, game_ao.c, game_view.h caps). ELF text 371,524 -> 394,828 B (+23,304): level_data.o +23,112 (vertices +632 x 16 = 10,112, vertex lights +632 x 6 = 3,792, faces +153 x 20 = 3,060, occluder boxes -19 x 24 = -456, cut-point blends `lv_blend` 550 x 12 = 6,600, count 4), game_ao.o +292 (the blend), game_view.o -44, alignment -56. The text is the const level tables and code, read-only, in main RAM like the rest of the image. Main RAM total +39,048 B. Start-up occlusion bake: 3,325,504 box tests against 3,351,680 before the split (the cut points blend, cast no rays), PC 26 to 27 ms against 28 to 29 ms; the SH-4 time is the boot line `AO: ...`, OPEN. Main RAM free at load end, COMPUTED from the image only: 16,777,216 B - 65,536 B below the load address - ELF 510,592 B (text 394,828 + data 5,832 + bss 109,932; 471,544 B before the split) = 16,201,088 B, less the KOS thread stacks and the audio side's heap. The walk side frees its load buffers (tiles, heights, greys). The boot line `GAME: RAM free <KB> KB (<B> B) at load end` gives the true figure, printed once after the sound load: never-claimed memory above the heap top (`mm_sbrk(0)`, up to `_arch_mem_top` less the 64 KB kernel stack) plus free heap chunks (`mallinfo().fordblks`). OPEN until a boot. The print adds 332 B of ELF text (394,828 -> 395,160).

Yard puddles, wet patch and water tag (wiki/modules/game-puddles.md): ELF text +5,516 B (level tables +4,970, code +546), bss +480 B (lv_col of 118 more vertices), VRAM 0, sound RAM 0 (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the storm). The two soft puddles as patches over a whole floor replace the cut floor: ELF text 404,372 -> 407,832 B (+3,460), bss 116,844 -> 117,100 B (+256), VRAM 0, sound RAM 0, TA up to 5,824 B with both in view (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the sky light).

Night sky loader and draw (wiki/modules/level-sky.md): ELF text +2,668 B, bss +6,348 B sky strip buffer (+6,432 B with alignment), heap 10,720 B (the mesh, kept), VRAM 8,192 B (the tile above), TA at most 6,496 B a yard frame (MEASURED: sh-elf-size, KOS build 2026-12-04, against the tree with the puddles; TA from a host sweep of 576 yard views). The load buffer of the tile (8,192 B) is freed after upload. Main RAM in all: about 19.8 KB, about 3.8 KB over the estimate of about 16 KB made before the code (the estimate left out the code and counted a smaller strip buffer).

Puddle reflection (wiki/modules/game-puddles.md): ELF text 407,832 -> 413,148 B (+5,316, with the untextured reflection and anchored strips), bss 117,100 -> 128,300 B (+11,200, the layer buffer of 448 vertices: 1.25 x the worst 354 measured), VRAM 16,384 B (the target), sound RAM 0 (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the mirror-layer dials). TA on frames with a puddle in view: the target scene at most 13,760 B + headers, the layer at most 11,360 B (MEASURED, host sweep of 512 yard views); each scene fills its own vertex buffer. bss is 11,200 B over the estimate of 0 B made before the code (the estimate left out the layer buffer: the layer is built before the reflection pass decides to run, so it needs its own).

Reload (wiki/modules/game-gun.md): text +1,436 B, object by object against commit 7658e75 with the same flags (game_gun.o 5,083 -> 6,223 B, game_app.o +296 B), rodata +40 B (gun_data.c runs and moves), bss 0, stack +16 B, TA 0, VRAM 0 (MEASURED, sh-elf-size, 2026-12-04). Priced +700 B before the code and +150 B for the lift: over by 586 B (the later look pass +12 B and the earlier settle +8 B of it), because the price left out the muzzle helper for the reload sounds (`gg_muzzle`), the magazine and slide easing functions and the cue table in game_app, and the lift came to +224 B, not +150.

Hand torch (wiki/modules/game-torch.md), GAME_TORCH=1 (default): text +3,380 B and bss +4,976 B, object by object against commit 7658e75 with the same flags (game_torch.o 492 B, sh4der_torch.o 1,868 B, game_app.o +440 B text and +4,912 B bss (the mesh buffer 4,904 B, the luminance sample 8 B in the view frame), game_render.o +192 B text and +64 B bss (two headers), game_view.o +380 B, game_gun.o +8 B), VRAM 0, sound RAM 0 (the click reuses a resident sound) (MEASURED, sh-elf-size, 2026-12-04). TA at most 9,856 B a frame while lit, 0 while off. GAME_TORCH=0: text and bss of every object equal to 7658e75 (game_render and game_app differ only by the stack slot of the sixth gr_draw argument) (MEASURED).

Exploding barrels (wiki/modules/game-barrel.md), GAME_BARREL=1 (default): ELF text 425,444 -> 432,308 B (+6,864; objects +6,752: game_barrel.o 6,212, game_render.o +296, game_app.o +244; the 112 B between are gm_ray and gm_room_at kept by the linker now that they are called from outside game_move, +120 B, less 8 B alignment), bss: objects +40 B (game_render), ELF +32 B (8 B into existing padding), VRAM 0, sound RAM 0 (MEASURED, sh-elf-size and sh-elf-nm, the Makefile kos-cc flags, make -B with GAME_BARREL 0 and 1, 2026-12-04). TA worst 9,024 B (host sweep). Against the estimate before the code (text 2.2 KB, bss 4.2 KB, TA 8,480 B): text 4.7 KB over (the near-plane polygon cutter and three streaming draws were not counted), bss 4.2 KB under (the strips stream through the store queues, no vertex buffer), TA 544 B over (near-plane cuts add corners).

Echo rings overlay (wiki/modules/game-echo.md), drawn only while the L trigger is held: ELF text 414,964 -> 417,788 B (+2,824), bss +0 B, VRAM 0, sound RAM 0 (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the flicker lamp and the ceiling rule). TA while held: mean 1,058 B, most 2,912 B measured over 103,680 host views, cap 6,560 B from the code (6 ticks a ring); 0 when not held. Against the estimate before the code (text 1.4 to 1.8 KB, bss 0, TA cap 6.9 KB): text about 1.0 KB over (the near-plane cut, run joining and the called store-queue put were under-counted), bss as estimated, TA cap 6,560 B under the 6.9 KB estimate (ticks capped at 6 a ring to pay for the 44 vertices a ring the code allows, not 40).

Flickering corridor lamp (wiki/modules/game-flick.md), off by default: ELF text 413,148 -> 414,964 B (+1,816, code), bss +0 B, VRAM 0, sound RAM 0. With the `flicker corE` line on: read-only +2,684 B against the off build (`lv_flick` +2,382, `lv_fixture` +42, `lv_vert` +128, `lv_vlit` +48, `lv_blend` +48, `lv_face` +40: sum 2,688, alignment -4), bss +1,216 B (`lv_flick_d` +1,191, `lv_col` +32: sum 1,223, alignment -7), heap at start `lv_vert_count` B freed after init, TA 256 B (the fixture) (MEASURED, sh-elf-size and sh-elf-nm, KOS build 2026-12-04, against the tree with the puddle reflection). Against the estimate before the code (read-only 2,376 B, bss 1,584 B, TA 256 B): read-only +308 B over (the fixture's level vertices were left out), bss 368 B under.
