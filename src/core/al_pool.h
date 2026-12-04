/* Audio Lab voice pool: positional one-shots for the walk demo. Audio thread only (the sole AICA writer).
 * A sound takes two voices: A plays direct (DISDL / DIPAN from the azimuth table, distance in TL) and sends to the rear bus of the sign-only encoder when the source is
 * beside or behind; B feeds the room reverb (bus 0) at the room's send step. Both are keyed by one KYONEX write (aica_keyon_single), stopped by one (aica_keyoff_single).
 * Start: KOS AICA_CMD_CHAN + AICA_CH_START_DELAY (not keyed), the voice is polled until the setup landed (two G2 reads per voice, once per start), then the shadow words
 * (al_shadow.c) go out and the voices are keyed on the next tick. Steal: lowest priority, then oldest. Listener moves: only changed words are written.
 * Cost (sh-elf-size): SH-4 RAM static 0.5 KB (512 B: 12 sounds x 32 B + channels + listener copy), code 3.3 KB (3,287 B), AICA voices 24 of 64, AICA RAM: the clips only (al_clip_load), DSP 0, VRAM 0.
 */
#ifndef AL_POOL_H
#define AL_POOL_H

#include <stdint.h>
#include "al_mbox.h"

#define AL_POOL_SOUNDS 12

typedef struct {
    uint32_t base;                       /* sound RAM address, 0 = not loaded (play does nothing) */
    uint32_t count;                      /* samples */
    uint16_t freq;                       /* Hz */
} al_clip_t;

typedef struct {
    int dsp;                             /* reverb and encoder usable (al_dsp_ok and the encoder on) */
    uint8_t feed;                        /* reverb send step (IMXL) of the listener's room, 0 = no reverb */
    uint8_t feed_tl;                     /* extra TL on the feed voice: a finer send under the IMXL step (walk demo: blend between rooms), 0 = none */
} al_mix_t;

int  al_pool_init(void);                 /* 24 channels from KOS (snd_sfx_chn_alloc); 0 ok, -1 not enough channels */
int  al_clip_load(al_clip_t *c, const char *path, uint16_t freq);   /* raw PCM16 mono file -> sound RAM, 2 ms raised-cosine edges (al_fade). 0 ok, -1 missing */

/* Start a sound at a world position. tl = level trim (0 = full, 16 = -6 dB at the working 0.375 dB a unit), flv = filter word (0 = filter off). Returns the slot or -1. */
int  al_pool_play(const al_clip_t *c, uint8_t prio, float x, float y, float z, uint8_t tl, uint16_t flv, uint32_t now);

/* Every tick: key on the voices whose setup landed, stop the finished ones, and (when lis is not NULL) place every playing sound for the new listener. */
void al_pool_tick(const al_listener_t *lis, const al_mix_t *mix, uint32_t now);
uint32_t al_pool_due_ms(uint32_t now);  /* ms until al_pool_tick has work, AL_WAIT_FOREVER = none */

void al_pool_all_off(void);              /* TL ramp 30 ms, one key-off write per 6 voices */
unsigned al_pool_playing(void);

#endif
