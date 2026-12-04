---
title: In-house spatial-audio DSP library: module plan
tags: [research, plan, dsp, library, aica, sh4]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md (AICA-022, 032, 050 to 052, 055, 060, 062, 070 to 072, 079, 090 to 093, 095, 097, 111, 118, 120); wiki/research/dsp-spatial-libraries.md; wiki/research/directsound3d.md; wiki/research/eaxefx.md; wiki/research/reference-clip-analysis.md; tools/knockgen.py (host model and generator); src/knock.c, src/knock_dsp.c, src/aica_reg.c; wiki/methods/maths-rule.md]
---
# In-house spatial-audio DSP library: module plan

**What you will learn:** which modules the Audio Lab library needs, what the Knock already has of each, where each runs, what it costs, and in what order the showcase demo needs them.
**For:** Lead (decision), Parity (review), Scholar (fills the citation column).

Owner rule: the DSP is built in-house, no node is built here. STK and Signalsmith DSP (MIT) are host-side references only, never copied to the Dreamcast without a notice (THIRD_PARTY_NOTICES). Tags: FACT, REPORTED, MEASURED, ESTIMATE, OPEN. No code until Lead says.

## Budget now (FACT from the build, ESTIMATE where marked)

- DSP program: 44 of 128 steps (84 free). COEF 44 words and MADRS 14 words per preset. One ring, 65,536 B (32,768 words); the presets use 1,372 to 11,036 words of it.
- AICA RAM free after samples: 1,790,592 B. Voices: 3 of 64.
- Odd-slot memory operations: the reverb uses about 20 of 64 (AICA-097); the remainder is the room for taps and delays.
- SH-4: register writes only at run time, a G2 lock per key-on or key-off, preset swap about 64 ms in 1 KB slices. No maths at run time yet (every value is baked on the host).

## Modules, in the order the showcase needs them

Where: R = SH-4 register writes (KOS g2 path), D = AICA DSP program, A = ARM7 (stock KOS driver today, nothing of ours), H = host tool (knockgen). Cost is ESTIMATE unless tagged.

