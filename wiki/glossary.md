---
title: Glossary
tags: [glossary]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md; Sega architecture document; Corlett notes]
---
# Glossary

**What you will learn:** what the terms on these pages mean.
**For:** anyone new to the sound chip or to matrix surround.

- **AICA:** the Dreamcast's sound chip: 64 voices, a DSP, an ARM7DI and 2 MB of sound RAM.
- **ARM7DI:** the sound chip's processor core.
- **ARM7fold:** our fixed-point maths library for the ARM7DI.
- **COEF:** the DSP's coefficient table (128 words, 13 bits).
- **MADRS:** the DSP's address table (64 words, 16 bits) that sets the ring offsets.
- **MPRO:** the DSP's microcode (128 steps of 64 bits).
- **MIXS:** the 16 input buses that sum the voices' DSP sends.
- **EFREG:** the 16 DSP outputs, each with a level and a pan to the output.
- **ISEL:** the field that picks one MIXS bus for a voice's DSP send. One bus per voice.
- **IMXL:** the level of a voice's DSP send.
- **DISDL, DIPAN:** a voice's direct-send level and pan. DIPAN is attenuation only.
- **TL:** channel attenuation, applied to both sides of a voice at once.
- **FNS, OCT:** the pitch fields. One FNS unit is 1.69 cents.
- **lpoff, voff:** bits in register 0x28: low-pass off, and volume off.
- **MRWINH:** the register at 0x2880 that inhibits sound-memory access by each device.
- **RBL, RBP:** the ring length and the ring's base, in the DSP's address register.
- **Odd step:** every second DSP step. Sound-RAM reads and writes are on odd steps only, per the Sega document (disputed; see AICA-033).
- **Ring:** a region of sound RAM that the DSP addresses with wrap-around. Used for delay lines.
- **Predelay:** a delay before the reverb's first reflections.
- **RT (RT60):** the time for a sound's tail to fall by 60 dB.
- **Lt, Rt:** the two channels of a matrix-encoded stereo pair.
- **Matrix encode:** folding five channels into Lt and Rt with fixed gains and phase shifts.
- **Pro Logic II (PLII):** a matrix decoder that recovers five channels from Lt and Rt.
- **Sign-only encode:** surround sent with signs and no phase shift.
- **90° network:** all-pass chains that give the surround a 90° phase shift.
- **Cs bus:** the centre-surround bus used for rear-centre sources.
- **FSCA, FIPR, FTRV:** SH-4 floating-point instructions (sine and cosine, dot product, matrix transform).
- **Probe:** a small DSP program that tests one fact by writing and reading back. See [probe safety](methods/dsp-probe-safety.md).
- **Ledger:** the table of facts with IDs and tags: [AICA ledger](hardware/ledger-aica.md).
