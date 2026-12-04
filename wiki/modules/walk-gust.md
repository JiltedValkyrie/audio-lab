---
title: Wind gust schedule (al_sched, walk_gust)
tags: [module, walk-demo, aica, sh4, tool]
updated: 2026-12-04
sources: [src/core/al_sched.h; src/demo/walk/walk_gust.c, walk_gust.h, gust_data.c; src/demo/walk/walk_audio.c gust_apply; tools/gust_bake.py; tools/gust_check.c]
---
# Wind gust schedule (al_sched, walk_gust)

**What you will learn:** how one baked table of wind gusts drives the yard's wind and rain sound and the weather picture; the table layout, the sampler, the loop, the reads ahead, the limits, the cost.
**For:** anyone wiring the weather effect or a KOSMOS node to the gusts, changing the schedule, or tuning how much the beds swell.

The gusts are not random at run time: `tools/gust_bake.py` writes them once into `gust_data.c` (seeded, the same bytes every bake). Every reader samples the same table with `al_sched_at`, a pure function in `al_sched.h`: table, time and time ahead in; strength 0..1 and direction out; nothing kept between calls. The sound reads 8 ms ahead, the picture 33 ms ahead (and 133 ms for its own look-ahead), so each lands on the same gust at the moment it is heard or seen.

## Interface

