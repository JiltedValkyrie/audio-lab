/* al_dsp.h: Audio Lab DSP engine: boot ring probe, program and room table load, output gate.
 *
 * At boot it places the reverb ring with the allocator and proves with three DSP write probes
 * that the ring is where and as long as expected; only then are reverb and the encoder used. It
 * loads the program and a room's tables, clears the ring in short slices, and opens, fades or
 * closes the two DSP outputs. Registers through aica_reg.h, sound RAM through KOS snd_mem_* and
 * spu_*. Probe steps, rules and costs: wiki/modules/al-dsp.md.
 *
 * Use: al_dsp_boot after snd_init; if al_dsp_ok, al_dsp_start with the first room's tables;
 * al_dsp_tables (gate closed) or al_dsp_coef_live on a room change; al_dsp_gate for a mute;
 * al_dsp_fade then al_dsp_stop at the end.
 */
#ifndef AL_DSP_H
#define AL_DSP_H

#include <stdint.h>

/* kosmos:node
   id: al.dsp.boot
   title: DSP boot probe
   call: al_dsp_boot
   stage: setup
   out: return int "Status"
*/
/* After snd_init: places the ring and runs the relative test and probes 1 and 2. Returns 0
 * (reverb and encoder available), or -1 (one line printed, program zeroed, nothing kept). */
int al_dsp_boot(void);

/* kosmos:node
   id: al.dsp.ok
   title: DSP ready
   call: al_dsp_ok
   stage: pure
   out: return bool "Ready"
*/
/* 1 when the boot probe passed. */
int al_dsp_ok(void);

/* Stops the program, clears TEMP, MEMS and the ring (sliced, about 64 ms), loads the tables coef
 * and madrs and the program, and opens both outputs. */
void al_dsp_start(const uint16_t *coef, const uint16_t *madrs);

/* Both outputs 15 -> 0 in 15 steps, about 80 ms; blocks. */
void al_dsp_fade(void);

/* kosmos:node
   id: al.dsp.gate
   title: DSP output gate
   call: al_dsp_gate
   stage: step
   arg: open bool "Open" default=1
*/
/* Mute: 0 fades both outputs to 0 and keeps them closed (start and tables respect it); 1 opens. */
void al_dsp_gate(int open);

/* kosmos:node
   id: al.dsp.stop
   title: DSP stop
   call: al_dsp_stop
   stage: step
*/
/* Zeroes the program and closes both outputs. */
void al_dsp_stop(void);

/* Room change, the gate closed by the caller: program stopped, ring cleared (sliced), COEF
 * (AL_DSP_STEPS) and MADRS (AL_DSP_MADRS) loaded, program restarted, outputs back to the gate. */
void al_dsp_tables(const uint16_t *coef, const uint16_t *madrs);

/* COEF words first..first + n - 1 from v13 while the program runs, no clear: only between rooms of
 * one delay class (same MADRS). n words = n G2 writes. */
void al_dsp_coef_live(unsigned first, const uint16_t *v13, unsigned n);

#endif
