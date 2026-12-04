---
title: EAX reverb on OpenAL EFX: a reference (eaxefx)
tags: [research, reference, eax, efx, reverb, licence]
updated: 2026-12-03
sources: [github.com/bibendovsky/eaxefx at commit 6c1abec099d5 (MIT): src/eaxefx_wrapper/src/eaxefx_eaxx_eax_reverb_effect.cpp; src/eaxefx_wrapper/src/eaxefx_eax_api.cpp; src/eaxefx_wrapper/src/eaxefx_eaxx_source.cpp; src/eaxefx_wrapper/include/eaxefx_eax_api.h; src/eaxefx_sys_lib/include/eaxefx_unit_converters.h; src/eaxefx_wrapper/lib/openal_soft/include/AL/efx-presets.h; src/eaxefx_wrapper/lib/openal_soft/COPYING; doc/doom_3_2004_init_reverb_props.md]
---
# EAX reverb on OpenAL EFX: a reference (eaxefx)

**What you will learn:** how each EAX reverb property is mapped to an OpenAL EFX reverb parameter, which EAX presets exist and what values they hold, and what licence terms apply if we copy any value or formula.
**For:** the team comparing our DSP reverb tail and room table with an existing EAX-to-EFX mapping.

The reference is a Windows wrapper that exposes EAX reverb calls on top of OpenAL Soft's EFX effects. It is MIT-licensed, and its authors merged its work into OpenAL Soft. This page records what the source code does. Nothing here was run. Every fact below is REPORTED (read from the source at the commit above). Comparisons with our own numbers are ESTIMATE.

## 1. Mapping: EAX reverb property to EFX parameter

Every row cites `src/eaxefx_wrapper/src/eaxefx_eaxx_eax_reverb_effect.cpp` at the commit above. Levels in millibels (mB) go through `level_mb_to_gain`, which is `10^(mB / 2000)`, with values at or below −10000 mB giving 0 (`src/eaxefx_sys_lib/include/eaxefx_unit_converters.h:41-52`).

| EAX property | EFX parameter | Mapping | Lines |
|---|---|---|---|
| Environment size | Density | density = size³ / 16, clamped to the EFX density range | 135-146 |
| Environment diffusion | Diffusion | direct, clamped | 148-157 |
| Room (mB) | Gain | `level_mb_to_gain`, clamped | 159-168 |
| Room HF (mB) | GainHF | `level_mb_to_gain`, clamped | 170-179 |
| Room LF (mB) | GainLF | `level_mb_to_gain`, clamped | 181-190 |
| Decay time (s) | Decay time | direct, clamped | 192-201 |
| Decay HF ratio | Decay HF ratio | direct, clamped | 203-212 |
| Decay LF ratio | Decay LF ratio | direct, clamped | 214-223 |
| Reflections (mB) | Reflections gain | `level_mb_to_gain`, clamped | 225-234 |
| Reflections delay (s) | Reflections delay | direct, clamped | 236-245 |
| Reflections pan | Reflections pan | vector, passed through | 247-254 |
| Reverb level (mB) | Late reverb gain | `level_mb_to_gain`, clamped | 256-265 |
| Reverb delay (s) | Late reverb delay | direct, clamped | 267-275 |
| Reverb pan | Late reverb pan | vector, passed through | 277-284 |
| Echo time, echo depth | Echo time, echo depth | direct, clamped | 286-306 |
| Modulation time, depth | Modulation time, depth | direct, clamped | 308-328 |
| Air absorption HF (dB) | Air absorption GainHF | `level_mb_to_gain` applied to the dB value, so −5 dB gives 0.994 | 330-339 |
| HF reference | HF reference | direct, clamped | 341-350 |
| LF reference | LF reference | direct, clamped | 352-361 |
| Room rolloff factor | Room rolloff factor | direct, clamped | 363-372 |
| Flag: decay HF limit | Decay HF limit | bit test on the flags word | 374-381 |

The reverb effect handles no occlusion, obstruction or exclusion.

## 2. Occlusion, obstruction and exclusion

These are source properties, not reverb properties. They are applied in `src/eaxefx_wrapper/src/eaxefx_eaxx_source.cpp`:

- **Direct path** (`make_direct_filter`, lines 348-393): obstruction and occlusion, weighted by their direct ratio and LF ratio, give a gain and a gain-HF value through `level_mb_to_gain`. These are set on an EFX low-pass filter (lines 446-449).
- **Room path** (`make_room_filter`, lines 395-440): occlusion (room ratio), exclusion and the send's own values give a second low-pass pair on the send.

So occlusion and obstruction are a low-pass and an attenuation on the voice, which is the mechanism the plan already uses for occlusion. The reverb itself is not filtered by them in this code.

## 3. Presets

The table exists. It is `EAXREVERB_PRESETS`, which holds 26 environments (`src/eaxefx_wrapper/src/eaxefx_eax_api.cpp:1150-1177`): generic, padded cell, room, bathroom, living room, stone room, auditorium, concert hall, cave, arena, hangar, carpeted hallway, hallway, stone corridor, alley, forest, city, mountains, quarry, plain, parking lot, sewer pipe, underwater, drugged, dizzy and psychotic.

