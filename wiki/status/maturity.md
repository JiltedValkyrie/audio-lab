---
title: "Maturity: how far along each part is"
tags: [status, maturity, index, start]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md, wiki/research/*.md, katam4ri LEDGER.md and MATURITY.md (commit 77b2494), ARM7fold README (commit 5d595dd)]
---
# Maturity: how far along each part is

**What you will learn:** for each part of the sound work, how mature it is, what that rests on, and what would move it up.
**For:** anyone deciding what to build on, and anyone checking how much evidence stands behind a part.

A label comes from the ledger alone: a part with a MEASURED ledger row can be ALPHA or higher. Host checks, arithmetic and secondary sources do not raise a label.

## The scale

| Label | Rule |
|---|---|
| PROTOTYPE | No MEASURED ledger row of its own. Its behaviour or API may change. |
| ALPHA | At least one MEASURED ledger row, with the API still open to change. |
| BETA | Measured, used by a client, no OPEN item in its rows, and tests cover it. |
| STABLE | Measured on more than one unit, with its tuning documented and no OPEN item. |

## Parts

| Part | Label | Rests on | What would move it up |
|---|---|---|---|
| Pro Logic II encode (sign-only and 90°) | PROTOTYPE | AICA-070 to AICA-079 (FACT for the structure; ESTIMATE for the rest) | A verified decoder test (P1, P2) |
| Mono reverb tail, one program | PROTOTYPE | AICA-090 (ESTIMATE) | A DSP schedule check (P9) and an identity run |
| Room presets (COEF and MADRS switch) | PROTOTYPE | AICA-095, AICA-096 (ESTIMATE) | A write-time measurement |
| Occlusion by channel filter and attenuation | PROTOTYPE | AICA-060 (FACT); the audible effect is untested | The occlusion test on hardware (Q9) |
| Per-voice panning in 3 dB steps | PROTOTYPE | AICA-050, AICA-051 (REPORTED) | The pan ramp test (Q13) |
| ARM7 driver, our build (14,572 bytes) | PROTOTYPE | AICA-110 (FACT, build size) | Its ARM7 timing measured on hardware |
| ARM7 timer and physics driver (sibling project) | ALPHA | AICA-010, AICA-100 (MEASURED, sibling ledger) | Second unit; the open ARM7 items (Q10) |
| ARM7 mixer on the p7 build (sibling project) | ALPHA | AICA-100 (MEASURED ticks) | A second unit, and the sound-quality checks |
| ARM7fold maths library | PROTOTYPE | AICA-105, AICA-108 (FACT: counted and host-tested) | An ARM7 build measured on hardware |
| KOSMOS Maths (SH-4 kernels) | PROTOTYPE | Not yet adopted; its notice and licence are open | A decision to use it, with its notice in place |
| The Knock demo script | PROTOTYPE | research/the-knock.md; script provisional until approved | The approval, and the build |
| Decoder path (Dolby Atmos for Windows) | PROTOTYPE | AICA-082 (OPEN) | The control test (P5) |

## Caps

A part is never labelled above its weakest claim. One OPEN item on a part caps it at PROTOTYPE, and the caps stay until the open item is closed.
