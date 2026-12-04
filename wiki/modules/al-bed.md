---
title: Ambient beds (al_bed)
tags: [module, aica, sh4]
updated: 2026-12-04
sources: [src/core/al_bed.c, src/core/al_bed.h]
---
# Ambient beds (al_bed)

**What you will learn:** how the looping ambient beds are loaded, faded and placed, and what they cost.
**For:** anyone changing a bed, its level slew or its voice setup.

A bed is a looping clip on one AICA voice, keyed once at load and left running. A silent bed sits at TL 255: no key off and no restart, so no click. The caller sets a target TL and cutoff per bed from where the listener stands (the walk demo blends across a portal band); `al_bed_tick` only slews toward it, so a jump in the target never steps the level. Beds have no reverb send: they are the ambience of the room the listener is in. A bed is centre unless `al_bed_place` gives it a direction (the outside voice of an outdoor bed, see [Outdoor beds of the yard](walk-outdoor.md)).

## Claims

| Claim | Status | Evidence |
|---|---|---|
| Clip format: raw PCM16 mono; the whole file is the loop, the seam baked by the stage tool, no edge fade in the engine (base wave as is), scaled by the caller's load gain (al_gain.h; `AL_GAIN_ONE` = as the file) | FACT | al_bed_load; tools/stage_knock.py bed() |
| At most 65,535 samples a bed: KOS writes the loop end as 16 bits (arm/aica.c, CHNREG32(ch, 12)) | FACT | KOS source |
| Slew: 1 TL unit a 1 ms tick (0.375 dB/ms at the working TL unit, AICA-052 disputed): a full 80 -> 255 jump takes 175 ms; walking moves the target far slower | FACT (code), ESTIMATE (dB) | AL_BED_SLEW_TL; ledger AICA-052 |
| Cutoff slew: 8 code units a 1 ms tick | FACT | AL_BED_SLEW_FLV |
| Voice setup: the start address is poisoned first and the setup polled for up to 60 ms; if it does not land the bed stays silent and keeps its channel (KOS has no channel free call here) | FACT | voice_setup |
| A shared bed (`al_bed_share`) plays the clip of another bed on a second voice, keyed a set delay after the first tick, so the two loops run out of step | FACT | al_bed_share, al_bed_tick |
| Threads: `al_bed_load` and `al_bed_share` before the audio thread starts; everything else on the audio thread only (the only AICA writer) | FACT | code |
| Cost: SH-4 static RAM about 0.1 KB (7 beds); AICA voices: one a bed (AL_BEDS 7); AICA RAM: each clip, 5.0 s at 11,025 Hz = 110,250 B, 110,272 B with the 32 B rounding; DSP 0; VRAM 0 | MEASURED (sh-elf-size), FACT (allocation) | al_bed.o; al_bed_load |
| The style pass of al_bed.c and al_bed.h (header, docs, braces, one statement and one field a line) changed no byte of any src object; the load gain after it (2026-12-04) adds al_bed.o +72 B text | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `snd_sfx_chn_alloc`, `snd_mem_malloc`, `spu_memload`, `snd_sh4_to_aica` (AICA_CMD_CHAN, loop 1, AICA_CH_START_DELAY), `aica_keyon_single` / `aica_keyoff_single` (aica_reg.c), register words through al_shadow.c, `fs_open` / `fs_read`. Maths: integer steps only.

## Related

- [Outdoor beds of the yard](walk-outdoor.md)
- [Audio thread wake](audio-wake.md)
