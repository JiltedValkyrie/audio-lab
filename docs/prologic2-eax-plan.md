# Pro Logic II, 3D positional audio and room effects on the Dreamcast AICA: plan

**Status:** see [wiki/status/maturity.md](../wiki/status/maturity.md). This extends `docs/aica-spatial-audio-plii.md`, which it supersedes for the numbers. It is written for the team; the demo for it is on branch `feature/plii-room-demo`.

## Labels

Every claim carries one label:

- **MEASURED** (the wiki's legend): run on real hardware, with the evidence named (a ledger row or a log).
- **DOCUMENTED**: stated in a named source (a Sega document section, or a project file at a commit).
- **INFERRED**: our reasoning from documented facts. The reasoning is given.
- **ESTIMATE**: a number from a model. The assumption is named.

Where a figure is a KATAM4RI ledger figure, its own label (MEASURED, DERIVED, ESTIMATE, as written in that ledger) is kept.

## Sources

Short names used below. Repo-relative project files are cited by commit.

- **[SEGA-ARCH]** Sega, Dreamcast development box system architecture (document). Cited by section and page.
- **[AICA-MAN]** AICA (FQ8005) sound-block user's manual, Ver 1.00. Our copy is hosted by a fan wiki; authorship is not confirmed, and the text is partly garbled. Check every value against the original PDF.
- **[CORLETT]** `neil_corlett_aica_notes.txt`, flycast repo, `docs/`, commit 6d81b9981.
- **[LEDGER-AICA]** sh4der-pvr, `wiki/hardware/ledger-aica.md`, commit 593bbe3.
- **[SND-PRE]** sh4der-pvr, `wiki/research/sound-chip-precompute.md`, commit 593bbe3.
- **[ARM7-NOTES]** sh4der-pvr, `demo/psm/ARM7_TOOLCHAIN_NOTES.md`, commit 593bbe3.
- **[NULLDC3]** nulldc3, `aica-dsp-asm/`, `tests/aica_dsp/`, `tests/arm7/`, commit 4e773df. Root licence is BSD-3 with GPL and LGPL files beside it; the subfolders carry no licence of their own. No code is copied from it.
- **[KAT]** KATAM4RI, `LEDGER.md`, `MATURITY.md`, `spike/arm7phys/`, `demo/proto/`, commit 77b2494.
- **[A7F]** ARM7fold, `include/`, `src/`, `tests/`, commit 5d595dd (pinned submodule in this repo).
- **[SH4ZAM]** SH4ZAM, commit ff39547.
- **[KOSMOS]** KOSMOS Maths, commit 1871c17.
- **[HALO]** this repo, `docs/AUDIO.md`, sections 3 to 7 (lessons from the Halo port).
- **[DOLBY]** Dolby's DP563 encoder page (https://professional.dolby.com/product/home-entertainment/dolby-surround-and-pro-logic-ii-encoder-dp563-support-only-267b7ee6/), Dolby's Pro Logic II page (https://professional.dolby.com/tv/dolby-pro-logic-ii/), and patent US 8,280,743 (https://patents.google.com/patent/US8280743B2/en). Read through search results and summaries; the decimal matrix values are not in a Dolby primary.
- **[EFX]** OpenAL Soft's `include/AL/efx.h` (https://github.com/kcat/openal-soft/blob/master/include/AL/efx.h), read as a summary.

## 1. Recommendation

1. **Demo in stereo first.** Room and distance effects come from per-voice level and filter, plus one reverb program on the DSP. Pro Logic II is an output mode that is switched on only after the two tests in section 7 pass on hardware.
2. **Matrix encode on the DSP**, with the 90° phase network only if the sign-only version fails on a real receiver. Budget 2 DSP steps for the sign-only encode on one mono bus (section 5 block table), or 40 to 60 for the 90° network.
3. **ARM7 streams parameters, nothing else.** It writes gains, filter codes and preset ids from tables. All geometry (angles, distance, air absorption) is computed on the SH-4 with SH4ZAM or KOSMOS, or precomputed on the host.
4. **Per-sample Pro Logic II on the ARM7 is ruled out.** It is about 13 times over the ARM7's budget (ESTIMATE, section 4).
5. **Offline Pro Logic II for music and cutscenes.** Encode on the host and stream the stereo Lt/Rt result. This costs no DSP steps. Positional sound effects cannot be pre-encoded.

## 2. What the hardware gives

| Item | Fact | Label | Source |
|---|---|---|---|
| Voices | 64 voices. Each has pitch, envelope, low-pass filter, LFO, direct send and DSP send | DOCUMENTED | SEGA-ARCH §4.2.2 p.227, §8.4.5 p.373 |
| Formats | 16-bit PCM, 8-bit PCM, 4-bit Yamaha ADPCM, noise. The "4-bit ADPCM long stream" code conflicts (see D1 below) | DOCUMENTED | SEGA-ARCH §8.4.5 p.375; CORLETT |
| Sound RAM | 2 MB (8 MB on development units). Loop points are 16-bit counts | DOCUMENTED | SEGA-ARCH §4.2.2.1 p.228, §8.4.5 p.375 |
| Direct send | Level DISDL, pan DIPAN | DOCUMENTED | SEGA-ARCH §8.4.5 p.377 |
| DSP send | Level IMXL onto one of 16 MIXS buses (ISEL). MIXS has no overflow protection: keep the sum at or below 0 dB | DOCUMENTED | SEGA-ARCH §8.4.5 p.376 |
| DSP return | EFREG 0 to 15, each with its own level and pan to the output. No path from the DSP back into a voice is documented | DOCUMENTED; the absence is INFERRED | SEGA-ARCH §8.4.5 pp.374, 377 |
| DSP program | 128 steps per sample at 44.1 kHz, one instruction per step. Step time inferred at about 177 ns | DOCUMENTED; step time INFERRED | SEGA-ARCH §8.1.1.8 p.271 |
| DSP buffers | COEF 128 x 13 bit; MADRS 64 x 16; MPRO 128 x 64 (55 bits used); TEMP 128 x 24 (ring, steps once per sample); MEMS 32 x 24; MIXS 16 x 20; EFREG 16 x 16; EXTS 2 x 16 (read-only) | DOCUMENTED; NULLDC3 core agrees | SEGA-ARCH §8.1.1.8 pp.273-274; [NULLDC3] core header |
| DSP sound-RAM access | MRD and MWT on **odd steps only**. PCM read slots block DSP access | DOCUMENTED (conflict: D2) | SEGA-ARCH §8.1.1.8 pp.272, 274; [AICA-MAN] |
| DSP ring | 8K, 16K, 32K or 64K words. Base step conflict (D3) | DOCUMENTED; conflict OPEN | SEGA-ARCH §8.1.1.8 p.272, §8.4.5 p.381 |
| Output | 44.1 kHz internal; 16- or 18-bit DAC interface; stereo out | DOCUMENTED | SEGA-ARCH §8.4.5 p.381 |
| ARM7 core | ARM7DI, seven interrupt levels | DOCUMENTED | SEGA-ARCH §4.2.2 p.227 |
| ARM7 clock | The document gives 22.5792 MHz for the audio block only. The ARM core clock is not given (D10) | DOCUMENTED (audio block); core clock OPEN | SEGA-ARCH §4.2.2 p.227 |
| ARM7 access | Sound RAM and AICA registers. No ARM path to main RAM. Register base 0x00800000 on the ARM side | DOCUMENTED; route INFERRED | SEGA-ARCH §4.2.1, §8.4.5 p.382; [AICA-MAN] |
| SH-4 to AICA | Reads can stall the CPU bus for up to about 16 µs. Access is 4 bytes at a time; no more than 8 consecutive writes before checking the buffer | DOCUMENTED | SEGA-ARCH §4.2.2.1 p.228, §4.2.2.3 pp.229-230 |

Conflicts in the sources (none resolved here):

- **D1** PCM format 3: "4-bit ADPCM long stream" in SEGA-ARCH; "prohibited, plays zeros" in CORLETT.
- **D2** DSP memory slots: odd-only in SEGA-ARCH and AICA-MAN; CORLETT says MWT "seems to work" on any step. [NULLDC3] `tests/aica_dsp/baseline.txt` (commit 4e773df, on disk) records console-compared results for even-step MWT. The raw console captures are not on disk, and the record is not re-run here. We keep odd-only as the conservative rule (Parity).
- **D3** Ring base step: 1K words in one place and 4K in another in SEGA-ARCH; [AICA-MAN] has the same split.
- **D4** TL bit weights (one conflict with D5). Working value: the Sega document's header gives bit weights of 48, 24, 12, 6, 3, 1.5, 0.8 and 0.4 dB by bit (table partly garbled in extraction), and the KOS volume table is 16 × log2(255/i). Both give 6 dB per 0x10, so one TL unit is 0.375 dB. [CORLETT] says 3 dB per 0x10: one source with its own doubt. Distance attenuation waits for test T3.
- **D5** Envelope depth: the same conflict as D4 (about 96 dB of TL span in SEGA-ARCH against about 48 dB in CORLETT). Test T3.
- **D10** ARM core clock: 22.5792 MHz is an assumption in [KAT]. It traces to an emulator comment (flycast `core/hw/arm7/arm7.h`, GitHub master at the time of the search, not pinned) and to [LEDGER-AICA] AICA-006. The [AICA-MAN] copy is silent on the ARM7 clock. Conflicting secondhand figures: about 2.82 MHz (Copetti's Dreamcast page, no source given) and 45 and 67 MHz (search snippets, no source given). None of these is from the manual. The NULLDC3 tree's `docs/DreamCast_Specs.md` (commit 4e773df) gives "Co-Processor Speed: 45 MHz". It is unsourced, and 45.158 MHz is 2 × 22.5792 MHz (test T4).

Also: no DSP instruction set, cycle count per sample, or ARM7-private memory map was found in any source (section 10).

## 3. Pro Logic II encode

**The matrix (our draft; structure DOCUMENTED in Dolby's patent US 8,280,743, which describes a passive encoder "compatible with Pro Logic II active matrix decoders"):**

```
Lt = L + 0.707 C - j (0.8718 Ls + 0.4899 Rs)
Rt = R + 0.707 C + j (0.4899 Ls + 0.8718 Rs)
```

**What the patent says (DOCUMENTED, patent US 8,280,743, priority 2005, filed 2007):**

- Centre enters both outputs at −3 dB (0.707). Our draft matches.
- Lt carries Ls at −1.2 dB and Rs at −6.2 dB, with a minus j. Rt carries Rs at −1.2 dB and Ls at −6.2 dB, with a plus j. Our draft has the same structure and the same signs.
- The exact values are our rounding of those dB figures: 0.8718 is −1.19 dB and 0.4899 is −6.20 dB (INFERRED from the dB values by arithmetic). The patent's own approximate form uses 0.87 and 0.56, and its 0.56 does not match −6.2 dB. We use the dB-derived value, not the patent's printed 0.56.
- Two sign conventions appear across Dolby's patents. The 1997 and 1999 patents put +j on Lt and −j on Rt, the opposite of the 2007 form. The sign choice changes the polarity of the rear difference, so a decoder test must check it (INFERRED).
- Power check: 0.8718² + 0.4899² ≈ 1.000 (INFERRED).

The patent is a passive encoder description. It is not a Dolby licence, and it is not a decoder specification. Decoder phase accuracy was not found in any Dolby document (NOT FOUND).

**What the surround looks like in Lt and Rt.** For pure surround content, Rt carries the negative of what Lt carries (INFERRED from the matrix). The two encodings differ in the phase of the surround relative to the front inside each output. The draft's line "out-of-phase content is what the decoder steers to the rear" is therefore only part of the story. Whether sign-only steering works is a question for a decoder test (section 7).

| Option | DSP steps (ESTIMATE) | What it is | Status |
|---|---|---|---|
| A. Sign only | 2 (one mono bus) | Surround coefficients with signs, no phase shift | Unverified. Try first. |
| B. 90° network | 40 to 60 | Four chains of first-order all-pass sections, 5 sections each (20 sections) for the 100 Hz to 15 kHz band: front L, front R, surround L, surround R | Phase fit checked (below). Used only if A fails. |

**Why four chains, not two.** The surround must sit exactly 90° from the front inside each output. Both paths pass through an all-pass chain, so the difference is the phase fit (INFERRED). The front chains change front phase by a fixed all-pass amount; this is inaudible in theory and must be tested.

**Phase fit (ESTIMATE, our own calculation; see wiki AICA-077).** Each phase pair is two chains of first-order all-pass sections, fitted so the pair's phase difference is 90°. The encode uses two pairs (four chains in all). Two bands: 100 Hz to 7 kHz is the Dolby Surround encoder band (the original Pro Logic limit); 100 Hz to 15 kHz is our assumed PLII band. The PLII spec ties its upper limit to sample rate, and 15 kHz is our choice, not a Dolby figure. Sample rate 44.1 kHz for both.

| Band | Sections per chain | Worst error, ideal arithmetic |
|---|---|---|
| 100 Hz to 7 kHz | 3 | 2.5 to 2.8° |
| 100 Hz to 7 kHz | 4 | 0.5° |
| 100 Hz to 7 kHz | 5 | 0.1° |
| 100 Hz to 15 kHz | 3 | 7.4° |
| 100 Hz to 15 kHz | 4 | 1.9° |
| 100 Hz to 15 kHz | 5 | 0.5° |
| 100 Hz to 15 kHz | 6 | 0.1° |

Coefficient rounding was checked on the 7 kHz band only: at 4 to 5 sections, 12-bit adds under 0.5°; 10-bit adds 1 to 4°. The 15 kHz band is not yet checked for rounding. Five sections per chain is the first choice for the 15 kHz band. Coefficients sit near ±1 at the low end, so precision matters.

The constants are generated on the host and baked into the DSP program. No maths runs on the console (see section 8 for the tool).

**Offline encode for non-positional audio (INFERRED).** Music and cutscene audio can be encoded on the host to a stereo Lt/Rt stream. That is two mono channels, the same as stereo, and it costs no DSP steps.

## 4. Positioning and the ARM7

**Per voice, per update (DOCUMENTED path, INFERRED use).** The direct path sends L, R and centre; the DSP send goes to a surround bus.

- **Pan law is attenuation only, not constant-power.** DIPAN is a 5-bit code. 0x00 or 0x10 is centre. Each step past centre attenuates one side by 3 dB, and the other side stays at full level (DOCUMENTED: [CORLETT], the DIPAN register description; not marked verified there). No constant-power split is available in the chip.
- **So a pan is quantised.** A target constant-power gain is rounded to 3 dB steps on each side, so each side can be up to about 1.5 dB off the target (INFERRED from the step size).
- **Centre at 0.707 comes from TL, not DIPAN.** Working value: 6 dB per 0x10 of TL, so one TL unit is 0.375 dB (from the Sega header bit weights and the KOS volume table; [CORLETT] says 3 dB per 0x10, one source with its own doubt). TL acts on both sides at once. Centre at −3 dB is therefore about 0x08 (INFERRED from the working value; test T3 decides).
- **Surround sends** use the same DISDL/DIPAN-style steps on the DSP send, so the surround level also moves in 3 dB steps.

**Mono only.** Stereo clips cannot be positioned on the AICA. [HALO] §6 states this as a fact from the Halo port (DOCUMENTED, repo doc). Positional sounds are mono.

**Pan update rate.** [HALO] §6 measures loop volume and pan updates at once per 30 Hz tick, quantised to steps of 4 (volume) and 8 (pan). A turn at camera speed will step audibly at that rate. With 3 dB DIPAN steps, a turn is stepped by design. The demo needs ramps, and whether ramps through DIPAN and TL are smooth enough is an open test (section 7).

**ARM7 cost (ESTIMATE, labelled by origin).**

| Item | Value | Label | Source |
|---|---|---|---|
| Timer A tick | 4410 Hz nominal; measured 4374 to 4423 Hz | MEASURED (rate) | [KAT] LEDGER KAT-006, KAT-009, KAT-021 |
| Recoil tick | 59.9 ticks per second | MEASURED | [KAT] LEDGER KAT-024 (p4 disc, float-ABI caveat) |
| Physics tick, p7 disc | 49 µs mean of 64 | DERIVED | [KAT] LEDGER KAT-029 from MEASURED ticks in KAT-028 |
| Mixer call, p7 disc | 71+ µs mean; worst 4 ticks (about 0.9 ms) | DERIVED; worst is MEASURED ticks | [KAT] LEDGER KAT-028, KAT-029 |
| Load on the ARM7 | About 0.7% busy under the p7 load | DERIVED from the rows above | this plan |
| Loop rate | 471,606 iterations per second, a 3-instruction loop with a store | MEASURED (count); 1.41 M instr/s DERIVED | [KAT] LEDGER KAT-001, KAT-002 |
| Clock for the rate | 22.5792 MHz assumed; wait states (Q28) open | assumed | [KAT] THESIS P1 |
| Per-voice update | 64 voices x about 20 instructions = about 0.9 ms per tick | ESTIMATE (20 instructions assumed) | this plan |
| ARM7fold maths, per call | mul 11 instr; dot3 42; div 141 fast (about 260 slow); sqrt 157 | DERIVED from source counts; see wiki AICA-105 | [A7F] src/a7f_arm7.S |
| Time per call at the loop rate | mul about 8 µs; dot3 about 30; div about 100 to 184; sqrt about 111 | ESTIMATE | this plan, from the counts above |
| Per-sample encode on ARM7 | About 420 instructions per output sample; budget is 32. About 13 times over | ESTIMATE | this plan |

Rules that follow: no divide or square root per voice per tick on the ARM7; use tables. The ARM7 does no per-sample work.

**Rate caveat.** 1.41 M instructions per second is a store-heavy loop with sound-RAM waits inside it. ALU-only code may run faster. Wait states (Q28) and MUL cost (Q29) are open. Any ARM7 budget here is conservative until measured on real hardware (wiki AICA-008).

**Physics on the ARM7 is a different cost class.** The ARM7 ran the ball-pit physics at about 70 to 95 times the SH-4's cost per contact [KAT] KAT-016, KAT-023 (rough). Do not use the ARM7 for per-frame geometry.

## 5. Environment effects (room effects)

| Feature | AICA mechanism | DSP steps / ARM7 cost | Label |
|---|---|---|---|
| Room reverb | DSP reverb: delay lines in sound RAM, fed from voice sends. 4 to 6 lines per room | mono tail 36 to 46 and stereo tail 61 to 73 DSP steps (ESTIMATE, Senior's block table below); delay lines sit in the one live ring of 16 to 128 KB (ring sizes DOCUMENTED, Sega §8.1.1.8) | DOCUMENTED path; costs ESTIMATE |
| Room presets | Switch by rewriting COEF (128 x 13-bit) and MADRS (64 x 16-bit) while the MPRO program stays loaded. A full switch is 192 register writes; write only the changed slots when presets share most of them | MPRO is not reloaded on a preset switch (INFERRED). Its full load is 512 x 32-bit SH-4 stores (the NULLDC3 assembler writes a 2,048-byte image). Presets are not RAM-bound: the limits are DSP steps and the one live ring (16 to 128 KB) | DOCUMENTED register sizes ([CORLETT]); load size from [NULLDC3] and the audit; write time unmeasured |
| Occlusion | Per-voice low-pass filter (five cutoffs, Q, four rates) plus extra TL attenuation | 0 DSP steps; ARM7 or SH-4 writes only | DOCUMENTED path; audible effect untested |
| Distance attenuation | TL, from a table | Table on the host; SH-4 writes | DOCUMENTED path; TL weights D4 open |
| Air absorption | Cutoff per distance, from a table | Table on the host | ESTIMATE of the curve |
| Doppler | Pitch from OCT and FNS. One FNS LSB is 1.69 cents (cents = 1200 log2((1024+FNS)/1024)) | Divide on the SH-4 (SH4ZAM `shz_divf`) | DOCUMENTED formula |

**Materials.** Five materials are five filter presets on voices (cutoff and Q), not five reverbs. That is the cheap way to do it.

**Reverb and PLII share one DSP program and its steps.** Budget per sample, all ESTIMATE.

**DSP step budget (Senior's block table; ESTIMATE, 2x error).** No DSP opcode table was found, so every count here carries up to a 2x error. Assumptions: one MAC per step; a memory op rides a MAC step; memory ops on odd steps only (about 20 of the 64 odd slots used); the 128-step schedule is fixed, so an unused line still costs its steps (a COEF of 0 does not free them).

| Block, mono tail (the demo) | Steps |
|---|---|
| Input from the MIXS reverb bus (Cs bus) | 2 |
| Predelay | 2 |
| Damped comb × 4, 4 steps each (read, 2 MAC for damping, MAC, write) | 16 |
| Comb sum and scale | 4 |
| All-pass × 2, 3 steps each | 6 |
| Tail out, anti-phase (−T to Lt, +T to Rt) | 2 |
| Sign-only surround encode on the Cs bus (−0.707 to Lt, +0.707 to Rt) | 2 |
| Mix and output overhead | 2 |
| **Total, mono tail** | **36 (range 36 to 46)** |
| Stereo tail: second comb and all-pass set at other lengths | +26, so about 62 (61 to 73) |

Totals:

- Option A, mono tail: 36 to 46 steps, encode included. Option A, stereo tail: 61 to 73.
- Option B (40 to 60 for the encode, which replaces the 2-step sign-only encode): mono tail 74 to 104; stereo tail 99 to 131, which does not fit at the top.
- At 2x: mono option A 72 to 92 (fits); stereo option A 122 to 146 (fits only just at the bottom).

Parity's per-element count (comb about 4 MAC, all-pass about 2 to 3, damping 1) gave mono 25 to 40 and stereo 45 to 60. The stereo figures disagree: 61 to 73 here, against 45 to 60 from Parity. The plan uses the larger table for fit decisions. Senior's block table is the schedule to write against; Senior writes the per-element schedule.

Mono tail first, as the Knock needs only the rear bloom. A stereo tail comes only if a test asks for it. Option B fits only with the mono tail, and only on the estimate, not at 2x.

Two open counts in the mono block, both from Senior: a comb may take 5 steps, not 4, if its read cannot ride the previous comb's MAC step (+4, mono 40); and the predelay input write needs its own memory slot, adding 1 or 2 steps. Both stay inside the 36 to 46 range. Only a DSP opcode table or a probe on real hardware can settle the schedule (wiki AICA-090 and [DSP probe safety](../wiki/methods/dsp-probe-safety.md)). Test T6 decides the latency side, not the arithmetic.

**Odd-step rule.** All DSP sound-RAM accesses in this plan go on odd steps. That is safe under the documented rule (D2) and under the console-tested NULLDC3 model, which also puts channel fetches on even steps (INFERRED from the core header). All-pass states and filter states live in TEMP, not sound RAM, so they need no odd-step slot (INFERRED from the TEMP definition).

**Starting reverb values (DOCUMENTED, with a caveat).** The OpenAL Soft EFX header's "standard reverb" defaults are: decay time 1.49 s, HF decay ratio 0.83, room HF 0.89, early reflections gain 0.05 at 7 ms, late reverb gain 1.26 at 11 ms, air absorption HF 0.994. The values came through a summarising fetch and must be spot-checked against the header before use. Use them as the starting point for the "large room" preset, not as the answer.

**EAX terms (what the sources define).** Decay time (time for the tail to fall 60 dB), HF decay ratio, early reflections and late reverb, diffusion and density are defined in Microsoft's I3DL2 reverb page and by the EAX and EFX documents. The EAX 1.0 and 2.0 parameter definitions and the EFX occlusion and obstruction definitions were NOT FOUND in a primary document: the Creative PDFs and the EFX guide body could not be read. Occlusion as a wall between listener and source is SECONDHAND (Wikipedia, EAX 2.0). Our plan uses per-voice filter and TL for occlusion, which does not depend on those definitions.

**the reference title: what the record shows (the brief asked for what was found, not assumed).**

- Developer-documented EAX use in the reference title (2001): NOT FOUND. No Remedy postmortem, talk or interview was found that mentions EAX, A3D, reverb or occlusion.
- Community reports say the original used DirectSound3D and no EAX (ANECDOTAL). A the sequel publisher page tells players to disable EAX when sound problems occur (DOCUMENTED publisher support, for the sequel only).
- Wikipedia's EAX table lists the reference title with no support note and the sequel as supported through ALchemy (SECONDHAND).
- Sound in play: press reviews do not describe environmental audio, and user reviews praise gunfire and bullet sounds around the listener (SECONDHAND and ANECDOTAL).
- Bullet-time sound: the sound designer said the start sound was largely accidental, built from layered impacts pitched down (SECONDHAND, a snippet).

So the reference title is a feel reference only. The evidence does not support copying an EAX preset from it. the sequel is the title with EAX evidence, and that evidence is anecdotal.

**Licensing for a PLII encoder (NOT FOUND).** Dolby's licensing page returned 404, and no developer licence terms for a PLII encoder were found. The only software PLII encoder found (Minnetonka SurCode) is a reseller product, no longer sold. Shipping a Pro Logic II encode in a game may need a Dolby licence, and patent status was not checked. A demo for this team is a different case from a release, and the owner must decide which applies (section 11).

## 6. The demo: The Knock

Gouache's pick, provisional until the owner says yes. 90 seconds exactly, with the beats as Gouache fixed them (sent through the lead). Surround is needed from 0:10, the first rear knock, not only at the turn.

| Time | Beat | Hardware | Label |
|---|---|---|---|
| 0:00 to 0:01 | Silence | none | script |
| 0:01 to 0:13 | 1a dry, one pass: knock at C, L, R, S, 3 s each, two knocks per slot. No room | direct send for C, L, R; surround send for S (the rear knock lands at 0:10). Reverb send 0. Encode option A from 0:01 | DOCUMENTED path; S level needs calibration |
| 0:13 to 0:14 | Silence | none | script |
| 0:14 to 0:20 | 1b knock hops: the same dry knock every 0.5 s, 12 knocks, hopping L to C to R in 11 equal pan steps. Each knock differs a hair: ±1.5 dB and ±2% pitch | one voice per knock, direct send only (no surround). L to C and C to R are each 15 DIPAN codes of 3 dB, so 11 equal angle steps are about 2.7 codes (about 8 dB of level) a hop. ±1.5 dB is about ±4 TL units at 0.375 dB; ±2% pitch is about ±35 cents (about ±20 FNS steps) | DOCUMENTED ([CORLETT] DIPAN, TL, FNS); randomisation ESTIMATE |
| 0:20 to 0:21 | Silence | none | script |
| 0:21 to 0:25 | 1c knock arc around the left: C to L to S, 8 knocks every 0.5 s, about 25° a knock. Expect a fold to one side midway | per knock, direct send for C and L, surround send for L to S. The DSP send picks one MIXS bus per voice (ISEL, one of 16), so an arc needs two voices per knock: one on the Ls bus, one on the Cs or Rs bus. Which side the fold takes is a path choice in the encode, not a decoder effect | DOCUMENTED (ISEL, Sega §8.4.5 p.376); fold INFERRED |
| 0:25 to 0:30 | 2a size: closet, RT 0.2 s | reverb preset 1; send ramped in and out | ESTIMATE |
| 0:30 to 0:31 | Dark 1 s | preset swap in this gap | script |
| 0:31 to 0:37 | 2b size: corridor, RT 0.5 s, side flutter | reverb preset 2, with a flutter on the tail. The flutter's DSP cost is not in the estimate | ESTIMATE; flutter cost OPEN |
| 0:37 to 0:38 | Dark 1 s | preset swap in this gap | script |
| 0:38 to 0:45 | 2c size: hall, RT 2.5 s, 40 ms predelay. Two knocks 3 s apart. Tail moves to the rear. Concrete colour | reverb preset 3. Predelay is 1,764 samples (40 ms) in the ring. Tail to the rear by the surround send | ESTIMATE |
| 0:45 to 1:08 | 3 material: carpet, wood, tile, metal, 5 s each, 1 s dark between. Fixed mid room, 4 × 5 m, base RT about 1 s. Only HF damping and ring change per material. Knock at C | reverb preset 4 (mid room, RT about 1 s). Per material, HF damping (COEF) and ring change are written in the 1 s dark gap. The ring change is not defined in the script | ESTIMATE; ring change UNDEFINED |
| 1:08 to 1:14 | 4a occlusion: door closed. Knock front-left at −30°, low-pass about 250 Hz, −15 dB, tail only | direct send muted, so only the tail is heard. Low-pass and TL on the voice. Whether the low-pass also filters the tail depends on the signal path | UNVERIFIED path; TL code open (D4); 250 Hz unsourced |
| 1:14 to 1:18 | 4b door opens: 4 s log ramp, low-pass 250 Hz to 16 kHz. Knock slides to C and rises in level | cutoff ramp as writes; the slide is DIPAN steps of 3 dB, so it is stepped | ramp DOCUMENTED path; slide stepped ([CORLETT]) |
| 1:18 to 1:22 | 4c open: full band, hall-size tail | reverb preset 3 | ESTIMATE |
| 1:22 to 1:26 | 4d turn 180° left at 45°/s, eased over 4 s. Knock C, L, S. The tail follows | encode weights move C to L to S over 4 s; the tail send follows | ESTIMATE; stepping DOCUMENTED |
| 1:26 to 1:28 | Behind | surround send S | script |
| 1:28 to 1:30 | End: one dry knock, then silence | reverb send 0 | script |

Tails are gated with an about 80 ms fade at each slot end (the reverb send ramps to 0). Screen cues follow the script clock, not the live encoder.

**Timing checks (INFERRED; the totals check out).** The sections run 0:00 to 0:25 for the dry and hop part (silences included), 0:25 to 0:45 for size (with two 1 s dark gaps), 0:45 to 1:08 for material (three 1 s gaps), and 1:08 to 1:30 for occlusion and turn. Every boundary matches the script's clock. The totals sum to 90 s.

| Need | Amount | Label |
|---|---|---|
| Simultaneous voices | about 3 to 4: one knock voice at a time (1a, the 1b hops, the size and material knocks), two voices at a time in 1c (one on the Ls bus, one on the Cs or Rs bus), one door knock for 4a and 4b. No tone voice | ESTIMATE |
| Reverb presets | 4 rooms: closet (RT 0.2 s), corridor (0.5 s, side flutter), hall (2.5 s, 40 ms predelay), mid room (RT about 1 s, the material beat). One active at a time; dry is send at 0 | DOCUMENTED (RT values from the script) |
| Material sets | 4 (carpet, wood, tile, metal): HF damping and a ring change, written in the 1 s dark gaps. The ring change is not defined in the script | ESTIMATE; ring change UNDEFINED |
| DSP steps, option A | 36 to 46 of 128 with the mono tail (encode included); 61 to 73 with a stereo tail. The dry beat is encode and mix only | ESTIMATE (2x error) |
| DSP steps, option B | 74 to 104 with the mono tail; 99 to 131 with a stereo tail, which does not fit at the top. Option B is not in the demo unless measured to fit | ESTIMATE (2x error) |
| Sound RAM | knock samples: a few KB. Presets share one live ring of 16 to 128 KB; the hall (2.5 s) needs the largest | ESTIMATE |
| Driver and register writes | Stock KOS driver; no custom ARM7 in the demo (decided by the lead from the Parity audit). Voice updates are SH-4 register writes, at most 8 in a row before a buffer check. Each read can stall the bus up to 16 µs. The 4 s door ramp is about 240 cutoff writes if written every tick at 60 Hz (ESTIMATE) | DOCUMENTED (Sega §4.2.2.1, §4.2.2.3) |
| Sound RAM for the driver | Stock KOS driver: 192 KB image ([HALO] §1). Our own ARM7 driver (14,572 B, [KAT]) is not in the demo | DOCUMENTED |
| SH-4 time for geometry | Angle, distance and gain per voice per frame on SH4ZAM or KOSMOS | not measured |

**Panning and turning** need ramped pan updates, not steps (section 4).

**Occlusion** is the cheapest effect: a filter and a TL change per voice, with no DSP steps and no ARM7 maths.

**The rear beat: what the owner should hear (INFERRED; every point needs a decoder test).**

- **Front to side.** As the sound leaves centre, its encode weight moves from C (0.707 into both Lt and Rt) into Ls and Rs. The decoder steers it toward that side.
- **Centre to rear.** A centred rear source needs Ls and Rs at equal level. With the draft weights (0.8718 and 0.4899), the sum into Lt is 1.36, against 0.707 for a front-centre source. That is about 5.7 dB hotter in Lt, so the draft must be normalised before any listening test. The normalised level is a number to measure on the receiver. Senior's fix, arithmetic checked by Parity: the Cs bus takes −0.707 to Lt and +0.707 to Rt for a rear-centre source, which matches the front-centre level. Per-side rear pans need the same normalisation (test).
- **Rear left against rear right.** This needs a decoder whose surround outputs are stereo. Gouache's claim, "PLII surround is mono, band-limited to about 7 kHz, and the rear cannot pan left and right", is checked as follows:
  - **Holds for original Pro Logic.** The rear is one mono channel, low-passed at 7 kHz (SECONDHAND: the Wikipedia article on Dolby Pro Logic). The matching Dolby encoder spec for Dolby Surround sets the surround band at 100 Hz to 7 kHz, "limited-range", ±2 dB (DOCUMENTED: Dolby's product page for the DP563 encoder, https://professional.dolby.com/product/home-entertainment/dolby-surround-and-pro-logic-ii-encoder-dp563-support-only-267b7ee6/).
  - **Does not hold for Pro Logic II.** Dolby's PLII page and the DP563 page both describe "five full-range channels", with Left Surround and Right Surround as two outputs (DOCUMENTED: https://professional.dolby.com/tv/dolby-pro-logic-ii/ and the DP563 page). The PLII surround lower limit is 100 Hz, and the upper limit "depends on sample rate". No 7 kHz figure for PLII was found in a Dolby source (NOT FOUND).
  - **Mode by mode.** No Dolby source gives the surround bandwidth separately for Movie, Music or Game. Wikipedia says Game is similar to Movie with more bass to LFE, and Music has optimised channel delays (SECONDHAND). Manual summaries say PLII Movie and Music both have full-band surrounds, with rear left and right at the decoder outputs (SECONDHAND). Discrete rear pan through our encode, and sign-only steering, stay UNVERIFIED.
  - **So:** the claim is decided by the decoder, not by the listening path. A Pro Logic I decoder gives a mono rear, so Gouache's claim holds for it. A PLII decoder can give separate rear left and right. The Dolby Atmos path is not yet known to do either (section 7, test 16).
- **Which decoder.** The owner has no surround receiver for this test. The listening path is the Dreamcast into a capture card, then Dolby Atmos for Windows. Nothing on that path is verified as a Pro Logic II decoder (section 7, test 16). A Pro Logic II result needs a verified decoder; section 11 lists the options. Record the decoder and its mode with each result.

## 7. Test plan

Every result is recorded in the wiki ledger with its status tag.

1. **Knock at five positions through a PLII decoder.** A knock at C, L, R, Ls and Rs (the 1a positions, rear included) must come from its own speaker, with no hole at the back. Needs a verified PLII decoder (section 11). The Dolby Atmos listening path is not one until test 16 says otherwise.
2. **DSP identity test.** Reverb program with the encode bypassed, on a stereo output. Confirms that the program runs and the odd-step rule holds. Step time is not measured by anything we have; use a knock as the test signal first. This test is plain stereo, so it needs no decoder; the Dolby Atmos path is not required for it.
3. **Sign-only (A) against the 90° network (B)**, back to back, on a verified PLII decoder (not the Dolby Atmos path, test 16). Listen for front leakage on rear content.
4. **Pan ramp test.** Turn the listener at camera speed, with steps and with ramps. Listen for zipper.
5. **Occlusion test.** Door closed against open, using only the voice filter and TL. KOS `aica_play` sets the low-pass off (lpoff=1), so the test must rewrite register 0x28 after the voice starts (Parity audit of the KOS driver; not re-read here).
6. **Sample lock (T0, Q64).** Being reworked by Senior around the knock; no result is claimed until that version lands. KOS sync-play is one write per channel, which does not prove sample lock. Lt and Rt pairs need this proof.
7. **Ring base (T1, Q60).** An impulse in the ring, read back at both candidate bases (1K and 4K words). The Sega document disagrees with itself on this (D3).
8. **Receiver modes (T2).** The 1c arc on a verified PLII decoder, sign-only against a baked 90° rear, in each mode the decoder offers. Record the mode.
9. **Door tail (4a).** Direct send muted, tail on, low-pass on the voice. Listen: is the tail low-passed? If not, the filter sits after the DSP send, and the door needs another route.
10. **Fold (1c).** The 1c knock arc, C to L to S. Listen for the side fold midway. Check the path against the encode weights, not against the decoder.
11. **Slide and turn stepping (1b, 4b, 4d).** DIPAN steps are 3 dB each. Listen for steps in the 1b hops, the door slide and the 180° turn, with the ramp written in 1 step per tick and in finer steps through TL.

12. **TL span (T3; D4 and D5).** Measure the level of a captured knock at TL 0x08, 0x10, 0x20 and 0x80 on the console. This decides 6 dB or 3 dB per 0x10, and the envelope depth. At the working value, −15 dB is about 0x28.
13. **ARM7 clock (T4).** Decide 22.5792 MHz against 45.158 MHz: time a loop of known instruction count against the SH-4 timer, the method of [KAT] KAT-002 and KAT-006. The 45 MHz figure has no primary source.
14. **Muted DSP (T5; Q59).** Set MRWINH bit 0 at 0x2880 (effects processor, [CORLETT]) and IMXL = 0 on every send. Check whether the DSP still computes from a preloaded tail. The Sega document says the ARM cannot write MRWINH (D6), so set it from the SH-4.
15. **DSP path latency (T6).** Impulse through the DSP send, EFREG and output, counted in samples. NULLDC3's notes say the MIXS read is one sample late (a console claim, not re-run), so the rear lags the front by at least one sample. The baked rear encode takes that shift in.

16. **Dolby Atmos path check (control; not a PLII verdict).** The owner has no surround receiver. Play a knock encoded to the rear (sign-only, then 90°) and a knock at the front through the capture card and Dolby Atmos for Windows, in headphone and home-theater modes if offered. Record whether the rear separates from the front, whether it sits behind or folds to one side, and whether the mode changes it. Windows applies spatial processing to playback endpoints, so the capture input needs a loopback to an output with Atmos enabled (INFERRED; the Atmos input handling is NOT FOUND in any Dolby page read). This test shows what that path does. It does not show that the path decodes Lt/Rt.

Tracker rows F-AUD-T0 to F-AUD-T6 in docs/plans/FEATURE_GAPS.md map to items 6 to 15: T0 is item 6, T1 item 7, T2 item 8, T3 item 12, T4 item 13, T5 item 14, T6 item 15. Item 16 has no tracker row yet.

## 8. Maths policy and gaps

The owner's policy: SH4ZAM covers regular SH-4 maths. KOSMOS Maths covers SH-4 maths SH4ZAM lacks; where SH4ZAM or KallistiOS already has a faster call, use theirs. ARM7fold covers the ARM7DI. A missing ARM7 routine is added to ARM7fold, not written inline. No hand-written maths unless it is faster than the library routine, with the measurement shown.

| Need | SH-4 library | ARM7 library | Note |
|---|---|---|---|
| sin/cos (angle) | SH4ZAM `shz_sincosf` (FSCA; documented error bound 4.8e-7) | none; avoided by design | geometry on SH-4 |
| atan2 (azimuth) | SH4ZAM `shz_atan2f` (1.4e-5 rad at 5 terms) | none; avoided | geometry on SH-4 |
| sqrt | SH4ZAM `shz_sqrtf` | ARM7fold `a7f_sqrt` (157 instructions) | too slow per voice; table instead |
| divide | SH4ZAM `shz_divf`, `shz_divf_fsrra` | ARM7fold `a7f_div` (141 instructions fast path) | too slow per voice; table instead |
| exp, log (dB, air, cutoff, RT60) | SH4ZAM `shz_expf` and `shz_logf` are bit-trick approximations; [KOSMOS] quotes up to 3.9% error for `shz_expf` (not re-derived here). `ksma_expf` is more accurate but UNTIMED | none | precompute on the host; measure before any runtime exp |
| Filter codes, pan law | host table from libm (not runtime) | table lookup | pan law table of 33 or 65 entries |
| All-pass coefficients (PLII) | host constants from a fit | none (constants in DSP program) | see note below |
| Matrix gains 0.707, 0.8718, 0.4899 | constants | constants | none |
| Vector ops | SH4ZAM `shz_vec*`; [KOSMOS] batch forms | ARM7fold `a7f_v3`, `a7f_dot3` | none |
| Integrators (projectiles, springs) | none | ARM7fold `a7f_proj` | none |

**Gaps, each to go into ARM7fold (not written inline):**

1. **`a7f_lut1d_lerp`**: 1-D table lookup with linear interpolation, Q16.16. Needed for pan law, distance, air and filter codes. Estimate about 20 to 25 ARM7 instructions per lookup, about 15 to 18 µs (ESTIMATE). Benchmark on real hardware before it is used in the demo ([benchmarking](../wiki/methods/benchmarking.md)).
2. **`a7f_sincos_tab`**: only needed if the ARM7 must compute azimuth. Avoided by design. Estimate about 40 instructions (ESTIMATE).
3. **Vector add and scale**: trivial; compose from existing calls.

**Hand-written maths in this plan.** The all-pass fit used to produce section 3's table is a hand-written least-squares loop, written as a host-side scratch tool. It is not console code. Under the owner's policy it should be replaced by a standard host solver, or moved to the repo's tools folder and documented as such, before its output is used. Its output is constants only.

**KOSMOS Maths needs a notice and a licence check before use.** Its README says MIT, with the licence in its `LICENSE` file. Before any routine is used, a row for it must go into the repo's THIRD_PARTY_NOTICES, and the licence file must be read (audit). Neither is done yet.

## 9. Risks

1. **Steering.** Neither the sign-only encode nor the 90° network has been checked against a Pro Logic II decoder. Option B may cost 40 to 60 DSP steps for nothing if A steers fine, or A may not steer at all. No verified decoder is in the repo, and the Dolby Atmos listening path is not verified as one.
2. **Unrun DSP and conflicting sources.** Nothing has run on the DSP in KATAM4RI. The odd-step rule (D2), ring base (D3), TL weights (D4), the ARM clock (D10) and muted-DSP behaviour (Q59) are all open (tests T3 to T6, section 7). The step estimates could be off by about two times (Senior's 2x).
3. **Real-time cost on the console.** ARM7 speed (Q28, Q29) is open. SH-4 writes can stall (about 16 µs), with a limit of 8 consecutive writes. Pan is 3 dB per DIPAN step ([CORLETT]), so a turn is stepped unless the pan-ramp test in section 7 shows the steps are inaudible. The sample-lock proof (Q64) is also open for any Lt and Rt pair.
4. **Licence.** No Dolby PLII encoder licence terms were found, and Dolby's licensing page returned 404. A matrix that is compatible with PLII may need a licence, and patent status was not checked. A team demo and a shipped game are different cases. The owner decides which applies before any PLII output leaves the team.

Also open, on sourcing: the ARM7 clock conflicts are in section 2 (D10). The [AICA-MAN] copy is silent on the ARM7 clock; the conflicting figures come from a secondhand web page and search snippets, not from the manual. The manual's chip register map is not labelled as the ARM view. The ARM-side base 0x00800000 comes from the NetBSD ARM microcode source (SECONDHAND, web), and the SH-4 side base differs by driver (0x00700000 in NetBSD, 0xA0700000 in Linux). Sources are web copies, not in the repo.

## 10. What we could not verify

- The ARM7 core clock, its wait states, MUL cost, and instruction cost per voice update.
- DSP step timing, instruction latency, cycles per sample, and the opcode table.
- The odd-step rule (D2), ring base (D3), TL weights (D4), envelope depth (D5), PCM format 3 (D1).
- Any Pro Logic II decoder's behaviour on either encode.
- The exact Pro Logic II matrix values. The patent gives −1.2 and −6.2 dB; our decimals are rounded from those, and no Dolby primary prints the decimals.
- The EAX 2.0 and EFX occlusion definitions (the Creative PDFs and the EFX guide body could not be read).
- the reference title's EAX use (not documented by its developer; section 5).
- Whether PLII Movie, Music or Game outputs stereo or mono surround, and each mode's surround bandwidth. No Dolby source found (section 6).
- The Dolby Pro Logic decoder's operating principles: Dolby's text returned a 404, and no archived copy was opened.
- The 15 kHz upper band for the PLII phase network is our assumption, not a Dolby figure.
- Whether DIPAN's 3 dB steps ([CORLETT], not marked verified there) can ramp smoothly at 60 Hz.
- Sample-locked L/R pairs (Q64): not proven. KOS sync-play is not proof.
- The KOS driver's behaviour at voice start (lpoff set): from the Parity audit; the KOS source was not re-read here.
- Preset switch time and MPRO load time on the console: unmeasured.
- Senior's DSP block counts rest on 1 MAC per step, memory ops on odd steps, and a fixed 128-step schedule. No opcode table was found, so the counts carry 2x error.
- The MIXS one-sample read latency (NULLDC3 notes; a console claim, not re-run): test T6.
- What Dolby Access / Dolby Atmos for Windows does with plain stereo, Lt/Rt matrix input, and capture-device input: NOT FOUND. The Dolby pages the fetch agent tried returned HTTP 500, a 404, or no article body. The only secondary text (Engadget, not fetched in full) says Dolby Atmos for Headphones renders a two-channel signal binaurally. A search snippet from Wikipedia's older Dolby Headphone entry (not opened) says that product accepts Pro Logic II encoded input. Whether it is related to Dolby Access is NOT FOUND. Test 16 is the check.
- the reference title's positional audio as heard in play: only press and user reports were found, and none is a measurement (section 5).
- Which ARM7 driver the demo uses: our 14.5 KB driver or the KOS driver image.

## 11. Open questions for the lead

- The Knock (Gouache's pick, section 6) is provisional until the owner says yes. The owner has no surround receiver for this test (lead, from the owner). Which verified PLII decoder the test uses decides the rear result in section 6.
- Answered by Gouache (via the lead): the 90 s timeline in section 6, with the beats and times fixed.
- For the team: the 250 Hz and 16 kHz values are design values, and the filter register to Hz mapping is unsourced (calibrate on the console).
- For the team: the TL code for −15 dB (D4 bit-weight conflict; at the working value about 0x28; test T3). Whether the channel low-pass acts before the DSP send, so the door's tail is filtered (UNVERIFIED; the Corlett wording does not say). The DSP cost of the side flutter. The ring change per material (not defined in the script). The predelay in the ring (1,764 samples). The S level for 1a (owner calibrates).
- For the owner (via the lead): a verified PLII decoder for the test (the owner has no surround receiver), and the licence decision (demo or release). The decoder options, with no recommendation: a PLII receiver or AV processor fed from the Dreamcast's analog outputs; licensed software decoders (Neyrinck's SoundCode LtRt Tools, which contains a Dolby-licensed Pro Logic IIx decoder and runs as an AAX plugin in Pro Tools, IIx rather than II; Minnetonka SurCode, which decodes Pro Logic II but whose Windows standalone is discontinued); a foobar2000 plugin (foo_dsp_fsurround, decodes Pro Logic I and II; licence and source not checked). Check the licence of each before use.
- One shared reverb program with presets, or one program per room type?
- Answered (lead, from the Parity audit and accepted): the demo runs the stock KOS driver with direct register writes from the SH-4. No custom ARM7 in the demo. The SH-4 side needs a DSP loader, which KOS does not have; we write it (a gap, tracker row F-AUD-REGLAYER).
