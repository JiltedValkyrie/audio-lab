/* walk_sounds.h: walk demo sound names shared by the game side (posts the events) and
 * walk_audio.c (plays them).
 * WALK_SND_*: the id of an AL_EV_ONESHOT event. WALK_TAG_WATER: the surface tag of a puddle
 * floor, the index of "water" in tools/level_bake.py TAGS (after the six tags of level_data.h).
 * Use: al_event_t e = { AL_EV_ONESHOT, 0, WALK_SND_BLAST, x, y, z, now }; al_mbox_post(&e);
 * A step on a WALK_TAG_WATER floor posts AL_EV_STEP with arg WALK_TAG_WATER, as any floor.
 */
#ifndef WALK_SOUNDS_H
#define WALK_SOUNDS_H

#define WALK_SND_BLAST  0u          /* barrel blast at the barrel's centre */
#define WALK_SND_THUNDER 1u         /* lightning strike point, posted with the flash: the
                                       thunder follows at the speed of sound */
#define WALK_SND_N      2u

#define WALK_TAG_WATER  6           /* level_bake.py TAGS index of "water" */

#endif
