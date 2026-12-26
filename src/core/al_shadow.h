/* al_shadow.h: Audio Lab shadow registers, the per-voice AICA words kept in SH-4 RAM.
 *
 * A live change is then a write only, never a G2 read. Words: 0x18 pitch, 0x20 send, 0x24
 * direct, 0x28 TL and filter, 0x2C..0x3C FLV0..4 (one value, all five), 0x40 and 0x44 envelope
 * rates. A setter stores the word and marks it dirty when it changed or is not known to be on the
 * chip; a flush writes the dirty words in batches of at most 8 a G2 lock. Voices owned here must
 * never get KOS AICA_CH_CMD_UPDATE (it rewrites 0x24, 0x28 and the pitch). Details and costs:
 * wiki/modules/al-shadow.md.
 *
 * Use: on the audio thread only. al_sh_kos_start once a KOS START has landed on a voice; the
 * setters; then al_sh_flush (or al_sh_flush_voice) to put the changes on the chip.
 */
#ifndef AL_SHADOW_H
#define AL_SHADOW_H

#include <stdint.h>

#define AL_SH_VOICES 64

/* After KOS START (AICA_CMD_CHAN) has landed on ch, or once at boot for a voice we will own:
 * takes what KOS aica.c writes at every start (byte 0x28 = 0x24: low-pass off, Q 4; byte 0x25 =
 * 0x0F: DISDL full) and marks every word not known, so the next setter always writes. */
void al_sh_kos_start(int ch);

/* Word 0x20 as given (IMXL << 4 | ISEL). */
void al_sh_send(int ch, uint16_t word);

/* Word 0x24 = DISDL << 8 | DIPAN. */
void al_sh_direct(int ch, int disdl, int dipan);

/* kosmos:node
   id: al.shadow.tl
   title: Shadow set TL
   call: al_sh_tl
   stage: step
   arg: ch int "Channel" min=0 max=63 default=0
   arg: tl int "TL" min=0 max=255 default=0
*/
/* Word 0x28 high byte (TL); the low byte is kept. */
void al_sh_tl(int ch, int tl);

/* Word 0x28 bits 5-0: low-pass off = !on, Q; TL and bits 6-7 kept. */
void al_sh_lpf(int ch, int on, int q);

/* Words 0x2C..0x3C, all five. */
void al_sh_flv(int ch, uint16_t flv);

/* Words 0x40 and 0x44 (envelope rates). */
void al_sh_rates(int ch, uint16_t r40, uint16_t r44);

/* Word 0x18 as given. */
void al_sh_pitch(int ch, uint16_t word);

/* kosmos:node
   id: al.shadow.flush
   title: Shadow flush
   call: al_sh_flush
   stage: step
   out: return int "G2 writes"
*/
/* Writes every dirty word; returns the number of G2 writes. */
unsigned al_sh_flush(void);

/* Writes only voice ch's dirty words; returns the number of G2 writes. */
unsigned al_sh_flush_voice(int ch);

/* The shadow word of slot AL_SH_* (host checks and diagnostics); 0 when out of range. */
uint16_t al_sh_get(int ch, unsigned slot);

enum {
    AL_SH_PITCH,
    AL_SH_SEND,
    AL_SH_DIRECT,
    AL_SH_LPF,
    AL_SH_FLV,
    AL_SH_R40,
    AL_SH_R44,
    AL_SH_SLOTS
};

#endif
