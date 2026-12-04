---
title: Decoder and listening paths
tags: [research, pro-logic-ii, decoder, listening]
updated: 2026-12-03
sources: [Dolby DP563 product page; Dolby Pro Logic II product page; US 8,280,743; secondary articles on Dolby Atmos for Headphones and on Pro Logic II decoders (listed in the plan)]
---
# Decoder and listening paths

**What you will learn:** what is known about the listening paths that could decode a Pro Logic II pair, and what each one would need before it can be trusted.
**For:** anyone choosing how to hear the encode, and anyone reading a Pro Logic II result.

A matrix-encoded pair (Lt and Rt) is decoded only by a Pro Logic II decoder. A listening path that is not a decoder can make the pair sound like ordinary stereo. Nothing in this page is a measurement.

## The claim to test

"Pro Logic II surround is mono, band-limited to about 7 kHz, and the rear cannot pan left and right."

- **Holds for original Pro Logic:** the rear is one mono channel, low-passed at 7 kHz (AICA-074).
- **Does not hold for Pro Logic II:** Dolby describes five full-range channels with separate left and right surround outputs (AICA-075). No 7 kHz figure for Pro Logic II was found in a Dolby source.
- **Mode by mode:** manual summaries say Movie and Music both give full-band surrounds (AICA-076). No Dolby primary gives bandwidth per mode.

## Listening path: Dolby Atmos for Windows

- **What it does with plain stereo, or with Lt/Rt:** not known (AICA-082, OPEN). The Dolby pages read returned errors or no article body.
- Secondary text says Dolby Atmos for Headphones renders stereo binaurally. A binaural renderer treats the two channels as two channels, so anti-phase rear content would come out wide, not steered (ESTIMATE).
- **Control test:** play a knock encoded to the rear (sign-only and 90°) and a knock at the front through the capture path, in each mode the software offers. Record whether the rear separates, and whether it sits behind or folds to one side. The result describes the path. It does not show that the path decodes Lt/Rt.
- A capture input reaches a playback output only through a loopback, which is an inference and must be checked.

## Decoder options

No option is recommended here. Check each licence before use.

| Option | What it is | Open point |
|---|---|---|
| A Pro Logic II receiver or AV processor | Fed from the Dreamcast's analog stereo outputs | Model and surround modes are not known |
| Neyrinck SoundCode LtRt Tools | Contains a Pro Logic IIx decoder licensed from Dolby. Runs as an AAX plugin in Pro Tools, on Mac and PC | It is IIx, not II; it needs Pro Tools |
| Minnetonka SurCode for Dolby Pro Logic II | A decoder and encoder for Pro Logic II | The Windows standalone is discontinued (legacy product) |
| foo_dsp_fsurround | A foobar2000 plugin that decodes Pro Logic I and II | Licence and source not checked |
| A GitHub LtRt matrix decoder (JSFX) | Experimental passive matrix decoder | Not Pro Logic II |

A decoder is verified only when a control result on it matches the expected rear behaviour, on the same test material.

## Licence

No Dolby developer licence terms for a Pro Logic II encoder were found, and the Dolby licensing page returned an error (AICA-083, OPEN).

## Open

- Test 16 (the Atmos control) and test 1, 3 and 8 on a verified decoder: see [open questions](../open-questions.md).

## Related

[The Pro Logic II plan](prologic2-plan.md), [the room demo script](the-knock.md), [errata](../errata/README.md).
