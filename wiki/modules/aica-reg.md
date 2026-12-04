---
title: AICA register layer (aica_reg)
tags: [module, aica, sh4, dsp]
updated: 2026-12-04
sources: [src/core/aica_reg.c, src/core/aica_reg.h]
---
# AICA register layer (aica_reg)

**What you will learn:** what Audio Lab writes to the AICA directly over G2 instead of through KOS, the hazards around it, and which offsets and bit layouts are checked and which are not.
**For:** anyone adding a register access or changing key on, key off or the DSP table load.

KOS comes first: sample RAM (`snd_mem_malloc`, `spu_memload`), voice setup and stop (AICA_CMD_CHAN, AICA_CH_START_DELAY, `snd_sfx_stop`). This module adds only what that path lacks: key on of several voices in one KYONEX write, the per-voice words 0x20, 0x24 and 0x28, and a bulk write for the DSP tables. G2 access is KOS `g2_read_32` / `g2_write_32` / `g2_fifo_wait` (4 bytes at a time, low 16 bits valid).

## Claims

| Claim | Status | Evidence |
|---|---|---|
| Offsets come from KATAM4RI's aica-registers page (KOS aica.c and Corlett's notes); the DSP offsets from Corlett's notes with flycast dsp.cpp as a reading aid; always offsets from AICA_REG_BASE (0xA0700000, KOS SNDREGADDR), never the ARM-side 0x0080xxxx view | FACT (sources) | aica_reg.h |
| The bit positions of word 0x20 (IMXL level, ISEL bus; SysArc Table 8-21) are not checked: the code writes the raw word only | UNVERIFIED | aica_voice_send_raw, al_sh_send |
| The cutoff envelope words are not set by `aica_voice_lpf` | FACT (code); their effect UNVERIFIED | aica_reg.c |
| MPRO step layout (64 bit, four 16-bit pieces, high piece first, 16 B stride) and the field builders follow Corlett and flycast; checked against the first capture | see AICA-114 | ledger-aica.md |
| KOS aica_play() writes word 0x28 = low-pass off and DISDL 0xF in 0x24 at every START: rewrite them after the start has landed | FACT | KOS arm/aica.c |
| KOS AICA_CH_CMD_UPDATE rewrites 0x24, TL (0x28 high byte) and the pitch: never send it to a voice this module owns | FACT | KOS arm/aica.c |
| A KYONEX write is global: it keys on every voice with KYONB = 1 and keys off every voice with KYONB = 0; KOS STOP and START both write it | FACT (Corlett) | ledger AICA-119 for the restart question |
| `aica_keyon_single` writes KYONB on every voice, then one KYONEX write; that this keys them in the same sample is REPORTED, not measured | REPORTED, OPEN | aica_keyon_single |
| `aica_keyoff_single`: KYONB cleared on every voice, then one KYONEX, inside one `g2_lock`; KOS `snd_sfx_stop` strobes once per voice, and whether such a strobe restarts a finished sibling still at KYONB = 1 is open | UNVERIFIED | ledger AICA-119 |
| At most 6 voices a key call (AICA_KEY_MAX): the SH-4 may not write more than 8 words before the G2 FIFO is checked | FACT (code); rule AICA-022 | aica_reg.h |
| Both key forms read every PLAY word first (a G2 read can stall the bus up to about 16 us, AICA-023), then write inside one `g2_lock` so no interrupt or G2 DMA sits between the writes | FACT | aica_reg.c |
| `aica_dsp_mpro_zero` is the first call in main, before `snd_init`, so a stale program from an earlier run cannot write into sound RAM while the KOS driver loads | FACT | callers |
| The ring register (RBL, RBP) is write-only: the ring is checked by its data | FACT | al_dsp.c probes |
| Cost: RAM 0, AICA RAM 0; one G2 write a few hundred ns (a figure from reports, not measured here) | ESTIMATE | |
| The style pass of aica_reg.c and aica_reg.h (header, docs, braces, one statement a line, status words moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

## Related

- [Shadow registers](al-shadow.md)
- [DSP engine](al-dsp.md)
- [AICA ledger](../hardware/ledger-aica.md)
