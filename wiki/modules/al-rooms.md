---
title: Room tables of the walk demo (al_rooms)
tags: [module, aica, dsp, walk-demo]
updated: 2026-12-04
sources: [src/core/al_rooms.h, tools/game_rooms.py, tools/rooms_bake.py, tools/knockgen.py]
---
# Room tables of the walk demo (al_rooms)

**What you will learn:** what the walk demo's per-room audio tables hold, which tool writes them and what they cost.
**For:** anyone changing a room's reverb, bed, the azimuth mapping or the outdoor beds.

tools/game_rooms.py writes al_rooms_data.c (GENERATED) from the room bake (tools/rooms_bake.py). al_rooms.h declares the tables and `al_pan_index`.

| Table | Rule | Status |
|---|---|---|
| `al_rooms` | reverb preset a room; index = the level's room index (level_data.c, the mailbox room field); the same 44-step program as the Knock (al_dsp_data.h `al_mpro`). `has` 0 = no preset baked, keep the current reverb. `cls` delay class 0 small, 1 medium, 2 large: rooms of one class share the MADRS, so a move between them is a COEF morph, no ring clear. `send` = reverb feed IMXL step; `rt_ms` = design RT, for the screen and notes | FACT (code) |
| `al_pan` | 64 entries, entry i = -180 + i x 5.625 degrees, 0 = ahead, + = right. The Knock's mapping (tools/knockgen.py place): front 60 degrees direct pan, beyond that the direct level falls and the rest goes to the Ls / Rs / Cs bus of the sign-only encoder. `fdl` / `fdp` = direct values with the encoder or the DSP off | FACT (code) |
| `al_bed_rooms` | ambient bed a room (tools/game_rooms.py BED): which bed (al_bed.h), its TL and cutoff; the other beds are silent | FACT (code) |
| Outdoor beds | see [walk-outdoor](walk-outdoor.md) | FACT (code) |
| `al_pan_index` | plan offset (dx, dy) m from a listener facing yaw (radians) to an `al_pan` index; within 0.3 m in plan: straight ahead | FACT (code) |

## Cost

| Item | Value | Status |
|---|---|---|
| SH-4 RAM, const | 1,604 B: rooms 10 x 122 B = 1,220 B + azimuth table 384 B; bed table 40 B | MEASURED (sh-elf-size) |
| AICA RAM | 0 (the Knock's ring) | FACT |
| DSP steps | 0 new | FACT |
| The style pass of al_rooms.h (header, one field a line, comments under 100 columns, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

## Related

- [DSP engine](al-dsp.md)
- [Ambient beds](al-bed.md)
- [Outdoor sound](walk-outdoor.md)
