---
title: Tuning decisions behind code constants
tags: [module, tuning, provenance, walk-demo, knock-demo, tools]
updated: 2026-12-04
sources: [src/demo/knock, src/demo/walk, src/apps, tools/ at commit b479bab and its history]
---
# Tuning decisions behind code constants

**What you will learn:** where a constant's value came from (a design pick, a look mock, a listening test, a milestone pick, a review, a project rule), with the date, for the constants whose source comments used to say who chose them.
**For:** anyone changing one of these values who needs to know what set it and what test would justify a change.

Source comments state what a value does, not who chose it. The kind of origin and its date are kept here; the row ID is stable. A value set by a look or listening test is OBSERVED (no figure comes from the test itself); a value from a mock or a model is ESTIMATE. Dates are the date of the decision where the comment gave one, otherwise the date the value first appears in the repository history.

## Claims

| ID | Constant or choice | Value | Origin | Date | Status | Source |
|---|---|---|---|---|---|---|
| TD-01 | Knock screen layout, colours, formulas | every number in knock_screen.c / .h | look mock | 2026-12-03 | ESTIMATE | src/demo/knock/knock_screen.c, knock_screen.h |
| TD-02 | `START_MS` (knock.c): side ticks fade in before script t = 0 | 500 ms | design pick | 2026-12-03 | OBSERVED (not recorded) | src/demo/knock/knock.c |
| TD-03 | `S_K` (knock_screen.c): S bar peak drop | 0.7381 (the 20 % drop) | design pick, from the look mock | 2026-12-03 | ESTIMATE | src/demo/knock/knock_screen.c |
| TD-04 | `KS_FADE` at 0:25 (knockgen.py): fade to black | 1 s | design pick | 2026-12-03 | OBSERVED (not recorded) | tools/knockgen.py |
| TD-05 | `shz_expf` error over [-10, 0], the reason the knock decays use `ksma_expf` | +2.0 % / -3.9 % relative | host probe | 2026-12-03 | REPORTED | src/demo/knock/knock_screen.c |
| TD-06 | Knock screen state names (KS_WAITING, KS_RUNNING) | knock_screen.h | proposed by the screen side to the engine | 2026-12-03 | FACT | src/demo/knock/knock_screen.h |
| TD-07 | Cue table type `ks_cue_t` (knock_script.h) | draft; the engine owns the table and the script clock, the screen reads it | proposed by the screen side to the engine; still a draft | 2026-12-03 | FACT | src/demo/knock/knock_script.h, knock_data.h |
| TD-08 | Pistol pose, scale, colours, light weights; `GAIN` 1.4 (not 2.2); smaller rear sight 0.006 x 0.004 x 0.006 m | as in tools/gun_model.py | look mock v2 | 2026-12-03 | ESTIMATE | tools/gun_model.py, src/demo/walk/gun_data.h |
| TD-09 | Level light | tools/level_lights.cfg | look mock | 2026-12-03 | ESTIMATE | tools/level_lights.cfg |
| TD-10 | Light of the source .blend (z 5.9 m, above the 4 m ceiling) | not used | look mock | 2026-12-03 | FACT | tools/level_lights.cfg |
| TD-11 | Wall panel joint: the line where two cast-concrete wall panels meet, drawn at weight 0.77 (floor tile joint 0.74, room E tile joint 0.76) | thin, quiet up close | design pick | 2026-12-03 | OBSERVED (not recorded) | tools/level_tiles.py |
| TD-12 | Walk bed and reverb blend by listener position, no time ramp | walk_bed.h | design spec | 2026-12-03 | FACT | src/demo/walk/walk_bed.h |
| TD-13 | `WALK_BED_BAND_M` | 1.5 m each side of an opening | design spec | 2026-12-03 | FACT | src/demo/walk/walk_bed.h |
| TD-14 | Bed levels by room type (game_rooms.py BED) | TL 56 / 60 / 64 (hall, corridor, small room), -21 / -22.5 / -24 dB; was 80 / 84 / 88, +9.0 dB each on the owner's b9 boot ("very quiet"); at the ear about -30 / -35 / -38 dBFS RMS (clip RMS -9.1 / -12.3 / -14.4 dBFS) | owner listening test b9, raised one step; set further by ear | 2026-12-04 | ESTIMATE (heard level from staged clip RMS) | tools/game_rooms.py |
| TD-15 | Knock pick K3, door pick D4 | knock_picks.cfg | design pick; K3 stays the default until a listening choice between K3 and K6 | 2026-12-03 | OBSERVED (not recorded) | tools/knock_picks.cfg |
| TD-16 | Game disc clips (steps, hit, ping, shot) | knock_picks.cfg | milestone pick | 2026-12-03 | FACT | tools/knock_picks.cfg |
| TD-17 | Soft steps fall back to the concrete clips if no file is found | no extra sound RAM | budget ruling | 2026-12-03 | FACT | tools/knock_picks.cfg |
| TD-18 | Ambient beds staged after review | knock_picks.cfg | review sent back, then staged | 2026-12-03 | FACT | tools/knock_picks.cfg |
| TD-19 | Hall feed 6 dB lower (`HALL_IMXL` 11), hall RT cap 2.5 s, damping change (an R03 cap of 1.5 s was dropped 2026-12-04, see TD-27) | knockgen.py, rooms_bake.py DESIGN_CAP | listening test, build b3: the hall tail heard as on top of the listener and very long | 2026-12-03 | OBSERVED | tools/knockgen.py, tools/rooms_bake.py |
| TD-20 | No tones, sweeps or noise in a test or on the disc; every test sound soft | t0_lock.c, stage_knock.py, knockgen.py | project rule | 2026-12-03 | FACT | src/apps/t0_lock.c, tools/stage_knock.py, tools/knockgen.py |
| TD-21 | T0 lock test judged by ear, faintest phase first | retired as a listening test, code kept | listening test design | 2026-12-03 | FACT | src/apps/t0_lock.c |
| TD-22 | Door open area up to the leaf top (`DOOR_OPEN_TO_LEAF`) | True | level author's assumption, to be confirmed | 2026-12-03 | ESTIMATE | tools/rooms_bake.py |
| TD-23 | Numbered images | come from the release process, not tools/build.ps1 | project rule | 2026-11-29 | FACT | tools/build.ps1 |
| TD-24 | Scratch output | outside the system drive; working folder kept, deleted by hand only | project rule | 2026-12-03 | FACT | tools/level_bake.py |
| TD-25 | Surface tag table for AL_EV_STEP / AL_EV_IMPACT; level rooms export | consumed by the engine and the acoustics bake | interface | 2026-12-03 | FACT | tools/level_bake.py, tools/export_level_rooms.py |
| TD-26 | blender_sealed_qem.py | MIT, ported from an earlier Dreamcast port by the same author | licence | 2026-11-29 | FACT | tools/lod/blender_sealed_qem.py, THIRD_PARTY_NOTICES |
| TD-27 | R03 yard reverb: open top (sky as an opening, alpha 1.0), physical value kept, no design cap | Eyring RT500 0.36 s, RT4k 0.34 s, send step 13, delay class small (same as C10: a COEF morph at the yard opening, no ring clear) | design ruling: open sky is short and dry, the contrast with the hall is the point | 2026-12-04 | ESTIMATE (bake of export v5b: volume 274.5 m3 closed by the export's top plane, open area 90.0 m2) | tools/rooms_bake.py |
| TD-28 | `GN_RELIEF` (game_nmap.h): depth of the wall height tile's full range | 3.0 texels (was 2.0) | look mock of height tile v2 | 2026-12-04 | ESTIMATE | src/demo/walk/game_nmap.h |
| TD-29 | `GN_GAIN` (game_nmap.h): highlight gain on SH4DER_NORMALMAP_STRENGTH | 4.5 (was 1.5, 1.0) | per-corner half vector: 4.5 matches the b8 relief strength on host stills | 2026-12-04 | OBSERVED | src/demo/walk/game_nmap.h |
| TD-30 | `GN_CAP` (game_nmap.h): the most a normal map cell's highlight adds over the lit picture | 0.85 of it (the weights' sum x strength held to 0.85 at each corner in game_view.c add_cell; per cell before 2026-12-04) | look mock of height tile v2 | 2026-12-04 | ESTIMATE | src/demo/walk/game_nmap.h, game_view.c |
| TD-31 | `ao_strength` (tools/level_lights.cfg): occlusion look | 2.0 = STRONG (the share squared) | look choice from host stills, plain against strong | 2026-12-04 | OBSERVED (not recorded) | tools/level_lights.cfg |

