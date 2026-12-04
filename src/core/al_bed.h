/* Audio Lab ambient beds: a few looping clips, one voice each, keyed once at load and left running; a silent bed is TL 255 (no key off, no restart click).
 * The caller sets a target TL and cutoff per bed from the listener's POSITION (walk demo: equal-power blend across a portal band); al_bed_tick only slews toward it
 * (AL_BED_SLEW_TL a 1 ms tick) so a jump in target never steps the level. Standing still holds; walking back reverses it.
 * Beds have no reverb send: ambience of the room the listener is in. A bed is centre unless
 * al_bed_place gives it a direction (the outside voice of an outdoor bed: direct pan and rear
 * bus toward the opening it is heard through).
 * Load: raw PCM16 mono, the whole file is the loop (loop seam baked by the stager, no edge fade here: base wave as is). At most 65,535 samples (KOS loop end is 16 bits).
 * KOS path: snd_sfx_chn_alloc, snd_mem_malloc, spu_memload, snd_sh4_to_aica (AICA_CMD_CHAN, loop = 1, AICA_CH_START_DELAY), key on aica_keyon_single,
 * register words through al_shadow.c. Audio thread only once it runs (the sole AICA writer); al_bed_load before it starts.
 * Cost (sh-elf-size): SH-4 RAM static 0.1 KB, AICA voices AL_BEDS, AICA RAM the clips (5.0 s at 11025 Hz = 110,250 B, 110,272 B with the 32 B rounding, each), DSP 0, VRAM 0.
 */
#ifndef AL_BED_H
#define AL_BED_H

#include <stdint.h>

#define AL_BEDS       7u          /* hall, corridor, small, wind in, wind out, rain in, rain out */
#define AL_BED_SLEW_TL  1u          /* TL units a 1 ms tick: 0.375 dB/ms, full 80 -> 255 in 175 ms only on a jump; walking moves the target far slower */
#define AL_BED_SLEW_FLV 8u          /* cutoff code units a 1 ms tick */
#define AL_BED_SILENT 255u
#define AL_BED_OPEN   0x1F95u      /* flv(11000) */
#define AL_BED_CENTRE 0xFFu        /* al_bed_place: centre, full direct level, no bus */


int  al_bed_load(unsigned i, const char *path, uint16_t freq);   /* 0 ok and looping silent, -1 missing (that bed stays silent) */
int  al_bed_share(unsigned i, unsigned src, uint16_t freq, uint32_t delay_ms);
                                     /* bed i: a second voice on bed src's clip, keyed delay_ms
                                        after the first al_bed_tick: the two loops run out of
                                        step. 0 ok, -1 none */
void al_bed_target(const uint8_t tl[AL_BEDS], const uint16_t flv[AL_BEDS]);   /* TL (AL_BED_SILENT = off), cutoff code (tools/knockgen.py flv, AL_BED_OPEN) */
void al_bed_tick(uint32_t now);                                  /* slew toward the target, 1 ms */
uint32_t al_bed_due_ms(uint32_t now);
                                     /* ms until al_bed_tick has work (a slew step or a delayed
                                        key on), 0xFFFFFFFF = none: the audio thread's deadline */
uint8_t al_bed_tl(unsigned i);                                   /* TL now (host check, diagnostics) */
void al_bed_place(unsigned i, uint8_t pan, int dsp);
                                     /* direction of bed i: al_pan index (direct pan and rear bus;
                                        the folded direct values when dsp is 0),
                                        AL_BED_CENTRE = centre.
                                        Writes only on a change. Audio thread. */
void al_bed_off(void);                                           /* TL 255 and key off every loaded bed */

#endif
