/* walk_bed.h: ambient bed levels and the reverb mix of the walk demo from the listener's position.
 *
 * Sets each bed's TL, cutoff and pan from where the listener stands: an equal-power blend across
 * the band of the nearest opening of the listener's room, then the outdoor beds through the
 * openings toward the yard. Gives the reverb weights of the room and every opening in reach, and
 * mixes the room presets' COEF words and send from them. A function of position only: standing
 * still holds, walking back reverses it.
 *
 * Use: each listener update call walk_bed_eval, then walk_out_eval, then walk_rev_mix; pass the
 * levels to al_bed_target / al_bed_place and the COEF words to the DSP. Call walk_out_reset after
 * a jump or a new level.
 */
#ifndef WALK_BED_H
#define WALK_BED_H

#include <stdint.h>
#include "al_bed.h"
#include "al_dsp_data.h"

#define WALK_BED_BAND_M 1.5f        /* half width of the blend band each side of an opening, m */
#define WALK_REV_N      5u          /* reverb slots: the room and at most 4 openings */

typedef struct {
    uint8_t tl[AL_BEDS];                 /* bed TL, AL_BED_SILENT = silent */
    uint16_t flv[AL_BEDS];               /* bed cutoff (FLV), AL_BED_OPEN = open */
    uint8_t pan[AL_BEDS];                /* al_pan index, AL_BED_CENTRE = centre */
    float out_dx;                        /* listener to the opening the outdoors comes through, */
    float out_dy;                        /* m; 0, 0 = none (in the yard, or no outdoor room) */
    int ra;                              /* the opening's room on the t = 0 side; the room when */
    int rb;                              /* no opening is in reach, then rb = -1 and t = 0 */
    float t;                             /* place across the band, 0 (room a) to 1 (room b) */
    unsigned rev_n;                      /* reverb slots used */
    int rev_room[WALK_REV_N];            /* [0] the room, then each opening's neighbour */
    float rev_w[WALK_REV_N];             /* reverb weight of each slot, not normalised */
} walk_bed_t;

#define WALK_REV_HYST   0.05f       /* class share margin: swap at 0.55 forward, 0.45 back */

/* Bed levels at listener (x, y) metres in room (-1 or out of range = none): fills o->tl, o->flv,
 * o->pan of the room beds, o->ra, o->rb, o->t, the reverb slots, and clears o->out_dx, o->out_dy.
 * No room: every bed silent. No return, no state. */
void walk_bed_eval(float x, float y, int room, walk_bed_t *o);

/* Outdoor beds of listener (x, y) metres facing yaw radians in room, after walk_bed_eval: writes
 * the level, cutoff and direction of the outdoor beds and o->out_dx, o->out_dy. Keeps the opening
 * it chose (see walk_out_reset). No return. */
void walk_out_eval(float x, float y, float yaw, int room, walk_bed_t *o);

/* Forgets the opening walk_out_eval chose last. No input, no return. */
void walk_out_reset(void);

/* Reverb mix from the slots of o, cur_cls the class playing now (-1 = none). Writes coef (the
 * weighted mean COEF words), *send (the class's highest IMXL step) and *feed_tl (the weighted
 * per-room step difference as feed-voice TL). Returns the class, -1 = no preset in reach: keep
 * the reverb, outputs untouched. */
int  walk_rev_mix(const walk_bed_t *o, int cur_cls, uint16_t coef[AL_DSP_STEPS], uint8_t *send,
                  uint8_t *feed_tl);

#endif
