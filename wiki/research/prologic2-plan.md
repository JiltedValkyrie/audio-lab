---
title: The Pro Logic II and room-effects plan
tags: [research, plan, pro-logic-ii, aica, dsp]
updated: 2026-12-03
sources: [docs/prologic2-eax-plan.md; docs/aica-spatial-audio-plii.md; wiki/hardware/ledger-aica.md]
---
# The Pro Logic II and room-effects plan

**What you will learn:** how the sound chip could produce a Pro Logic II stereo output and EAX-style room effects, what each part costs, and what is still unknown.
**For:** the team deciding whether to build the encode and the presets, and the people who will write the DSP schedule.

The plan encodes surround into a stereo pair (Lt and Rt) on the sound chip's DSP, and adds a reverb with a few room presets, occlusion by filter and level, and per-voice panning. Each number links to its ledger row. Nothing here is a measurement: the ledger has no MEASURED row for the encode, the reverb or the presets yet.

## Recommendation

1. **Stereo first.** Room and distance effects come from per-voice level and filter, plus one reverb program. The Pro Logic II output is an option switched on only after the tests in the Open section pass.
2. **Sign-only encode first.** The surround is sent to the DSP with signs and no phase shift (AICA-090 counts it at 2 steps). The 90° network (option B) is used only if the sign-only version fails the decoder test (AICA-072, AICA-084).
3. **Mono reverb tail.** The mono tail fits; the stereo tail does not fit with option B (AICA-093).
4. **The ARM7 writes parameters only.** It does no per-sample maths. Geometry (angles, distance, air) is computed on the SH-4 or precomputed on the host ([the maths rule](../methods/maths-rule.md)).
5. **Offline encode for non-positional music.** Encode on the host and stream the stereo Lt/Rt result. This costs no DSP steps (ESTIMATE).

## The encode

- The matrix structure follows Dolby's patent (AICA-070). The decimals are our rounding (AICA-071).
- Sign convention is disputed across Dolby's patents (AICA-072). The decoder test decides it.
- The phase network needs four first-order all-pass chains (two per output, one each for front and surround). Four sections per chain hold 90° to about 0.5° over 100 Hz to 7 kHz, and five per chain over 100 Hz to 15 kHz (AICA-077). Coefficient rounding at 10 bits costs 1 to 4° (AICA-078).
- The front and surround paths each pass through a chain. This is why the network has four chains, not two (ESTIMATE, from the structure).

## Budgets

| Part | Steps | Ledger |
|---|---|---|
| Mono reverb tail, including the sign-only encode | 36 (range 36 to 46) | AICA-090 |
| Stereo reverb tail | 61 to 73 | AICA-091 |
| 90° network, option B | 40 to 60 | AICA-092 |
| Total with the mono tail and sign-only encode | fits 128 steps; 92 at 2x | AICA-093 |

Every count here is an ESTIMATE with a 2x margin. The DSP opcode table is not in any source read, so the schedule itself must be written and checked by probe ([DSP probe safety](../methods/dsp-probe-safety.md)).

## Presets and memory

- Presets switch by rewriting COEF and MADRS: at most 192 register writes (AICA-096). The microcode does not reload.
- The active preset's delay lines sit in one live ring of 16 to 128 KB. Presets are not limited by RAM; the limit is the DSP steps and that ring (AICA-095).
- The free sound RAM for samples is open: 1728 KB in two chunks (512 KB and 1216 KB), with ring candidates at 0x030000 and 0x0C0000. The earlier 1600 KB figure is superseded (AICA-094).

## Rear placement and levels

- A rear-centre source needs the surround weights set so that it matches the front-centre level. Cs bus weights of −0.707 and +0.707 do this (AICA-079). The draft weights run about 5.7 dB hot.
- A front/rear timing difference is a phase, not a level: about 8.2° per sample at 1 kHz (AICA-080). A level figure from an earlier note is withdrawn.
- The DSP's MIXS read may be one sample late, so the rear lags the front by at least one sample (AICA-081). The probe for this is T6.

## Pan and level on the chip

- AICA pan is attenuation only, not constant-power. A constant-power target is rounded to 3 dB steps (AICA-050, AICA-051).
- The centre level comes from channel attenuation, whose unit is disputed: 0.375 dB or 0.1875 dB per unit (AICA-052). The working value is 6 dB per 0x10; test T3 settles it.

## Occlusion and filters

- Occlusion is per-voice low-pass plus attenuation. It costs no DSP steps (AICA-060).
- The cutoff code for a given frequency is not in any source (AICA-062). It needs calibration.
- Whether the channel filter acts before the DSP send is open (AICA-064). It decides whether a low-passed reverb tail is possible.

## What the chip cannot do here

- Per-sample Pro Logic II on the ARM7 is about 13 times over its budget (AICA-107).
- Geometry per voice on the ARM7 with divide or square root is too slow; the ARM7 uses tables (AICA-105, AICA-106).

## Risks

1. **Steering.** No verified decoder is in the repository, and the listening path is not verified as one (AICA-082, [decoder options](decoder-options.md)).
2. **The DSP schedule.** The odd-step rule, the ring base and the TL weight are disputed (AICA-033, AICA-034, AICA-052). The step counts could be off by about 2x.
3. **Pan steps on turns.** A 3 dB DIPAN step makes a turn stepped (AICA-050). Ramps are untested.
4. **Licence.** No Pro Logic II encoder licence terms were found (AICA-083).

## Open

See [open questions](../open-questions.md), section "Pro Logic II plan".

## Related

[The room demo script](the-knock.md), [decoder and listening paths](decoder-options.md), [the AICA ledger](../hardware/ledger-aica.md), [errata](../errata/README.md).
