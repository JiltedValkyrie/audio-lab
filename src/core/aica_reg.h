/* SH-4 direct access to the AICA registers over G2, for what KOS has no call for: key-on of several voices in ONE KYONEX write,
 * the per-voice words 0x20 / 0x24 / 0x28, and a bulk write for the DSP tables later.
 * KOS path first: sample RAM (snd_mem_malloc, spu_memload), voice setup and stop (AICA_CMD_CHAN, AICA_CH_START_DELAY, snd_sfx_stop).
 * This module only adds what that path lacks. G2 access is KOS g2_read_32 / g2_write_32 / g2_fifo_wait (4 bytes at a time, low 16 bits valid).
 * Cost (ESTIMATE, a G2 write time is a figure from reports, not a measurement of ours): RAM 0, AICA RAM 0, one G2 write ~ a few hundred ns, a read can stall the buses up to 16 us.
 * Offsets: KATAM4RI wiki/hardware/aica-registers.md (KOS aica.c + Corlett); anything not in that list says UNVERIFIED. Evidence tags live in wiki/, not here.
 * Hazards:
 *  - KOS aica_play() writes word 0x28 = lpoff ON (filter off) and 0x24 DISDL = 0xF at every START; rewrite them AFTER the start has landed.
 *  - KOS AICA_CH_CMD_UPDATE rewrites 0x24, TL (word 0x28 high byte) and pitch: never send it to a voice this module owns.
 *  - A KYONEX write is global: it keys on every voice with KYONB = 1 and keys off every voice with KYONB = 0 (Corlett). KOS STOP and START both write it.
 */
#ifndef AICA_REG_H
#define AICA_REG_H

#include <stddef.h>
#include <stdint.h>

#define AICA_REG_BASE       0xA0700000u    /* KOS hardware/spu.c SNDREGADDR */
#define AICA_VOICE_STRIDE   0x80u
#define AICA_VOICE_OFF(ch, w) ((uint32_t)(ch) * AICA_VOICE_STRIDE + (w))

/* word offsets inside a voice block */
#define AICA_V_PLAY     0x00u   /* KYONEX 15, KYONB 14, SSCTL 10, LPCTL 9, PCMS 8-7, SA bits 22-16 in 6-0 */
#define AICA_V_SA_LO    0x04u   /* SA bits 15-0 */
#define AICA_V_SEND     0x20u   /* IMXL level + ISEL bus (SysArc Table 8-21). Bit positions UNVERIFIED: raw word only */
#define AICA_V_DIRECT   0x24u   /* DISDL 11-8, DIPAN 4-0 */
#define AICA_V_LPF      0x28u   /* TL 15-8, voff 6, lpoff 5, Q 4-0 */

#define AICA_PLAY_KYONEX 0x8000u
#define AICA_PLAY_KYONB  0x4000u

/* most voices one call keys together: the SH-4 may not write more than 8 words before the G2 FIFO is checked */
#define AICA_KEY_MAX     6u

uint32_t aica_rd(uint32_t off);                 /* register word, low 16 bits */
void aica_wr(uint32_t off, uint32_t v);

void aica_voice_direct(int ch, int disdl, int dipan);   /* DISDL 0..15 (15 = full), DIPAN 0..31 (0 or 16 = centre, 15 full right, 31 full left) */
void aica_voice_tl(int ch, int tl);                     /* TL 0..255, 0 = full level */
void aica_voice_lpf(int ch, int on, int q);             /* on = 1 clears lpoff; q 0..31. The cutoff envelope words are NOT set here (UNVERIFIED) */
void aica_voice_send_raw(int ch, uint32_t word);        /* word 0x20 as given */

/* Key on voices chs[0..n), n <= AICA_KEY_MAX. Every voice must already be set up by KOS with AICA_CH_START_DELAY (KYONB = 0).
 * single: KYONB written on every voice, then ONE KYONEX write (Q64: that this keys them in one sample is REPORTED, OPEN).
 * each: a KYONEX write per voice, the way KOS aica_sync_play does it. Returns 0, or -1 on bad arguments. */
