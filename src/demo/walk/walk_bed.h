/* Walk demo: ambient bed levels and the reverb blend from the listener's POSITION. No time ramp.
 * Nearest opening (lv_edge) of the listener's room within WALK_BED_BAND_M of its line: t = distance along the opening's normal, from -band (room a side, t = 0)
 * to +band (room b side, t = 1); 0.5 on the line. Equal power: g_a = cos(t pi/2), g_b = sin(t pi/2). Rooms sharing a bed add power (cos^2 + sin^2 = 1: no dip).
 * Standing still holds, walking back reverses it exactly (t is a function of position only). Away from every opening: the room's bed at its TL, t = 0.
 * Reverb weights: ALL openings of the room in reach, not the nearest (the junction has four and ties at its centre lines): room 1, neighbour tan^2(t pi/2),
 * t from the room's side (at most 0.5 inside it). One opening = cos^2 / sin^2, the bed's own blend. Continuous in position, no tie flip.
 * Pure: level tables in, levels out (walk_out_eval keeps one state: the opening it last chose); host check tools/al_bed_check.c. Cost: SH-4 RAM 0 static, const 0 new (lv_edge, al_bed_rooms), per listener update
 * at most 9 openings tested + 1 sincos + up to 3 log2 (SH4ZAM).
 */
#ifndef WALK_BED_H
#define WALK_BED_H

#include <stdint.h>
#include "al_bed.h"
#include "al_dsp_data.h"

#define WALK_BED_BAND_M 1.5f        /* half width of the blend band each side of an opening (data) */
#define WALK_REV_N      5u          /* the room + at most 4 openings (the junction) */

typedef struct {
    uint8_t tl[AL_BEDS];
    uint16_t flv[AL_BEDS];
    uint8_t pan[AL_BEDS];                /* al_pan index, AL_BED_CENTRE = centre */
    float out_dx, out_dy;                /* listener to the opening the outdoors comes through, m;
                                            0, 0 = none (in the yard, or no outdoor room) */
    int ra, rb;                          /* the opening's rooms (a = t 0 side), -1 = no opening in reach: ra = the room, t = 0 */
    float t;
    unsigned rev_n;                      /* reverb weights: the listener's room (1) and every opening of it in reach (tan^2 of its t: cos^2 / sin^2 for one opening) */
    int rev_room[WALK_REV_N];
    float rev_w[WALK_REV_N];             /* not normalised */
} walk_bed_t;

#define WALK_REV_HYST   0.05f       /* delay-class swap at a 0.55 share forward, 0.45 back: no chatter on the line */

void walk_bed_eval(float x, float y, int room, walk_bed_t *o);
void walk_out_eval(float x, float y, float yaw, int room, walk_bed_t *o);
                                     /* after walk_bed_eval: level, cutoff, direction of the
                                        outdoor beds */
void walk_out_reset(void);           /* forget the last chosen opening (a jump, a new level) */
int  walk_rev_mix(const walk_bed_t *o, int cur_cls, uint16_t coef[AL_DSP_STEPS], uint8_t *send, uint8_t *feed_tl);
                                     /* the class, -1 = keep the reverb. send = the class's highest IMXL step, feed_tl = the weighted per-room difference (8 TL a step) */

#endif
