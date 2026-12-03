---
title: The maths rule
tags: [method, maths, sh4, arm7]
updated: 2026-12-03
sources: [project policy recorded 2026-12-03; wiki/hardware/ledger-aica.md AICA-105 to AICA-108; wiki/research/prologic2-plan.md section 8]
---
# The maths rule

**What you will learn:** which library provides each maths routine, and when hand-written maths is allowed.
**For:** anyone writing or choosing a maths routine for the SH-4 or the ARM7.

## The policy (recorded 2026-12-03)

- **SH-4 maths:** SH4ZAM covers regular SH-4 maths.
- **KOSMOS Maths** covers SH-4 maths that SH4ZAM does not. Where SH4ZAM or KallistiOS already has a call that is faster, use theirs.
- **ARM7DI maths:** ARM7fold covers it. A routine the ARM7 needs and ARM7fold lacks is added to ARM7fold, not written inline.
- **Hand-written maths** is allowed only when it is faster than the library routine, and the measurement is shown.

## Which library gives what

| Need | Library | Status |
|---|---|---|
| sin and cos (angle) | SH4ZAM sincos (FSCA, error bound 4.8e-7 per its header) | available |
| atan2 (azimuth) | SH4ZAM atan2 (1.4e-5 rad at 5 terms) | available |
| square root, divide | SH4ZAM sqrt and divide | available |
| exp and log (distance dB, air absorption, RT60, cutoff) | SH4ZAM exp and log are bit-trick approximations. KOSMOS Maths has a more accurate exp, untimed. | measure before use |
| filter codes, pan law | table built on the host | no runtime maths |
| all-pass coefficients | host constants | no runtime maths |
| ARM7 multiply, divide, square root, 3-vector | ARM7fold | available ([AICA-105](../hardware/ledger-aica.md)) |
| ARM7 table lookup with interpolation | none | gap: add to ARM7fold |
| ARM7 sine, cosine, log, exp | none | gap: avoided by design; geometry stays on the SH-4 |

## Gaps

1. **ARM7fold: a 1-D table lookup with linear interpolation.** Needed for pan law, distance, air and filter codes. Estimated at 20 to 25 ARM7 instructions per lookup (ESTIMATE).
2. **ARM7fold: sine and cosine by table**, only if the ARM7 must compute an angle. Avoided by design.

## KOSMOS Maths: before use

Its notice must go into the repository's third-party notices, and its licence must be read. Neither is done yet.

## Related

[Host test first](host-test-first.md); [the AICA ledger](../hardware/ledger-aica.md), rows AICA-105 to AICA-108.
