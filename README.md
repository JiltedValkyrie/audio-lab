# Audio Lab for Dreamcast

A Sega Dreamcast audio library built around the **AICA** sound chip and its 128-step DSP. Provides 3D positional voice pooling, per-room AICA DSP reverb with boot-time safety probes, priority bus ducking, and header-only **Stereo**, **Pro Logic II**, and **Binaural Headphone** spatial output.

Designed to be easy for developers to integrate **and** clear enough for AI coding agents to follow without guesswork.

---

## Repository Layout

| Path | What Is In It |
|---|---|
| `src/core/` | AICA register layer (`aica_reg`), shadow register cache (`al_shadow`), DSP boot probe & room reverb engine (`al_dsp`, `al_dsp_data`), positional voice pool (`al_pool`), ambient room beds (`al_bed`), mailbox & listener physics (`al_mbox`, `al_phys`, `al_rooms`, `al_sched`). |
| `src/effects/` | Header-only SH4ZAM spatial effects: `al_pl2.h` (Pro Logic II-compatible Hilbert matrix surround), `al_binaural.h` (Stereo / PLII / Woodworth ITD+ILD+LPF Binaural Headphones), `al_env_preset.h` (5 acoustic room presets with selective outdoor reverb gating). |
| `src/attenuation/` | Header-only load-time gain (`al_gain.h`) and priority bus ducking / tinnitus deafness (`al_duck.h`). |
| `src/demo/` | Two showcases: `walk` (first-person walkable room demo) and `knock` (scripted listening showcase). |
| `src/apps/` | Standalone test programs (`main.c`, `t0_lock.c`). |
| `tests/` | Host unit tests: `al_binaural_test.c`, `al_pl2_test.c`, `al_env_preset_test.c`, `al_duck_test.c`. |
| `wiki/` | Hardware ledgers, methods, module docs, and maturity status. Start at [wiki/README.md](wiki/README.md). |

---

## Quickstart: Header-Only Integration

The effects and attenuation headers are host-portable and require only **SH4ZAM** on the include path:

```text
-I<audio-lab>/src/effects
-I<audio-lab>/src/attenuation
-I<audio-lab>/src/core
-I<sh4zam>/include
```

### 3-Mode Spatial Output (`al_binaural.h` & `al_pl2.h`)

```c
#include "al_binaural.h"
#include "al_pl2.h"

/* 1. Choose listening mode: */
/*    AL_OUTPUT_STEREO              -> TV / 2.0 speakers (clean pan, rear buses muted) */
/*    AL_OUTPUT_PLII_RECEIVER       -> AV receiver / Pro Logic II decoder (Lt/Rt)      */
/*    AL_OUTPUT_HEADPHONES_BINAURAL -> Stereo headphones (Woodworth ITD + ILD + LPF)   */
al_output_mode_t mode = AL_OUTPUT_STEREO;

/* 2. Compute spatial cues at voice start or listener move (0% per-sample SH-4 CPU): */
al_binaural_cue_t cue;
al_binaural_place(mode, azimuth_rad /* 0 = front, +PI/2 = right */, &cue);

/* 3. For PLII receiver mode, initialize the Hilbert pair once and encode 5.0 -> Lt/Rt: */
al_pl2_hilbert_t pl2;
al_pl2_hilbert_init(&pl2);

float lt, rt;
al_pl2_encode_sample(&pl2, &cue.pl2_weights, &lt, &rt);
```

### Acoustic Presets & Bus Ducking (`al_env_preset.h` & `al_duck.h`)

```c
#include "al_env_preset.h"
#include "al_duck.h"

const al_env_preset_t *env = al_env_preset_get(AL_ENV_OUTDOOR_SELECTIVE);
uint8_t send = al_env_reverb_send(env, is_loud_impulse);

al_duck_state_t duck;
al_duck_init(&duck);
al_duck_step(&duck, dt);
```

---

## Building the Full Demo Programs

1. Install **KallistiOS (KOS)** (built with `-m4-single`), its `sh-elf` toolchain, and `mkdcdisc` outside this repository.
2. Copy `config/config.example.cfg` to `config/config.local` and fill in your local paths (`KOS_BASE`, `KOS_CC_BASE`, `MKDCDISC`). `config/config.local` is git-ignored.
3. Fetch pinned dependencies:
   ```bash
   git submodule update --init
   python tools/fresh_deps.py --ensure
   ```
4. Build with `tools/build.ps1` (select demo via `APP=game_app`, `APP=knock`, `APP=knock_screen_app`, `APP=main`, or `APP=t0_lock`).

---

## Agent Rules & Hardware Notes

- **Host-test first:** Every change to `src/effects/` or `src/attenuation/` should pass its host test in `tests/`.
- **SH4ZAM math only:** Use `shz_*` primitives; do not introduce `<math.h>` calls in runtime audio headers.
- **ABI guard:** Always build Dreamcast binaries with `-m4-single` (never `-m4-single-only`).
- **Headphone rule:** Never feed `AL_OUTPUT_PLII_RECEIVER` anti-phase rear buses into headphones — without a matrix decoder they fold wide/hollow instead of behind. Use `AL_OUTPUT_HEADPHONES_BINAURAL` paired with the AICA room ring (`al_dsp.h`).
- **Hardware honesty:** Check `wiki/status/maturity.md` before assuming any module or DSP path is confirmed on physical Dreamcast hardware.

---

## Credits & License

- **License:** MIT License. See [LICENSE](LICENSE).
- **Third-party notices:** See `THIRD_PARTY_NOTICES.md`.
- **AICAflow** (`github.com/dfchil/AICAflow`, MIT) published AICA DSP documentation and hardware test reports that informed our float reverb format. No code was copied.
