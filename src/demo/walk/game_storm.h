/* Storm over the yard: lightning strikes at random times and places around the open-top room.
 * Each strike gives a strike point for the thunder (AL_EV_ONESHOT WALK_SND_THUNDER, the audio
 * side delays it by distance) and a short flicker of sky light over the yard (gv_build's sky).
 * Pure maths, no PVR or audio calls: builds on a PC.
 * Use: gs_init once with the yard centre, then each frame gs_tick (post the thunder when it
 * returns 1) and gs_sky for that frame's flash level. */
#ifndef GAME_STORM_H
#define GAME_STORM_H
#include <stdint.h>

#ifndef GS_FLASH
#define GS_FLASH        0            /* 1: the sky flash draws; 0: thunder only */
#endif
#define GS_GAP_MIN_MS   20000u       /* least time between strikes */
#define GS_GAP_MAX_MS   45000u       /* most time between strikes */
#define GS_RING_MIN_M   150.0f       /* nearest strike to the yard centre */
#define GS_RING_MAX_M   800.0f       /* farthest strike */
#define GS_FRAMES       3            /* frames of one flash */

typedef struct {
    uint32_t seed;                   /* random state */
    uint32_t next_ms;                /* time of the next strike */
    int frame;                       /* frame of the flash under way, GS_FRAMES = none */
    float cx;                        /* yard centre, metres */
    float cy;
} gs_state_t;

/* Starts the storm. cx, cy: yard centre (m); now_ms: the clock; seed: any number (the same
 * seed gives the same storm). The first strike comes one gap after now. */
void gs_init(gs_state_t *g, float cx, float cy, uint32_t now_ms, uint32_t seed);

/* Advances to now_ms. Returns 1 when a strike falls now and writes its point x, y (m); starts
 * its flash. Returns 0 otherwise. */
int gs_tick(gs_state_t *g, uint32_t now_ms, float *x, float *y);

/* The sky flash for this frame, 0..1, and steps the flash on by one frame. 0 when no flash
 * is under way or GS_FLASH is 0. Call once a frame. */
float gs_sky(gs_state_t *g);
#endif
