/* Audio Lab shadow registers: the per-voice AICA words we own, kept in SH-4 RAM, so a live change is a write only, never a G2 read
 * (aica_reg.h: a read can stall the buses; the old aica_voice_* setters read-modify-write).
 * Words: 0x18 pitch (OCT/FNS), 0x20 send, 0x24 direct, 0x28 TL/filter, 0x2C..0x3C FLV0..4 (one value, all five the same), 0x40 and 0x44 envelope rates.
 * A setter stores the new word and marks it dirty only when it changed (or the word is not known to be on the chip); al_sh_flush writes the dirty words,
 * at most 8 per g2_lock, each batch closed by g2_fifo_wait (the 8-write rule, wiki AICA-022).
 * Audio thread only (the sole AICA writer). Voices this module owns must never get KOS AICA_CH_CMD_UPDATE (it rewrites 0x24, 0x28 and pitch).
 * Cost: static RAM 1,024 B (64 voices x 7 words x 2 B = 896 B + 64 B dirty mask + 64 B known mask; sh-elf-size bss 1,024), code 1,515 B, AICA RAM 0, DSP steps 0, VRAM 0.
 */
#ifndef AL_SHADOW_H
#define AL_SHADOW_H

#include <stdint.h>

#define AL_SH_VOICES 64

/* After KOS START (AICA_CMD_CHAN) has landed on ch, or once at boot for a voice we will own: the shadow takes what KOS aica.c writes at every start
 * (byte 0x28 = 0x24: lpoff on, Q 4; byte 0x25 = 0x0F: DISDL full) and treats every word as not known, so the next setter always writes. */
void al_sh_kos_start(int ch);

void al_sh_send(int ch, uint16_t word);              /* word 0x20 as given (IMXL << 4 | ISEL) */
void al_sh_direct(int ch, int disdl, int dipan);     /* word 0x24 = DISDL << 8 | DIPAN */
void al_sh_tl(int ch, int tl);                       /* word 0x28 high byte, low byte kept */
void al_sh_lpf(int ch, int on, int q);               /* word 0x28 bits 5-0: lpoff = !on, Q; TL and bit 6-7 kept */
void al_sh_flv(int ch, uint16_t flv);                /* words 0x2C..0x3C, all five */
void al_sh_rates(int ch, uint16_t r40, uint16_t r44);
void al_sh_pitch(int ch, uint16_t word);             /* word 0x18 as given */

unsigned al_sh_flush(void);                          /* writes every dirty word; returns the number of G2 writes */
unsigned al_sh_flush_voice(int ch);                  /* only this voice's dirty words */

uint16_t al_sh_get(int ch, unsigned slot);           /* host checks and diagnostics: the shadow word, slot AL_SH_* */

enum { AL_SH_PITCH, AL_SH_SEND, AL_SH_DIRECT, AL_SH_LPF, AL_SH_FLV, AL_SH_R40, AL_SH_R44, AL_SH_SLOTS };

#endif