## Open

- The OBSERVED rows marked "not recorded" have no test record. Test: repeat the look or listening test and record date and result here.
| TD-32 | Outdoor source TL (`OUTDOOR` in game_rooms.py) and load gain (`OUT_GAIN`, walk_audio.c) | wind TL 16, rain TL 8, both clips loaded x4 (+12.04 dB): wind +6.0 dB, rain +9.0 dB over the file; was TL 76 / 84 at x1 (-28.5 / -31.5 dB): wind +34.5 dB, rain +40.5 dB. Deep in the yard about -32.9 / -30.6 dBFS RMS, together about -28.6, 12 dB under the shot (was -67.4 / -71.1: about inaudible). Peaks after the gain -8.8 / -2.4 dBFS: nothing held at full scale | owner listening test b9 ("thunderstorm very quiet"); the clips are quiet files (RMS -38.9 / -39.6 dBFS) and TL only cuts, so the rise above the file is a load gain (TD-39) | 2026-12-04 | ESTIMATE (heard level from staged clip RMS) | tools/game_rooms.py, src/demo/walk/walk_audio.c, wiki/modules/walk-outdoor.md |
| TD-33 | Outdoor law and outside cutoff (`OUT_NEAR_M`, `OUT_TL_HOP`, `OUT_FLV_HZ`); outside voice key-on lag | 3 dB a doubling past 1.5 m, 1 dB a further opening; open, 6, 4, 2.5, 1.5 kHz a doubling; lag half a loop (wind 2,500 ms, rain 1,250 ms) | design spec: area source, approved in review | 2026-12-04 | ESTIMATE | src/demo/walk/walk_bed.c, src/demo/walk/walk_audio.c, tools/game_rooms.py |
| TD-34 | Barrel blast level (`BLAST_TL`, walk_audio.c) | TL 40: 6 dB under the shot by RMS of the first 0.3 s; the clip and the shot peak alike (-0.3 and -0.5 dBFS), the blast is 8.8 dB louder by RMS | cap rule: no sound louder than 6 dB under the loudest existing one (retired for thunder 2026-12-04, owner-ordered: TD-36); clip pick by fastest decay of 18 candidates | 2026-12-04 | MEASURED (clip levels), ESTIMATE (the cap reading by RMS) | src/demo/walk/walk_audio.c, tools/knock_picks.cfg |
| TD-35 | Metal clang pitch (`CLANG_FREQ`) and splash layer level (`SPLASH_TL`, `SPLASH_GAIN`) | hit and ping at 16,538 Hz (3/4 rate, a fourth lower); splash TL 11 on a clip loaded x2 (+1.9 dB over the file; was TL 48, -18.0 dB): raised +19.9 dB with the step, so it keeps its place under the step | design spec: a heavier body from the nail clips; the splash sits under the step | 2026-12-04 | ESTIMATE | src/demo/walk/walk_audio.c |
| TD-36 | Thunder (`THUNDER_TL`, `SOUND_MPS`, `FS_THUNDER`) | TL 17: loudest 0.3 s RMS at the shot's (-16.9 against -16.7 dBFS) in the yard, +6.0 dB over TL 33; indoors the outdoor law takes the same extra TL off as before; delay distance / 343 m/s; 11,025 Hz | owner listening test b9 ("thunderstorm very quiet"); the blast's cap rule (6 dB under the loudest) does not hold for thunder: Lead ruling on the owner's order, docs/EXECUTIVEACTIONS.md; speed of sound at 20 C; the one-shot sample limit | 2026-12-04 | MEASURED (clip levels), ESTIMATE (rule reading) | src/demo/walk/walk_audio.c, tools/stage_knock.py CLIP_RATE |
| TD-37 | Relief dials a height (`gn_dial`, game_nmap.c): floor_lane gain and soft dark side (`GN_SOFT_DARK`) | wall, wall_base, wall_repair, wall_repair_b: relief 3.0, gain 1.0, soft 0; floor_lane: relief 3.0, gain 0.6, soft 1 (dark side kept at 0.5); `GN_FLOOR_FULL` 1 = the wall's dial on every height | look review: the floor joints flashed as a bar at the wall's strength and the dark side went black; 0.6 and the soft banks keep it mid-dark (worst texel 0.58 of the picture at the cap) | 2026-12-04 | OBSERVED (host stills; floor darkest 0.78 measured) | src/demo/walk/game_nmap.c, game_nmap.h |
| TD-39 | Step level (`STEP_TL`, `STEP_GAIN`) and the load gain (al_gain.h) | step TL 3 on clips loaded x2: +4.9 dB over the file, was TL 40 (-15.0 dB): +19.9 dB. At the ear (feet 1.7 m below, 4.6 dB distance loss) loudest 0.3 s about -30.6 dBFS, 13.9 dB under the shot (was -50.5, 33.8 under). Soft floors on the hard set stay TL +6 under that. Step peaks after the gain -2.8 / -4.4 / -4.2 dBFS (C1..3): nothing held at full scale. Load gain: 8.8 fixed point, x2 and x4 only, applied in the staging buffer before the copy to sound RAM; the file on the disc is untouched, sound RAM size the same | owner listening test b9 ("footsteps way too quiet"); TL 0 alone gives only +15 dB and the clips are quiet files (RMS -31.0 to -32.5 dBFS) | 2026-12-04 | ESTIMATE (heard level from staged clip RMS) | src/demo/walk/walk_audio.c, src/core/al_gain.h |
| TD-40 | Torch click (`TORCH_TL`, `TICK_FREQ`, walk_audio.c) | the resident HIT clip at 3/2 rate (33,075 Hz, a fifth up: shorter, brighter, a switch tick) at TL 32 (-12 dB): loudest 0.3 s about -36 dBFS posted within 1 m of the ear, about 6 dB under a step (-30.6) | Lead rule: the click reuses a resident sound (no new sound RAM); the nail hit is the only short dry transient resident (PING rings, the steps are low thuds) | 2026-12-04 | ESTIMATE (level from the staged clip RMS, not heard) | src/demo/walk/walk_audio.c |
| TD-38 | Sky light of the yard (`sky` in tools/level_lights.cfg) | 0.07 0.09 0.18: the horizon band's hue, faint; cool only, no warm spill; not to go stronger | look review of a before/after host still (three yard views with the sky drawn) | 2026-12-04 | OBSERVED (host stills) | tools/level_lights.cfg, tools/level_ao.c |

## Related

- [Pistol and shot (game_gun)](game-gun.md)
- [Disc streaming check (main)](main.md)
