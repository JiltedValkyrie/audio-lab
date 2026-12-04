/* walk_gust.h: the wind gust schedule of the walk demo, one table for the sound and the picture.
 *
 * walk_gust is a baked al_sched_t (gust_data.c, tools/gust_bake.py): each gust's start, rise,
 * hold, fall, strength and wind direction over a loop. The audio thread and the picture read it
 * with al_sched_at (al_sched.h) on the same clock, each with its own cursor and its own time
 * ahead. Direction: 0 = the wind blows toward +z, a positive step turns it toward +x; degrees
 * = dir x 360 / 256; it changes only at a gust's start. walk_gust_tl moves an outdoor bed's TL
 * with the gust strength.
 *
 * Use: g = al_sched_at(&walk_gust, t_ms, WALK_GUST_AHEAD_VIS_MS, &dir) for the picture;
 * walk_audio.c reads it for the outdoor beds and calls walk_gust_tl.
 */
#ifndef WALK_GUST_H
#define WALK_GUST_H

#include <stdint.h>
#include "al_sched.h"

#define WALK_GUST_AHEAD_VIS_MS 33u  /* picture: a frame shows about two frames after it is
                                       built (the boot's frame timing sets it) */

extern const al_sched_t walk_gust;

/* TL tl moved by gust g (0..1) over span TL units: tl + span / 2 at g = 0, tl - span / 2 at
 * g = 1, held to 0..254; AL_BED_SILENT stays silent. */
uint8_t walk_gust_tl(uint8_t tl, float g, unsigned span);

#endif
