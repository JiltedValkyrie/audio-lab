---
title: Voice pool (al_pool)
tags: [module, aica, sh4]
updated: 2026-12-04
sources: [src/core/al_pool.c, src/core/al_pool.h]
---
# Voice pool (al_pool)

**What you will learn:** how a positional one-shot gets its two voices, how it is placed for the listener, how a sound is stolen and stopped, and what the pool costs.
**For:** anyone changing one-shot playback, distance loss, the steal rule or the reverb feed.

A sound takes two voices. Voice A plays direct (DISDL / DIPAN from the azimuth table, distance in TL) and sends to the rear bus of the sign-only encoder when the source is beside or behind; voice B feeds the room reverb (bus 0) at the room's send step. One KYONEX write keys both (`aica_keyon_single`), one stops them (`aica_keyoff_single`).

## Claims

| Claim | Status | Evidence |
|---|---|---|
| Start: KOS AICA_CMD_CHAN with AICA_CH_START_DELAY (not keyed); the start address is poisoned first, then each voice is polled until the setup landed (two G2 reads a voice, once a start); the shadow words go out and the voices are keyed on the next tick | FACT | voice_setup, ready, al_pool_tick |
| A setup that has not landed in 60 ms is dropped (the ARM driver lands one within a few ms); the first 4 drops print | FACT | READY_MS |
| Steal: a free slot first, else the lowest priority, then the oldest; never a sound of a higher priority class | FACT | al_pool_play |
| Distance: no loss inside 1 m, then 16 TL units a doubling (6 dB at the working 0.375 dB a unit; the unit is disputed, AICA-052, and the spike LEVEL block measures it), capped at 160 | FACT (code), ESTIMATE (dB) | place; ledger AICA-052 |
| The reverb feed voice takes half the direct path's distance loss: the room keeps more of a far sound than the direct path | ESTIMATE (design choice, not measured) | place |
| A listener move writes only the words that changed (al_shadow) | FACT | place, al_shadow.c |
| Stop: the clip's length plus 30 ms grace after the key on | FACT | STOP_GRACE_MS |
| `al_pool_all_off`: TL ramp in 6 steps 5 ms apart (30 ms), then one key-off write for every 6 voices | FACT | al_pool_all_off |
| Clips: raw PCM16 mono, at most 65,534 samples, scaled by the caller's load gain (al_gain.h; `AL_GAIN_ONE` = as the file), 2 ms raised-cosine edges (the Knock's Q15 table), base wave otherwise as is; a 64 B zero margin after the last sample, allocation rounded to 32 B | FACT | al_clip_load |
| Cost: SH-4 static RAM 512 B (12 sounds x 32 B, channels, listener copy); code about 3.3 KB; AICA voices 24 of 64; AICA RAM the clips only; DSP 0; VRAM 0 | MEASURED | sh-elf-size |
| The style pass of al_pool.c and al_pool.h (header, docs, braces, one statement and one field a line, comments' numbers moved here) changed no byte of any src object; the load gain after it (2026-12-04) adds al_pool.o +76 B text | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `snd_sfx_chn_alloc`, `snd_mem_malloc`, `spu_memload`, `snd_sh4_to_aica` (AICA_CMD_CHAN, AICA_CH_START_DELAY), `fs_open` / `fs_read`, `thd_sleep`; register words through al_shadow.c; key on and off through aica_reg.c. Maths: SH4ZAM (`shz_sqrtf`, `shz_mag_sqr3f`, `shz_log2f`). The host check is tools/al_pool_check.c.

## Related

- [Shadow registers](al-shadow.md)
- [Ambient beds](al-bed.md)
- [Audio thread wake](audio-wake.md)
