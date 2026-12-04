---
title: Flickering corridor lamp (game_flick)
tags: [module, walk-demo, sh4, graphics, lighting, tool]
updated: 2026-12-04
sources: [src/demo/walk/game_flick.c/.h; src/demo/walk/game_ao.c/.h; src/demo/walk/game_app.c; tools/level_bake.py; tools/level_ao.c; tools/level_lights.cfg; host checks]
---
# Flickering corridor lamp (game_flick)

**What you will learn:** how one lamp of the walk level flickers now and then, what the build step prepares for it, how the colours move and come back exactly, its fixture on the ceiling, what it costs, and how it is turned on.
**For:** anyone changing the level light, the lamp, or the flicker look.

One lamp named in `tools/level_lights.cfg` with `flicker NAME` dips twice in a short burst every 8 to 15 s. Its own light share goes down and up on the vertices it lights; every other lamp, the ambient part and the occlusion stay as they are. Silent: no sound event.

## Switch

- **Off by default.** The cfg holds the line commented out: `# flicker corE`. Off, the bake writes empty tables (`lv_flick_count` 0, `lv_fixture_count` 0), no fixture face, and every other table of `level_data.c` is the same as without the feature. `gfl_tick` then returns at once.
- **On:** remove the `#` and rebake. `level_ao.c` skips the `flicker` key; `level_bake.py` reads it (`read_flicker`) and refuses a name that is not a lamp.

## What the build writes (level_data.c)

| Table | Content | Size |
|---|---|---|
| `lv_flick` | vertices that follow the lamp, sorted: vertex, the lamp's Lh share r g b (0 for a blend point) | 6 B a vertex |
| `lv_flick_d` | RAM: each listed vertex's colour step from lamp on to off, written at start | 3 B a vertex |
| `lv_fixture` | fixture vertices: vertex, colour, 1 = diffuser, 0 = housing | 6 B a vertex |

- **The lamp's share:** `level_ao` runs twice, the second time with a copy of the cfg without that lamp line (`lights_without_<name>.cfg` in the `level_ao` scratch folder). The share is Lh with the lamp less Lh without it, a vertex and channel.
- **Who is listed:** every vertex with a share above 0 that casts its own light (not a blend point, not a fixture vertex), then every blend point (panel cut point, puddle patch vertex) with a listed corner, repeated until no new one. A blend point's colour comes from its corners, so it moves with them.

## How the colours move

- **Start (`gfl_init`, after `gao_bake`):** the on colours are kept in `lv_flick_d`; `gao_recolour` redoes the colour pass with the listed shares taken off (the off colours, with the same occlusion bytes, blends and wet floor); the step is on less off a channel; `gao_recolour` without a list puts the on colours back. Then the fixture is painted.
- **A level q (0..255):** a listed colour shows `on - step x (255 - q) / 255`, rounded. On a frame the level changes, `show` rebuilds on from the shown colour and the old level, then writes the new level. The rebuild is exact, so no copy of the on colours is kept: 3 B a vertex.
- **Burst:** five frames, levels 255, 115, 217, 89, 255 (`gfl_burst`): full, a dip, nearly back, a deeper dip, full. Gap 8 to 15 s (`GFL_GAP_MIN_MS`, `GFL_GAP_MAX_MS`), linear congruential step on `FLICK_SEED` (`game_app.c`): the same seed gives the same bursts.
- **Photosensitive safety:** ITU-R BT.1702 and WCAG 2.3.1 allow at most 3 flashes in one second. A burst is two dips in 83 ms, bursts at least 8 s apart: at most 2 in any second.

## Fixture

- **Where:** on the ceiling face over the lamp, in the room whose plan holds the lamp, the housing 0.5 cm and the diffuser 1 cm under the ceiling (`FIX_DROP`), facing down (`fixture_faces`).
- **Diffuser:** 1.20 x 0.15 m (`FIX_HALF`), colour (226, 238, 255) x 0.80 (`FIX_CAP`) = (181, 190, 204) at full level, times the lamp level. Untextured, opaque, not shaded by the occlusion.
- **Housing:** the diffuser plus a 4 cm rim (`FIX_RIM`). Its corners take the ceiling's colour at that spot (a blend of the ceiling face that holds each corner, like a cut point) plus 8 a channel (`FIX_LIFT`). It does not follow the lamp level.
- **Light:** the fixture faces are not occluders and cast no lamp shadow (left out of the `level_ao` triangles).

## Numbers (corridor E lamp, export v5c)

| Item | Value | Status |
|---|---|---|
| Listed vertices | 398: 254 own, 144 blend points; Lh share max 46 a channel | MEASURED (bake output) |
| Colour step | max 81 a channel, mean 11.8; all 398 move | MEASURED (host) |
| Fixture | 8 vertices, 2 faces; level vertices 4,071 -> 4,079, faces 1,145 -> 1,147, blends 732 -> 736 | MEASURED (bake output) |
| Other lamps' light | no vertex's A or Lh changes; the tables shift by the 8 inserted vertices only | MEASURED (diff of the two bakes) |
| Exact return | 10 min at 60 Hz: 52 bursts, gap 8,117 to 14,816 ms, 104 dips, at most 2 a burst; on every full-level frame all 4,079 colours equal the on colours | MEASURED (host) |
| Start-up time on a PC | under 0.1 ms for two colour passes | MEASURED (host, not the SH-4) |
| Start-up time on the SH-4 | printed once: `FLICK: <n> verts follow the lamp, fixture <n> verts, <us> us` | OPEN until a boot |

## Cost

| Item | Off (default) | On (corridor E) | Status |
|---|---|---|---|
| ELF text | +1,816 B code (game_flick.o, `gao_recolour`, the wiring) | +2,684 B read-only more, against the off build: `lv_flick` +2,382 (2,388 less the 6 B empty row), `lv_fixture` +42 (48 less 6), `lv_vert` +128 (8 x 16), `lv_vlit` +48 (8 x 6), `lv_blend` +48 (4 housing rows x 12), `lv_face` +40 (2 x 20); sum 2,688, alignment -4 | MEASURED (sh-elf-size, sh-elf-nm, KOS build) |
| bss | +0 B (3 B fits in alignment) | +1,216 B against the off build: `lv_flick_d` +1,191 (1,194 less the 3 B empty row), `lv_col` +32 (8 x 4); sum 1,223, alignment -7 | MEASURED |
| Heap at start | 0 | `lv_vert_count` bytes for the occlusion bytes, freed after `gfl_init` | FACT (code) |
| TA | 0 | the fixture: 2 strips of 4 vertices, 256 B | FACT (code) |
| CPU a frame | one test | 4 frames a burst: 398 vertices x 3 channels and 4 diffuser vertices rewritten | FACT (code) |
| VRAM, sound RAM | 0 | 0 | FACT |

## Open

| Check | What to look for | Status |
|---|---|---|
| Look on hardware | the dips read as a tired tube, not a strobe; the diffuser reads lit at full | OPEN until a boot with the line on |
| Start-up time | the `FLICK:` line | OPEN until a boot |

## See also

- [Level occlusion baked at start](game-ao.md)
- [Storm over the yard](game-storm.md)
- [Puddles in the yard](game-puddles.md)
