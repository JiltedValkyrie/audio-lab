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

A frame's vertex data sits in one set's vertex buffer (524,288 B). The worst yard frame is about 80,000 B, plus about 16,500 B for a mirror scene (ESTIMATE). The look batch adds, a frame: the first-person hands 10,112 B (12,800 B at their 400-triangle limit), the pistol's chrome pass 416 B, the ceiling light planes 384 B each (at most 5,376 B for all 14), the grain and vignette mesh 3,488 B. Worst frame with all of it: 80,000 + 16,500 + 12,800 + 416 + 5,376 + 3,488 = 118,580 B = 22.6 % of one vertex buffer, 405,708 B left (ESTIMATE: a sum of counted parts, not a count of one frame).

## Textures

| Item | Bytes | Status |
|---|---|---|
| Level colour tiles, 8 x 64 x 64 RGB565, 8,192 B each, no mip levels | 65,536 B (before the wall detail: 3 tiles, 24,576 B) | FACT (format size) |
| Relief grey maps, 5 heights x 2 maps x 4,096 B (8-bit, the minus copy drawn through an inverted palette bank) | 40,960 B (before the palette banks: 1 height x 4 maps, 16,384 B) | FACT |
| Planar reflection target 128 x 64 x 2 (`gr_init`, printed as `mirror: target ...`) | 16,384 B | FACT |
| Sky window tile (SKY.BIN, loaded by `load_sky`) | 8,192 B | FACT |
| Total | 131,072 B | FACT |

Free after all of it: 5,658,368 B, against the 1,024 KB reserve (COMPUTED). Measured on the first boot that prints the line.

Palette RAM: all four 8-bit banks (4 x 256 entries) hold the relief greys (wiki/modules/game-nmap.md); no bank is free.

Main RAM of the view frame: strip vertices 2,048 x 24 B = 49,152 B, relief cells 55 x 184 B = 10,120 B. Demo ELF bss 109,932 B (MEASURED, sh-elf-size, 2026-12-04): +15,744 B against the palette batch (94,188 B), of which vertex buffer +12,288, cells +920, vertex colours (lv_col) +2,528. Measured on a clean export of 32afebf with and without the split (tools/level_bake.py, level_data.c, level_data.h, game_ao.c, game_view.h caps). ELF text 371,524 -> 394,828 B (+23,304): level_data.o +23,112 (vertices +632 x 16 = 10,112, vertex lights +632 x 6 = 3,792, faces +153 x 20 = 3,060, occluder boxes -19 x 24 = -456, cut-point blends `lv_blend` 550 x 12 = 6,600, count 4), game_ao.o +292 (the blend), game_view.o -44, alignment -56. The text is the const level tables and code, read-only, in main RAM like the rest of the image. Main RAM total +39,048 B. Start-up occlusion bake: 3,325,504 box tests against 3,351,680 before the split (the cut points blend, cast no rays), PC 26 to 27 ms against 28 to 29 ms; the SH-4 time is the boot line `AO: ...`, OPEN. Main RAM free at load end, COMPUTED from the image only: 16,777,216 B - 65,536 B below the load address - ELF 510,592 B (text 394,828 + data 5,832 + bss 109,932; 471,544 B before the split) = 16,201,088 B, less the KOS thread stacks and the audio side's heap. The walk side frees its load buffers (tiles, heights, greys). The boot line `GAME: RAM free <KB> KB (<B> B) at load end` gives the true figure, printed once after the sound load: never-claimed memory above the heap top (`mm_sbrk(0)`, up to `_arch_mem_top` less the 64 KB kernel stack) plus free heap chunks (`mallinfo().fordblks`). OPEN until a boot. The print adds 332 B of ELF text (394,828 -> 395,160).

Yard puddles, wet patch and water tag (wiki/modules/game-puddles.md): ELF text +5,516 B (level tables +4,970, code +546), bss +480 B (lv_col of 118 more vertices), VRAM 0, sound RAM 0 (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the storm). The two soft puddles as patches over a whole floor replace the cut floor: ELF text 404,372 -> 407,832 B (+3,460), bss 116,844 -> 117,100 B (+256), VRAM 0, sound RAM 0, TA up to 5,824 B with both in view (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the sky light).

Night sky loader and draw (wiki/modules/level-sky.md): ELF text +2,668 B, bss +6,348 B sky strip buffer (+6,432 B with alignment), heap 10,720 B (the mesh, kept), VRAM 8,192 B (the tile above), TA at most 6,496 B a yard frame (MEASURED: sh-elf-size, KOS build 2026-12-04, against the tree with the puddles; TA from a host sweep of 576 yard views). The load buffer of the tile (8,192 B) is freed after upload. Main RAM in all: about 19.8 KB, about 3.8 KB over the estimate of about 16 KB made before the code (the estimate left out the code and counted a smaller strip buffer).

Puddle reflection (wiki/modules/game-puddles.md): ELF text 407,832 -> 413,148 B (+5,316, with the untextured reflection and anchored strips), bss 117,100 -> 128,300 B (+11,200, the layer buffer of 448 vertices: 1.25 x the worst 354 measured), VRAM 16,384 B (the target), sound RAM 0 (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the mirror-layer dials). TA on frames with a puddle in view: the target scene at most 13,760 B + headers, the layer at most 11,360 B (MEASURED, host sweep of 512 yard views); each scene fills its own vertex buffer. bss is 11,200 B over the estimate of 0 B made before the code (the estimate left out the layer buffer: the layer is built before the reflection pass decides to run, so it needs its own).

Echo rings overlay (wiki/modules/game-echo.md), drawn only while the L trigger is held: ELF text 414,964 -> 417,788 B (+2,824), bss +0 B, VRAM 0, sound RAM 0 (MEASURED, sh-elf-size, KOS build 2026-12-04, against the tree with the flicker lamp and the ceiling rule). TA while held: mean 1,058 B, most 2,912 B measured over 103,680 host views, cap 6,560 B from the code (6 ticks a ring); 0 when not held. Against the estimate before the code (text 1.4 to 1.8 KB, bss 0, TA cap 6.9 KB): text about 1.0 KB over (the near-plane cut, run joining and the called store-queue put were under-counted), bss as estimated, TA cap 6,560 B under the 6.9 KB estimate (ticks capped at 6 a ring to pay for the 44 vertices a ring the code allows, not 40).

Flickering corridor lamp (wiki/modules/game-flick.md), off by default: ELF text 413,148 -> 414,964 B (+1,816, code), bss +0 B, VRAM 0, sound RAM 0. With the `flicker corE` line on: read-only +2,684 B against the off build (`lv_flick` +2,382, `lv_fixture` +42, `lv_vert` +128, `lv_vlit` +48, `lv_blend` +48, `lv_face` +40: sum 2,688, alignment -4), bss +1,216 B (`lv_flick_d` +1,191, `lv_col` +32: sum 1,223, alignment -7), heap at start `lv_vert_count` B freed after init, TA 256 B (the fixture) (MEASURED, sh-elf-size and sh-elf-nm, KOS build 2026-12-04, against the tree with the puddle reflection). Against the estimate before the code (read-only 2,376 B, bss 1,584 B, TA 256 B): read-only +308 B over (the fixture's level vertices were left out), bss 368 B under.
