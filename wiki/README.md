---
title: Audio wiki
tags: [start]
updated: 2026-12-03
sources: [wiki/STRUCTURE.md, docs/prologic2-eax-plan.md, docs/aica-spatial-audio-plii.md]
---
# Audio wiki

**What you will learn:** what this wiki holds, how to read a page, and where to start.
**For:** anyone working on the Dreamcast sound chip (AICA), its DSP and ARM7, the Pro Logic II encode, or the room demo; and automated readers of this repository.

This wiki holds the facts, the estimates and the open questions for the AICA sound chip, its DSP and its ARM7, together with the Pro Logic II and room-effects plan. Each fact carries a status tag, a source and a stable ID. Each open question names the test that would settle it. Status and evidence live in this wiki and nowhere else.

## Where to start

- New here? [What it is](start-here/what-it-is.md), then [Where to start](start-here/where-to-start.md).
- Need a hardware fact? [The AICA ledger](hardware/ledger-aica.md).
- Two sources disagree? [Errata](errata/README.md), which states the rule we follow.
- What is not known yet? [Open questions](open-questions.md).
- How far along is each part? [Maturity](status/maturity.md).
- Method rules? [Host test first](methods/host-test-first.md), [the maths rule](methods/maths-rule.md), [DSP probe safety](methods/dsp-probe-safety.md), [address offsets](methods/address-offsets.md), [benchmarking](methods/benchmarking.md).
- The plan itself? [Research](research/README.md): [the Pro Logic II plan](research/prologic2-plan.md), [the room demo script](research/the-knock.md), [decoder and listening paths](research/decoder-options.md).

## How to read a page

Each page opens with **What you will learn** and **For**. Every number carries a status tag.

| Tag | Meaning |
|---|---|
| MEASURED | Run on real hardware, with the date, the count of units, and the photo or log name. |
| FACT | Stated in a primary document (a Sega document, a patent, a manufacturer's page), or in source code we hold, where the source is the behaviour. |
| REPORTED | Someone else's statement or result: a forum, an encyclopaedia, a manual summary, an earlier note, or an emulator's code or output. An emulator result is always REPORTED: emulator, not evidence. |
| OBSERVED | Seen by a person in a listening or look test, with no figure recorded. No number may come from it. |
| ESTIMATE | Our arithmetic or model. It names its assumption. Never mixed with MEASURED in one row or one sum. |
| DISPUTED | Sources disagree. Every side is listed with its tag, and the rule we follow is stated. |
| OPEN | Not known yet. The page names the test that would settle it. |

Stable IDs (AICA-001 and up) never change, even when the fact moves.

## The tree

- `start-here/`: [what it is](start-here/what-it-is.md), [where to start](start-here/where-to-start.md)
- `hardware/`: [the AICA ledger](hardware/ledger-aica.md)
- `methods/`: [host test first](methods/host-test-first.md), [the maths rule](methods/maths-rule.md), [DSP probe safety](methods/dsp-probe-safety.md), [address offsets](methods/address-offsets.md), [benchmarking](methods/benchmarking.md)
- `research/`: [research notes](research/README.md), [the Pro Logic II plan](research/prologic2-plan.md), [the room demo script](research/the-knock.md), [decoder and listening paths](research/decoder-options.md)
- `src/effects/`: [Pro Logic II-compatible matrix surround](pl2-matrix.md) (`al_pl2.h`), [3-mode headphone binaural](binaural-headphones.md) (`al_binaural.h`), [environment presets](env-presets.md) (`al_env_preset.h`)
- `src/attenuation/`: load-time gain (`al_gain.h`), [priority bus ducking & attenuation](bus-ducking.md) (`al_duck.h`)
- `errata/`: [conflicts and the rule we follow](errata/README.md)
- `status/`: [maturity](status/maturity.md)
- [glossary](glossary.md), [open questions](open-questions.md), [INDEX](INDEX.md), [llms.txt](llms.txt), [STRUCTURE](STRUCTURE.md)