| # | Module | What it does | Algorithm and source | Where | Cost | Knock status | Gap and ledger |
|---|---|---|---|---|---|---|---|
| 1 | Panner and distance law | Angle to DIPAN and DISDL steps, distance to TL: 6 dB per doubling | Equal-power pan rounded to 3 dB steps (AICA-050, 051); 1/distance with min and max clamp (DirectSound 3D, directsound3d.md section 2); Corlett | R (values baked on H today; SH-4 later) | 3 words per voice per update, 8-write rule (AICA-022); 0 DSP steps | BUILT (pan_codes and step_gain on H, per-voice words at run time) | TL step DISPUTED (AICA-052); stepped pan up to 1.5 dB off (AICA-051) |
| 2 | Matrix encode (sign-only) | Rear voices into Lt, Rt (Cs, Ls, Rs buses) | Dolby matrix structure, patent US 8,280,743 (AICA-070); weights 0.8718, 0.4899 (AICA-071) | D | 2 steps of the 44; no ring | BUILT, host model exact to 0.001 | Decoder test OPEN (AICA-072 sign, AICA-079 rear level, AICA-118) |
| 3 | Reverb tail and room sizes | Mono tail: 4 comb + 2 all-pass, damping per comb, predelay; rooms are data (COEF and MADRS) | Schroeder / Moorer family; STK JCRev and NRev as host reference (dsp-spatial-libraries.md section 2) | D | In the 44 steps; ring use 1,372 to 11,036 words per preset; a new room costs 0 steps and 0 AICA RAM | BUILT: 7 presets, preset swap with program stop and sliced ring clear | Model RT is not the chip's (RT_TRIM 1.2 is a host fudge, ESTIMATE); decay definitions differ from EAX (eaxefx.md section 4); capture OPEN |
| 4 | Air absorption and occlusion LPF | Per-voice low-pass: distance air loss, door, wall | EAX / EFX: occlusion = gain + low-pass on the direct path and on the send (eaxefx.md section 2); AICA channel filter, five cutoffs (AICA-060) | R | 6 words per voice per change; 0 DSP steps | BUILT for the door (250 Hz to 16 kHz glide, flv() from Corlett) | Cutoff code for a frequency OPEN (AICA-062): needs a capture |
| 5 | Distance walk-away beat (modules 1 + 4 together) | A knock recedes 1 m to about 8 m: three doublings of TL, air LPF | DS3D rolloff 1.0 (directsound3d.md section 5) | R | 0 steps | NOT BUILT (script only) | AICA-052 and AICA-062 decide the numbers |
| 6 | Early-reflection taps | 4 to 6 delayed copies of the feed before the tail, per-room delay and gain | EAX reflections delay and gain per preset (eaxefx.md section 1); reference only | D | 1 odd-slot memory read plus 1 MAC per tap: about 8 to 12 steps for 4 to 6 taps; ring a few KB (short taps) | NOT BUILT (the hall has a 40 ms predelay only) | Odd-slot schedule check (AICA-097); the knockgen step model covers it; the reference clip has no evidence for reflection delay |
| 7 | Doppler pitch | Pitch by speed past the listener | Pitch cents = 1200 log2((1024 + FNS) / 1024), 1.69 cents per FNS unit (AICA-055); DS3D Doppler factor | R, maths on SH-4 | 1 word per voice per update | NOT BUILT | Stepping at walk speed OPEN; needs a pass-by beat |
| 8 | Cone | Direction-dependent gain and LPF on a source (the door beat is the nearest case) | DS3D inner and outer cone, outside volume (directsound3d.md section 2) | R, maths on SH-4 | 1 dot product + 2 words per voice per update; 0 DSP steps | NOT BUILT (the door uses a fixed occlusion) | Needs TL and cutoff codes (AICA-052, AICA-062) |
| 9 | Decorrelator (front and rear share of the tail) | Splits the mono anti-phase tail so part of it is heard in front | Short delay or all-pass chain, 10 to 20 ms, on a front bus; idea held in ledger AICA-120 | D | 2 to 6 steps, ring 2 to 4 KB, a few COEF words per preset (ESTIMATE) | ON HOLD (Parity: decoder test first) | Encode change: weights and the AICA-118 rear calibration need re-measuring |
| 10 | 90 degree phase network | PLII-style rear encode with a +/-90 degree shift | Patent US 8,280,743 (AICA-070); 20 all-pass sections (AICA-092) | D | 40 to 60 steps (ESTIMATE); does not fit beside a stereo tail at the top of its range (AICA-093) | NOT BUILT; sign-only stands in | Needs the decoder test result first |
| 11 | Listener-relative math | World position and facing to source angle, distance, cone dot, Doppler speed | SH4ZAM and KOSMOS Maths only (methods/maths-rule.md); host reference first | SH-4, per frame | OPEN until benchmarked per call (methods/benchmarking.md) | NOT BUILT (the host bakes it) | Cost per source per frame OPEN |
| 12 | Parameter smoothing | Ramps for TL, pan and cutoff so changes do not click | Fixed-step ramps, as the TL ramp in voices_off | R, or A if the SH-4 frame budget needs it | 1 write per step per voice | PARTLY (a 30 ms TL ramp on stop only) | ARM7 work OPEN; the stock driver has no ramp call (walkable-v3-questions.md) |

## What the Knock already gives the library (FACT)

