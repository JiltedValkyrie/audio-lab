---
title: Outdoor beds of the yard (walk_out_eval, al_bed_share)
tags: [module, walk-demo, aica, sh4, tool]
updated: 2026-12-04
sources: [src/demo/walk/walk_bed.c walk_out_eval; src/core/al_bed.c; src/core/al_rooms.h; src/demo/walk/walk_audio.c; tools/game_rooms.py OUTDOOR; tools/al_bed_check.c outdoor()]
---
# Outdoor beds of the yard (walk_out_eval, al_bed_share)

**What you will learn:** how the walk demo plays the yard's wind and rain, inside the yard and through its openings from the rest of the level; the law, the tables the tool writes, the numbers, the cost, and why it is built this way.
**For:** anyone changing an outdoor sound's level, adding a source, moving the yard, or checking the sound RAM budget.

Room R03 is open to the sky. Its sounds (wind, rain) are not a point in the room: they are the whole open top. Each source has two beds on one clip: an **inside** bed, centre and enveloping, heard in the yard, and an **outside** bed, a second voice on the same clip, heard through the openings and panned toward the one it comes through. Away from the yard only the outside bed plays; deep in the yard only the inside one.

## Call order

At load (walk_audio.c): `al_bed_load` the source's clip into its inside bed, then `al_bed_share` the outside bed onto the same clip with a key-on delay. Each listener update: `walk_bed_eval`, then `walk_out_eval` (writes the outdoor beds' TL, cutoff and direction into the same `walk_bed_t`), then `al_bed_target` and `al_bed_place` for each bed. `al_bed_tick` keys the shared voice on once its delay has passed, and slews every bed's TL and cutoff.

## The law

| Part | Rule | Status |
|---|---|---|
| Inside share | the yard's equal-power share across the band of a yard opening (sin² / cos² of the band t of `walk_bed_eval`); 1 inside the yard, 0 elsewhere | FACT (code) |
| Outside share | 1 − inside: inside + outside power is 1 across the opening, no dip | FACT (code) |
| Outside distance d | distance to the nearest point of the chosen opening + `path_m` of that opening (centre to centre through other openings to the yard) | FACT (code) |
| Chosen opening | of the listener's room's openings with a path, the one with the smallest d; the last chosen one is kept until another is 0.5 m nearer (`OUT_HYST_M`), so the direction does not flip on a midline | FACT (code) |
| Outside level | TL = source TL + 8.0274 · log2(max(d, 1.5) / 1.5) + 2.6667 · hops: 3 dB a doubling past 1.5 m, 1 dB a further opening | ESTIMATE (design law, no measurement) |
| Outside cutoff | row = log2(max(d, 1.5) / 1.5) + hops − 1, linear between rows: open, 6 kHz, 4 kHz, 2.5 kHz, 1.5 kHz, held past the last | ESTIMATE (set by reasoning, no listening test yet) |
| Direction | `al_pan_index` toward the nearest point of the chosen opening's span: direct pan and rear bus with the DSP on, folded direct values with it off | FACT (code) |
| Silent | power share under 0.0001 (−40 dB), or TL past 254 | FACT (code) |

3 dB a doubling is the fall of a large area source seen from its edge (a line-like source), not the 6 dB of a point. The yard's open top is about 90 m² against a doorway of about 1 m, so a point law makes the corridor go quiet a few steps from the door, which does not match a yard full of rain.

## Tables the tool writes

`tools/game_rooms.py` writes them into `al_rooms_data.c` from the level's openings (`OUTDOOR`, `OUT_FLV_HZ` in the tool):

- `al_out_room`: the yard's room index (R03), −1 = no outdoor room.
- `al_out_src[2]`: per source the inside bed, the outside bed and the TL. Wind 3 / 4 at TL 16, rain 5 / 6 at TL 8, both clips loaded x4 (walk_audio.c `OUT_GAIN`, TD-32; ESTIMATE: set by ear on the b9 boot).
- `al_out_edge[n]`: per opening the shortest path to the yard (Dijkstra over opening centres), the openings passed after it, and whether it reaches the yard at all. `al_out_edge_count` must equal the level's `lv_edge_count`; when it does not, `walk_out_eval` changes nothing.
- `al_out_flv[5]`: the cutoff rows as AICA FLV codes 0x1F95, 0x1F26, 0x1EBD, 0x1E33, 0x1D8A.

