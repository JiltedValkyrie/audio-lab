---
title: Walk demo audio thread (walk_audio)
tags: [module, walk-demo, aica, dsp, sh4]
updated: 2026-12-04
sources: [src/demo/walk/walk_audio.c, src/demo/walk/walk_sounds.h, src/demo/walk/game_app.c]
---
# Walk demo audio thread (walk_audio)

**What you will learn:** what the walk demo's audio thread plays for each event, which clips it loads, how the reverb and beds follow the listener, and what it costs.
**For:** anyone adding a sound to the walk demo, changing a level, or reading the load prints.

The thread drains the mailbox ([audio wake](audio-wake.md), posted by game_app.c) and is the only AICA writer while it runs. game_app.c calls `al_audio_start` after the PVR and video setup and `al_audio_stop` before the spike screen; the stop takes about 120 ms (TL ramp, DSP fade, thread joined).

## Events

| Event | Sound | Status |
|---|---|---|
| STEP | one of three step clips in turn. Soft floors (wood, carpet) use STEP_S1..3 when all three are on the disc, else the hard set at TL +6 (a further -2.25 dB) and a 2 kHz cutoff (FLV 0x1DFC, tools/knockgen.py flv(2000)); the library has no soft clip, a DEPARTURE in the tracker | FACT (code) |
| STEP on water (LV_TAG_WATER) | the hard step plus SPLASH.PCM loaded x2 at TL 11, under the step (TD-35) | FACT (code) |
| FIRE | SHOT.PCM at TL 0 | FACT (code) |
| IMPACT | HIT.PCM at TL 8; id 1 (the ricochet landing) PING.PCM at TL 13, or the hit when PING.PCM is missing. On metal both play at 16,538 Hz (3/4 of 22,050 Hz, a fourth lower: a heavier body, TD-35), same sound RAM | FACT (code) |
| ONESHOT WALK_SND_BLAST | BLAST.PCM at TL 40 (TD-34) | FACT (code) |
| ONESHOT WALK_SND_THUNDER | queued (2 at most), played distance / 343 m/s later, see [Outdoor beds of the yard](walk-outdoor.md#thunder) (TD-36) | FACT (code) |
| ONESHOT WALK_SND_TORCH | the torch switch click: HIT.PCM at 33,075 Hz (3/2 of 22,050 Hz, a fifth up, about 0.33 s) at TL 32, same sound RAM as the hit; silent without HIT.PCM (TD-40) | FACT (code) |
| ONESHOT WALK_SND_MAG_OUT, MAG_IN, SLIDE | MAG_OUT.PCM, MAG_IN.PCM, SLIDE.PCM at TL 16, PRIO_HIT, at the muzzle; the game posts them at 0.10, 0.85 and 1.25 s of the reload, the slide only on a reload from empty (TD-41) | FACT (code) |
| ONESHOT WALK_SND_DRY | trigger on an empty gun: HIT.PCM at 44,100 Hz (twice the rate, an octave up, a snap) at TL 24, PRIO_HIT, same sound RAM as the hit (TD-41) | FACT (code) |
| DOOR | nothing: no clip on this disc | FACT (code) |

Priorities in the voice pool: step 1, hit 2, shot (and blast, thunder) 3. Every sound goes through the pool ([voice pool](al-pool.md)): direct pan by azimuth, distance in TL, a feed to the room reverb.

## Levels

| Constant | Value | Reason | Status |
|---|---|---|---|
| `STEP_TL`, `STEP_GAIN` | 3 on clips loaded x2: +4.9 dB over the file (TL 0.375 dB a unit) | steps under the shots, about 14 dB at the ear | TD-39 |
| `PING_TL` | 13 | PING peaks 1.8 dB over HIT in the file: +5 TL (1.9 dB) over HIT puts it at the nail hit's peak | ESTIMATE; the TL figure is DISPUTED |
| `HIT_TL` | 8 | | ESTIMATE |
| `BLAST_TL` | 40, -15 dB | 6 dB under the shot by RMS of the first 0.3 s | TD-34 |
| `THUNDER_TL` | 17 | loudest roll at the shot's level in the yard | TD-36 |
| `TORCH_TL`, `TICK_FREQ` | 32 (-12 dB), 33,075 Hz | the click about 6 dB under a step at the ear | TD-40 |
| `RELOAD_TL` | 16 (-6 dB), one level for the three | keeps the pack's own balance: slide loudest | TD-41 |
| `DRY_TL`, `DRY_FREQ` | 24 (-9 dB), 44,100 Hz | dry fire under a step, over the torch click | TD-41 |
| `OUT_GAIN` | x4 on BED_WIND and BED_RAIN | quiet files; their TL is in game_rooms.py OUTDOOR | TD-32 |

A clip's gain is applied once at load, in the staging buffer ([al_gain.h](../../src/attenuation/al_gain.h), 8.8 fixed point, held at full scale); the disc file stays as it is and sound RAM holds the same bytes. Load cost: one integer multiply and clamp a sample, over the gained clips only (steps, splash, wind, rain); time ESTIMATE, not measured. tools/stage_knock.py `LOAD_GAIN` fails the stage when a gained clip would pass int16. TL only cuts, so a clip that must play above its file's level takes a gain.

## Reverb and beds

The room reverb is the Knock's 44-step DSP program with the listener's room preset (al_rooms.h, baked from the level). The thread starts it with the Knock closet tables; the first room replaces them. Inside a room: its preset. Across an opening (the ±1.5 m band of [walk_bed](walk-bed.md)) the COEF words follow the listener's position, only changed words written, no ring clear. A delay-class change (the hall door) swaps the tables when the other class's share passes 0.55 (back below 0.45): fade about 75 ms plus sliced clear about 64 ms, a tail dip of about 140 ms in the middle of the bed blend, not on a timer (ESTIMATE). The junction (no preset) blends its corridors.

Ambient beds ([al_bed](al-bed.md)): BED_HALL, BED_CORR, BED_SMALL.PCM, PCM16 mono 11,025 Hz loops (hall and corridor 5.0 s, small room 3.75 s: its 27,584 B pay for the reload clips, a departure in the tracker), one voice each, levels by position (equal power across the opening band, the same t as the reverb); the slew is at most 0.375 dB a ms. Wind and rain: inside bed and a shared outside voice, keyed on half a loop late (wind 2,500 ms, rain 1,250 ms), see [Outdoor beds of the yard](walk-outdoor.md). Rain runs at 22,050 Hz (hiss: most of it lies above 5.5 kHz).

## Disc files

STEP_C1..3.PCM, STEP_S1..3.PCM (optional), SHOT, HIT, PING, BLAST, SPLASH, MAG_OUT, MAG_IN, SLIDE: raw PCM16 mono 22,050 Hz. THUNDER: 11,025 Hz (a low roll: 5 s fits the 65,534-sample limit). Beds: 11,025 Hz, rain 22,050 Hz. Staged by the image build, never in git. A missing file: that sound silent (PING falls back to the hit; a partial STEP_S set gives its sound RAM back and the hard set is used). The load ends with one print, the largest free sound RAM block in KiB (`snd_mem_available` / 1024).

## Open

- HIT.PCM is a metal nail impact, not a wall hit: whether it suits a shot hitting a concrete wall has not been checked by ear. Test: shoot a wall at 2 m and at 10 m and listen.
- STEP_S1..3 (soft floors): no clip picked yet; soft floors use the concrete set (TL +6, 2 kHz cutoff).

## Clip cuts

| Clip | Cut | Status |
|---|---|---|
| SPLASH.PCM | the strongest transient of PlayOnLoop's water stream ambience (no licence-clear dedicated splash in the library): 0.300 s from 3.070 s, fades 2 / 50 ms | ESTIMATE (cut and fades by waveform reading) |
| THUNDER.PCM | the first roll of PlayOnLoop's distant thunders: 4.9 s from 1.5 s, raised-cosine fades 300 / 400 ms | ESTIMATE (cut and fades by waveform reading) |

## Thread

Each pass: drain the mailbox, take a fresh listener (beds, outdoor beds, reverb), `al_bed_tick`, `al_pool_tick`, the thunder queue, then `al_mbox_wait` until the earliest of: the next post or listener write, the next bed slew step, a pool start check or key off, the next thunder. game_app.c sets `thd_set_hz(1000)`: 1 ms timeouts.

## Cost

| Item | Value | Status |
|---|---|---|
| SH-4 static RAM here | 385 B (clip table, morph state) | MEASURED (sh-elf-size), before the thunder |
| SH-4 code | 2,071 B, plus al_pool and al_shadow | MEASURED (sh-elf-size), before the thunder; thunder added +932 B text, see walk-outdoor.md |
| AICA voices | 27 of 64 (24 pool + 3 room beds), 31 with the outdoor beds | FACT |
| Sound RAM | ring 65,536 B (64 KiB); room beds 3 × 110,272 B = 330,816 B (323.1 KiB, 32 B rounding); clips as printed at load | FACT |
| DSP | 44 of 128 steps | FACT |
| VRAM | 0 | FACT |
| The style pass of walk_audio.c (header, docs, braces, one statement and one declaration a line, named constants, numbers moved here) changed no byte of any src object; the levels and load gain after it (2026-12-04) add walk_audio.o +40 B text | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `snd_init`, `snd_mem_free`, `snd_mem_available`, `thd_create` / `thd_join`, `timer_ms_gettime64`; clips through `al_clip_load` (al_pool.c), beds through al_bed.c, DSP through al_dsp.c.

## Related

- [Room beds and reverb by position](walk-bed.md)
- [Outdoor beds of the yard](walk-outdoor.md)
- [Audio wake](audio-wake.md)
- [Tuning decisions](tuning-decisions.md)
