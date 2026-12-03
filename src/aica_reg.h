/* SH-4 direct access to the AICA registers over G2, for what KOS has no call for: key-on of several voices in ONE KYONEX write,
 * the per-voice words 0x20 / 0x24 / 0x28, and a bulk write for the DSP tables later.
 * KOS path first: sample RAM (snd_mem_malloc, spu_memload), voice setup and stop (AICA_CMD_CHAN, AICA_CH_START_DELAY, snd_sfx_stop).
 * This module only adds what that path lacks. G2 access is KOS g2_read_32 / g2_write_32 / g2_fifo_wait (4 bytes at a time, low 16 bits valid).
 * Cost (EST, G2 write cost not measured): RAM 0, AICA RAM 0, one G2 write ~ a few hundred ns, a read can stall the buses up to 16 us.
 * NOT RUN. Offsets: KATAM4RI wiki/hardware/aica-registers.md (KOS aica.c + Corlett); anything not in that list says UNVERIFIED.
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
 * single: KYONB written on every voice, then ONE KYONEX write (Q64: that this keys them in one sample is REPORTED, not run).
 * each: a KYONEX write per voice, the way KOS aica_sync_play does it. Returns 0, or -1 on bad arguments. */
int aica_keyon_single(const uint8_t *chs, unsigned n);
int aica_keyon_each(const uint8_t *chs, unsigned n);

/* Bulk word write for the DSP tables (COEF, MADRS, MPRO). Checks the G2 FIFO every 8 words. Offsets of the tables are NOT in this module yet:
 * COEF is 128 words at 0x3000 (Parity, from Corlett); MADRS and MPRO offsets are UNVERIFIED. Nothing calls this before the DSP tests. */
void aica_dsp_write(uint32_t off, const uint32_t *w, size_t n);

#endif
