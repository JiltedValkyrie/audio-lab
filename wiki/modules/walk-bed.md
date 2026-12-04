---
title: Room beds and reverb by position (walk_bed)
tags: [module, walk-demo, aica, dsp, sh4]
updated: 2026-12-04
sources: [src/demo/walk/walk_bed.c, src/demo/walk/walk_bed.h, tools/al_bed_check.c, tools/game_rooms.py]
---
# Room beds and reverb by position (walk_bed)

**What you will learn:** how the walk demo sets each ambient bed's level and the reverb mix from where the listener stands, the law behind both, the guards, and the cost.
**For:** anyone changing the blend band, a room's bed or preset, or the reverb class swap.

Everything here is a function of position only: no time ramp. Standing still holds; walking back reverses the change exactly. The slew that turns a level step into a fade is in [Ambient beds](al-bed.md). The outdoor beds (the yard's wind and rain) are set after this by `walk_out_eval`, see [Outdoor beds of the yard](walk-outdoor.md).

## Call order

Each listener update: `walk_bed_eval(x, y, room, &o)`, then `walk_out_eval(x, y, yaw, room, &o)`, then `walk_rev_mix(&o, cur_cls, coef, &send, &feed_tl)`. `walk_out_reset` after a jump or a new level.

## Bed blend

| Part | Rule | Status |
|---|---|---|
| Band | the nearest opening (`lv_edge`) of the listener's room within `WALK_BED_BAND_M` (1.5 m) of its floor span | FACT (code) |
| t | distance along the opening's normal, from -1.5 m (room a side, t = 0) to +1.5 m (room b side, t = 1); 0.5 on the line. The normal points toward room b's plan centre | FACT (code) |
| Gains | equal power: g_a = cos(t pi/2), g_b = sin(t pi/2). Rooms sharing a bed add power (cos² + sin² = 1): no dip | FACT (code) |
| Away from every opening | the room's own bed at its TL, t = 0, `rb` = -1 | FACT (code) |
| Bed TL | base TL - 8.0274 · log2(power): power halved = -3.0103 dB = 8.03 TL units at 0.375 dB a unit | FACT (code) |
| One TL a bed | rooms on the same bed carry the same TL; `tools/game_rooms.py` asserts it | FACT (tool) |
| Cutoff | the cutoff (FLV) of the louder side | FACT (code) |
| Silent | power under 0.0001 (-40 dB), or TL past 254. The target then jumps one step (about TL 187 to 255; TL 187 is already about -70 dB); the bed slew of 1 TL a ms turns that jump into a 68 ms fade | FACT (code), dB figures ESTIMATE (0.375 dB a unit) |

## Reverb weights

| Part | Rule | Status |
|---|---|---|
| Which openings | ALL openings of the room within the band, not the nearest: the junction has four, and its centre lines tie | FACT (code) |
| Weights | the room 1; each neighbour tan²(t pi/2), t from the room's side toward the neighbour, clamped to at most 0.5 inside the room. One opening gives cos² / sin², the bed's own blend. Continuous in position, no tie flip | FACT (code) |
| Guard | a weight of 1e12 when cos(t pi/2) is under 1e-6; with t clamped to 0.5 it is never reached | FACT (code) |
| Slots | `WALK_REV_N` 5: the room and at most 4 openings | FACT (code) |
| Room with no preset (the junction) | hands its weight to its neighbours that have one, equally (at most 8 neighbours) | FACT (code) |
| Delay class | weights summed per class (3 classes). The current class stays while its share is at least 0.5 - `WALK_REV_HYST` (0.05): a swap at a 0.55 share forward, 0.45 back, so no chatter on the line (the hall door) | FACT (code) |
| COEF | the weighted mean over the class's rooms of each 13-bit signed COEF word, rounded half away from zero | FACT (code) |
| Send | one IMXL step for the class (its highest); each room's lower step goes to the feed voice's TL, 8 TL (3 dB) a step, weighted: continuous, no 3 dB jump when the heaviest room changes | FACT (code) |
| No preset in reach | returns -1: the caller keeps the reverb it has | FACT (code) |

## Outdoor cutoff rows

`out_flv(k)`: row 0 up to the first doubling of distance past 1.5 m, then one row a doubling (and one a further opening), linear between rows, held past the last row of `al_out_flv`. The law and the rows are in [Outdoor beds of the yard](walk-outdoor.md).

## Checks

| Claim | Status | Evidence |
|---|---|---|
| Gains monotonic across each band, power sum 1, walking back gives the same TL at the same spot, standing still holds | MEASURED | host check tools/al_bed_check.c |
| Reverb COEF along a straight walk: largest change per 0.1 m step against the word's spread; class swaps counted | MEASURED | host check tools/al_bed_check.c rev_walk |
| The style pass of walk_bed.c and walk_bed.h (header, docs, braces, one statement and one declaration a line, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

## Cost

| Item | Value | Status |
|---|---|---|
| SH-4 static RAM | 0 for the room blend; the outdoor part keeps one int (the last chosen opening) | FACT (code) |
| Const data | 0 new: reads `lv_edge`, `al_bed_rooms`, `al_rooms` | FACT (code) |
| Per listener update | at most 9 openings tested, 1 sincos and up to 3 log2 for the blend, plus one sincos per opening in reach for the reverb weights | FACT (code) |
| Sound RAM, voices, DSP steps, VRAM | 0 | FACT |

Maths: SH4ZAM (`shz_sincosf`, `shz_log2f`, `shz_vec2_*`, `shz_lerpf`, `shz_clampf`, `shz_saturatef`); the host check uses SH4ZAM's portable C path. `shz_log2f` errs by up to 0.17 dB, see [Outdoor beds of the yard](walk-outdoor.md).

## Related

- [Ambient beds](al-bed.md)
- [Outdoor beds of the yard](walk-outdoor.md)
- [DSP engine](al-dsp.md)
