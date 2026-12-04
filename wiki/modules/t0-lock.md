---
title: Lock null test (t0_lock)
tags: [module, app, aica, test]
updated: 2026-12-04
sources: [src/apps/t0_lock.c, Makefile (APP=t0_lock)]
---
# Lock null test (t0_lock)

**What you will learn:** how the T0 program asks whether two AICA voices key on in the same sample, what each phase plays, the numbers behind the by-ear judgement, and its status.
**For:** anyone reviving the key-on timing question (Q64) or reusing its voice setup.

Status: retired as a listening test, code kept (tracker F-AUD-T0). Key-on timing between voices is Q64, OPEN: an emulator's model of it is REPORTED, not evidence about the chip. Built with `APP=t0_lock` (tools/build.ps1 -App t0_lock).

## How it works

Voice P plays the knock S, voice N plays its exact negation SN, same level, both centre. Locked: P + N cancel and the output is silent. One output sample apart (22.7 us) leaves the knock's difference signal. The test sound is the knock: no tones, sweeps or noise (TD-20).

Phases, one A press each; the list repeats until START. Each: 1 s quiet, one knock (0.3 s), 1 s quiet. B mutes every voice at once; nothing starts without A. Judged by ear, so the faintest comes first and the volume is set from it:

| Phase | Voices | Expect |
|---|---|---|
| CAL | P + N1, N1 = SN advanced 1 source sample (2 output samples, 45.4 us) | the known error: a faint click, 18.7 dB under the knock RMS |
| NULL1 | P + N, one KYONEX write (`aica_keyon_single`, the Q64 method) | silence, or far quieter than CAL |
| NULL2 | P + N, a KYONEX write per voice (`aica_keyon_each`, how KOS `aica_sync_play` keys) | silence, or far quieter than CAL |
| REF | P alone | one full knock, the loudest |

By ear: if CAL is clearly audible, a 1-output-sample miss is only 6 dB under CAL and is audible too, while a locked pair is silent: the difference is readable. If CAL itself is not audible, the test says nothing (TV or DAC hiss, room noise). A line-out recording would add numbers (NULL peak -65 dBFS or lower = 20 dB under a 1-sample miss) but is not needed for a yes or no.

## Numbers

Host calculation on the sample set (fractional delay by FFT phase; E at -18 dBFS peak, 22,050 Hz, 6,615 samples; knock energy 98 % under 1 kHz, 82 % at 200-500 Hz). All ESTIMATE.

| Case | Residual |
|---|---|
| Knock | peak -18.0 dBFS, RMS -40.7 dBFS |
| CAL (2 output samples) | RMS -18.7 dB, peak -17.7 dB under the knock: -35.7 dBFS peak |
| 1 output sample (a real lock miss) | RMS -24.7 dB, peak -23.7 dB under the knock: -41.7 dBFS peak, 6 dB under CAL |
| 2 source samples (4 output) | RMS -12.7 dB |

## Details

| Part | Rule | Status |
|---|---|---|
| Samples | T0_S.PCM (S) and T0_SN.PCM (SN), raw PCM16 little-endian mono 22,050 Hz, staged on the disc root by the image build, never in git. Missing, unequal, or SN not the exact negation of S: the test refuses and says so | FACT (code) |
| Voice setup | KOS AICA_CMD_CHAN + AICA_CH_START_DELAY (set up, not keyed); the SA low word is poisoned first so a stale match from the last phase cannot pass the ready check; ready = SA words match and KYONB still 0, waited up to 100 ms, then 20 ms margin for the rest of the voice | FACT (code) |
| Mute | TL 255 on both (a register write), KOS stops, 60 ms for the driver to write them, TL back to 0. A finished knock voice keeps KYONB = 1 (Q66), so every phase ends here | FACT (code) |
| Cost | RAM about 13 KB staging (freed after each load); sound RAM 39,744 B (3 × 13,248 B, 38.8 KiB); AICA channels 2 of 64; no stream, no PVR; disc read once at start, never in a phase | ESTIMATE |
| The style pass of t0_lock.c (header, docs, braces, one statement and one declaration a line, numbers moved here) changes no code; the only byte change is the sound RAM print, now labelled KiB | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `snd_init`, `snd_mem_malloc` + `spu_memload`, `snd_sfx_chn_alloc`, `snd_sh4_to_aica` (AICA_CMD_CHAN + AICA_CH_START_DELAY), `snd_sfx_stop`, `fs_open` / `fs_read`; direct: `aica_keyon_single`, `aica_keyon_each`, `aica_voice_tl` (aica_reg.c). Controller via maple, text via bfont.

## Related

- [AICA register layer](aica-reg.md)
- [The Knock demo](knock.md)
