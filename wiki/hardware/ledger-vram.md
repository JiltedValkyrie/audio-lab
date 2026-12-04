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

1,024 KB free minimum after load (Lead, 2026-12-04). A build that leaves less is sent back.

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

The worst yard frame (about 80 KB of vertex data, plus about 16.5 KB for a mirror scene) uses under a fifth of one vertex buffer.

## Textures

| Item | Bytes | Status |
|---|---|---|
| Level colour tiles, 8 x 64 x 64 RGB565, 8,192 B each, no mip levels | 65,536 B (before the wall detail: 3 tiles, 24,576 B) | FACT (format size) |
| Relief grey maps, 5 heights x 2 maps x 4,096 B (8-bit, the minus copy drawn through an inverted palette bank) | 40,960 B (before the palette banks: 1 height x 4 maps, 16,384 B) | FACT |
| Planar reflection target 128 x 64 x 2 | 16,384 B | FACT, planned |
| Sky | 8,192 B | FACT (tracker F-GAME-SKY) |
| Planned total | 131,072 B | FACT |

Free after all of it: 5,658,368 B, against the 1,024 KB reserve (COMPUTED). Measured on the first boot that prints the line.

Palette RAM: all four 8-bit banks (4 x 256 entries) hold the relief greys (wiki/modules/game-nmap.md); no bank is free.

Main RAM of the relief cells at `GV_NM_CELLS` 50: 9,200 B. Demo ELF bss 94,188 B against 91,948 B for a clean build of 68dc415: +2,240 B (MEASURED, sh-elf-size, both KOS builds 2026-12-04).
