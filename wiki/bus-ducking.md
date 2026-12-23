---
title: Priority bus ducking and attenuation (al_duck.h)
tags: [module, attenuation, ducking, underwater, tinnitus]
updated: 2026-12-22
sources: [src/attenuation/al_duck.h, tests/al_duck_test.c]
---
# Priority bus ducking and attenuation (`src/attenuation/al_duck.h`)

**What you will learn:** how to drive a 6-level priority bus ducker, underwater gain/LPF muffle, blast-deafness recovery, and directional microphone beam shaping at control rate.
**For:** game audio programmers mixing BGM and world SFX on Dreamcast.

## Priority bus ducking (`al_duck_state_t`)

Highest active flag wins for the BGM target gain, slewing down over `800 ms` (`AL_DUCK_DOWN_S`) and recovering over `1000 ms` (`AL_DUCK_UP_S`):

| Priority | Flag | Ambient BGM | Action BGM | Extra SE / LPF effect |
|---|---|---|---|---|
| 1 (highest) | `AL_DUCK_FLAG_DEAFNESS` | `0 / 127` (mute) | `28 / 127` (-13.1 dB) | 7.5 s full mute + 0.5 s linear ramp |
| 2 | `AL_DUCK_FLAG_UNDERWATER` | `32 / 127` (-12 dB) | `32 / 127` (-12 dB) | 0.5x (-6 dB) SE gain, 600 Hz LPF |
| 3 | `AL_DUCK_FLAG_DIR_MIC` | `32 / 127` (-12 dB) | `32 / 127` (-12 dB) | 2.5x range, +3.52 dB cone boost |
| 4 | `AL_DUCK_FLAG_SCOPE` | `80 / 127` (-4.0 dB) | `72 / 127` (-4.9 dB) | — |
| 5 | `AL_DUCK_FLAG_RADIO` | `96 / 127` (-2.4 dB) | `64 / 127` (-6.0 dB) | — |
| 6 (default) | none | `127 / 127` (0 dB) | `127 / 127` (0 dB) | 18 kHz open LPF |

## Recommended settings

- **Start with:** `AL_DUCK_DOWN_S = 0.8f`, `AL_DUCK_UP_S = 1.0f`, `AL_UNDERWATER_LPF_HZ = 600.0f`, `AL_TINNITUS_RADIUS_M = 10.0f`.
- **Cost:** 0 KB VRAM, ~30 SH-4 cycles per frame (control rate only).
- **Do:** call `al_duck_step()` once per frame and scale BGM/SE voices from `bgm_gain`, `se_gain`, and `lpf_hz`.
- **Do not:** clear `AL_DUCK_FLAG_DEAFNESS` manually; let `al_duck_step()` decay `tinnitus_timer`.