Modules 1 to 4 at run-time level, the preset swap, the host generator with its step-loop model (it checks the encode weights and each preset's RT60 on the host before a build), the boot probe, and the register layer. The library is these, split into: a register layer (aica_reg), a DSP loader and probe (knock_dsp), a host generator (knockgen), and the data it emits. Modules 5 to 12 are additions on that base.

## Order for the showcase (ESTIMATE)

1. Live-update path first (listener mailbox, shadow registers, table-driven pan, TL, cutoff and pitch): every beat of the showcase needs it. No new DSP steps.
2. Finish the two calibrations the existing modules wait on: AICA-052 (TL step) and AICA-062 (cutoff codes). They can be folded into the showcase video capture, not into a tuning disc.
3. Module 6, early reflections: the most audible gain for a room and for the gunshot, 8 to 12 of the 84 free steps.
4. Modules 7 and 5 live: pitch ramp for the slow-motion tail, Doppler for the pass-by, distance walk-away; SH-4 registers only.
5. Module 8, cone, only if a beat needs it (the door swing).
5. Module 9, decorrelator, only after the decoder test shows the all-rear tail is a problem on its own (AICA-120).
6. Module 10 only if the decoder test shows sign-only is not enough.

## Showcase milestone: cost per beat (ESTIMATE)

Owner direction: one build shown as a video, no tuning discs. Public wording is "3D positional audio" and "room effects"; this page is internal, the research names stay out of anything shown. Beats are Gouache's concept v3 (scene v2: corridor, hall, material room, door, turn; a gunshot beat; one listener-move beat). Steps are DSP steps of 128 in use during the beat; ring is the live ring; voices of 64. SH-4 and ARM7 figures are per frame at 60 Hz; no figure here is measured.

| Beat | New modules | DSP steps of 128 | Ring (live) | Voices | SH-4 per frame | ARM7 |
|---|---|---|---|---|---|---|
| Corridor, material room | 1, 2, 3 (as built) + 6 taps | 44 now, 54 with 6 taps | 64 KB ring, preset uses 2.7 to 22 KB | 3 | about 12 voice-word writes (4 per voice), ESTIMATE under 10 us | 0 (stock driver idle) |
| Hall | same, long tail | 54 | same ring, 22 KB used | 3 | same | 0 |
| Door (occlusion glide, then open) | 4 | 54 | same | 3 | LPF word per voice per update | 0 |
| Turn (rear sweep, 180 degrees) | 1, 2 live | 54 | same | 3 to 6 (two-voice crossfade for fine pan, see hard 1) | 6 voices x 4 words = 24 writes, 3 FIFO checks (8-write rule, AICA-022) | 0 |
| Gunshot: dry front, rear, room tail, slow-motion tail | 6, 7 (pitch), reverb feed | 54 | same | 3 to 4 (front, rear, tail feed, optional second tail layer) | pitch ramp: 1 word per voice per frame | 0 |
| Listener move: walk away, then pass-by | 1, 4, 5, 7 live | 54 | same | 3 to 6 | 4 words per voice per frame, plus listener math per source (SH4ZAM, OPEN until benchmarked) | 0 |
| Seamless room change (optional, A/B reverb crossfade) | 3 twice | 88 (two 44-step programs), 98 with taps on both | one ring: the two programs use different MADRS offsets inside the same 32,768 words (see the level section) | same | 2 input-gain COEF writes per frame during the fade | 0 |

AICA RAM for the showcase sounds: sample clips cost size + 64 B margin rounded to 32 B per copy (current clips 6,688 and 15,520 B each); a gunshot of 1 s at 22,050 Hz mono 16 bit is about 44,100 B. Free sound RAM is 1,790,592 B, so tens of clips fit; 4-bit ADPCM (KOS AICA_SM_ADPCM) is the fallback and is not tested here (OPEN).

### What the 3D scene needs from the engine

1. Live listener position and yaw from the camera at 60 Hz, posted to the audio thread through a mailbox (one writer, as the screen state does today). The audio thread stays the only writer of AICA registers.
2. Per source per frame, on the SH-4 with SH4ZAM only: relative vector, azimuth, distance, radial speed. To keep run-time trig out, azimuth to pan and bus codes, distance to TL and cutoff, and radial speed to FNS offset come from tables baked by knockgen into the ELF (host generated, like the script today); the run-time work is a table index. Table size ESTIMATE: 360 azimuth rows x 6 B = 2.2 KB; distance rows 256 x 4 B = 1 KB.
3. Register updates, direct writes through aica_reg (never KOS AICA_CH_CMD_UPDATE, which rewrites pan, TL and pitch): DIPAN and DISDL (0x24), send level and bus (0x20), TL and LPF (0x28), cutoff words, pitch (FNS and OCT).
4. Per-room preset swap on entering a room. Today it is a program stop, 64 ms sliced clear and reload: fine behind a cut or a closed door, audible as a gap during a continuous walk.
5. Voice management: a pool of the 64 voices, key-on and key-off in one KYONEX each (aica_keyon_single and aica_keyoff_single exist).

### What is hard (ESTIMATE, in order of risk)

1. **Pan and send are 3 dB steps** (AICA-050, 051). A slow turn or a pass-by steps audibly. Fix to test on the host first: put one source on two voices with fixed neighbouring pans and crossfade them with TL (finer than 3 dB at the working TL step, which itself is DISPUTED, AICA-052). Costs voices, not DSP steps.
2. **Read-modify-write on live registers.** aica_voice_direct, tl and lpf read a register before writing it, and a G2 read can stall the buses up to 16 us. At 6 voices that is up to about 12 reads per frame, worst case near 190 us (ESTIMATE from the register layer's own header figure). The live path needs shadow copies of each voice's words so a frame is writes only.
3. **Seamless room change.** The 64 ms swap leaves a gap; the A/B crossfade removes it for 44 more steps and no more ring (corrected 2026-12-03: the DSP has one ring, both programs share it by MADRS offset), leaving about 30 steps for taps and a decorrelator. This is a decision for Lead, not a default.
4. **Slow motion.** Pitching the voices down is a register write, but the DSP ring plays at the chip's fixed rate, so the room tail itself does not slow: only what feeds it does. A longer hall preset behind the slow-motion beat is the cheap cover (ESTIMATE; to hear, not to measure).
5. **Pass-by Doppler.** At 10 m/s the shift is about 50 cents (30 FNS units of 1.69 cents), enough to hear and fine enough to step smoothly; the cost is the radial speed from two frames of distance, which jitters at 60 Hz and wants a short smoothing (module 12).
6. **Update timing.** The audio thread wakes about every 1 ms (wake jitter UNVERIFIED). A 60 Hz mailbox is fine; the writes must stay out of the draw thread's sq_mutex windows (only the ring clear touches it, and that is sliced).
7. **Decoder dependence.** Every rear cue relies on the matrix decode of the listener's path. The decoder test (AICA-072, 079, 118) is still OPEN, and a plain stereo path turns rear into wide anti-phase.

## Level geometry: rooms from the owner's mesh (ESTIMATE, nothing built)

The owner's Blender level has many closed, semi-open and open rooms, halls and closets. The aim: the host bakes each room's reverb from its geometry, so the engine only selects data. Every room uses the same 44-step program; a room is a COEF set (44 words) and a MADRS set (14 words), 116 B in the ELF, 0 DSP steps, 0 AICA RAM.

### 1. Reverb parameters from geometry (host, in knockgen)

Inputs from the mesh, per room: a closed room mesh, a material name on every face (mapped to an absorption table), and portals (planes with an area and the two room ids they join, plus a door state).

- Volume V (m3) = |sum over triangles of p0 . (p1 x p2) / 6| on the closed shell (signed-tetrahedron sum). A room with an opening gets a virtual lid on the opening for V.
- Surface area S_m (m2) per material m = sum of the triangle areas with that material.
- Open area S_open (m2) = the area of the portals that are open, taken as absorption 1 (an open window absorbs everything, Sabine).
- Mean absorption per band b (two bands are enough for the damping: 500 Hz and 4 kHz): a_b = (sum over m of S_m alpha_m,b + S_open) / S, with S the total surface including portals.
- RT60 per band, Eyring (reduces to Sabine when a_b is small, and is right for dead rooms such as the closet and carpet): RT_b = 0.161 V / (-S ln(1 - a_b) + 4 m_b V), where 4 m V is air absorption (m_b taken as 0 at 500 Hz (OPEN), and 4.1e-3 per m at 4 kHz, energy attenuation at 20 C and 50 to 70 % humidity, 0.018 dB per m (REPORTED, wiki/research/room-acoustics-sources.md section 2); it matters only for big halls).
- Comb damping d: the host solves d so that the host model (the existing Dsp class in knockgen, as the RT check does now) gives RT_4k / RT_500, with the 500 Hz value as the base RT. Comb gains g_i = 10^(-3 D_i / (FS RT_500)) exactly as preset_data does now.
- Delay lengths: mean free path L = 4V / S (m); comb delays D_i = FS L / c times (0.7, 0.85, 1.0, 1.2), rounded to mutually prime word counts, c = 343 m/s; predelay from the shortest source-to-wall path (2 x distance / c) when the level gives one. A hall of V = 3,000 m3 and S = 1,200 m2 gives L = 10 m, about 29 ms, about 1,285 words per comb: inside the ring budget (the hall preset used 11,036 of 32,768 words).
- Wet level: critical distance d_c = 0.057 sqrt(V / RT) m; at listener distance r the wet-to-dry energy ratio is (r / d_c)^2. The host picks the send step (3 dB per step, the FEED_IMXL scale) so the reference distance r_ref (1.5 m, working value) gives that ratio; the dry part then follows the distance law live (module 1). A small closet gets a lower send than a hall.
- Validation: the same RT check in knockgen (`--check`) prints design RT against host-model RT for every baked room; the capture of the spike run checks the model against the chip (RT_TRIM is still a host fudge, ESTIMATE).

Absorption coefficients per material (carpet, wood, tile, concrete, metal, glass, plaster) come from published architectural-acoustics tables; Scholar to cite. I enter no numbers here until they have a source.

Cost per room on the AICA: 0 DSP steps, 0 AICA RAM (the ring holds whichever preset is live; presets used 1,372 to 11,036 of 32,768 words), 116 B in the ELF. With 100 rooms that is 11.6 KB, or cluster the rooms into about 16 presets (1.9 KB) by nearest RT, damping and size class and store only a preset id and a send step per room. Limits: one program means 4 combs + 2 all-passes + predelay for every room; very different shapes (a long corridor with flutter) look alike. ESTIMATE; to hear, not to measure.

### 2. Semi-open and coupled rooms

A room open to a bigger hall decays in two slopes: its own fast decay, then the slow tail the hall feeds back through the opening. One reverb has one slope per comb, but each comb has its own gain, so there are two cheap options and one expensive one:

| Option | What it does | DSP steps | AICA RAM | Writes | Limits |
|---|---|---|---|---|---|
| A. Two reverbs in parallel | Each room has its own program: A for the listener's room, B for the neighbour. Both read the same input bus; each has its own input-gain COEF. Crossfade by those COEF words (13 bit, smooth, not 3 dB steps) | 44 more (88 total, 98 with taps) | 0: both share the one ring through different MADRS offsets, if the two presets total 32,768 words or fewer (hall 11,036 + another up to 11,036 fits). The 128 KB I quoted before is not needed (correction) | 2 COEF words per frame while fading | 88 of 128 steps; leaves about 30; MADRS 28 of 64, COEF 88 of 128 |
| B. Pre-blended coupled preset per opening state | Two combs set to the room's fast RT and two to the hall's slow RT: the sum of two exponentials approximates the double slope. One preset for door closed, one for door open | 0 | 0 | 44 COEF words per state change, morphed (section 3) | An approximation: the host chooses the knee level and the slow slope; to hear before trusting |
| C. Plain preset swap with clear (now) | One room at a time, 64 ms in a dip | 0 | 0 | 64 ms, see above | Audible gap in a continuous walk |

Recommendation: B for door states (the usual case: a room and a door), A only for a beat where the listener stands in an opening and both rooms are heard for seconds. C stays for scene cuts. A source in another room, with one reverb, excites the listener's room (wrong but plausible); with A it can feed the neighbour's program through its own input gain.

### 3. Switching rooms while walking: COEF morph, no clear

The 64 ms clear exists because a new MADRS (new delay lengths) makes each read pointer jump into other content. If two rooms share MADRS and differ only in COEF, a COEF morph needs no clear: the ring keeps its content and the tail simply decays at the new rate.

- Define a few delay classes (MADRS sets), for example small (closet, about 229 to 359 words), medium (corridor and mid rooms, about 1,051 to 1,823), large (hall, about 1,559 to 2,699 plus predelay). Every room maps to the nearest class by L = 4V / S; the room's own RT, damping and wet level live in COEF only.
- Morph: the host stores COEF for each room; the engine interpolates comb gains g_i, damping d and input gain over about 10 frames (167 ms at 60 Hz) and writes only the changed words: about 12 to 16 words per frame (4 combs x gain, damping, input gain), a few microseconds of G2 writes (ESTIMATE, 8-write rule AICA-022). Interpolating g in the log domain keeps the RT change smooth.
- Changing class (small to large, say) is the only case that still needs swap-and-clear (C, 64 ms, behind a fade, as now), or option A for a seamless result.
- Possible click: a gain change under a running comb is a smooth multiplication, not a pointer jump; the host model can check the step size before it is trusted (ESTIMATE).
- Portal logic on the host: a room graph with portals gives, for any listener position, the room id and the neighbour ids with their opening areas; the engine reads the room id from a table at 60 Hz (SH4ZAM position test against baked room volumes or a cell grid; cost OPEN until benchmarked).

To measure or hear first: the COEF morph step audibility (host model, then the showcase capture), the class mismatch (RT against echo density) by ear, and the air-absorption and material tables once Scholar has sources.

## What needs a measurement first

| Item | Ledger | What to measure |
|---|---|---|
| TL step 3 or 6 dB per 0x10 | AICA-052 | Capture of a knock at three TL codes |
| Cutoff code to frequency | AICA-062 | Capture through three cutoff codes |
| Encode sign and rear level | AICA-072, AICA-079, AICA-118 | Decoder test of five positions |
| Reverb RT on the chip | none yet (the model has RT_TRIM) | Capture of a knock in each preset |
| Odd-slot and step schedule of any new module | AICA-097 | Host step model in knockgen, then the chip |
| SH-4 cost of listener-relative math | none yet | Benchmark per call (methods/benchmarking.md) |

## Open

- Scholar: fill the primary citations for the reference entries (STK class names, EAX preset rows, DS3D pages); this page names the pages already read.
- Parity: review what runs where and the step estimates. This demo has no original game, so the original-bounds rule does not apply.
- Nothing here is built or changed by this page; each module needs Lead's yes.
