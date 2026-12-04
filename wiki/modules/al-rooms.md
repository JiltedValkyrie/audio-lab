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

## Bake inputs

| Input | Value | Status |
|---|---|---|
| Bed a room type (tools/game_rooms.py BED) | bed 0 hall, 1 corridor, 2 small room; junction = corridor bed; TL about -30 dB under the demo level, start soft; cutoff open, a closet and an alcove 4 kHz (small, soft: darker) | ESTIMATE (set by ear) |
| Outdoor bed TL and outside cutoff (OUTDOOR, OUT_FLV_HZ) | see [walk-outdoor](walk-outdoor.md) | ESTIMATE |
| Absorption (tools/rooms_bake.py ALPHA) | 500 Hz and 4 kHz rows of [room acoustics sources](../research/room-acoustics-sources.md) section 1; concrete_rough 4 kHz DISPUTED; plaster = the library's hard-surface average, plaster-only value OPEN; metal has no row (OPEN); carpet_soft = the 10 mm soft carpet row, the level's carpet thickness unknown (OPEN); open doorway 1.0 is a convention (textbook source OPEN); origin of each row OPEN | REPORTED |
| Air (AIR_4K) | 4.1e-3 1/m energy at 4 kHz, 20 C, 50 to 70 % humidity; 500 Hz taken as 0 | REPORTED (4 kHz), OPEN (500 Hz) |
| Geometry (tools/rooms_bake.py input) | from the room export; its own note says the room cut is a plan-box heuristic | ESTIMATE |
| Materials | the export has no material per face yet; every room gets the bare shell below unless it carries a "materials" object {floor, wall, ceiling}. In the v2 export: floor tag = dominant floor face tag by area, wall tag = dominant wall segment tag by area, ceiling = the floor tag (one material per room for floor and ceiling); carpet has no thickness in the export, so carpet_soft | PLACEHOLDER (bare shell); ASSUMPTION (ceiling = floor); OPEN (carpet thickness) |
| Openings | only portals in the export count; doorways without a portal (corridor ends, the alcove side, the junction) are missing, so such a room shows a longer RT than it will have (the table says so per room); portals of unknown state count as closed. v2: open floor connections become open portals, area = floor-edge width x the lower room height; door portals from the portals list | FACT (code) |
| Door open area (DOOR_OPEN_TO_LEAF) | True = width x the door leaf's top (doors[] part 'leaf', bounds_max z), the mesh hole above it taken as a fixed transom (the level author's reading, to be confirmed); False = the full mesh hole (opening_area_m2) | ASSUMPTION |
| Host model numbers (tools/knockgen.py, rooms_bake.py) | the step-loop model is not the chip: every number it prints is a host value until a capture says otherwise | ESTIMATE |
| Default shell (DEFAULT_SHELL) | floor concrete_smooth, wall concrete_rough, ceiling plaster: a placeholder until per-room materials | FACT (code) |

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
