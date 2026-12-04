---
title: DSP spatial-audio libraries for a node graph: candidates, licences and a first node set
tags: [research, dsp, licence, node-graph, candidates]
updated: 2026-12-03
sources: [KOSMOS Designer source (read-only): core/include/kosmos/node_def.h, core/include/kosmos/pin_type.h, docs/NODE_CATALOGUE.md (sections 1, 12, 13), docs/RUNTIME.md (lines 17, 430), docs/ARCHITECTURE.md (lines 59, 72), dc-base/docs/lessons/AUDIO.md; candidate repositories read through the GitHub API at the time of this page (licence files and trees); wiki/hardware/ledger-aica.md]
---
# DSP spatial-audio libraries for a node graph: candidates, licences and a first node set

**What you will learn:** what a KOSMOS node needs, which open-source DSP and spatial-audio libraries could be built or referenced for it, under which licences, and a first node set the team could start from.
**For:** the team deciding whether a node graph in KOSMOS Designer can carry the room and positional effects, and which library to start from.

Tags: REPORTED for what was read from a repository, file or doc. ESTIMATE for anything we derived. No code was written, nothing was fetched into this repository, and no commit was made.

## 1. What KOSMOS does with a node (REPORTED)

- **A node is data.** A node definition has an id, a title, a family, a control kind, typed pins, settings and a C template (`core/include/kosmos/node_def.h`). A template is C text with `{name}` slots. The header says a template never holds a copy of a runtime or library body; generated C calls only `ksm_*` runtime functions.
- **Control kinds.** Event (where a run starts), Linear (one statement), Branch, Sequence, Pure (an expression, worked out where it is read), Constant (a value typed in). (`node_def.h`, enum `Control`.)
- **Typed pins.** Flow, bool, int, float, vec3, colour, entity, light, string, kind, asset, id (`core/include/kosmos/pin_type.h`). **There is no audio or bus pin type.** An audio-rate signal cannot be wired between nodes today.
- **Settings.** Choice, float (with a range) and count. A float setting can carry a note saying its starting value is a guess.
- **Run rate.** `event.tick` runs at each fixed step, 60 a second on NTSC (`NODE_CATALOGUE.md`, section 2). Nodes run at control rate, not per sample.
- **Allocation and waiting.** Nothing allocates while the game runs, and no node waits (`NODE_CATALOGUE.md`, section 1, rules 2 and 6). A DSP node therefore needs all its state allocated at load.
- **Costs.** The catalogue shows counts for triangles, lights and entities only. "A node never shows a time it did not measure" (`NODE_CATALOGUE.md`, section 1, rule 5). A DSP node would need a measured cost before it shows one.
- **Existing audio nodes.** `audio.play`, `audio.play_at` (host maths; "preview, not evidence"), `audio.music`, `audio.stop_music` (`NODE_CATALOGUE.md`, section 13). They call runtime functions.
- **Runtime state.** `source/runtime` has no audio implementation: a search for audio and sound symbols finds only `ksm_player`. `RUNTIME.md` line 430 lists the sound player as not written and says "a host audio library (none chosen; its licence file is read first)".
- **Targets.** The generated C is the game's C, built for the Dreamcast through KallistiOS. The AICA DSP and the ARM7 are not targets in the graph. KallistiOS has no DSP loader (wiki AICA-111). `ARCHITECTURE.md` line 59 runs the same generated C on the host through `kosmos-play`, with the SH4ZAM software back end.
- **Number formats.** Pins hold 32-bit float (`float`), and the SH-4 has an FPU. The AICA DSP works on 24-bit fixed-point words and one multiplier per step (wiki AICA-032). The ARM7 is integer only (ARM7fold).
- **Audio practice from an earlier project (REPORTED, `dc-base/docs/lessons/AUDIO.md`).** A one-shot takes its volume and pan at start, and the KOS sound manager has no per-clip update call. Positional updates therefore go to the chip's registers, not through a KOS call.

**What a DSP node needs, in KOSMOS terms (ESTIMATE):** an audio pin type; a control-rate float pin per parameter; a load-time allocation for its ring; a per-node cost class with a measured value before it shows; and a loader for the AICA DSP program, which does not exist yet.

## 2. Candidates

Licence is read from the repository's licence file or its SPDX field, at the time of this page.

