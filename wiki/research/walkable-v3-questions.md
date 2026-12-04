---
title: Walkable version: questions for the engine work
tags: [research, demo, v3, questions]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md (AICA-022 to AICA-023, AICA-036, AICA-050, AICA-058, AICA-060, AICA-064, AICA-094, AICA-095, AICA-100, AICA-105, AICA-106); wiki/research/concept-v2.md; wiki/research/eaxefx.md]
---
# Walkable version: questions for the engine work

**What you will learn:** what a player-controlled version (walk a corridor into a room, open doors, enter rooms with live reverb) would need from the sound chip, written as questions. This is not a plan.
**For:** the engine work (SH-4, DSP and ARM7), to answer before any plan is written.

The scripted version (v2) stays the test. A walkable version would replace the script with live listener position and live rooms. Each question carries its ledger row and what would settle it.

## Questions

1. **Ring per room.** Can each room keep its own delay ring resident in sound RAM, switched by a base change, or must the active room's ring be rewritten on each entry? Cost of each option? Ledger: AICA-035 (ring sizes), AICA-095 (one live ring). Settles: a write-time measurement.
2. **Preset switch while walking.** A switch takes up to 192 register writes (AICA-096). While the listener moves, the tail must not click. Is a crossfade of two rooms possible, given the steps needed for two reverbs (AICA-090, AICA-091)? Ledger: AICA-090, AICA-096.
3. **Live pan and occlusion at 60 Hz.** How many voices can update their pan, level and filter each tick within the write rule (at most eight writes before a buffer check, AICA-022) and the stall (up to about 16 µs, AICA-023)? Ledger: AICA-050, AICA-058, AICA-060.
4. **Pan steps while walking.** Pan is 3 dB per step (AICA-050). A walking listener turns smoothly; the steps may be audible. Can a finer pan be built from level and filter, or is the step accepted? Ledger: AICA-050, AICA-051.
5. **Door and tail path.** Whether the channel low-pass acts before the DSP send decides whether a door can filter a reverb tail (AICA-064). A walkable door needs the answer.
6. **ARM7 work.** Per-voice occlusion and pan done on the ARM7 by table lookup: the lookup routine is a gap in the ARM7 library (AICA-105, AICA-106). What is the cost per voice per tick, and how many voices fit the ARM7 budget (AICA-100)?
7. **Latency.** The DSP path latency (test T6) matters more when the listener moves. What is the measured value, and does it differ for the rear path? Ledger: AICA-081.
8. **Sound RAM budget.** Samples for many rooms, plus rings, against the free sound RAM, which is open (AICA-094: 1728 KiB in two chunks, the 1600 KiB figure is superseded).
9. **Voice budget.** Walking adds footsteps, doors, and ambience loops to the knock and tone set. Is 64 voices enough at the peak? Ledger: AICA-001.
10. **Screen and sound clock.** Which clock drives the picture and which drives the sound when the player controls the timing? Screen cues currently follow the script clock; a walkable version needs one rule.

## Open

- Each question above is OPEN until a measurement or a source settles it.

## Related

[Concept v2](concept-v2.md), [release needs](release-needs.md), [the AICA ledger](../hardware/ledger-aica.md), [open questions](../open-questions.md).
