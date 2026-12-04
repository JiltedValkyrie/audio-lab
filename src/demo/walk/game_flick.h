/* game_flick.h: the flickering corridor lamp (the lamp the light cfg names with "flicker").
 *
 * At start it works out, for each vertex that follows the lamp (lv_flick), the colour step from
 * the lamp on to off, and paints the lamp's fixture (lv_fixture). Then a short burst of lamp
 * levels comes now and then; on a frame where the level changes, the listed vertex colours and
 * the diffuser move to it. Silent. With no flicker in the cfg the tables are empty and it does
 * nothing. Pure maths, no PVR: builds on a PC.
 *
 * Use: gfl_init once right after gao_bake (with gao_bake's bytes), gfl_start with the clock,
 * then gfl_tick once a frame before gv_build.
 */
#ifndef GAME_FLICK_H
#define GAME_FLICK_H
#include <stdint.h>

#define GFL_GAP_MIN_MS 8000u        /* least time between bursts */
#define GFL_GAP_MAX_MS 15000u       /* most time between bursts */
#define GFL_FRAMES     5            /* frames of one burst */
#define GFL_FULL       255u         /* lamp level, 0..255 */

typedef struct {
    uint32_t seed;                  /* random state */
    uint32_t next_ms;               /* start of the next burst */
    int frame;                      /* frame of the burst under way, GFL_FRAMES = none */
    unsigned level;                 /* the level the colours show now */
} gfl_state_t;

/* Fills lv_flick_d from the occlusion bytes gao_bake wrote (NULL: all open) and paints the
 * fixture. Leaves lv_col as gao_bake made it, the fixture added. Returns the vertices that
 * follow the lamp (0: no flicker). */
int gfl_init(const uint8_t *bytes);

/* Starts the timer: the first burst one gap after now_ms. seed: any number (the same seed
 * gives the same bursts). No return. */
void gfl_start(gfl_state_t *g, uint32_t now_ms, uint32_t seed);

/* Advances to now_ms by one frame: steps a burst on, starts one when due, and rewrites the
 * colours when the level changes. Returns the level shown, 0..GFL_FULL. */
unsigned gfl_tick(gfl_state_t *g, uint32_t now_ms);
#endif