| Candidate | Licence (REPORTED) | Language and size | Float or fixed | Dreamcast port | Node-graph wrapper |
|---|---|---|---|---|---|
| Steam Audio (ValveSoftware/steam-audio) | Apache-2.0 (SPDX) | C++ with a C API; about 81 MB repository | Float | Host only (ray tracing, HRTF); no port | Panner, reflection and occlusion nodes, host side only |
| OpenAL Soft (kcat/openal-soft) | LGPL-2.0 (COPYING); LICENSE-pffft and Apache-2.0 files for its parts | C and C++; about 29 MB | Float | Host only. Its EFX reverb is the mapping read in the [EAX reference](eaxefx.md) | Effect-slot node; LGPL linking terms apply to any linked build |
| libmysofa (hoene/libmysofa) | BSD-style (LICENSE; redistribution clauses) | C; about 259 MB, mostly HRIR data | Float | Offline only: reads SOFA head-related impulse responses, so it can run at build time | Asset node (HRIR file) at build time |
| libspatialaudio (videolan/libspatialaudio) | LGPL-2.1 or later, with a commercial licence also offered (LICENSE) | C and C++; about 12 MB | Float | Host only; ambisonic encode and decode, which could be precomputed | Encoder node; LGPL linking terms apply |
| Faust (grame-cncm/faust) | Compiler: LGPL (COPYING.txt). Licence of the generated code: OPEN | Language and compiler, C++; about 391 MB | Float; generates C and C++ | Generated C could run on the SH-4 for small blocks (ESTIMATE); not on the AICA DSP | Its block-diagram composition matches node wiring; each Faust process could be a node |
| STK, Synthesis ToolKit (thestk/stk) | MIT-style permission text (LICENSE, Cook and Scavone) | C++; about 8 MB | Float | Port to C by hand (ESTIMATE). Contains JCRev, NRev and PRCRev reverbs, Delay, DelayL, DelayA, TapDelay and Filter classes | Each class is a node: reverb, delay, tap, filter |
| Signalsmith DSP (Signalsmith-Audio/dsp, GitHub mirror) | MIT (SPDX) | C++ headers; about 91 KB | Float | Port to C by hand (ESTIMATE). Headers: delay, filters, envelopes, curves, mix, spectral, rates. No reverb header | Delay and filter nodes |
| Resonance Audio | OPEN. The name google/resonance-audio returned not found. A repository named UniCommunity/resonance-sdk claims to be the Resonance Audio SDK, is not a fork, and has no parent | Unknown | Unknown | Not usable until its origin is checked | Not evaluated |
| Freeverb | OPEN. No permissive canonical repository was located. The forks found are GPL-3.0 or unlicensed | C (forks) | Float or fixed in forks | Possible in principle; not evaluated | Reverb node |
| Dattorro plate reverb | Published paper; no code read | Reference | Float | Reference only (ESTIMATE: a plate needs about the same steps as a comb-and-all-pass tail) | Reverb node, once a design is chosen |
| FDN (feedback delay network) | Technique; no repository read | Reference | Float or fixed | Reference only | Reverb node |

## 3. What we can fetch and build now, and what is only a reference

**Fetch and build now (host, in scratch, never in this repository):**

- **STK** (MIT-style). Its reverbs and delays are the most direct source for a host reference of a room tail.
- **Signalsmith DSP** (MIT). Its fractional delay and filters are the most direct source for a host reference of a tap and a low-pass.

Both are C++. Neither runs on the Dreamcast as it stands. A port to C would be written by hand, with the licence notice kept (ESTIMATE).

**Reference only:**

- **Steam Audio** and **OpenAL Soft** are host-scale and float-heavy. Read them for the parameter sets; do not build them for the Dreamcast.
- **libmysofa** is useful only at build time, to precompute filters.
- **libspatialaudio** is LGPL. Read it for ambisonic maths; linking it would bring the LGPL terms into the build.
- **Faust** is a design tool. Its generated code's licence is OPEN and must be read before use.
- **Resonance Audio**, **Freeverb** and the Dattorro and FDN designs are OPEN until their origin or licence is checked.

## 4. Recommended first node set (ESTIMATE)

| Node | What it does | Where it runs | Cost basis |
|---|---|---|---|
| Panner | Converts a listener-relative angle to DIPAN steps (3 dB) and a TL for the centre level | SH-4, per frame: register writes | Register writes, the 8-write rule (wiki AICA-022) |
| Distance and air filter | TL for distance gain (6 dB a doubling at the working value), per-voice low-pass for air and occlusion | SH-4, per frame | Register writes; cutoff codes OPEN (AICA-062) |
| Early-reflection tap | A delay tap in the DSP ring | AICA DSP | One memory operation per tap, on an odd step |
| Reverb (FDN or comb and all-pass) | Room tail, preset by COEF and MADRS | AICA DSP | Mono tail 36 to 46 steps (AICA-090), stereo 61 to 73 (AICA-091) |
| Matrix encoder | Surround into Lt and Rt | AICA DSP | Sign-only 2 steps; 90° network 40 to 60 (AICA-092) |

Every node above needs KOSMOS work that does not exist yet: an audio bus pin type, a per-node cost class, a load-time allocation for rings, and a DSP program loader.

## 5. Open

- Which host audio library KOSMOS will choose (`RUNTIME.md` line 430: none chosen). The choice is the KOSMOS team's; this page lists the trade-offs only.
- Resonance Audio's official repository and licence: OPEN.
- Freeverb's canonical licence: OPEN.
- Faust's generated-code licence: OPEN.
- Whether STK or Signalsmith DSP ports to SH-4 C within the step and memory budget: OPEN (test: a host build with a Dreamcast-sized block).

## Related

[The EAX reference](eaxefx.md), [DirectSound 3D](directsound3d.md), [release needs](release-needs.md), [the AICA ledger](../hardware/ledger-aica.md).
