/* al_dsp_data.h: DSP engine data tables.
 *
 * Declares the reverb program (mono room tail + sign-only encode), the boot probe programs and
 * the sample edge fade that tools/knockgen.py writes into al_dsp_data.c, plus the probe and
 * filter constants. Preset COEF / MADRS tables belong to whoever uses the program.
 *
 * Use: al_dsp.c loads al_mpro and the probes; sample loaders apply al_fade at both ends.
 */
#ifndef AL_DSP_DATA_H
#define AL_DSP_DATA_H

#include <stdint.h>

#define AL_DSP_STEPS    44u     /* MPRO steps used of 128 */
#define AL_DSP_MADRS    14u

/* MIXS buses (the voice ISEL): 0 reverb feed, 1 Cs, 2 Ls, 3 Rs */
enum { AL_BUS_FEED, AL_BUS_CS, AL_BUS_LS, AL_BUS_RS };

extern const uint64_t al_mpro[AL_DSP_STEPS];
extern const uint64_t al_probe_mpro[2];        /* ring length probe (TABLE = 0) */
extern const uint64_t al_probe_mpro_rel[2];    /* relative and ring base probe (TABLE = 1) */
#define AL_FADE_N   44u     /* raised-cosine edge in samples, applied at load at both ends */
extern const uint16_t al_fade[AL_FADE_N];   /* 15-bit fraction, rising */

#define AL_PROBE_TEMP   0x123456u   /* marker in all 128 TEMP words */
#define AL_PROBE_COEF   0x0800u     /* 0.5 as 13 bit */
#define AL_PROBE_REL0   0x6800u     /* relative test MADRS word: marker 0xD000 B from RBP */
#define AL_PROBE_REL    0x6000u     /* ring base probe MADRS word: marker 0xC000 B from RBP */
#define AL_PROBE_WORD   0x091Au     /* model result (marker * 0.5) >> 8; any nonzero word passes */
#define AL_LPF_Q        4           /* 0x04 = 0 dB resonance (Corlett) */

#endif
