/* walk_sounds.h: walk demo sound names shared by the game side (posts the events) and
 * walk_audio.c (plays them).
 * WALK_SND_*: the id of an AL_EV_ONESHOT event.
 * Use: al_event_t e = { AL_EV_ONESHOT, 0, WALK_SND_BLAST, x, y, z, now }; al_mbox_post(&e);
 * A step on a puddle floor posts AL_EV_STEP with arg LV_TAG_WATER (level_data.h), as any floor.
 */
#ifndef WALK_SOUNDS_H
#define WALK_SOUNDS_H

#define WALK_SND_BLAST  0u          /* barrel blast at the barrel's centre */
#define WALK_SND_THUNDER 1u         /* lightning strike point, posted with the flash: the
                                       thunder follows at the speed of sound */
#define WALK_SND_MAG_OUT 2u         /* reload: the magazine drops, at the muzzle */
#define WALK_SND_MAG_IN  3u         /* reload: the new magazine seats, at the muzzle */
#define WALK_SND_SLIDE   4u         /* reload from empty: the slide, at the muzzle */
#define WALK_SND_TORCH   5u         /* torch switch click, at the player */
#define WALK_SND_DRY     6u         /* trigger pulled on an empty gun, at the muzzle */
#define WALK_SND_N      7u

#endif
