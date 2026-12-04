---
title: Research notes
tags: [research, index]
updated: 2026-12-03
sources: [wiki/research/*.md; docs/prologic2-eax-plan.md; docs/aica-spatial-audio-plii.md]
---
# Research notes

**What you will learn:** what each research note covers and what it settled.
**For:** anyone looking for the plan, the script or the decoder notes.

| Note | Covers | Settled so far |
|---|---|---|
| [The Pro Logic II and room-effects plan](prologic2-plan.md) | The encode, the DSP budgets, presets, rear levels, the risks | The stereo-first recommendation; the step budgets as ESTIMATE; the rear-level correction (AICA-079) |
| [The Knock: the room demo script](the-knock.md) | The 90-second script, beat by beat, with the hardware each beat asks for | The timing checks; the 1b and 1c voice counts |
| [Decoder and listening paths](decoder-options.md) | What a listening path can and cannot show; the decoder options | The claim's mode-by-mode status; the Atmos path marked OPEN |
| [Concept v2: making the rear turn legible](concept-v2.md) | Rear cues without a decoder, staged turns, the first 3 seconds, free sound packs | The visible-scene recommendations; the viewer test; the CC0 pack fit |
| [Reference: what a 2001 action title did with sound](reference-title-sound.md) | Gunfire, bullet time, slow motion, music, and the open EAX and room questions | Mostly REPORTED; room types, occlusion, transitions and dream treatments are OPEN |
| [What a release version needs](release-needs.md) | Dolby notices already in place, own sounds, CC0 packs, the trademark restriction, open items | The name must not appear in a release; the Dolby legal review is OPEN |
| [Walkable version: questions for the engine work](walkable-v3-questions.md) | Ring per room, live pan and occlusion, ARM7 work, latency, budgets, as questions | All OPEN; not a plan |
| [DSP spatial-audio libraries for a node graph](dsp-spatial-libraries.md) | How a KOSMOS node is built and run, the candidate libraries with their licences, and a first node set | REPORTED from repositories and the KOSMOS docs; the first node set is ESTIMATE; the host audio library is not chosen |
| [Sound sources for the demo: OpenGameArt candidates](sfx-sources.md) | Gunshots, doors and knocks, wood impacts, footsteps, with licences as the search results show them | REPORTED from search snippets only; every item page returned an access error; all licences to be checked in a browser |
| [Reference clip analysis: numbers from the comparison capture](reference-clip-analysis.md) | The measurement list, the comparison targets, and the reading rules for the reference title's EAX on and off states | OPEN: measurements pending; no clip content in the repo |
| [In-house spatial-audio DSP library: module plan](inhouse-dsp-plan.md) | Twelve modules (panner, encode, reverb, LPF, taps, Doppler, cone, decorrelator, 90 degree network, listener math, smoothing) with where they run, cost, Knock status and ledger gaps | ESTIMATE plan, no code; each module needs Lead's yes; citations by Scholar |
| [EAX reverb on OpenAL EFX: a reference](eaxefx.md) | The EAX-to-EFX reverb mapping with line citations; the preset table; licence terms | The mapping is read from source (REPORTED); the RT60 comparison is ESTIMATE; the preset numbers' provenance is OPEN |

Two earlier notes in the repository's docs folder hold the same material in its original words: `docs/prologic2-eax-plan.md` and `docs/aica-spatial-audio-plii.md`. The wiki pages above are the summary; the ledger holds the status.
