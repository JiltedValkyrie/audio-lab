---
title: DSP probe safety
tags: [method, dsp, aica, test]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md AICA-030 to AICA-035; review note of 2026-12-03]
---
# DSP probe safety

**What you will learn:** the conditions a DSP probe must meet before its result counts, and why each one is there.
**For:** anyone who writes a DSP program to test the ring base, the odd-step rule, the mute behaviour or the latency.

A probe is a small DSP program that writes a value and reads it back, to settle a question the sources disagree on. A probe can give a wrong answer for reasons that have nothing to do with the question, so it runs under these conditions. They come from a review of 2026-12-03.

## The conditions

1. **Zero MPRO first.** Load an empty program before anything else, so no leftover microcode writes to memory during the setup.
2. **Zero both rings before writing a marker.** Clear the ring the probe writes and the ring it reads from. Only then write one unique marker value, so a read of the marker cannot come from an old run.
3. **Read results from ring data only.** Judge the result from the words in the ring, read back. Do not judge from a status word, a register, or the value the program meant to write.
4. **Run the TABLE 1 relative test first.** A relative test reads one known value against a known offset. It shows whether the addressing works at all before the ring-base question is asked.
5. **Use RBL 2 for the ring base probe.** Set the ring length by RBL 2 for the base test, so the two candidate bases ([AICA-034](../hardware/ledger-aica.md)) are the only variable.

## Why each condition

- Without an empty program first, a leftover write can look like the probe's own result.
- Without zeroed rings and a unique marker, an old value can read back as new.
- A status word can say "done" while the write failed. Only the ring holds the write.
- The relative test separates an addressing error from a real answer.
- A fixed ring length removes one variable from the base test.

## What a probe settles

| Question | Probe | Ledger |
|---|---|---|
| Ring base step (1K or 4K words) | Write at two bases one step apart; read back | AICA-034; test T1 |
| Odd-step rule (even-step MWT) | Write on an even step; read back | AICA-033 |
| Muted DSP computes | Preload a tail; mute; read the output | AICA-038; test T5 |
| MIXS read latency | Impulse through the DSP send to EFREG and output; count samples | AICA-081; test T6 |

## Open

- No probe result is in the ledger yet. Until one is, every DSP fact in the ledger stays DISPUTED or ESTIMATE.
- The DSP opcode table is not in any source read. The probe is the only way to settle the step schedule.

## Related

[Host test first](host-test-first.md), [benchmarking](benchmarking.md), [the AICA ledger](../hardware/ledger-aica.md), [open questions](../open-questions.md).
