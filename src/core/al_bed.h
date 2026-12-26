/* al_bed.h: Audio Lab ambient beds, a few looping clips on one AICA voice each.
 *
 * Each bed is keyed once at load and left running; a silent bed sits at TL 255 (no key off, no
 * restart click). The caller sets a target TL and cutoff per bed from where the listener stands;
 * al_bed_tick slews toward it so a jump in the target never steps the level. Beds have no reverb
 * send. A bed is centre unless al_bed_place gives it a direction. Clips are raw PCM16 mono, the
 * whole file the loop. Details and costs: wiki/modules/al-bed.md.
 *
 * Use: al_bed_load (and al_bed_share) before the audio thread starts; then on the audio thread
 * only: al_bed_target and al_bed_place from the listener, al_bed_tick each pass, al_bed_due_ms
 * for its deadline, al_bed_off at the end.
 */
#ifndef AL_BED_H
#define AL_BED_H

#include <stdint.h>

#define AL_BEDS         7u          /* hall, corridor, small, wind in and out, rain in and out */
#define AL_BED_SLEW_TL  1u          /* TL units a 1 ms tick */
#define AL_BED_SLEW_FLV 8u          /* cutoff code units a 1 ms tick */
#define AL_BED_SILENT   255u
#define AL_BED_OPEN     0x1F95u     /* flv(11000) */
#define AL_BED_CENTRE   0xFFu       /* al_bed_place: centre, full direct level, no bus */

/* Loads path as bed i's loop at freq Hz, scaled by gain (al_gain.h, AL_GAIN_ONE = as the file),
 * keyed and silent. Returns 0, or -1 (that bed stays silent). */
int al_bed_load(unsigned i, const char *path, uint16_t freq, unsigned gain);

/* Bed i as a second voice on bed src's clip at freq Hz, keyed delay_ms after the first
 * al_bed_tick, so the two loops run out of step. Returns 0, or -1. */
int al_bed_share(unsigned i, unsigned src, uint16_t freq, uint32_t delay_ms);

/* Each bed's target TL (AL_BED_SILENT off) and cutoff code (tools/knockgen.py flv, AL_BED_OPEN). */
void al_bed_target(const uint8_t tl[AL_BEDS], const uint16_t flv[AL_BEDS]);

/* kosmos:node
   id: al.bed.tick
   title: Bed slew tick
   call: al_bed_tick
   stage: step
   arg: now int "Now ms" default=0
*/
/* Slews toward the targets, at most once a ms; now: audio-thread ms. */
void al_bed_tick(uint32_t now);

/* ms until al_bed_tick has work (a slew step or a delayed key on), 0xFFFFFFFF none: the audio
 * thread's deadline. */
uint32_t al_bed_due_ms(uint32_t now);

/* Bed i's TL now (host check, diagnostics). */
uint8_t al_bed_tl(unsigned i);

/* kosmos:node
   id: al.bed.place
   title: Bed place
   call: al_bed_place
   stage: step
   arg: i int "Bed index" min=0 max=6 default=0
   arg: pan int "Pan index" min=0 max=255 default=255
   arg: dsp bool "DSP active" default=0
*/
/* Direction of bed i: al_pan index (direct pan and rear bus; the folded direct values when dsp
 * is 0), AL_BED_CENTRE centre. Writes only on a change. */
void al_bed_place(unsigned i, uint8_t pan, int dsp);

/* kosmos:node
   id: al.bed.off
   title: Bed all off
   call: al_bed_off
   stage: step
*/
/* TL 255 and key off every loaded bed. */
void al_bed_off(void);

#endif
