---
title: Errata
tags: [errata, aica, dsp]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md]
---
# Errata

**What you will learn:** where the sources disagree with each other, what the disagreement is, and which rule we follow until a test settles it.
**For:** anyone who finds a sound-chip value in one source and a different one in another.

Each entry names the conflict, the sources on each side with their tags, and the rule we follow. The full rows are in the ledger.

| # | Subject | The conflict | Rule we follow | Ledger |
|---|---|---|---|---|
| ER-01 | TL unit | 6 dB per 0x10 (Sega header; KOS table) against 3 dB per 0x10 (Corlett notes) | 6 dB per 0x10 as the working value; test T3 | AICA-052 |
| ER-02 | Envelope span | About 96 dB (Sega) against about 48 dB (Corlett). The same conflict as ER-01 | Test T3 | AICA-053 |
| ER-03 | DSP ring base | 1K words (Sega §8.4.5; manual p.14 and p.32 disagree) against 4K words (Sega §8.1.1.8) | Probe with RBL 2 first; test T1 | AICA-034 |
| ER-04 | DSP sound-RAM memory slots | Odd steps only (Sega; manual copy) against even-step MWT in NULLDC3's console-compared records (raw captures not in the repo) | Odd steps only, as the conservative rule; probe | AICA-033 |
| ER-05 | ARM core clock | 22.5792 MHz (an emulator comment) against 45 MHz (NULLDC3 spec sheet, no source), with two further unsourced values | 22.5792 MHz as the working assumption, flagged; test T4 | AICA-005 |
| ER-06 | MRWINH: who may write it | The ARM cannot write it (Sega §8.4.5 p.382) against setting bit 2 from the ARM locks it (Corlett) | Set it from the SH-4 only; test T5 | AICA-039 |
| ER-07 | Filter bypass | Q = 4h with FLV 0x1FF8 (Sega p.379) against lpoff (Corlett) | Use lpoff | AICA-063 |
| ER-08 | DMA rate | 11.3 and 14.4 MB/s (Sega) against 5.0 to 5.7 MB/s (measured) | Plan with the measured rate | AICA-021 |
| ER-09 | PCM format 3 | "4-bit ADPCM long stream" (Sega p.375) against "prohibited, plays zeros" (Corlett) | Not used in the design | — |
| ER-10 | Pan law | An earlier note said constant-power panning | Withdrawn: AICA pan is attenuation only | AICA-050, AICA-051 |
| ER-11 | Stereo positional sound | An earlier draft used a stronger tag | Withdrawn: REPORTED from a prior port's notes | AICA-057 |
| ER-12 | Front/rear figure | A level figure in an earlier note (not quoted here) | Withdrawn. The figure is a phase: about 8.2° per sample at 1 kHz | AICA-080 |
| ER-13 | Matrix sign | +j on Lt (1997, 1999 patents) against −j on Lt (2007 patent) | The draft follows 2007; the decoder test decides | AICA-072 |
| ER-14 | KOS low-pass default | The KOS driver turns the low-pass off at voice start (review of its source) | Occlusion rewrites register 0x28 after start | AICA-061 |
| ER-15 | Sample lock | KOS sync-play is one write per channel (review) | Not proof of lock; test T0 | (test T0, open) |
| ER-16 | Start/stop click at a voice's end | The flycast model does not restart a voice whose KYONB is still set after a non-looped end. KOS writes KYONEX with KYONB cleared, and a restart is possible in principle (AICA-119). An observed click on build b2 is a hardware result that the model does not produce. | Keep the single key-off set, the 2 to 20 ms edge fades and the sliced ring clear, since build b3 lost the click with all three; the mechanism stays OPEN until the split test runs. Build b3 result is OBSERVED (a listening; no figures) | AICA-119; Q16 |

## Adding an entry

Add a row when two sources disagree on a sound-chip fact. Name both sides with their tags, and state the rule until a test settles it.
