---
title: Shadow registers (al_shadow)
tags: [module, aica, sh4]
updated: 2026-12-04
sources: [src/core/al_shadow.c, src/core/al_shadow.h]
---
# Shadow registers (al_shadow)

**What you will learn:** which AICA voice words Audio Lab keeps a copy of, how a change reaches the chip, and what it costs.
**For:** anyone adding a voice parameter or changing how register writes are batched.

The per-voice AICA words Audio Lab owns are kept in SH-4 RAM, so a live change is a write only, never a G2 read (a read can stall the buses; the old `aica_voice_*` setters did read-modify-write). A setter stores the new word and marks it dirty only when it changed, or when the word is not known to be on the chip; `al_sh_flush` writes the dirty words.

## Claims

| Claim | Status | Evidence |
|---|---|---|
| Words kept: 0x18 pitch (OCT/FNS), 0x20 send, 0x24 direct, 0x28 TL and filter, 0x2C..0x3C FLV0..4 (one value, written to all five), 0x40 and 0x44 envelope rates | FACT | al_shadow.c slot_off |
| Writes go out at most 8 per `g2_lock`, each batch closed by `g2_fifo_wait` (the 8-write rule) | FACT (code); rule: ledger AICA-022 | voice_out |
| After a KOS START lands (`al_sh_kos_start`), the copy takes what KOS aica.c writes at every start (byte 0x28 = 0x24: low-pass off, Q 4; byte 0x25 = 0x0F: DISDL full) and treats every word as not known, so the next setter always writes | FACT | KOS arm/aica.c play(); al_sh_kos_start |
| Voices this module owns must never get KOS AICA_CH_CMD_UPDATE: it rewrites 0x24, 0x28 and the pitch behind the copy | FACT | KOS arm/aica.c |
| Audio thread only (the only AICA writer) | FACT | callers |
| No G2 read anywhere in the module | FACT | al_shadow.c |
| Cost: static RAM 1,024 B (64 voices x 7 words x 2 B = 896 B + 64 B dirty mask + 64 B known mask); code about 1.5 KB; AICA RAM 0, DSP 0, VRAM 0 | MEASURED | sh-elf-size |
| The style pass of al_shadow.c and al_shadow.h (header, docs, braces, one statement a line) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `g2_lock`, `g2_write_32_raw`, `g2_fifo_wait`, `g2_unlock`. The host check (tools/al_host_check.c, AL_HOST) records the writes instead.

## Related

- [Ambient beds](al-bed.md)
