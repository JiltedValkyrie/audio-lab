/* al_pool.h: Audio Lab voice pool, positional one-shots for the walk demo.
 *
 * A sound takes two voices: A plays direct (pan from the azimuth table, distance in TL) and sends
 * to the rear bus of the encoder when the source is beside or behind; B feeds the room reverb.
 * Both are keyed and stopped together. A start is set up unkeyed, polled until it landed, placed
 * and keyed on the next tick. A full pool steals the lowest priority, then the oldest. A listener
 * move writes only the words that changed. Details and costs: wiki/modules/al-pool.md.
 *
 * Use: al_pool_init and al_clip_load before the audio thread starts; then on the audio thread
 * only: al_pool_play per sound, al_pool_tick each pass, al_pool_due_ms for its deadline,
 * al_pool_all_off at the end.
 */
#ifndef AL_POOL_H
#define AL_POOL_H

#include <stdint.h>
#include "al_mbox.h"
#include "al_gain.h"

#define AL_POOL_SOUNDS 12

/* A clip in sound RAM. */
typedef struct {
    uint32_t base;                       /* sound RAM address, 0 = not loaded (play does nothing) */
    uint32_t count;                      /* samples */
    uint16_t freq;                       /* Hz */
} al_clip_t;

/* The mix of the listener's room for this tick. */
typedef struct {
    int dsp;                             /* reverb and encoder usable */
    uint8_t feed;                        /* reverb send step (IMXL) of the room, 0 = no reverb */
    uint8_t feed_tl;                     /* extra TL on the feed voice, a finer send under the IMXL
                                            step (walk demo: blend between rooms), 0 = none */
} al_mix_t;

/* kosmos:node
   id: al.pool.init
   title: Pool init
   call: al_pool_init
   stage: setup
   out: return int "Status"
*/
/* Takes the pool's channels from KOS. Returns 0, or -1 when there are not enough. */
int al_pool_init(void);

/* Loads the raw PCM16 mono file path into sound RAM as clip *c at freq Hz, with 2 ms
 * raised-cosine edges, scaled by gain (al_gain.h, AL_GAIN_ONE = as the file). Returns 0, or -1
 * when missing, unreadable, too long or out of sound RAM. */
int al_clip_load(al_clip_t *c, const char *path, uint16_t freq, unsigned gain);

/* kosmos:node
   id: al.pool.play
   title: Pool play
   call: al_pool_play
   stage: step
   arg: c runtime
   arg: prio int "Priority" min=0 max=255 default=128
   arg: x float "X" default=0
   arg: y float "Y" default=0
   arg: z float "Z" default=0
   arg: tl int "Level trim" min=0 max=255 default=0
   arg: flv int "Filter word" default=0
   arg: now int "Now ms" default=0
   out: return int "Slot"
*/
/* Starts clip c at world position x, y, z (m) with priority prio; tl: level trim in TL units
 * (0 full); flv: filter word (0 filter off); now: audio-thread ms. Returns the slot, or -1. */
int al_pool_play(const al_clip_t *c, uint8_t prio, float x, float y, float z, uint8_t tl,
                 uint16_t flv, uint32_t now);

/* kosmos:node
   id: al.pool.tick
   title: Pool tick
   call: al_pool_tick
   stage: step
   arg: lis runtime
   arg: mix runtime
   arg: now int "Now ms" default=0
*/
/* Each pass: keys on the sounds whose setup landed, stops the finished ones, and when lis is not
 * NULL places every playing sound for the new listener. */
void al_pool_tick(const al_listener_t *lis, const al_mix_t *mix, uint32_t now);

/* ms until al_pool_tick has work, AL_WAIT_FOREVER none. */
uint32_t al_pool_due_ms(uint32_t now);

/* kosmos:node
   id: al.pool.all_off
   title: Pool all off
   call: al_pool_all_off
   stage: step
*/
/* Ramps every voice down over 30 ms and keys them all off. */
void al_pool_all_off(void);

/* kosmos:node
   id: al.pool.playing
   title: Pool active slots
   call: al_pool_playing
   stage: pure
   out: return int "Active slots"
*/
/* Slots in use. */
unsigned al_pool_playing(void);

#endif
