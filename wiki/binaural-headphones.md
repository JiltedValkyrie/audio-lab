# 3-Mode Spatial Audio & Headphone Binaural (`al_binaural.h`)

Selects between TV stereo, Pro Logic II receiver surround, and AICA-native headphone
binaural spatialization without anti-phase rear cancellation or per-sample SH-4 CPU cost.

## Output Modes (`al_output_mode_t`)

| Mode | Best for | Rear handling |
|---|---|---|
| `AL_OUTPUT_STEREO` | TV / 2.0 speakers | Clean constant-power pan; rear anti-phase buses muted |
| `AL_OUTPUT_PLII_RECEIVER` | AV receiver / PLII decoder | 5.0 weights for `al_pl2.h` (`Lt/Rt` matrix surround) |
| `AL_OUTPUT_HEADPHONES_BINAURAL` | Stereo headphones | Woodworth ITD, ILD, far-ear LPF shadow, rear pinna darkening, wet boost |

## Binaural Cues (at 44.1 kHz)

- **ITD (Woodworth spherical head, `a = 0.0875 m`, `c = 343 m/s`):** up to `~28.9` samples
  (`0.655 ms`) delay on the far ear at `+/- 90°`.
- **ILD & Head Shadow:** far-ear gain drops from `1.0` to `0.35`, far-ear AICA FLV low-pass
  drops from `18 kHz` to `2.2 kHz`.
- **Rear Pinna & Externalization:** rear hemisphere (`cos(az) < 0`) softens both ears' LPF
  ceiling toward `4.8 kHz` and raises room-reverb send (`wet_boost` `1.0 -> 1.45`).

## Recommended settings

- Default to `AL_OUTPUT_STEREO` on first boot and expose all three modes in the Audio
  options menu.
- Compute `al_binaural_place()` only when a sound starts or the listener moves (~40 SH-4
  cycles per voice move, 0% per-sample SH-4 CPU).
- Pair `AL_OUTPUT_HEADPHONES_BINAURAL` with the AICA room ring (`al_dsp.h`) so `wet_boost`
  pushes rear cues outside the head.

## Pitfalls

- Do not feed `AL_OUTPUT_PLII_RECEIVER` anti-phase rear buses into headphones: without a
  matrix decoder, sounds behind the listener fold wide or hollow instead of behind.
