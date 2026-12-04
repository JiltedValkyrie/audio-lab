/* aica_reg.h: SH-4 direct access to the AICA registers over G2, for what KOS has no call for.
 *
 * KOS stays the path for sample RAM, voice setup and stop. This adds key on and key off of
 * several voices in one KYONEX write, the per-voice words 0x20, 0x24 and 0x28, a bulk write for
 * the DSP tables, and the DSP register map with its MPRO field builders. Offsets only, from
 * AICA_REG_BASE. Hazards: KOS START rewrites 0x24 and 0x28, KOS UPDATE also the pitch, and a
 * KYONEX write is global. Sources, hazards and what is not checked: wiki/modules/aica-reg.md.
 *
 * Use: aica_dsp_mpro_zero first in main, before snd_init. Voices set up by KOS with
 * AICA_CH_START_DELAY, then aica_keyon_single / aica_keyoff_single; DSP tables through the
 * aica_dsp_* loaders.
 */
#ifndef AICA_REG_H
#define AICA_REG_H

#include <stddef.h>
#include <stdint.h>

#define AICA_REG_BASE       0xA0700000u    /* KOS hardware/spu.c SNDREGADDR */
#define AICA_VOICE_STRIDE   0x80u
#define AICA_VOICE_OFF(ch, w) ((uint32_t)(ch) * AICA_VOICE_STRIDE + (w))

/* word offsets inside a voice block */
#define AICA_V_PLAY     0x00u   /* KYONEX 15, KYONB 14, SSCTL 10, LPCTL 9, PCMS 8-7,
                                   SA bits 22-16 in 6-0 */
#define AICA_V_SA_LO    0x04u   /* SA bits 15-0 */
#define AICA_V_SEND     0x20u   /* IMXL level + ISEL bus, written as a raw word */
#define AICA_V_DIRECT   0x24u   /* DISDL 11-8, DIPAN 4-0 */
#define AICA_V_LPF      0x28u   /* TL 15-8, voff 6, lpoff 5, Q 4-0 */

#define AICA_PLAY_KYONEX 0x8000u
#define AICA_PLAY_KYONB  0x4000u

/* most voices one call keys together: the SH-4 may not write more than 8 words before the G2
 * FIFO is checked */
#define AICA_KEY_MAX     6u

/* Register word at off, low 16 bits (a G2 read: it can stall the bus). */
uint32_t aica_rd(uint32_t off);

/* Writes v to the register word at off. */
void aica_wr(uint32_t off, uint32_t v);

/* DISDL 0..15 (15 full), DIPAN 0..31 (0 or 16 centre, 15 full right, 31 full left);
 * read-modify-write. */
void aica_voice_direct(int ch, int disdl, int dipan);

/* TL 0..255, 0 full level; read-modify-write. */
void aica_voice_tl(int ch, int tl);

/* on 1 clears lpoff; q 0..31. The cutoff envelope words are not set here. */
void aica_voice_lpf(int ch, int on, int q);

/* Word 0x20 as given. */
void aica_voice_send_raw(int ch, uint32_t word);

/* Key on voices chs[0..n), n <= AICA_KEY_MAX, each already set up by KOS with
 * AICA_CH_START_DELAY (KYONB = 0). single: KYONB written on every voice, then one KYONEX write.
 * each: a KYONEX write a voice, as KOS aica_sync_play does. Returns 0, or -1 on bad arguments. */
int aica_keyon_single(const uint8_t *chs, unsigned n);
int aica_keyon_each(const uint8_t *chs, unsigned n);

/* Key off voices chs[0..n), n <= AICA_KEY_MAX: KYONB = 0 written on every voice, then one KYONEX
 * write, all inside one g2_lock. Returns 0, or -1 on bad arguments. */
int aica_keyoff_single(const uint8_t *chs, unsigned n);

/* Bulk word write for the DSP tables; checks the G2 FIFO every 8 words. */
void aica_dsp_write(uint32_t off, const uint32_t *w, size_t n);

/* DSP part: offsets from AICA_REG_BASE. Every table word is one 32-bit G2 write, low 16 bits
 * valid. */
#define AICA_FX_MIX_BASE   0x2000u   /* 16 words, one per MIXS bus: EFSDL bits 11-8, EFPAN bits
                                        4-0 (3 dB per step) */
#define AICA_FX_BUSES      16u
#define AICA_RING_REG      0x2804u   /* RBL bits 14-13 (0 = 8K, 1 = 16K, 2 = 32K, 3 = 64K words),
                                        RBP bits 11-0; write-only */