Paths in the current level (export v5c):

| Opening | Path to the yard | Further openings |
|---|---|---|
| C10 - R03 | 0 m | 0 |
| C10 - J06 | 12.00 m | 1 |
| C07 - J06 | 13.41 m | 2 |
| C07 - R01 | 31.41 m | 3 |
| C09 - R02 | 30.03 m | 3 |

## Numbers

| Claim | Status | Evidence |
|---|---|---|
| Wind TL in the corridor 3 m from the yard opening: 24 (law 24), source TL 16 | MEASURED | host check al_bed_check, 2026-12-04 |
| Wind TL 5 m into R01 from its doorway: 60 (law 61); R02: 60. Each source's outdoor TLs moved by its own source TL change alone (wind -60, rain -76): the law and the power sum unchanged | MEASURED | host check, 2026-12-04 |
| In the hall the wind is about 15 dB under the hall bed | ESTIMATE | TL difference of the host check figures at 0.375 dB a unit |
| Inside + outside power across the yard opening within 0.5 dB of 1: worst -0.26 dB with the check's maths on SH4ZAM (shz_powf, shz_log10f; -0.36 dB with the C library before, 2026-12-04); every other line of the check's output unchanged by that switch. The 0.5 dB limit stays and the check keeps SH4ZAM as its oracle; known bias of SH4ZAM's host software path: shz_powf reads about 2.9 % low, about 0.13 dB of bias in the power sum, resolution about 0.15 dB; shz_log2f is offset +0.057 at 1.0 | MEASURED | host check sweep, 0.1 m steps, 2026-12-04 |
| Largest TL step a 0.1 m move, within 15 dB of the source: at most 6 (2.25 dB), before the slew | MEASURED | host check sweep |
| Deep in the yard: inside TL = source TL, outside silent | MEASURED | host check |
| On the junction's midline where the wind's opening switches, 40 steps of +-0.05 m: 0 direction changes (39 with the memory off) | MEASURED | host check, 2026-12-04 |
| R01 and R02 hear the wind from behind when facing away from their doorway | MEASURED | host check, pan within 34 degrees of behind |

`shz_log2f` is a bit-trick approximation: its level error is up to 0.17 dB, also at a power share of exactly 1. KOSMOS Maths has no log. The room-bed blend has the same error; the host check tolerance (0.5 dB) is set to the library's error, not tighter.

## Clips

| Clip | Format | Size | Note |
|---|---|---|---|
| `BED_WIND.PCM` | PCM16 mono, 11,025 Hz, 5.0 s loop | 110,272 B in sound RAM (32 B rounding) | from a licensed sound library; staged at build time, never in git |
| `BED_RAIN.PCM` | PCM16 mono, 22,050 Hz, 2.5 s loop (55,125 samples) | 110,272 B in sound RAM | "light rain", PlayOnLoop.com, CC BY 4.0 (THIRD_PARTY_NOTICES); cut from 5.3 s; loop seam step 0.06 dB |

Rain runs at 22,050 Hz because it is hiss: 59.8 % of its energy lies above 5.5 kHz, which 11,025 Hz would cut away. The rain loop is 2.5 s to stay inside the same sound RAM as the wind.

The outside voice keys on half a loop after the inside one (wind 2,500 ms, rain 1,250 ms), so where both play (across the yard opening) the two copies are out of step and do not sum into one louder copy.

## Cost

