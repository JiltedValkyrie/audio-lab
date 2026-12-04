---
title: DSP engine (al_dsp)
tags: [module, aica, dsp, sh4]
updated: 2026-12-04
sources: [src/core/al_dsp.c, src/core/al_dsp.h, src/core/al_dsp_data.h]
---
# DSP engine (al_dsp)

**What you will learn:** how Audio Lab proves the AICA DSP ring is where it thinks before it uses it, how a room's tables are loaded and how the outputs are gated, and what it costs.
**For:** anyone changing the reverb program, its tables, the ring or the boot probe.

At boot, after `snd_init`, `al_dsp_boot` places two candidate rings with the allocator, runs three probes that write with the DSP and read the result back through sound RAM, keeps the ring that passed and frees the other. Only then are reverb and the encoder used (`al_dsp_ok`). The probe rules are in [DSP probe safety](../methods/dsp-probe-safety.md).

## Boot probe

| Step | What it does | Pass |
|---|---|---|
| Placement | snd_mem is best fit, split from the front: ring A (64 KB) lands at 0x030000, a 512 KB filler after it, ring B at 0x0C0000; the filler is freed | the three addresses as expected |
| Relative test (rule 4) | every TEMP word holds a marker; a two-step program halves it and writes it with TABLE = 1 at RBP + 0xD000 bytes. If TABLE = 1 were absolute, the marker would land in the unused program area of the KOS driver (image 3,360 B, stack top 0xB000, queues from 0x10000), not in live data. TABLE = 1 adding RBP is REPORTED (flycast dsp_interp.cpp) | exactly one word set in the two rings, and the driver word at 0x0D000 unchanged |
| Probe 1: ring base unit | the same at 0xC000 after both rings are zeroed again | the marker in A only (2 KB unit) or in B only (8 KB unit) |
| Probe 2: ring length | writes through the ring counter (TABLE = 0) for 0.8 s (35,280 samples, one lap of the 32,768-word ring) | all 32,768 words of the chosen ring written; the 4 KB after it and the other ring zero |

The probe ring base register RBP is 0x60: in a 2 KB base unit that is 0x030000 (ring A), in an 8 KB unit 0x0C0000 (ring B), so one setting covers both answers. The ring registers are write-only, so every check reads data. Any failure prints one line, zeroes the program, frees both rings and leaves reverb and the encoder off.

## Claims

| Claim | Status | Evidence |
|---|---|---|
| Run-time ring clear: 64 slices of 1,024 B, one `spu_memset_sq` each, 1 ms sleep between, about 64 ms in all; `spu_memset_sq` holds `g2_lock` (interrupts off, KOS spu.c) for the whole call: about 0.2 ms a slice at 5.7 MB/s, so the 1 kHz tick and a draw thread waiting on the store-queue mutex lose at most one slice | ESTIMATE (rate from AICA-020) | zero_ring_sliced |
| On a room change the program is stopped before the sliced clear, so the old tail cannot write back into cleared slices | FACT | al_dsp_tables |
| `al_dsp_coef_live` writes COEF words while the program runs, without a clear: only between rooms of one delay class (same MADRS); n words = n G2 writes | FACT | al_dsp_coef_live |
| `al_dsp_fade`: both outputs 15 -> 0 in 15 steps 5 ms apart, about 80 ms, blocking | FACT | al_dsp_fade |
| The output gate (the Knock's B mute) closes both outputs and keeps them closed; start and tables respect it | FACT | gate_open |
| Cost: AICA RAM 65,536 B (one ring; the second probe ring is freed); driver tables 44 program steps, 44 COEF and 14 MADRS words a preset (SH-4 writes); SH-4 RAM nothing persistent; transient peak about 6,656 B at boot (4,096 B read window on the heap for one call, 2,048 B stack in aica_dsp_mpro_load and zero, 512 B marker table) | ESTIMATE (stack and heap by reading), FACT (ring) | al_dsp.c |
| The style pass of al_dsp.c and al_dsp.h (header, docs, braces, one statement a line, guard renamed AL_DSP_H, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

## Data tables (al_dsp_data.h)

tools/knockgen.py writes the tables into al_dsp_data.c (GENERATED, no disc data). The preset COEF / MADRS tables belong to whoever uses the program: knock_data.c for the Knock demo, al_rooms_data.c for the walk demo ([room tables](al-rooms.md)).

| Item | Rule | Status |
|---|---|---|
| `al_mpro` | the 44-step program (mono room tail + sign-only encode) of the 128 MPRO steps | ESTIMATE (host model of the step loop) |
| `AL_DSP_MADRS` | 14 MADRS words a preset | FACT |
| Buses | MIXS (the voice ISEL): 0 reverb feed, 1 Cs, 2 Ls, 3 Rs | FACT |
| `al_probe_mpro` | ring length probe: write at MADRS + ring counter (TABLE = 0) | FACT |
| `al_probe_mpro_rel` | relative test and ring base probe: write at RBP + MADRS, no ring counter (TABLE = 1) | FACT |
| `al_fade` | raised-cosine edge, 44 samples (2 ms at 22050 Hz), 15-bit fraction, rising; at load the first 44 samples are scaled up and the last 44 down | FACT |
| `AL_PROBE_TEMP` 0x123456 | marker in all 128 TEMP words | FACT |
| `AL_PROBE_COEF` 0x0800 | 0.5 as 13 bit | FACT |
| `AL_PROBE_REL0` 0x6800 | relative test MADRS word: the marker lands 0xD000 bytes from RBP | FACT |
| `AL_PROBE_REL` 0x6000 | ring base probe MADRS word: the marker lands 0xC000 bytes from RBP. Both sit above the KOS driver stack (0xB000) and image (3,360 B), in its unused program area | FACT |
| `AL_PROBE_WORD` 0x091A | what the model writes: (marker x 0.5) >> 8, 16-bit linear. The chip may differ; the test passes on any nonzero word | FACT (model) |
| Memory format | every memory step of the program uses the 16-bit linear format (NOFL = 1), so a zeroed ring reads as silence; in the float format a raw 0x0000 reads back as a large value (flycast model: exponent 0 with implicit bit). Float vs linear on the chip | FACT (code), UNVERIFIED (chip) |
| `AL_LPF_Q` 4 | 0x04 = 0 dB resonance (Corlett) | REPORTED |
| The style pass of al_dsp_data.h (header, one comment a line under 100 columns, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `snd_mem_malloc` / `snd_mem_free`, `spu_memread`, `spu_memset_sq`, `thd_sleep`; DSP registers through aica_reg.c (`aica_dsp_*`, `aica_fx_bus`).

## Related

- [DSP probe safety](../methods/dsp-probe-safety.md)
- [Voice pool](al-pool.md)
