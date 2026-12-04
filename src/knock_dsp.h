/* DSP side of the Knock demo: boot ring probe, program and room preset load, output gate. SH-4 register path (aica_reg.h), sound RAM through KOS snd_mem_* and spu_*.
 * Cost (KB = 1000 B, bytes in brackets): AICA RAM 65.5 KB (65,536 B, one ring, the second probe ring is freed), driver tables 44 MPRO steps + 44 COEF + 14 MADRS words per preset (SH-4 writes), SH-4 RAM: nothing persistent; transient peak about 6.7 KB (6,656 B) at boot (4.1 KB (4,096 B) read window on the heap for one call, 2.0 KB (2,048 B) stack in aica_dsp_mpro_load / zero, 0.5 KB (512 B) marker table) (ESTIMATE). */
#ifndef KNOCK_DSP_H
#define KNOCK_DSP_H

#include <stdint.h>

/* After snd_init. Allocator trick (snd_mem is best fit, split from the front): ring A at 0x030000, a filler, ring B at 0x0C0000, then the filler is freed.
 * Step 0, the relative test (wiki/methods/dsp-probe-safety.md rule 4): one marker written with TABLE = 1 at RBP + 0xD000 bytes; exactly one word may be set in the two rings and the driver word at 0x0D000 must not change
 * (TABLE = 1 adds RBP: flycast dsp_interp.cpp, REPORTED; if it were absolute the marker would land in the unused program area of the KOS driver, not in live data).
 * Probe 1 repeats it at 0xC000 after zeroing both rings: the marker shows whether the ring base unit is 2 KB (A) or 8 KB (B).
 * Probe 2 writes through the ring counter (TABLE = 0) for 0.8 s: all 32768 words of the chosen ring must be written, the 4 KB after it and the other ring must stay zero.
 * The ring registers are write-only, so every check reads DATA. Returns 0 (reverb and encode available) or -1 (one diagnostic line printed, MPRO zeroed, nothing allocated). */
int ks_dsp_boot(void);
int ks_dsp_ok(void);

void ks_dsp_start(unsigned preset);    /* stop program, clear TEMP, MEMS and the ring (64 slices of 1,024 B, 1 ms apart, about 64 ms, about 0.2 ms IRQ-off per slice, ESTIMATE); load preset and program; open both outputs */
void ks_dsp_fade(void);                /* both outputs 15 -> 0, 15 steps, about 80 ms (blocks) */
void ks_dsp_preset(unsigned preset);   /* gate is closed by the caller: stop program, sliced ring clear (about 64 ms), load COEF, MADRS and program, open outputs */
void ks_dsp_gate(int open);            /* B mute: 0 = fade both outputs to 0 and keep them closed (presets respect it), 1 = open */
void ks_dsp_stop(void);                /* zero MPRO, close outputs */
/* Walk demo (al_game.c). tables: like ks_dsp_preset with any COEF (KS_STEPS) and MADRS (KS_MADRS) table: program stopped, sliced ring clear, load, restart.
 * coef_live: COEF words first..first+n written while the program runs, no clear: only between rooms of one delay class (same MADRS). n words = n G2 writes. */
void ks_dsp_tables(const uint16_t *coef, const uint16_t *madrs);
void ks_dsp_coef_live(unsigned first, const uint16_t *v13, unsigned n);

#endif
