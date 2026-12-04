/* Audio Lab ambient beds: a few looping clips, one voice each, keyed once at load and left running; a silent bed is TL 255 (no key off, no restart click).
 * A room move sets a target TL and cutoff per bed; al_bed_tick ramps every bed there in AL_BED_STEPS steps (300 ms), beside the room reverb's COEF morph.
 * Beds are direct only (centre, no reverb send, no rear bus): ambience of the room the listener is in, not a source in it.
 * Load: raw PCM16 mono, the whole file is the loop (loop seam baked by the stager, no edge fade here: base wave as is). At most 65,535 samples (KOS loop end is 16 bits).
 * KOS path: snd_sfx_chn_alloc, snd_mem_malloc, spu_memload, snd_sh4_to_aica (AICA_CMD_CHAN, loop = 1, AICA_CH_START_DELAY), key on aica_keyon_single,
 * register words through al_shadow.c. Audio thread only once it runs (the sole AICA writer); al_bed_load before it starts.
 * Cost (sh-elf-size): SH-4 RAM static 0.1 KB, AICA voices AL_BEDS, AICA RAM the clips (5.0 s at 11025 Hz = 110,250 B, 110,272 B with the 32 B rounding, each), DSP 0, VRAM 0.
 */
#ifndef AL_BED_H
#define AL_BED_H

#include <stdint.h>

#define AL_BEDS       3u
#define AL_BED_STEPS  10u
#define AL_BED_STEP_MS 30u          /* 10 x 30 ms = 300 ms, the reverb morph's time */
#define AL_BED_SILENT 255u
#define AL_BED_OPEN   0x1F95u      /* flv(11000) */

typedef struct {
    uint8_t tl[AL_BEDS];                 /* AL_BED_SILENT = that bed off */
    uint16_t flv[AL_BEDS];               /* cutoff code (tools/knockgen.py flv); filter always on, AL_BED_OPEN = above what an 11025 Hz clip holds */
} al_bed_mix_t;

int  al_bed_load(unsigned i, const char *path, uint16_t freq);   /* 0 ok and looping silent, -1 missing (that bed stays silent) */
void al_bed_go(const al_bed_mix_t *to, uint32_t now);            /* ramp from where the beds are now to 'to' over 300 ms */
void al_bed_tick(uint32_t now);
void al_bed_off(void);                                           /* TL 255 and key off every loaded bed */

#endif
