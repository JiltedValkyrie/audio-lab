---
title: What it is
tags: [start]
updated: 2026-12-03
sources: [wiki/README.md; docs/prologic2-eax-plan.md; docs/AUDIO.md]
---
# What it is

**What you will learn:** what the sound chip can do, what the plan adds, and what this wiki covers.
**For:** someone joining the audio work for the first time.

The Dreamcast's sound chip (AICA) mixes 64 voices, runs a 128-step DSP on each sample, and has its own ARM7 processor and 2 MB of RAM. The work here asks whether the chip can produce a Pro Logic II stereo pair and a few room effects, and what each part costs. The answer so far is a plan with estimates and open tests, not a set of measured results.

## Parts

- The AICA ledger: each fact about the chip, with its status ([AICA ledger](../hardware/ledger-aica.md)).
- The Pro Logic II plan: the encode, the budgets and the risks ([plan](../research/prologic2-plan.md)).
- The room demo script ([The Knock](../research/the-knock.md)).
- The listening paths and decoder options ([decoder options](../research/decoder-options.md)).
- The conflicts between sources and the rule for each ([errata](../errata/README.md)).

## Dependencies

- SH4ZAM (SH-4 maths) and KOSMOS Maths (SH-4 kernels), by the [maths rule](../methods/maths-rule.md).
- ARM7fold (ARM7 maths), a pinned submodule of this repository.
- KallistiOS (the Dreamcast SDK), which has no DSP loader.

## Related

[Where to start](where-to-start.md), [open questions](../open-questions.md).
