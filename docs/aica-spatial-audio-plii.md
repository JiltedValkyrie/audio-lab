# Spatial audio on the AICA: Pro Logic II 5.0 and EAX-style effects

**Status:** see [wiki/status/maturity.md](../wiki/status/maturity.md). Check every register and DSP figure against the Sega architecture document (sections cited in `docs/prologic2-eax-plan.md`) before building on it.

**For:** a 3D game on the Dreamcast (for example a third-person shooter port like Max Payne) that wants positional sound, room effects and surround from a home receiver.

**Why the original isn't here:** the first write-up came from another Claude chat and wasn't saved anywhere searchable. This page is a fresh write-up of the same idea.

## The short answer

The Dreamcast only outputs stereo. Pro Logic II (PLII) is a *matrix* format, though: five channels (L, C, R, Ls, Rs) folded into two (Lt/Rt) that a PLII receiver unfolds again. So the AICA only has to *encode*. It has the parts:

- **64 voices**, each with its own level and pan, for positioning.
- **Effect sends** from each voice into the on-chip **DSP**, for the surround channels and for reverb.
- **Per-voice filters and pitch**, for the occlusion and Doppler that EAX provided on PC.

**What's lost:** there is no discrete **.1** (LFE) channel, because PLII has none. A receiver with its speakers set to "small" still sends the low end to the subwoofer through bass management, so the sub usually plays anyway, just without a dedicated effects track. (INFERRED: a receiver setting, not measured.)

## 1. The PLII encode

The PLII encode matrix, structure from Dolby's patent US 8,280,743 (j = a +90° phase shift; the decimal values are our rounding of the −1.2 and −6.2 dB figures, see `docs/prologic2-eax-plan.md`):

```
Lt = L + 0.707·C − j(0.8718·Ls + 0.4899·Rs)
Rt = R + 0.707·C + j(0.4899·Ls + 0.8718·Rs)
```

How each part maps onto the AICA:

| Channel | How to make it on the AICA |
|---|---|
| L, R | Direct path: voice level (TL / DISDL) and pan (DIPAN) |
| C | Direct path at centre: TL about 0x08 (−3 dB on both sides, 0.707 each; working value, 0.375 dB per TL unit, see `docs/prologic2-eax-plan.md` D4; test T3) |
| Ls, Rs | Effect send into the DSP; the DSP adds them to the outputs with the weights above, opposite signs on the two sides, and the phase shift |

AICA pan is not constant-power. DIPAN attenuates one side by 3 dB per step past centre (DOCUMENTED, [CORLETT] notes; not marked verified there). A voice between two speakers therefore gets a 3 dB-stepped split, rounded from the target law (INFERRED). The PC 5.1 law does not carry over.

### Two ways to do the surround phase

1. **Cheap, and the first one to try: sign only, no 90° shift.**
   - Send surround content into the DSP and output it with a **negative** coefficient on Lt and a positive one on Rt, weighted 0.8718/0.4899 by side.
   - Out-of-phase content is what the decoder steers to the rear, so this decodes as surround.
   - Expect a little more front leakage and less left/right separation at the rear than a true encode.
   - Panning can't flip a voice's sign; only the DSP (negative COEF) or a pre-negated sample can.
2. **Full encode: a 90° all-pass network in the DSP.**
   - Two chains of first-order all-pass sections, one on the front mix and one on the surround mix, tuned so the two outputs stay about 90° apart across the speech and effects band.
   - It costs DSP steps on every output sample. Check how many of the DSP's program steps (128 steps; Sega architecture document §8.1.1.8) it takes before committing, because reverb wants the same steps.

The all-pass coefficients are constants worked out offline by a tool and baked into the DSP program, not computed on the console.

## 2. Positioning the 64 voices (the "3D" part)

Once per game frame, for each playing sound:

1. Work out the sound's direction (azimuth) and distance from the listener.
2. Azimuth gives the speaker weights: which pair of L/C/R/Ls/Rs it sits between, then the split, rounded to 3 dB DIPAN steps (not constant-power).
3. Distance gives the attenuation (TL), and optionally more reverb send as the sound gets further away.
4. Write the new level, pan and send values to the voice's registers.

- **Where it runs:** on the SH-4, or on the AICA's ARM7 so the main CPU stays free. In KATAM4RI terms, the maths goes through SH4ZAM on the SH-4, or ARM7fold on the ARM7.
- **Smoothing:** step the levels over a few audio frames so they don't click; the AICA's envelope can help here.
- **Voice budget:** 64 voices is plenty for a shooter, but a gunfight with echoes uses them up fast. You need a priority and voice-stealing scheme. The KATAM4RI mixer's steal rules and its key-on hazards (in `wiki/hardware/aica-registers.md`) apply directly.

## 3. EAX-style effects

EAX on PC did four things. Here's the AICA equivalent of each:

| EAX feature | AICA way |
|---|---|
| Environmental reverb (room presets) | A DSP reverb (delay lines in sound RAM) fed by each voice's effect send; one program per room type, loaded when the player changes area |
| Occlusion / obstruction (sound behind a wall) | Per-voice low-pass filter (the filter envelope's cutoff and Q) plus extra attenuation |
| Distance and air absorption | TL attenuation plus a slightly lower cutoff with distance |
| Doppler | Per-voice pitch (OCT/FNS) from the closing speed |

The catch is the DSP's steps. **Reverb and the PLII surround share one DSP program.** The budget probably goes like this:

- a modest reverb plus the sign-only surround should fit;
- a long hall reverb plus the full 90° encode may not.

Measure it before promising both.

The reverb delay lines also take sound RAM. That RAM is 2 MB in total, and the sample bank needs most of it.

## 4. Testing it

- **First test:** through a verified PLII decoder (see wiki/open-questions.md P1) (the Dolby Atmos listening path is not one; see `docs/prologic2-eax-plan.md`, test 16), a knock at each of the five positions (C, L, R, Ls, Rs). No tones and no sweeps. Each position should come from its own speaker, with no hole at the back. That test proves the encode before any game uses it.
- **Then:** the sign-only and full encodes back to back, listening for front leakage on rear sounds.
- **Then:** occlusion and reverb on and off, with the voice count and the DSP step count read off a HUD, the same way KATAM4RI shows its mixer counters.

Every result goes in the wiki ledger with its status tag.