#define AICA_DSP_COEF      0x3000u   /* 128 words, 13-bit value in bits 15-3 */
#define AICA_DSP_COEF_N    128u
#define AICA_DSP_MADRS     0x3200u   /* 64 words, 16-bit word-unit address */
#define AICA_DSP_MADRS_N   64u
#define AICA_DSP_MPRO      0x3400u   /* 128 steps x 4 words (16-bit pieces, high piece first),
                                        stride 16 bytes */
#define AICA_DSP_STEPS     128u
#define AICA_DSP_TEMP      0x4000u   /* 128 x 24 bit */
#define AICA_DSP_MEMS      0x4400u   /* 32 x 24 bit */
#define AICA_DSP_MIXS      0x4500u   /* 16 x 20 bit */
#define AICA_DSP_EFREG     0x4580u   /* 16 x 16 bit */
#define AICA_DSP_EXTS      0x45C0u

#define AICA_RING_RBL_8K   0u
#define AICA_RING_RBL_16K  1u
#define AICA_RING_RBL_32K  2u
#define AICA_RING_RBL_64K  3u

/* MPRO field builders (one step = 64 bit), field positions per Corlett and flycast. */
#define MPRO_TRA(x)   ((uint64_t)((x) & 0x7Fu) << 57)
#define MPRO_TWT      ((uint64_t)1 << 56)
#define MPRO_TWA(x)   ((uint64_t)((x) & 0x7Fu) << 49)
#define MPRO_XSEL(x)  ((uint64_t)((x) & 1u) << 47)
#define MPRO_YSEL(x)  ((uint64_t)((x) & 3u) << 45)
#define MPRO_IRA(x)   ((uint64_t)((x) & 0x3Fu) << 39)
#define MPRO_IWT      ((uint64_t)1 << 38)
#define MPRO_IWA(x)   ((uint64_t)((x) & 0x1Fu) << 33)
#define MPRO_TABLE    ((uint64_t)1 << 31)
#define MPRO_MWT      ((uint64_t)1 << 30)
#define MPRO_MRD      ((uint64_t)1 << 29)
#define MPRO_EWT      ((uint64_t)1 << 28)
#define MPRO_EWA(x)   ((uint64_t)((x) & 0xFu) << 24)
#define MPRO_ADRL     ((uint64_t)1 << 23)
#define MPRO_FRCL     ((uint64_t)1 << 22)
#define MPRO_SHFT(x)  ((uint64_t)((x) & 3u) << 20)
#define MPRO_YRL      ((uint64_t)1 << 19)
#define MPRO_NEGB     ((uint64_t)1 << 18)
#define MPRO_ZERO     ((uint64_t)1 << 17)
#define MPRO_BSEL     ((uint64_t)1 << 16)
#define MPRO_NOFL     ((uint64_t)1 << 15)
#define MPRO_MASA(x)  ((uint64_t)((x) & 0x3Fu) << 9)
#define MPRO_ADREB    ((uint64_t)1 << 8)
#define MPRO_NXADR    ((uint64_t)1 << 7)

/* Zeroes all 128 MPRO steps (an all-zero step writes nothing). First call in main, before any
 * snd_init, so a stale program cannot write into sound RAM while the KOS driver loads.
 * Returns 0. */
int aica_dsp_mpro_zero(void);

/* Loads n steps (n <= 128) and zeroes the rest, so the program is exactly what the caller gave.
 * Returns 0, or -1 on bad arguments. */
int aica_dsp_mpro_load(const uint64_t *steps, unsigned n);

/* Reads one step back (a G2 read a piece: boot checks only). 0 for a step out of range. */
uint64_t aica_dsp_mpro_read(unsigned step);

/* COEF words first..first + n - 1: the caller gives the 13-bit value, placed in bits 15-3.
 * Returns 0, or -1 when out of the table or v13 is NULL. */
int aica_dsp_coef_load(unsigned first, const uint16_t *v13, unsigned n);

/* MADRS words first..first + n - 1, 16-bit word-unit values as is. Returns 0, or -1. */
int aica_dsp_madrs_load(unsigned first, const uint16_t *v, unsigned n);

/* Ring: rbp = base in ring units (12 bit), rbl = AICA_RING_RBL_*. Write-only registers. */
void aica_dsp_ring_set(unsigned rbp, unsigned rbl);

/* Effect-return mix of MIXS bus: efsdl 0..15 (level, 3 dB a step, 0 silent), efpan 0..31 (as
 * DIPAN). */
void aica_fx_bus(unsigned bus, unsigned efsdl, unsigned efpan);

#endif
