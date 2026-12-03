---
title: Benchmarking
tags: [method, benchmark]
updated: 2026-12-03
sources: [wiki/STRUCTURE.md; wiki/hardware/ledger-aica.md]
---
# Benchmarking

**What you will learn:** how a number from real hardware is recorded, and how it is kept apart from an estimate.
**For:** anyone taking a timing, a count or a level from the Dreamcast.

## Rules

1. **One line a number.** Each row holds one figure, with its unit.
2. **Name the run.** Give the date, the number of units, the program and page, and the photo or log name.
3. **Never mix MEASURED and ESTIMATE in one row or one sum.** A sum that includes an estimate is an estimate.
4. **Emulator output is REPORTED, not MEASURED.**
5. **Look-only results are OBSERVED.** No number may come from them.
6. **Write the result to the ledger.** A result that is not in the ledger does not exist for the wiki.

## What to measure first

Items with an OPEN or DISPUTED tag, in the order of [open questions](../open-questions.md): the ARM core clock (T4), the TL weight (T3), the ring base (T1), the muted DSP (T5), the latency (T6), and the sample lock.

## Related

[Host test first](host-test-first.md), [DSP probe safety](dsp-probe-safety.md).
