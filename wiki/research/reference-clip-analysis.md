---
title: Reference clip analysis: numbers from the comparison capture
tags: [research, reference, measurement, eax, rt60]
updated: 2026-12-03
sources: [wiki/research/eaxefx.md (EAX preset values, lines cited there); wiki/research/reference-title-sound.md; wiki/research/the-knock.md; wiki/hardware/ledger-aica.md (AICA-050 to AICA-064); the measurement pass of 2026-12-03 (numbers only)]
---
# Reference clip analysis: numbers from the comparison capture

**What you will learn:** what the reference title's EAX off and on states change in its sound, as measured numbers, and what those numbers do and do not say for the knock script's room presets, damping, reflection delay and occlusion step.
**For:** the team tuning the room presets and the occlusion step for the knock script.

Only numbers are recorded here. No audio, frame, plot or waveform from the capture is copied into the repository, and the capture's file path does not appear in any page. The reference title is called "the reference title" in text.

## What the clip contains

- One tiled shower room. The camera orbits a standing character (ESTIMATE: content check by the measurement pass).
- No door, gunshot or footstep. The clip therefore has no reverb tail that can be measured for decay, and no occlusion or early-reflection event (OBSERVED: content check).

## Measured numbers (ESTIMATE, one measurement pass)

| Measurement | Value | Tag |
|---|---|---|
| EAX switch | off to on at 13.0 s of clip time | ESTIMATE |
| Change in the 40 to 200 Hz band with EAX on | +16 to +20 dB | ESTIMATE |
| Change in the mid and high bands with EAX on | none measured | ESTIMATE |
| Left-right correlation in the 40 to 200 Hz band, EAX on | −0.65 to −0.82 (anti-phase) | ESTIMATE |
| Left-right correlation, close or turned view | +0.0 to +0.3, with the right channel +6 dB | ESTIMATE |
| Left-right correlation, wide view | 0.96 to 0.99 (near mono) | ESTIMATE |
| Low band near a wall with EAX on, against a wide view | about 12 dB lower | ESTIMATE |
| RT60, early reflections, damping, occlusion step | not measurable: the clip has no tail or door event | OBSERVED (content) |

The stereo width follows the camera: close or turned views are wide and decorrelated, wide views are near mono (ESTIMATE).

## Comparison targets (already in the wiki)

| Target | Decay or RT60 (s) | Source |
|---|---|---|
| Our closet | 0.20 | [the room demo script](the-knock.md) |
| Our corridor | 0.50 | [the room demo script](the-knock.md) |
| Our mid room (material beat) | 0.99 | [the room demo script](the-knock.md) |
| Our hall | 2.37 | [the room demo script](the-knock.md) |
| EAX bathroom | 1.49 (decay HF ratio 0.54; reflections 7 ms, −370 mB; reverb 11 ms, +1030 mB) | [EAX reference](eaxefx.md), read from the preset table (REPORTED) |
| EAX room | 0.40 | [EAX reference](eaxefx.md) |
| EAX living room | 0.50 | [EAX reference](eaxefx.md) |
| EAX hallway (corridor) | 1.49 | [EAX reference](eaxefx.md) |
| EAX stone corridor | 2.70 | [EAX reference](eaxefx.md) |
| EAX concert hall | 3.92 | [EAX reference](eaxefx.md) |
| EAX auditorium | 4.32 | [EAX reference](eaxefx.md) |

EAX decay values use the EAX definition; our RT60 values are our own model. Any comparison is ESTIMATE unless both sides use the same definition.

## Interpretation (ESTIMATE)

- **Which EAX environment.** The room is a tiled shower room. By room type, the nearest EAX preset is the bathroom. The clip gives no tail to check that against, so the match is by name only.
- **What a listener hears change, off to on.** The change is in the low band: a lift of 16 to 20 dB across 40 to 200 Hz, with anti-phase content between the channels. The mid and high bands do not change. The change is not a reverb change in this clip.
- **RT60 values for the knock script.** This clip cannot settle them. The closet, corridor and hall values stay our own model. The EAX decay values stay REPORTED. The corridor is about three times longer in EAX than in our model; that comparison is still open.
- **Damping for the material beat.** The high band does not change with EAX on. The clip gives no evidence for or against the high-frequency damping in the material beat.
- **Reflection delay for the room beat.** No evidence in this clip.
- **Occlusion step for the door beat.** The clip has no door. The low-band drop of about 12 dB near a wall is a proximity effect in a different setup. It is close in size to our door step of −15 dB, but it is not the same condition, so it is not a basis for the door step.
- **Width follows the camera.** The stereo width changes with the listener's view: wide when close or turned, near mono when wide. For the knock script this is an idea for the turn beat only, not a plan (ESTIMATE).
- **Anti-phase low band.** The anti-phase content matches the principle of our surround encode (surround carried in anti-phase). Its band is 40 to 200 Hz. The Dolby surround band starts at 100 Hz (FACT, the DP563 product page, see [the AICA ledger](../hardware/ledger-aica.md) AICA-073). The two bands overlap only from 100 to 200 Hz. This is not a decoder check.

## Open

- RT60, reflection delay, damping and occlusion step from the reference title: OPEN. The clip cannot measure them. Test: a reference capture with a door, a footstep or a gunshot in a room with a known tail.
- Whether the reference title's EAX on state is a reverb change in other scenes: OPEN.
- The bathroom preset's values against the clip: OPEN, since the clip has no tail.

## Related

[The reference title's sound](reference-title-sound.md), [the EAX reference](eaxefx.md), [the room demo script](the-knock.md), [open questions](../open-questions.md).
