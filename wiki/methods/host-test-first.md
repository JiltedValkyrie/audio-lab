---
title: Host test first
tags: [method, test]
updated: 2026-12-03
sources: [wiki/methods/maths-rule.md; wiki/research/prologic2-plan.md section 8]
---
# Host test first

**What you will learn:** how a model or a maths routine is checked on a PC before it is used, and what a host check can and cannot show.
**For:** anyone writing a DSP schedule, a table, or an ARM7 routine.

## What a host check shows

- A routine gives the same bits as its exact reference, over a large set of inputs.
- A schedule adds up to the count it claims.
- A table matches its formula.

## What a host check does not show

- How long anything takes on real hardware. Timing is ESTIMATE until it is measured.
- That a DSP program is valid for the chip. The DSP opcode table is not in any source read.
- That a decoder steers a matrix pair correctly.

A host check raises no status. Its results are written as ESTIMATE, with the assumption named.

## Current host checks

| Item | Check | Result | Ledger |
|---|---|---|---|
| ARM7fold routines | Bit-exact against the int64 definition, over edge and random inputs | Passed, per the library's README and maturity table | AICA-108 |
| Phase network | Worst error over 100 Hz to 7 kHz and to 15 kHz, ideal arithmetic | Recorded | AICA-077 |
| Step budget | Block table sums | Recorded | AICA-090 to AICA-093 |

## Related

[The maths rule](maths-rule.md), [DSP probe safety](dsp-probe-safety.md), [benchmarking](benchmarking.md).
