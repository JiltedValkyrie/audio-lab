---
title: DirectSound 3D (DS3D): what it defines, and what our layer covers
tags: [research, reference, directsound3d, positional, mapping]
updated: 2026-12-03
sources: [Microsoft DirectSound 3D reference pages (IDirectSound3DBuffer8::SetMinDistance, minimum and maximum distances, SetConeOutsideVolume, KS property pages for Doppler and rolloff), read via search and fetch as listed below; wiki/hardware/ledger-aica.md; wiki/research/eaxefx.md; wiki/research/reference-title-sound.md]
---
# DirectSound 3D (DS3D): what it defines, and what our layer covers

**What you will learn:** the parameters DirectSound 3D defines for a positional sound, the defaults we could read, what it leaves to other extensions, and how our sound chip layer covers each parameter.
**For:** the team deciding which positional effects the demo shows, and how each maps to the chip.

Status tags: REPORTED for values read from a Microsoft page or mirror; OPEN where a parameter was not read; ESTIMATE for the mapping to our layer.

## 1. Status of the API

- DirectSound is a legacy feature, superseded by XAudio2 and Audio Graphs (REPORTED: Microsoft's DirectSound page, https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee417991(v=vs.85)).

## 2. What it defines, and the defaults we read

| Parameter | Default | Status | Source |
|---|---|---|---|
| Minimum distance | 1.0 (one distance unit, 1 m by default) | REPORTED | ee417991 page; minimum and maximum distances page (mirror) |
| Maximum distance | effectively infinite | REPORTED | minimum and maximum distances page (mirror) |
| Distance factor (metres per unit) | 1.0 | REPORTED | mirror of the older DirectSound C++ docs; not confirmed on a Microsoft page |
| Loudness with distance | halves each time distance doubles, from a 1 m reference | REPORTED | search snippet of the Microsoft reference |
| Rolloff factor | 1.0, range 0.0 to 10.0 | REPORTED | Microsoft KS property page, rollofffactor |
| Doppler factor | 1.0, range 0.0 to 10.0 | REPORTED | Microsoft KS property page, dopplerfactor |
| Inner and outer cone angles | 360 degrees (omnidirectional) | REPORTED | search snippet of the Microsoft cone pages |
| Cone outside volume | 0, meaning no attenuation until an application changes it | REPORTED | Microsoft SetConeOutsideVolume page (snippet); units are hundredths of a decibel |
| 3D modes | normal, head-relative, disabled | REPORTED | Microsoft reference (snippet) |
| Apply timing | deferred (until CommitDeferredSettings) or immediate | REPORTED | ee417991 page |
| Listener position and velocity | — | OPEN (not read) | |
| Buffer position and velocity | — | OPEN (not read) | |
| 3D algorithms (default, no virtualization, light and full HRTF) | — | OPEN (not read) | |
| Speaker configurations | — | OPEN (not read) | |

## 3. What DS3D does not define

- Reverb and occlusion are not in the base DS3D parameter set. They belong to other extensions: EAX (see the [EAX reference](eaxefx.md), which maps EAX reverb to EFX and treats occlusion as a low-pass on the sends) and I3DL2 (environmental reverb; REPORTED, Microsoft's reverb page). This follows from the sources read; the base API's absence of reverb is REPORTED from the same pages.

## 4. Mapping to our sound chip layer (ESTIMATE)

| DS3D feature | Our layer | Cost | Status |
|---|---|---|---|
| Pan (position to left and right) | DIPAN in 3 dB steps, plus DISDL level (AICA-050, AICA-051) | voice register writes | ESTIMATE; stepped |
| Distance gain (1/distance law) | channel attenuation TL, 0.375 dB per unit (working value; AICA-052 is DISPUTED) | voice register writes | ESTIMATE; 6 dB per doubling is 16 TL units at the working value |
| Min and max distance | clamp TL at the minimum (no louder), silence beyond the maximum | host arithmetic | ESTIMATE |
| Doppler (pitch by speed) | pitch by OCT and FNS; 1.69 cents per FNS unit (AICA-055) | voice register writes | ESTIMATE; walk speeds give small shifts |
| Air absorption, cone outside volume, occlusion | per-voice low-pass (five cutoffs, AICA-060); cutoff codes for frequencies are OPEN (AICA-062) | voice register writes | ESTIMATE |
| Rear (surround) placement | matrix encode on the DSP (AICA-070 to AICA-072, AICA-090) | 2 DSP steps for the sign-only encode | ESTIMATE; decoder test OPEN |
| Room reverb | DSP reverb program, not DS3D (AICA-090, AICA-091) | 36 to 46 DSP steps (mono tail) | ESTIMATE |

## 5. What the knock script covers, and what beats could show the rest

**Covered now (ESTIMATE):**

- Pan: the 1a positions and the 1b hops (DIPAN steps).
- Occlusion at the door (beat 4a and 4b): a low-pass and an attenuation on the voice, which plays the role of the cone outside volume and the occlusion.
- Room size and damping: the DSP reverb presets, which are not DS3D.

**Not covered:**

- Distance walk-away: no source moves away from the listener. A new beat could recede a knock from 1 m to about 8 m: three doublings give about 18 dB at the working value (ESTIMATE), with the air-absorption low-pass added.
- Doppler pass-by: a knock passing the listener would show the pitch shift. The shift at walking speed is small (ESTIMATE); a faster pass-by would be needed to hear it.
- Cone and orientation: no directional source in the script. The door beat is the nearest case.
- Listener velocity, head-relative mode and HRTF: not in the script, and the chip has no HRTF path.

## 6. Open

- Listener and buffer position and velocity, the 3D algorithms and the speaker configurations: OPEN (not read in this pass).
- Game audio book sources on DS3D practice: OPEN (not read).
- Distance factor on a Microsoft page: OPEN (the value is from a mirror).

## 7. How the 2001 reference title used DirectSound 3D and EAX (only what sources say)

- **Requirements (REPORTED):** the 2001 publisher specification lists DirectX 8 and a DirectSound-compatible sound card (search snippet of a 2001 news item).
- **DirectSound 3D (ANECDOTAL):** a community thread reports that the executable and documentation show DirectSound3D use and no EAX references (https://www.vogons.org/viewtopic.php?p=1370986; page returned no body).
- **EAX (REPORTED, secondary):** the encyclopaedia's EAX table lists the 2001 title with no support note, and the 2002 sequel as supported through a Creative driver utility (ALchemy).
- **Sequel support page (REPORTED, publisher):** the publisher asks players to use a 100 percent DirectSound-compatible card, and to disable EAX when sound problems occur. This concerns the sequel only.
- **OPEN:** whether the 2001 title's positional audio used DS3D parameters (distance, Doppler, cones), and whether EAX was ever active in its shipped build. No developer source was read.

## Related

[The EAX reference](eaxefx.md), [the room demo script](the-knock.md), [the AICA ledger](../hardware/ledger-aica.md), [the reference title's sound](reference-title-sound.md).
