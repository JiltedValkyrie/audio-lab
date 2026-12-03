---
title: "Ledger: AICA sound chip, its DSP and its ARM7"
tags: [hardware, ledger, aica, dsp, arm7]
updated: 2026-12-03
sources: [Sega Dreamcast/Dev.Box System Architecture (sections cited per row); katam4ri LEDGER.md and spike/arm7phys/README.md (commit 77b2494); sh4der-pvr wiki/hardware/ledger-aica.md (commit 593bbe3); NULLDC3 tests/aica_dsp and docs/DreamCast_Specs.md (commit 4e773df); ARM7fold (commit 5d595dd); docs/prologic2-eax-plan.md; docs/AUDIO.md section 6]
---
# Ledger: AICA sound chip, its DSP and its ARM7

**What you will learn:** each fact we rely on for the sound chip, the DSP and the ARM7, with its status, its evidence, its source and the test that would settle it.
**For:** anyone who sets a budget, writes an ARM7 program, writes DSP microcode, or quotes a sound-chip number.

Each row is one fact. The legend is in [the wiki README](../README.md). A row marked DISPUTED lists every side, and the rule we follow until the test runs. Where a row says "Test T1" or similar, the test list is in [open questions](../open-questions.md).

## Processor and clocks

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-001 | The chip has 64 voices. Each has pitch, envelope, low-pass filter, LFO, a direct send and a DSP send. | FACT | Sega §4.2.2 p.227; §8.4.5 p.373 | Sega architecture document | none | voice budget |
| AICA-002 | Sound RAM is 2 MB (8 MB on development units), shared by the ARM, the voices, the DSP and the SH-4. | FACT | Sega §4.2.2.1 Table 4-8 p.228; §4.2.2.4 Table 4-9 p.231 | Sega architecture document | none | sample and reverb budgets |
| AICA-003 | The sound processor is an ARM7DI. | FACT | Sega §4.2.2 p.227 | Sega architecture document | none | ARM7 programs |
| AICA-004 | The audio block clock is 22.5792 MHz. One 44.1 kHz sample is 512 of its clocks. | FACT | Sega §4.2.2 p.227 (clock); arithmetic for 512 | Sega architecture document | none | timing |
| AICA-005 | The ARM core clock. Values in circulation: 22.5792 MHz, 45 MHz, about 2.82 MHz, 67 MHz. | DISPUTED | 22.5792 MHz: REPORTED (an emulator's code comment; sh4der-pvr ledger AICA-006). 45 MHz: REPORTED (NULLDC3 docs/DreamCast_Specs.md, "Co-Processor Speed: 45 MHz", no source). 2.82 MHz: REPORTED (a Dreamcast overview page, no source). 67 MHz: REPORTED (a search snippet, no source). The Sega document gives the audio block only. Rule we follow: 22.5792 MHz as the working assumption, flagged. | as listed | T4 | ARM7 budgets |
| AICA-006 | ARM7 wait states on sound RAM. | OPEN | No source gives a count. | none | Time N loads on the ARM timer, with and without SH-4 bus traffic (katam4ri Q28). | ARM7 budgets |
| AICA-007 | A three-instruction store loop on the ARM7 (add, store to sound RAM, branch) ran 471,606 times per second. | MEASURED | katam4ri LEDGER KAT-001: one run, one unit, 2026-11-30; photo held outside the repo | katam4ri LEDGER.md | none | ARM7 budgets |
| AICA-008 | That loop is about 1.41 million instructions per second. It is a loop rate, not a MIPS figure. | ESTIMATE | Arithmetic on AICA-007 (katam4ri KAT-002). Wait states are inside it; ALU-only code may run faster. | katam4ri LEDGER.md KAT-002 | T4; AICA-006 | ARM7 budgets |
| AICA-009 | The ARM7DI has no divide instruction, no FPU, no 64-bit multiply and no halfword loads. The team label is "ARMv3". | REPORTED | The team's instruction scan of the built driver (katam4ri build log, 3,643 instructions scanned); ARM7fold README (commit 5d595dd). The chip's own reference was not read. | katam4ri build log; ARM7fold | none for budgets; the label needs the chip reference | code rules |
| AICA-010 | The Timer A interrupt on FIQ runs at 4410 Hz nominal, derived from the sample clock (reload 246, ten samples per tick). Measured 4374 to 4423 Hz. | MEASURED | katam4ri KAT-006, KAT-009, KAT-021 | katam4ri LEDGER.md | none | ARM7 timing; the program converts ticks to milliseconds from this rate |
| AICA-011 | The ARM's register view: sound RAM from address 0; AICA registers at 0x00800000. | FACT | Sega §4.2.2.1 Table 4-8 p.228 | Sega architecture document | none | address handling |
| AICA-012 | The SH-4's view: sound RAM at 0x00800000 (or its uncached mirror 0xA0800000); AICA registers at 0x00700000 (or 0xA0700000), plus the register offset. Code stores offsets only. | FACT | Driver sources agree on the offsets; the 0xA0 base is the uncached alias of 0x00 | driver source as read in review (not in the repo) | Read one known register from both bases on hardware | address handling; see [address offsets](../methods/address-offsets.md) |

## Sound RAM access and bus

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-020 | G2 DMA copies main RAM to sound RAM at 5.7 MB/s, and sound RAM back at 4.9 to 5.0 MB/s. | MEASURED | sh4der-pvr ledger AICA-020 and AICA-021, bench h2, one unit | sh4der-pvr wiki/hardware/ledger-aica.md (commit 593bbe3) | none | sample load time: 128 KB is about 23 ms at 5.7 MB/s (ESTIMATE) |
| AICA-021 | Sega gives 11.3 and 14.4 MB/s for AICA DMA. The measured rate in AICA-020 is about half. | DISPUTED | Sega's table against the measured rate | Sega architecture document; sh4der-pvr ledger AICA-024 | none | plan with the measured rate |
| AICA-022 | The SH-4 writes sound RAM 4 bytes at a time, and must check the buffer after at most 8 writes. | FACT | Sega §4.2.2.1 p.228; §4.2.2.3 pp.229-230 | Sega architecture document | none | per-frame write budget |
| AICA-023 | An SH-4 access to the AICA may stall the CPU bus for up to about 16 µs. | FACT | Sega §4.2.2.3 p.229 ("sometimes") | Sega architecture document | none | frame budget |

## DSP

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-030 | The DSP runs 128 steps per sample at 44.1 kHz, one instruction per step, with no branches. | FACT | Sega §4.2.2 p.227; §8.1.1.8 p.271 | Sega architecture document | none | DSP budget |
| AICA-031 | One DSP step takes about 177 ns: 1 / (128 × 44.1 kHz), which is 4 clocks of the audio block. | ESTIMATE | Arithmetic on AICA-030 and AICA-004 | this wiki | T6 | DSP budget |
| AICA-032 | DSP buffers: COEF 128 × 13 bit; MADRS 64 × 16; MPRO 128 × 64 (55 bits used); TEMP 128 × 24 (a ring that steps once per sample); MEMS 32 × 24; MIXS 16 × 20; EFREG 16 × 16; EXTS 2 × 16, read-only. | FACT | Sega §8.1.1.8 pp.273-274; the NULLDC3 core header (commit 4e773df) agrees; the Corlett register map | Sega architecture document; NULLDC3 | none | DSP tables |
| AICA-033 | DSP sound-RAM reads and writes (MRD, MWT) take odd steps only: 64 slots per sample. | DISPUTED | Odd steps only: Sega §8.1.1.8 pp.272, 274, and the AICA manual copy. Even-step MWT: NULLDC3 tests/aica_dsp/baseline.txt (commit 4e773df) records console-compared results; the raw captures are not in the repo. Rule we follow: odd steps only. | Sega architecture document; NULLDC3 | DSP probe: write on an even step, read back ([probe rules](../methods/dsp-probe-safety.md)) | DSP schedule |
| AICA-034 | The DSP ring buffer's base steps by 1K words or by 4K words. | DISPUTED | 1K: Sega §8.4.5 p.381 (2 KB units). 4K: Sega §8.1.1.8 p.272. The AICA manual copy disagrees with itself at p.14 and p.32. Corlett reports 2 KB steps (1K words). Rule we follow: probe with RBL 2 first ([probe rules](../methods/dsp-probe-safety.md)). | Sega architecture document; AICA manual copy; Corlett notes | T1: write at two bases one step apart; read back | ring placement |
| AICA-035 | The ring length is 8K, 16K, 32K or 64K words, set by RBL. Table mode skips the ring wrap and can index up to 64K words. | FACT | Sega §8.1.1.8 p.272 | Sega architecture document | none | ring budget |
| AICA-036 | Each voice's DSP send goes to one of 16 MIXS buses (ISEL), at a level (IMXL). MIXS has no overflow protection: keep the sum at or below 0 dB. | FACT | Sega §8.4.5 p.376 | Sega architecture document | none | gain staging; a rear arc needs two voices (see [the Pro Logic II plan](../research/prologic2-plan.md)) |
| AICA-037 | The DSP has 16 EFREG outputs, each with a level and a pan to the output mixer. The Sega document shows no path from the DSP back into a voice. | FACT (outputs); ESTIMATE (no return path) | Sega §8.4.5 pp.374, 377 | Sega architecture document | none | routing |
| AICA-038 | Whether a muted DSP (send level 0, and MRWINH bit 0 set) still computes and writes. | OPEN | The Sega document does not say. Corlett's register list gives MRWINH at 0x2880. | Corlett notes (flycast docs, commit 6d81b9981) | T5: set MRWINH bit 0 and IMXL = 0 on every send; check the DSP's output from a preloaded tail | DSP schedule |
| AICA-039 | MRWINH (0x2880, bits 3 to 0) inhibits sound-memory access by the main CPU, the sound CPU, the samples and the effects processor (bit 0). Who may write it is disputed. | DISPUTED | Sega §8.4.5 p.382 says the ARM cannot write it. Corlett's notes say setting bit 2 from the ARM locks the ARM. Rule we follow: set it from the SH-4 only. | Sega architecture document; Corlett notes | T5 | muted-DSP test |
| AICA-040 | The SH-4 can read and write COEF, MADRS, MPRO, TEMP, MEMS and EFREG; MIXS writes are for test only. | FACT | Sega §8.1.1.8 pp.272-273; §8.4.5 p.388 | Sega architecture document | none | DSP loader |

## Voices, pan and level

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-050 | Direct send: DISDL is a 4-bit level, full at 0xF, each step down 3 dB. DIPAN is a 5-bit pan: 0x00 or 0x10 is centre; each step past centre attenuates one side by 3 dB; the other side stays at full level. | REPORTED | Corlett notes. The notes mark DISDL as verified by their author; DIPAN is not marked that way. | Corlett notes (flycast docs, commit 6d81b9981) | Pan ramp (plan test 4, 11) | positioning |
| AICA-051 | So AICA pan is attenuation only, not constant-power. A constant-power target is rounded to 3 dB steps on each side, so each side can be up to about 1.5 dB off. | ESTIMATE | Consequence of AICA-050 | this wiki | none | positioning |
| AICA-052 | The channel attenuation TL: 6 dB per 0x10 (one unit 0.375 dB), or 3 dB per 0x10 (one unit 0.1875 dB). | DISPUTED | Sega header bit weights 48, 24, 12, 6, 3, 1.5, 0.8, 0.4 dB by bit (the table is partly garbled in extraction). KOS volume table 16 × log2(255/i), which gives 6 dB per 0x10. Corlett's notes: 3 dB per 0x10, with the author's doubt. Rule we follow: 6 dB per 0x10 as the working value. | Sega architecture document; KOS driver source (review); Corlett notes | T3: measure a captured knock at TL 0x08, 0x10, 0x20 and 0x80 | levels, occlusion, centre |
| AICA-053 | Envelope span: about 96 dB against about 48 dB. The same conflict as AICA-052. | DISPUTED | Sega §8.1.1.3 p.265 against Corlett's envelope notes | Sega architecture document; Corlett notes | T3 | envelope |
| AICA-054 | Centre at −3 dB is about TL 0x08 at the working value. | ESTIMATE | Arithmetic on AICA-052 | this wiki | T3 | centre level |
| AICA-055 | Pitch: cents = 1200 × log2((1024 + FNS) / 1024); one FNS unit is 1.69 cents. | FACT | Sega §8.4.5 p.376 | Sega architecture document | none | Doppler; small detune |
| AICA-056 | A ±2% pitch change is about ±35 cents, which is about ±20 FNS units. | ESTIMATE | Arithmetic on AICA-055 | this wiki | none | per-knock variation |
| AICA-057 | Stereo clips cannot be positioned on the AICA; positional sounds are mono. | REPORTED | docs/AUDIO.md section 6 in this repo, from a prior port's notes. An earlier draft used a stronger tag; that tag is withdrawn. | docs/AUDIO.md §6 | none | positional sound |
| AICA-058 | A looping voice's volume and pan are updated once per 30 Hz tick, quantised to 4 (volume) and 8 (pan) steps, in a prior port's loop code. | REPORTED | docs/AUDIO.md section 6 | docs/AUDIO.md §6 | pan ramp at 60 Hz | update rate |

## Filter and channel register

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-060 | The channel low-pass has five cutoffs (13-bit), a resonance Q from −3 to +20.25 dB, and four rates. | FACT | Sega §8.4.5 pp.377-379; Corlett register map 0x2C to 0x44 | Sega architecture document; Corlett notes | none | occlusion |
| AICA-061 | Register 0x28 holds lpoff (bit 5, low-pass off) and voff (bit 6). The KOS driver sets lpoff at voice start (review of the driver source, not re-read in this repo). Occlusion must rewrite 0x28 after the voice starts. | FACT (layout); REPORTED (KOS behaviour) | Corlett's register map; KOS driver source as read in review | Corlett notes; KOS driver source | occlusion test (plan test 5) | occlusion |
| AICA-062 | The cutoff code for a frequency (for example 250 Hz or 600 Hz) is not in any source. | OPEN | No source gives the mapping | none | Calibrate on hardware: capture a knock through three cutoff codes, measure each corner | occlusion, door |
| AICA-063 | Filter bypass: Sega uses Q = 4h with FLV 0x1FF8; Corlett uses lpoff. | DISPUTED | Sega p.379 against Corlett bit 5 at 0x28 | Sega architecture document; Corlett notes | none; low priority | bypass |
| AICA-064 | Whether the channel low-pass acts before the DSP send. If it does, a low-passed DSP tail is possible. | OPEN | Corlett: the channel output runs through the low-pass; the notes do not say whether the send is taken after it | Corlett notes | door-tail test (plan test 9) | door, occlusion |

## Pro Logic II encode

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-070 | Matrix structure: centre 0.707 (−3 dB) into both outputs; surround at −1.2 dB and −6.2 dB, with a ±90° shift; the structure matches Dolby's patent US 8,280,743. | FACT | US 8,280,743 (patent text) | patent US 8,280,743 | decoder test | encode |
| AICA-071 | The decimals 0.8718 and 0.4899 are our rounding of −1.2 and −6.2 dB. No Dolby primary gives the decimals. | ESTIMATE | Arithmetic: 0.8718 is −1.19 dB, 0.4899 is −6.20 dB; their power sum is 1.000 | this wiki | decoder test | encode |
| AICA-072 | Sign convention: the 1997 and 1999 patents put +j on Lt; the 2007 patent puts −j on Lt. The draft follows the 2007 form. | DISPUTED | US 5,862,228; US 6,760,448; US 8,280,743 | patents | decoder test (plan test 3) | encode |
| AICA-073 | Dolby Surround encoder band: 100 Hz to 7 kHz, limited range. PLII band: lower limit 100 Hz; upper limit depends on sample rate. | FACT | Dolby DP563 product page | Dolby product page (see [decoder options](../research/decoder-options.md)) | none | band of the phase network |
| AICA-074 | The original Pro Logic rear is one mono channel, low-passed at 7 kHz. | REPORTED | A published encyclopaedia summary; no Dolby primary read | encyclopaedia | none | decoder expectations |
| AICA-075 | PLII outputs five full-range channels, with separate left and right surround outputs. | FACT | Dolby's Pro Logic II product page (manufacturer statement) | Dolby product page | none | decoder expectations |
| AICA-076 | PLII Movie and Music give full-band surrounds with rear left and right. Game is Movie with more bass to the LFE. | REPORTED | Manual summaries and an encyclopaedia summary; no Dolby primary found | manuals; encyclopaedia | decoder test per mode | decoder modes |
| AICA-077 | A phase network of two chains of first-order all-pass sections, 4 per chain, holds 90° to about 0.5° over 100 Hz to 7 kHz (ideal arithmetic). Five per chain holds 0.5° over 100 Hz to 15 kHz. | ESTIMATE | Host calculation; the script must live in the repo's tools folder before it is used | this wiki | T6 and the decoder test | option B |
| AICA-078 | Coefficient rounding: 12-bit adds under 0.5° at 4 to 5 sections on the 7 kHz band; 10-bit adds 1 to 4°. The 15 kHz band is not checked for rounding. | ESTIMATE | Host arithmetic on AICA-077 | this wiki | check the 15 kHz band | option B |
| AICA-079 | A rear-centre source needs equal surround weights. Cs bus weights −0.707 to Lt and +0.707 to Rt match the front-centre level. The draft weights (0.8718, 0.4899) put a rear-centre source about 5.7 dB hot in Lt. | ESTIMATE | Arithmetic, checked in review | this wiki | per-side rear normalisation test | rear level |
| AICA-080 | The front/rear figure is the phase of the fixed DSP latency: about 8.2° per sample at 1 kHz (360 × 1000 / 44100 = 8.16°). It is a phase, not a level. A level figure from an earlier note is withdrawn: do not quote it. | ESTIMATE | Arithmetic; review note | this wiki | T6 | front/rear timing |
| AICA-081 | The MIXS read may be one sample late, so the DSP rear lags the front by at least one sample. | REPORTED | NULLDC3 notes (tests/aica_dsp, commit 4e773df); a console claim that was not re-run here | NULLDC3 | T6 | the baked rear encode takes the shift in |
| AICA-082 | What Dolby Atmos for Windows does with plain stereo, or with Lt/Rt input, and whether its rear separates for a matrix pair. | OPEN | The Dolby pages read returned errors or no article body. Secondary text says the Atmos for Headphones product renders stereo binaurally. | secondary articles | control test 16 ([decoder options](../research/decoder-options.md)) | listening path |
| AICA-083 | Licence terms for a Pro Logic II encoder in a shipped game. | OPEN | The Dolby licensing page returned an error; no developer terms found | Dolby (unreachable) | decision on demo or release | release |
| AICA-084 | Whether a given PLII decoder steers the phase network's output correctly. | OPEN | No decoder is in the repo; no Dolby document gives decoder phase accuracy | none | tone-free knock test on a verified decoder (plan test 1, 3, 8) | decoder test |

## DSP budgets

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-090 | Mono reverb tail, one shared program: 36 steps (range 36 to 46), including the 2-step sign-only encode. | ESTIMATE | Block table in [the Pro Logic II plan](../research/prologic2-plan.md); one MAC per step; memory operations on odd steps; a 2x error margin | this wiki | DSP identity run; schedule check | DSP budget |
| AICA-091 | Stereo reverb tail: 61 to 73 steps. A second count gives 45 to 60. The two disagree. | ESTIMATE | Block table against a per-element count | this wiki | schedule check | DSP budget |
| AICA-092 | The 90° network (option B), 20 sections: 40 to 60 steps. | ESTIMATE | AICA-077 at 2 to 3 steps per section | this wiki | schedule check | DSP budget |
| AICA-093 | With the mono tail and the sign-only encode, the DSP fits: about 36 to 46 of 128 steps, and under 128 at a 2x error (92). A stereo tail and option B do not fit at the top of their ranges. | ESTIMATE | AICA-090 to AICA-092 | this wiki | schedule check | DSP budget |
| AICA-094 | Free sound RAM for samples after the driver and the reverb: 1600 KB (a review estimate) or 1728 KB (an allocator estimate). | OPEN | No measurement | this wiki | Read free sound RAM after the load, with and without the allocator change | sample budget |
| AICA-095 | Presets are not RAM-bound: the active preset's delay lines sit in one live ring of 16 to 128 KB. The limits are the DSP steps and that ring. | ESTIMATE | Design review | this wiki | none | preset design |
| AICA-096 | A preset switch rewrites COEF (128 words) and MADRS (64 words): at most 192 register writes. An MPRO load is 512 32-bit SH-4 stores (a 2 KB image). | ESTIMATE | Register sizes (AICA-032); load size from NULLDC3's assembler output (2,048 bytes) | NULLDC3 (commit 4e773df); this wiki | write time on hardware | preset switch |
| AICA-097 | Odd-step memory operations: about 20 of 64 odd slots are used by the mono tail. | ESTIMATE | Block table (AICA-090) | this wiki | schedule check | DSP schedule |

## ARM7 budgets and library

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| AICA-100 | The Recoil ARM7 program, p7 build: physics tick mean 49 µs; mixer call mean at least 71 µs; worst mixer call 4 ticks (about 0.9 ms). | MEASURED (ticks); the µs are derived | katam4ri KAT-028 (ticks, one unit, photo outside the repo); KAT-029 (derived mean) | katam4ri LEDGER.md | none | ARM7 budget |
| AICA-101 | The ARM7 program ticks 59.9 times per second, mean of 60. | MEASURED | katam4ri KAT-024, p4 build only; float-ABI mismatch, so it stands for that build | katam4ri LEDGER.md | none | tick rate |
| AICA-102 | ARM7 time under the p7 load is about 0.7%: about 120 µs of each 16.7 ms tick. | ESTIMATE | Arithmetic on AICA-100 and AICA-101 | this wiki | none | ARM7 budget |
| AICA-103 | A per-voice ARM7 update of about 20 instructions costs about 0.9 ms per tick for 64 voices. | ESTIMATE | The 20-instruction count is an assumption | this wiki | count the update loop's instructions | ARM7 budget |
| AICA-104 | ARM7 physics costs about 70 to 95 times the SH-4's cost per contact (rough). | ESTIMATE | katam4ri KAT-016 and KAT-023 (labelled derived, rough) | katam4ri LEDGER.md | none | do not use the ARM7 for per-frame geometry |
| AICA-105 | ARM7fold instruction counts per call, counted from the source: multiply 11; dot product 42; divide 141 on the fast path (about 260 on the slow path); square root 157. | FACT | Counted from ARM7fold's assembly source | ARM7fold src/a7f_arm7.S (commit 5d595dd) | none | ARM7 maths choice |
| AICA-106 | Time per call at 1.41 million instructions per second: multiply about 8 µs; dot product about 30 µs; divide about 100 µs (fast) to 184 µs (slow); square root about 111 µs. | ESTIMATE | AICA-008 and AICA-105 | this wiki | T4; AICA-006 | ARM7 maths choice |
| AICA-107 | Per-sample Pro Logic II on the ARM7 is about 13 times over budget: about 420 instructions per sample against about 32. | ESTIMATE | Arithmetic on AICA-008 | this wiki | none | rules out per-sample encode on the ARM7 |
| AICA-108 | The ARM7 library has multiply, divide, square root and 3-vector maths. It has no sine, cosine, logarithm or exponential. | FACT | ARM7fold README (commit 5d595dd) | ARM7fold | none | [maths rule](../methods/maths-rule.md) |
| AICA-110 | Our ARM7 driver is 14,572 bytes, under the 40,960-byte limit (the image must end below 0xA000; the stack sits at 0xB000). | FACT | Build log and README | katam4ri spike/arm7phys README; build log (commit 77b2494) | none | driver budget |
| AICA-111 | KallistiOS has no DSP loader and no DSP symbols. The SH-4 side DSP loader must be written. | REPORTED | Review of the KOS source | KOS (review) | none | DSP loader gap |
