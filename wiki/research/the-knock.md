---
title: The Knock: the room demo script
tags: [research, demo, script]
updated: 2026-12-03
sources: [docs/prologic2-eax-plan.md section 6; the script timing as supplied by the design team on 2026-12-03 (provisional until approved)]
---
# The Knock: the room demo script

**What you will learn:** the 90-second demo script, what each beat asks of the hardware, and which ledger rows each beat rests on.
**For:** whoever builds the demo, and whoever checks what it can show.

The Knock is a scripted 90-second demo: one dry knock, then the same knock in rooms of different size, in five materials, behind a door, and turning. The script is provisional until the design team approves it. It contains no tone and no sweep; all sound is knocks and the room tail.

## Timeline

| Time | Beat | What it asks of the hardware | Ledger |
|---|---|---|---|
| 0:00 to 0:01 | Silence | none | — |
| 0:01 to 0:13 | 1a. Dry, one pass: knock at C, L, R and S, 3 s each, two knocks per slot. No room. The rear knock lands at 0:10 | Direct send for C, L, R; surround send for S; reverb send 0 | AICA-036, AICA-079 |
| 0:13 to 0:14 | Silence | none | — |
| 0:14 to 0:20 | 1b. Knock hops: the same dry knock every 0.5 s, 12 knocks, L to C to R in 11 equal pan steps. Each knock differs by ±1.5 dB and ±2% pitch | One voice per knock, direct only. A pan step is a DIPAN code of 3 dB, so the steps are uneven in code; ±1.5 dB is about ±4 TL units | AICA-050, AICA-051, AICA-052, AICA-056 |
| 0:20 to 0:21 | Silence | none | — |
| 0:21 to 0:25 | 1c. Knock arc around the left: C to L to S, 8 knocks every 0.5 s, about 25° a knock. A fold to one side is expected midway | One voice on the Ls bus and one on the Cs or Rs bus, per knock (one MIXS bus per voice) | AICA-036 |
| 0:25 to 0:30 | 2a. Size: closet, RT 0.2 s | Reverb preset 1; send ramped in and out | AICA-095 |
| 0:30 to 0:31 | Dark 1 s | Preset switch in this gap | AICA-096 |
| 0:31 to 0:37 | 2b. Size: corridor, RT 0.5 s, with a side flutter | Reverb preset 2; the flutter's DSP cost is not in the estimate | ESTIMATE only |
| 0:37 to 0:38 | Dark 1 s | Preset switch in this gap | AICA-096 |
| 0:38 to 0:45 | 2c. Size: hall, RT 2.5 s, 40 ms predelay, two knocks 3 s apart; the tail moves to the rear | Reverb preset 3; predelay of 1,764 samples in the ring; tail to the rear by the surround send | AICA-095 |
| 0:45 to 1:08 | 3. Material: carpet, wood, tile, metal, 5 s each, 1 s dark between. Fixed mid room, 4 × 5 m, base RT about 1 s. Knock at C | Reverb preset 4; per material, HF damping (COEF) and a ring change in the dark gap. The ring change is not defined in the script | AICA-096 |
| 1:08 to 1:14 | 4a. Occlusion: door closed. Knock front-left at −30°, low-pass about 250 Hz, −15 dB, tail only | Direct send muted; low-pass and attenuation on the voice. Whether the tail is also filtered depends on the signal path | AICA-060, AICA-062, AICA-064 |
| 1:14 to 1:18 | 4b. Door opens: 4 s log ramp of the low-pass from 250 Hz to 16 kHz. The knock slides to C and rises in level | Cutoff ramp as writes; the slide is DIPAN steps (stepped) | AICA-050, AICA-062 |
| 1:18 to 1:22 | 4c. Open: full band, hall-size tail | Reverb preset 3 | AICA-095 |
| 1:22 to 1:26 | 4d. Turn 180° left at 45° a second, eased over 4 s. Knock C, L, S; the tail follows | Encode weights move C to L to S over 4 s (stepped) | AICA-050 |
| 1:26 to 1:28 | Behind | Surround send S | — |
| 1:28 to 1:30 | End: one dry knock, then silence | Reverb send 0 | — |

Tails are gated with about an 80 ms fade at each slot end.

## Checks on the timing

- The sections sum to 90 s with no gap or overlap.
- The 1b hops are not equal in DIPAN codes: L to C and C to R are each 15 codes of 3 dB, so an equal angle step is about 8 dB of level per hop (AICA-050).
- The 1c arc needs two voices per knock, because a voice feeds one MIXS bus.
- The 1c fold to one side is a path choice in the encode, not a decoder effect (ESTIMATE).

## Open

- The mid room's ring change per material is not defined (test: ask the design team).
- The door's cutoff codes for 250 Hz and 16 kHz are not in any source (AICA-062).
- The TL code for −15 dB is at about 0x28 at the working value (AICA-052, T3).
- Which room is active in the material beat is stated by inference only.

## Related

[The Pro Logic II plan](prologic2-plan.md), [decoder and listening paths](decoder-options.md), [open questions](../open-questions.md).