| Name | Type | Unit | Range | Header |
|---|---|---|---|---|
| `al_sched_at(T, t_ms, ahead_ms, dir)` | function, `static inline`, returns `float` | strength | 0..1 (0 between gusts) | al_sched.h |
| `T` | `const al_sched_t *` | | a valid schedule (below) | al_sched.h |
| `t_ms` | `uint32_t` | ms of the caller's clock (its zero is the caller's choice) | 0..2^32 - 1 | al_sched.h |
| `ahead_ms` | `uint32_t` | ms added to `t_ms` | 0..2^32 - 1 (sum taken modulo 2^32) | al_sched.h |
| `dir` | `uint8_t *`, may be NULL | 256 steps a turn; degrees = dir x 360 / 256 (1.40625 degrees a step) | 0..255; 0 = the wind blows toward +z, a positive step turns toward +x (this project's convention; the weather call `sh4der_fx_wind` uses the same, see below). The walk demo's gusts blow along the rain's flow heading, within +-11 degrees; the sound does not use the direction | al_sched.h, walk_gust.h |
| Direction timing | | | the gust's own direction from its start; between gusts the last gust's; it changes only at a gust's start (strength 0 there) | al_sched.h |
| `al_sched_t.loop_ms` | `uint32_t` | ms | 1..655,350 (the u16 start in 10 ms units) | al_sched.h |
| `al_sched_t.count` | `uint32_t` | gusts | 1..any; in time order | al_sched.h |
| `al_sched_t.e` | `const al_sched_entry_t *` | | `count` entries | al_sched.h |
| `al_sched_entry_t.start` | `uint16_t` | 10 ms (`AL_SCHED_START_MS`) | 0..65,535 (0..655,350 ms) | al_sched.h |
| `al_sched_entry_t.rise` | `uint8_t` | 20 ms (`AL_SCHED_EDGE_MS`) | 1..255 (20..5,100 ms) | al_sched.h |
| `al_sched_entry_t.hold` | `uint8_t` | 20 ms | 0..255 (0..5,100 ms) | al_sched.h |
| `al_sched_entry_t.fall` | `uint8_t` | 20 ms | 1..255 (20..5,100 ms) | al_sched.h |
| `al_sched_entry_t.strength` | `uint8_t` | 1 / 255 | 0..255 = 0..1 | al_sched.h |
| `al_sched_entry_t.dir` | `uint8_t` | 256 steps a turn | 0..255 | al_sched.h |
| `al_sched_entry_t.pad` | `uint8_t` | | 0 | al_sched.h |
| Entry layout | 8 B, little-endian (SH-4 -ml), no padding (`_Static_assert`): start (2 B), rise, hold, fall, strength, dir, pad (1 B each) | | | al_sched.h |
| `walk_gust` | `const al_sched_t` | | the walk demo's schedule | walk_gust.h, gust_data.c |
| `WALK_GUST_AHEAD_VIS_MS` | macro | ms | 33 (picture: build to scan-out, about two frames; the boot's frame timing sets it) | walk_gust.h |
| Wind bed gain | `float` g into `walk_gust_tl(tl, g, 16)` | strength | 0..1 -> TL offset +8..-8 (+3 dB..-3 dB around the bed's own level) | walk_gust.h |
| Rain bed gain | `walk_gust_tl(tl, g, 8)` | strength | 0..1 -> TL offset +4..-4 (+1.5 dB..-1.5 dB) | walk_gust.h |
| AICA targets | the TL targets of the four outdoor bed voices: wind inside (bed 3), wind outside (bed 4), rain inside (bed 5), rain outside (bed 6), through `al_bed_target`; a silent bed stays silent; TL held to 0..254 | | | walk_audio.c |

Reads in a frame:

| Reader | Call | Use |
|---|---|---|
| Sound | `al_sched_at(&walk_gust, now - t0, 8, NULL)` | the four outdoor bed TL targets (walk_audio.c `gust_apply`, each listener update) |
| Picture | `al_sched_at(&walk_gust, t, 33, &dir)` | the gust level and the wind direction of the frame |
| Picture ahead | `al_sched_at(&walk_gust, t, 133, NULL)` | the picture's look-ahead level (33 + 100 ms: six frames at 60 Hz); its direction is taken from the 33 ms read |

Cost of a call: a binary search over the gusts (6 steps for 41), one smoothstep (`shz_smoothstepf`: one `fsrra` for the reciprocal, an FMA, a few multiplies), no division, no libm, no state: three calls a frame cost the same as one, about a microsecond in all (ESTIMATE).

## The smoothstep

The rise and fall use SH4ZAM's `shz_smoothstepf(x, edge0, edge1)`: 3t^2 - 2t^3 through `shz_fmaf`, with 1 / (edge1 - edge0) taken as the square of `shz_inv_sqrtf_fsrra`. The fall reads the time left to the gust's end, so one call shape covers both edges. Kosmaths has no smoothstep. On the host software path (exact 1 / sqrtf) the curve stays within 0.00001 of the plain scan over every ms of the loop (MEASURED, host check). On the SH-4, `fsrra`'s error enters the curve about 3 times over (squared reciprocal, then t in the cubic): analysed, not measured on hardware. `shz_smoothstepf_safe` (a true division) is the fallback if a later schedule needs exact edges.

## The clock and the loop

| Part | Rule | Status |
|---|---|---|
| Loop | the read time is (t_ms + ahead_ms) modulo 2^32, then modulo `loop_ms` | FACT (code) |
| Seam | the bake keeps every gust and a quiet gap of at least 1.5 s inside the loop, so the strength is 0 on both sides of the seam and the wrap is seamless | FACT (bake check) |
| Clock wrap at 2^32 ms (49.7 days) | the loop time jumps from 299,295 ms to 0 there (2^32 is not a multiple of 301,000); both lie in the quiet gap of this schedule, so the strength stays 0 across it. Another schedule must keep (2^32 - 1) mod `loop_ms` in its final quiet gap, or accept one cut every 49.7 days | MEASURED (host check) |
| Sound clock | walk_audio.c sets its zero (`gust_t0`) once at `al_audio_start`, before the audio thread starts; the picture's zero belongs to the game side and must be the same moment for the two to agree | FACT (code) |
| Read ahead | the sound reads 8 ms ahead: half a 60 Hz listener update, so a level written each update lands on its gust's time within about 8 ms; the bed slew (1 TL a ms) never lags a gust (a gust moves under 1 TL a frame). The picture reads 33 ms ahead: a frame is seen about two frames after it is built. Together sound and picture agree within about 10 ms, inside the about 45 ms audio-early tolerance of ITU-R BT.1359 | ESTIMATE (the picture's 33 ms is set from the boot's frame timing) |
| Thunder and lightning | independent: the storm's own random strikes; the thunder's level reads the outdoor beds before the gust moves them | FACT (code) |

## The schedule (tools/gust_bake.py)

| Constant | Value | Meaning |
|---|---|---|
| `SEED` | 0x4755 | the generator's seed |
| `LOOP_MS` | 301,000 | about five minutes; not a multiple of the 5 s wind loop or the 2.5 s rain loop |
| `GAP_MS` | 1,500..6,000 | quiet time after a gust's fall, before the next |
| `RISE_MS`, `HOLD_MS`, `FALL_MS` | 400..800, 300..1,500, 1,000..2,500 | the gust's edges and top |
| `STRENGTH` | 0.4..1.0 | top strength |
| `FLOW_HEADING_DEG` | 30 degrees (dir 21 after rounding to 256 steps a turn, 29.5 degrees). Frame: the gust's +z is the weather library's +z, which is the game plan's +y (north); +x is east in all three; positive turns toward +x in both, so dir 0 and flow heading 0 are the same direction | the rain's flow heading, the centre of every gust's direction; taken from tools/level_sky.py (which defines it with the flow speed for the puddles' moving ripple strips), else the bake's own constant of the same value |
| `DIR_STEP`, `DIR_SPAN` | 3, 8 steps | a random walk around the flow heading: at most 3 steps a gust, reflected at +-8 steps (+-11 degrees). Current table: dir 13..28, offsets -8..+7 |
| `DIR_SEED` | `SEED` ^ 0xF6 | the walk's own generator, picked for a mean offset near 0 with both sides reached; the timing generator keeps one unused draw a gust (`TIMING_DRAW`), so the gust times are those of the first bake |

The bake rejects, with one line an error, a schedule that a reader could not take: a loop outside 1..655,350 ms, a field outside its range, a gust that overlaps or comes within the quiet gap of the one before, a first gust inside the gap after the seam, or a last gust that leaves less than the gap before the loop end (`validate()`; a KOSMOS bake can call it). `python tools/gust_bake.py --check` fails when the committed file differs from a fresh bake; tools/checks.py runs it.

| Claim | Value | Status |
|---|---|---|
| The current schedule | 41 gusts over 301,000 ms; first start 3,040 ms, last end 293,230 ms | MEASURED (host check) |
| Strength over a loop | 0..0.996, mean 0.197; in a gust 44.5 % of the time | MEASURED (host check, 1 ms sweep) |
| Largest strength change a ms | 0.00356 (limit 0.004 = 1.5 / the shortest edge) | MEASURED |
| Binary search against a plain scan, every ms | same direction; strength within 0.00001 | MEASURED (host software path) |
| A read ahead (8, 33, 133 ms) against the later plain read | identical | MEASURED |
| Direction changes away from a gust's start | 0 | MEASURED |

## The level swing

Between gusts (strength 0) the outdoor beds sit 3 dB (wind) and 1.5 dB (rain) under the levels set by [the outdoor law](walk-outdoor.md); at full strength 3 and 1.5 dB over. The offset is span x (0.5 - g) TL units (+8 at g 0, -8 at g 1 on the wind), spans 16 and 8 (6 dB and 3 dB). With a mean strength of 0.197 the yard averages about 2 dB under the level without gusts. ESTIMATE: set by reasoning (over about 8 dB on the wind reads as pumping), not heard.

`GAME_GUST=1` (the Makefile default) builds it in; `GAME_GUST=0` leaves walk_audio.o byte-identical to the build without it (MEASURED, objdump, 2026-12-04).

## Cost

| Item | Value | Status |
|---|---|---|
| Sound RAM, voices, DSP, VRAM | 0 | FACT |
| Rodata | 340 B: 41 entries x 8 B + the 12 B schedule record | MEASURED (sh-elf-size) |
| Text | 800 B: walk_gust.o 112 B + walk_audio.o +688 B (the sampler is inline there) | MEASURED (sh-elf-size, 2026-12-04) |
| Bss | 4 B (`gust_t0`) | MEASURED (sh-elf-size) |
| CPU | one sampler call and four TL offsets a listener update; under a microsecond | ESTIMATE |
| AICA words | the four bed TL words, written only when they change (al_shadow) | FACT (code) |

KOS path: `timer_ms_gettime64` (the clock); `al_bed_target` -> al_shadow TL words; nothing new.

## Weather side

The weather effect's wind call is `sh4der_fx_wind` in sh4der-pvr: its node block and parameters are in `include/sh4der_fxbase.h` (with `sh4der_emit.h` and `sh4der_splash.h`), staging commit 691a36c, checked by that repo's `tools/check_nodes.py`. The header is the reference; this page only says what feeds it. One call a step, in the step stage, before `sh4der_fx_step`. Status: FACT (header, 691a36c); host-tested only, no console run.

| Wind call input | Feed from this table |
|---|---|
| gust level now (0..1) | `al_sched_at(&walk_gust, t, 33, &dir)` |
| gust level ahead (0..1; below 0 = not supplied) | `al_sched_at(&walk_gust, t, 133, NULL)` |
| direction, degrees (0 toward +z, 90 toward +x) | the 33 ms read's dir x 360 / 256: the same convention |
| base and peak wind speed | the game's choice: calm and full gust |

Splash and puddle calls: in sh4der-pvr staging (include/sh4der_splash.h, include/sh4der_puddle.h; node blocks in the headers); their response to the gust is not wired here: PLANNED.

## Open

- The picture's read ahead (33 ms) is a placeholder until the boot measures build-to-scan-out.
- The swing (6 dB wind, 3 dB rain) has not been heard. Test: stand in the yard for a minute, then in the corridor by the yard door.
- The picture side's clock zero must be the sound's `gust_t0` moment; set when the weather effect lands.

## Related

- [Outdoor beds of the yard](walk-outdoor.md)
- [Walk demo audio thread](walk-audio.md)
- [Storm over the yard](game-storm.md)
- [Tuning decisions](tuning-decisions.md)
