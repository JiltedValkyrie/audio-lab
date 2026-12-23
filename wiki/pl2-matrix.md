# Pro Logic II-Compatible Matrix Surround (`al_pl2.h`)

5.0-to-2.0 matrix surround encoder for `audio-lab`, designed to run inside the AICA's
128-step DSP alongside the existing 44-step room reverb (`al_dsp_data.h`).

## Matrix Equation

```text
Lt = FL + 0.7071 * C - j * (0.8660 * SL + 0.5000 * SR)
Rt = FR + 0.7071 * C + j * (0.5000 * SL + 0.8660 * SR)
```

Where `j` is a wideband 90-degree phase shift produced by a 3-stage cascaded first-order
all-pass Hilbert pair (`al_pl2_hilbert_init()`).

## Recommended settings

- **Sample rate:** 44.1 kHz (native AICA rate).
- **Center gain:** `0.7071` (`-3 dB`), AICA 13-bit COEF word `al_pl2_coef_13bit(0.7071f)`.
- **Surround fold:** `0.8660 / 0.5000` asymmetric split (`SL` and `SR` separated cleanly by
  matrix decoders).
- **DSP budget:** ~24–30 instructions per sample, leaving >50 steps for room reverb and
  gameplay filters — at **0% SH-4 CPU cost**.

## Pitfalls

- Keep surround bus gains at or below unity before summing to prevent DSP overflow.
- Never run the phase shift on the host SH-4 when the AICA DSP is available.
