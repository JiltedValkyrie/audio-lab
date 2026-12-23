---
title: Acoustic environment presets (al_env_preset.h)
tags: [module, aica, dsp, reverb, effects]
updated: 2026-12-22
sources: [src/effects/al_env_preset.h, tests/al_env_preset_test.c]
---
# Acoustic environment presets (`src/effects/al_env_preset.h`)

**What you will learn:** how to pick one of five reusable room reverb classes and gate outdoor reverb sends so footsteps stay dry while gunshots get a tail.
**For:** game audio programmers using the AICA DSP on Dreamcast.

For priority bus ducking, underwater muffle, blast deafness, and directional microphone shaping, see [bus-ducking.md](bus-ducking.md) (`src/attenuation/al_duck.h`).

## Five room presets (`al_env_preset_id_t`)

| Preset | Delay class | Send (`IMXL`) | Selective dry | RT60 (ms) | Wet gain | Default LPF (Hz) |
|---|---|---|---|---|---|---|
| `AL_ENV_OUTDOOR_SELECTIVE` | 0 | 2 | Yes | 420 | 0.157 | 18000 |
| `AL_ENV_INDOOR_MEDIUM` | 1 | 2 | No | 750 | 0.157 | 16000 |
| `AL_ENV_CAVERN_HANGAR` | 1 | 4 | No | 1400 | 0.252 | 12000 |
| `AL_ENV_SILO_TUNNEL` | 2 | 5 | No | 2100 | 0.315 | 10000 |
| `AL_ENV_ETHEREAL_SPACE` | 2 | 3 | No | 3200 | 0.189 | 14000 |

In `AL_ENV_OUTDOOR_SELECTIVE`, `al_env_reverb_send(preset, is_loud_impulse)` returns `0` for quiet footsteps, UI, and dialogue while forwarding loud impulses (gunshots, explosions) to the DSP ring.

## Recommended settings

- **Start with:** `AL_ENV_OUTDOOR_SELECTIVE` for outdoor stages, `AL_ENV_INDOOR_MEDIUM` for rooms and caves.
- **Cost:** 0 KB VRAM, integer lookup per voice start.
- **Do:** pass `is_loud_impulse = true` only for high-energy transients outdoors.
- **Do not:** send quiet footsteps into an outdoor reverb tail.