int aica_keyon_single(const uint8_t *chs, unsigned n);
int aica_keyon_each(const uint8_t *chs, unsigned n);

/* Key off voices chs[0..n), n <= AICA_KEY_MAX: KYONB = 0 written on every voice, then ONE KYONEX write, all inside one g2_lock. KOS snd_sfx_stop (aica_stop) writes
 * KYONEX once per voice; whether such a strobe restarts a finished sibling that still has KYONB = 1 is UNVERIFIED (wiki/hardware/ledger-aica.md). Returns 0, or -1 on bad arguments. */
int aica_keyoff_single(const uint8_t *chs, unsigned n);

/* Bulk word write for the DSP tables. Checks the G2 FIFO every 8 words (KOS g2_write_block_32 + g2_fifo_wait). */
void aica_dsp_write(uint32_t off, const uint32_t *w, size_t n);

/* DSP part. OFFSETS only, from AICA_REG_BASE (Corlett notes, flycast dsp.cpp as reading aid). Never a full address, never the ARM-side 0x0080xxxx view.
 * Every table word is one 32-bit G2 write, low 16 bits valid. MPRO bit layout is a reading-aid claim: check it against the first capture. */
#define AICA_FX_MIX_BASE   0x2000u   /* 16 words, one per MIXS bus: EFSDL bits 11-8, EFPAN bits 4-0 (3 dB per step) */
#define AICA_FX_BUSES      16u
#define AICA_RING_REG      0x2804u   /* RBL bits 14-13 (0 = 8K, 1 = 16K, 2 = 32K, 3 = 64K words), RBP bits 11-0. WRITE-ONLY: the ring is checked by its DATA */
#define AICA_DSP_COEF      0x3000u   /* 128 words, 13-bit value in bits 15-3 */
#define AICA_DSP_COEF_N    128u
#define AICA_DSP_MADRS     0x3200u   /* 64 words, 16-bit word-unit address */
#define AICA_DSP_MADRS_N   64u
#define AICA_DSP_MPRO      0x3400u   /* 128 steps x 4 words (16-bit pieces, HIGH piece first), stride 16 bytes */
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

/* MPRO field builders (one step = 64 bit). Field positions per Corlett / flycast: UNVERIFIED until the first capture. */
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

/* Zero all 128 MPRO steps (an all-zero step writes nothing: TWT, IWT, MWT, EWT all 0). First call in main, BEFORE any snd_init, so a stale program from a
 * previous run cannot write into sound RAM while the KOS driver loads. Returns 0. */
int aica_dsp_mpro_zero(void);

/* Load n steps (n <= 128) and zero the rest, so the program is always exactly what the caller gave. Returns 0, or -1 on bad arguments. */
int aica_dsp_mpro_load(const uint64_t *steps, unsigned n);

/* Read one step back (a G2 read per piece: boot checks only, a read can stall the buses up to 16 us). */
uint64_t aica_dsp_mpro_read(unsigned step);

/* COEF: caller gives the 13-bit value, the function puts it in bits 15-3. MADRS: 16-bit word-unit value as is. first + n inside the table, else -1. */
int aica_dsp_coef_load(unsigned first, const uint16_t *v13, unsigned n);
int aica_dsp_madrs_load(unsigned first, const uint16_t *v, unsigned n);

/* Ring: rbp = base in ring units (12 bit), rbl = AICA_RING_RBL_*. Write-only registers. */
void aica_dsp_ring_set(unsigned rbp, unsigned rbl);

/* Effect-return mix per MIXS bus: efsdl 0..15 (level, 3 dB per step, 0 = silent), efpan 0..31 (same coding as DIPAN). */
void aica_fx_bus(unsigned bus, unsigned efsdl, unsigned efpan);

#endif