| Item | Value | Status |
|---|---|---|
| Sound RAM | 220,544 B (215.4 KiB; two clips of 110,272 B); the outside voices share the clips | FACT (allocation size) |
| AICA voices | +4 (27 to 31 of 64) | FACT |
| DSP steps | 0 new (44 of 128) | FACT |
| SH-4 code | +2,712 B text: al_bed.o +740, walk_bed.o +1,688, walk_audio.o +188, al_rooms_data.o +96 const | MEASURED (sh-elf-size, 2026-12-04) |
| SH-4 static RAM | +196 B (bed state, 7 beds; the last chosen opening) | MEASURED (sh-elf-size) |
| Per listener update | one pass over the openings, one log2, one sincos, one atan2 | FACT (code) |
| VRAM | 0 | FACT |

KOS path: `snd_sfx_chn_alloc`, `snd_mem_malloc`, `spu_memload`, `snd_sh4_to_aica` (AICA_CMD_CHAN, loop = 1, AICA_CH_START_DELAY) at load; key on `aica_keyon_single` from `al_bed_tick`; register words through al_shadow.c.

## Thunder

The storm's thunder follows the same law. The game posts a one-shot `WALK_SND_THUNDER` at the lightning's strike point the frame of the strike ([Storm over the yard](game-storm.md)); the audio thread queues it (two at most) and plays it distance / 343 m/s later, measured from where the listener stood at the post. Where it is heard:

| Listener | Level | Cutoff | Direction |
|---|---|---|---|
| In the yard | `THUNDER_TL` plus the inside wind bed's share | open | toward the strike |
| Elsewhere, the opening louder | `THUNDER_TL` plus the outside wind bed's extra TL (3 dB a doubling past 1.5 m, 1 dB a further opening) | the outside wind bed's cutoff row | toward the nearest point of that opening |
| No way out (both silent) | not played | | |

It is played 1 m from the listener, so the voice pool adds no distance loss: the strike's distance gives the delay only (thunder is always far). `THUNDER_TL` 17 puts its loudest 0.3 s RMS (-10.5 dBFS in the clip) at the shot's (-16.9 against -16.7 dBFS) in the yard (TD-36).

| Item | Value | Status |
|---|---|---|
| Clip | `THUNDER.PCM`, PCM16 mono 11,025 Hz, 4.9 s (54,022 samples, 108,044 B); al_clip_load allocates 108,128 B | FACT (staged size) |
| Rate | 11,025 Hz: a one-shot is capped at 65,534 samples, 2.97 s at 22,050 Hz, too short for a roll; over 99 % of the clip's energy is under 5 kHz | FACT |
| Source | first roll of "Distant Thunders", PlayOnLoop.com, CC BY 4.0, cut 1.5 s to 6.4 s, raised-cosine fades 300 / 400 ms | FACT |
| Sound RAM after load, all staged clips (thunder included) | used 974,272 B (951.4 KiB, the two 64 KiB DSP rings in it); free 926,272 B (904.6 KiB) in two blocks, 914,368 B and 11,904 B; floor 900 KiB (921,600 B) for the storm | MEASURED (host model of KOS snd_mem best fit over the walk demo's load order and the staged files; tools: none committed) |
| Without the thunder | free 1,034,400 B (1,010.2 KiB) | MEASURED (same model) |
| The load print `AL: sound RAM largest free block` | `snd_mem_available` returns the largest free block, not the sum: 892 KiB expected (914,368 B; the print divides by 1024) | FACT (KOS snd_mem.c); the boot's load print gives the figure |
| SH-4 | text +984 B (walk_audio +932, walk_bed +52), static RAM +160 B (last listener and its exposure, queue, clip) | MEASURED (sh-elf-size) |
| Voices, DSP, VRAM | 0 new (the pool), 0, 0 | FACT |

## Open

- The rain loop is 2.5 s: a repeat rhythm may be heard. Test: 30 s standing in the yard, listen for the repeat.
- Thunder level and its muffling indoors are set by reasoning only. The game posts the strikes ([Storm over the yard](game-storm.md)); a boot has not heard them yet.
- Source TLs and the cutoff rows are set by reasoning only. Test: walk from the hall to the yard and back with the beds on.

## Related

- [Wind gust schedule](walk-gust.md)
- [Tuning decisions](tuning-decisions.md)
- [Host test first](../methods/host-test-first.md)
- [The maths rule](../methods/maths-rule.md)
