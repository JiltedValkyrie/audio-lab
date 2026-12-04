/* game_render.h: PVR submit of a game_view frame.
 *
 * Loads the level tiles and the relief maps into video memory, then each frame sends the level
 * strips, the normal map cells and the pistol to the opaque list and the normal map passes and
 * the additive effects to the translucent list (drawn in the order sent: autosort off).
 *
 * Use: gr_init once after pvr_init; gr_draw once a frame (it runs the whole scene); gr_nm_stats
 * for the last scene's numbers.
 */
#ifndef GAME_RENDER_H
#define GAME_RENDER_H
#include "game_view.h"
#include "game_gun.h"

/* The last scene's normal map numbers. */
typedef struct {
    int cells;                      /* normal map cells */
    int draws;                      /* draws they took */
    unsigned ta_bytes;              /* TA bytes they sent */
    float submit_ms;                /* CPU ms of the whole submit */
} gr_nm_stats_t;

/* Compiles the headers and loads tiles and relief maps (prints VRAM free). No input, no return;
 * missing assets leave the level untextured or without relief. */
void gr_init(void);

/* One whole scene of frame f, the pistol gun and the additive effects fx: wait ready, begin,
 * opaque list (level, normal map flat cells, pistol), translucent list (normal map passes,
 * effects), finish. No return. */
void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx);

/* The last scene's normal map numbers. */
const gr_nm_stats_t *gr_nm_stats(void);
#endif
