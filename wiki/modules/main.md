---
title: Disc streaming check (main)
tags: [module, app, sh4, streaming, aica]
updated: 2026-12-04
sources: [src/apps/main.c at commit 968aba6; Makefile (APP); docs/AUDIO.md, streaming section]
---
# Disc streaming check (main)

**What you will learn:** what the default program does, how its music reaches the sound chip without waiting on the disc, which KOS calls it uses, and what it costs.
**For:** anyone changing the disc streaming path or using the default program to check a disc image.

The default program (`APP=main`, the Makefile's default) shows one VQ still and loops one ADPCM stereo music file from the disc until START is pressed. A reader thread owns every disc read and fills a read-ahead ring in main RAM; the `snd_stream` fill callback only copies from that ring, so a slow disc read becomes a ring underrun count, not a stall inside the stream poll. The assets (`/cd/TITLE.DT`, `/cd/TITLE.ADP`) are made at build time by `tools/build_assets.py` from the user's own disc; nothing from a disc is in the repository.

## Call order

1. `pvr_init_defaults`, 640 x 480 RGB565.
2. Load the still (`still_load`): DT file header, then `pvr_mem_malloc` and `pvr_txr_load`.
3. Allocate the stage and the ring, open the music file, start the reader thread and wait until the ring is full (the first fill must not wait on the disc).
4. `snd_stream_init_ex(2, RING_BYTES)`, `snd_stream_alloc(music_fill)`, `snd_stream_start_adpcm` at 48,000 Hz stereo, then the poll thread (`snd_stream_poll` every 20 ms).
5. Frame loop: read the controller (START quits), fade the still in over 90 frames, draw one textured quad letterboxed to 16:9.
6. On exit: print the underrun count, stop and destroy the stream, close the file, free the texture.

## Claims

| Claim | Status | Evidence | Source |
|---|---|---|---|
| KOS path: PVR direct submit of one textured quad (`pvr_prim`), `snd_stream` with ADPCM (hardware decode, KOS DMA split), controller via maple. | FACT | the calls in the file | src/apps/main.c |
| The ring is 8 blocks of 16 KB = 128 KB of main RAM. At 4-bit ADPCM, 48,000 Hz, 2 channels (48,000 B/s) that holds about 2.7 s. | ESTIMATE | 131,072 B / 48,000 B/s = 2.73 s; the earlier source comment said 0.7 s, which does not match this arithmetic | src/apps/main.c, RING_BLOCKS |
| Main RAM about 144 KB: the 128 KB ring and a 16 KB stage. | ESTIMATE | sum of the two `memalign` sizes; heap overhead not counted | src/apps/main.c |
| Sound RAM about 64 KB: two stream buffers of `SND_STREAM_BUFFER_MAX_ADPCM` (32 KB less 64 B). | ESTIMATE | KOS constant x 2 channels | src/apps/main.c, RING_BYTES |
| VRAM about 130 KB for a 1024 x 512 VQ still; disc about 4.4 MB music and 130 KB still. | ESTIMATE | example figures from a reference title screen, not measured for this build | earlier file header |
| The stage is 16 KB: one disc read, a CD sector multiple. | FACT | STAGE_BYTES | src/apps/main.c |
| A reader thread owning all disc reads, with the poll copying from RAM only, follows the streaming notes from an earlier Dreamcast port. | REPORTED | docs/AUDIO.md, streaming section | docs/AUDIO.md |
| The DT still has a 32-byte header; the data starts at (byte 9 + 1) x 32. | FACT | KOS utils/pvrtex/file_dctex.h | src/apps/main.c, still_load |
| One behaviour change (print only): the VRAM print `TITLE: still ..., VRAM free %lu KB` divided by 1024; it now divides by 1000, so its KB matches the VRAM ledger (1 KB = 1000 B). The printed number is about 2.4 % larger for the same free VRAM; nothing else changes. | FACT | the printf in main; object diff: the divisor constant and nothing else | src/apps/main.c |
| The style pass of main.c (braces, one statement and one declaration a line, long lines wrapped) changes no byte of any src object. | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 | src/apps/main.c |

## Open

- The ring length in seconds: the old comment (0.7 s) and the arithmetic (2.7 s) disagree. Test: pause the reader with the ring full and count frames until the first underrun.
- Underruns on hardware with a slow GD-ROM read: the program prints the count on exit. Test: run from a disc image, play 10 minutes, read the count.

## Related

- [Pistol and shot (game_gun)](game-gun.md): the module page format.
- [Host test first](../methods/host-test-first.md)
