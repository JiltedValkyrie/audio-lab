---
title: Acoustic environment presets and bus ducking (al_env_preset.h)
tags: [module, aica, dsp, reverb, ducking]
updated: 2026-12-22
sources: [src/core/al_env_preset.h, src/core/al_env_preset_test.c]
---
# Acoustic environment presets and bus ducking (`al_env_preset.h`)

**What you will learn:** how to pick one of five reusable room reverb classes, gate outdoor reverb sends so footsteps stay dry while gunshots get a tail, drive a 6-level priority bus ducker, and shape directional microphone, underwater, and blast-deafness cues.
**For:** game audio programmers using the AICA DSP on Dreamcast.

## Five room presets (`al_env_preset_id_t`)

| Preset | Delay class | Send (`IMXL`) | Selective dry | RT60 (ms) | Wet gain | Default LPF (Hz) |
|---|---|---|---|---|---|---|
| `AL_ENV_OUTDOOR_SELECTIVE` | 0 | 2 | Yes | 420 | 0.157 | 18000 |
| `AL_ENV_INDOOR_MEDIUM` | 1 | 2 | No | 750 | 0.157 | 16000 |
| `AL_ENV_CAVERN_HANGAR` | 1 | 4 | No | 1400 | 0.252 | 12000 |
| `AL_ENV_SILO_TUNNEL` | 2 | 5 | No | 2100 | 0.315 | 10000 |
| `AL_ENV_ETHEREAL_SPACE` | 2 | 3 | No | 3200 | 0.189 | 14000 |

In `AL_ENV_OUTDOOR_SELECTIVE`, `al_env_reverb_send(preset, is_loud_impulse)` returns `0` for quiet footsteps, UI, and dialogue while forwarding loud impulses (gunshots, explosions) to the DSP ring.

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

- **Start with:** `AL_ENV_OUTDOOR_SELECTIVE` for outdoor stages, `AL_ENV_INDOOR_MEDIUM` for rooms and caves, `AL_DUCK_DOWN_S = 0.8f`, `AL_DUCK_UP_S = 1.0f`, `AL_UNDERWATER_LPF_HZ = 600.0f`.
- **Cost:** 0 KB VRAM, ~30 SH-4 cycles per frame (control rate only).
- **Do:** call `al_duck_step()` once per frame and pass `is_loud_impulse = true` only for high-energy transients outdoors.
- **Do not:** send quiet footsteps into an outdoor reverb tail.