**Not in the table:** a closet preset, and a metal preset. The nearest small room is ROOM (decay 0.40 s). The EFX preset header lists the same environment names, with no closet or metal entry (`src/eaxefx_wrapper/lib/openal_soft/include/AL/efx-presets.h`).

Values as read from `eaxefx_eax_api.cpp` (REPORTED; millibels, seconds, Hz as in the file):

| Preset | Lines | Env size | Room (mB) | Room HF (mB) | Decay (s) | Decay HF ratio | Reflections (mB) | Refl. delay (s) | Reverb (mB) | Reverb delay (s) | Air (dB) | HF ref (Hz) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Generic (default) | 421-447 (macros in eaxefx_eax_api.h) | 7.5 | −1000 | −100 | 1.49 | 0.83 | −2602 | 0.007 | 200 | 0.011 | −5.0 | 5000 |
| Room | 477-503 | 1.9 | −1000 | −454 | 0.40 | 0.83 | −1646 | 0.002 | 53 | 0.003 | −5.0 | 5000 |
| Living room | 533-559 | 2.5 | −1000 | −6000 | 0.50 | 0.10 | −1376 | 0.003 | −1104 | 0.004 | −5.0 | 5000 |
| **Hallway (the EAX corridor)** | 757-783 | 1.8 | −1000 | −300 | 1.49 | 0.59 | −1219 | 0.007 | 441 | 0.011 | −5.0 | 5000 |
| **Stone corridor** | 785-811 | 13.5 | −1000 | −237 | 2.70 | 0.79 | −1214 | 0.013 | 395 | 0.020 | −5.0 | 5000 |
| Stone room | 561-587 | 11.6 | −1000 | −300 | 2.31 | 0.64 | −711 | 0.012 | 83 | 0.017 | −5.0 | 5000 |
| **Auditorium (large hall)** | 589-615 | 21.6 | −1000 | −476 | 4.32 | 0.59 | −789 | 0.020 | −289 | 0.030 | −5.0 | 5000 |
| **Concert hall** | 617-643 | 19.6 | −1000 | −500 | 3.92 | 0.70 | −1230 | 0.020 | −2 | 0.029 | −5.0 | 5000 |

Each entry also carries the decay LF ratio (1.0 in every read entry), the echo and modulation values (0.25 s, depth 0 in the reads), and the LF reference (250 Hz in the reads). The carpeted hallway entry (729-755) was not read in full.

**Material-like presets** the table holds: carpeted hallway (carpet), stone room and stone corridor (stone), concert hall and auditorium (large, hard surfaces). A metal preset does not exist.

## 4. Comparison with our tail (ESTIMATE)

Our DSP reverb model uses RT60 values of 0.20, 0.50, 2.37 and 0.99 s for closet, corridor, hall and the mid room. The EAX decay values for the nearest presets are:

| Our room | Our RT60 (s) | Nearest EAX preset | EAX decay (s) | Difference |
|---|---|---|---|---|
| Closet | 0.20 | Room | 0.40 | ×2 longer in EAX |
| Corridor | 0.50 | Hallway | 1.49 | ×3 longer in EAX |
| Hall | 2.37 | Auditorium / concert hall | 4.32 / 3.92 | ×1.7 to ×1.8 longer in EAX |
| Mid room | 0.99 | Living room | 0.50 | ×2 shorter in EAX |

These are not like-for-like. EAX decay is defined by its own standard (REPORTED: Microsoft's I3DL2 reverb documentation, https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee417547(v=vs.85), which the team read in an earlier search), and our RT60 is our own model. The table says only that the corridor value differs by about three times, and the room values disagree in direction for the mid room. The review should decide which definition the demo uses before any number moves.

## 5. Licence terms

- **The wrapper code** is MIT (repository licence, read through the repository's licence endpoint). A copy of any file keeps its copyright line and the MIT permission notice.
- **The preset table file** (`eaxefx_eax_api.cpp`) carries an MIT header with a copyright line for its author and contributors (lines 1-27). Copying the table verbatim copies that file's contents, so the MIT notice must travel with it.
- **The numbers.** The file does not say where the EAX values came from. They are numerical data, not code, but whoever holds their provenance must confirm that they may be reused. Until that is confirmed, treat them as REPORTED, and do not copy them into a shipped table. Re-deriving our own values by measurement is the safe route.
- **The mapping.** A mapping idea (for example, density from size cubed) is not code and needs no notice. Cite the page and the commit. A formula written into our code in our own words needs no notice either.
- **The EFX preset header** (`efx-presets.h`) comes from OpenAL Soft, whose licence file is GNU LGPL version 2 (`src/eaxefx_wrapper/lib/openal_soft/COPYING`). Copying from that header means the LGPL terms apply.
- **Notice row.** If any file or table from this reference is copied, add a row to the repository's third-party notices with the name, the URL, the commit, the licence and what was taken.

## 6. Open

- Provenance of the EAX preset numbers: OPEN. The file does not state it.
- Whether the decay definitions of the EAX and our model match: OPEN. Test: measure one known room on hardware and compare with both definitions.
- The carpeted hallway entry in full: OPEN (not read here).

## Related

[The Pro Logic II plan](prologic2-plan.md), [the room demo script](the-knock.md), [the AICA ledger](../hardware/ledger-aica.md), [errata](../errata/README.md).
