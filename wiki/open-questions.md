---
title: Open questions
tags: [open]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md; wiki/research/*.md; wiki/methods/dsp-probe-safety.md]
---
# Open questions

**What you will learn:** everything the sound-chip work does not know yet, in the order we would settle it, with the test that would settle each.
**For:** whoever plans the next round of tests.

When a test settles an item, move the answer into the ledger, update the page that cites it, and remove the line here.

## Sound chip: fact and conflict

| # | Question | Test | Ledger |
|---|---|---|---|
| Q1 | Ring base step: 1K or 4K words | T1: write at two bases one step apart, read back, with [probe rules](methods/dsp-probe-safety.md) | AICA-034 |
| Q2 | TL unit: 6 or 3 dB per 0x10; and the envelope span | T3: level of a captured knock at TL 0x08, 0x10, 0x20, 0x80 | AICA-052, AICA-053 |
| Q3 | ARM core clock: 22.5792 MHz or 45 MHz | T4: time a loop of known instruction count against the SH-4 timer | AICA-005 |
| Q4 | Does a muted DSP still compute and write? | T5: MRWINH bit 0 at 0x2880 and IMXL = 0; check the output from a preloaded tail | AICA-038 |
| Q5 | Odd-step rule: even-step MWT | Write on an even step, read back ([probe rules](methods/dsp-probe-safety.md)) | AICA-033 |
| Q6 | Latency from the DSP send to the output, and the MIXS read delay | T6: impulse through the DSP send, EFREG and output; count samples | AICA-081 |
| Q7 | Sample lock between two voices from one key-on | T0: a P and an N voice from one key-on; being reworked around the knock | ER-15 |
| Q8 | Cutoff code for 250 Hz, 600 Hz and 16 kHz | Calibrate: capture a knock through three cutoff codes; measure each corner | AICA-062 |
| Q9 | Does the channel low-pass act before the DSP send? | Door-tail test: direct send muted, tail on, low-pass on the voice | AICA-064 |
| Q10 | ARM7 wait states on sound RAM | Time N loads on the ARM timer, with and without SH-4 bus traffic | AICA-006 |
| Q11 | Free sound RAM after the driver and the reverb: 1728 KiB in two chunks (512 KiB and 1216 KiB), ring candidates 0x030000 and 0x0C0000. The 1600 KiB figure is superseded | Read free sound RAM after the load at each ring candidate, with and without the allocator change | AICA-094 |
| Q12 | Address offsets: the two register views agree | Read one register from the SH-4 base and the ARM base | AICA-012 |
| Q13 | Pan ramps through DIPAN and TL: smooth enough for a turn? | Ramped pan test at 60 Hz, with captured output | AICA-050, AICA-058 |
| Q14 | ARM7DI instruction set: the "ARMv3" label, and whether halfword loads and BX are present | Read the chip's own reference; or run one instruction of each class in a test program and observe whether it traps | AICA-009 |
| Q15 | Sound RAM DMA rate: Sega's 11.3 and 14.4 MB/s against the measured 5.0 to 5.7 MB/s | Repeat the DMA timing with the settings the Sega figures assume, and compare with the measured rate | AICA-021 |
| Q16 | Start/stop click: which of the three changes in build b3 removed it (2 to 20 ms edge fades, the single key-off set, the sliced ring clear), and does a non-looped voice end restart on a KYONEX write? | Run the diagnostic split toggles (L chain off, R fades off) against build b3 on hardware, then the two-voice test in AICA-119; record each run as OBSERVED or MEASURED | AICA-119; ER-16 |

## Pro Logic II plan

| # | Question | Test | Ledger |
|---|---|---|---|
| P1 | Does a verified decoder steer the sign-only encode? | Sign-only knock at the five positions, through a verified decoder | AICA-084 |
| P2 | Does the 90° network steer better than the sign-only encode? | Back-to-back, same material, verified decoder | AICA-077 |
| P3 | Which way does the sign convention go? | Decoder test on both signs | AICA-072 |
| P4 | Rear behaviour in each decoder mode | 1c arc, on a verified decoder, in each mode it offers | AICA-076 |
| P5 | What does the Dolby Atmos path do with a rear-encoded pair? | Control test: rear-encoded knock and front knock through the capture path | AICA-082 |
| P6 | Licence for a Pro Logic II encoder in a shipped game | A decision on demo or release, with the licence terms | AICA-083 |
| P7 | Per-side rear normalisation | Level of a rear knock against a front knock, on a verified decoder | AICA-079 |
| P8 | Stepping on slides and the turn | Listen for steps in the 1b hops, the 4b slide and the 4d turn | AICA-050 |
| P9 | The step schedule for the mono tail | DSP identity run, with the probe rules; compare to the block table | AICA-090 |

## Demo

| # | Question | Test | Ledger |
|---|---|---|---|
| D1 | The mid room's ring change per material | Ask the design team for the ring change | research/the-knock.md |
| D2 | Which room is active in the material beat | Ask the design team | research/the-knock.md |
| D3 | Side flutter: DSP cost | Schedule the flutter and count steps | ESTIMATE only |
| D4 | Door ramp time and turn speed | Confirm with the script | research/the-knock.md |
