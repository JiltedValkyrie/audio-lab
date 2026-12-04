/* game_render.h: PVR submit of a game_view frame.
 *
 * Loads the level tiles, the relief maps and the night sky into video memory, then each frame
 * sends the level strips, the sky strips, the normal map cells and the pistol to the opaque list
 * and the normal map passes, the reflection layer, the torch, the echo rings and the additive
 * effects to the translucent list (drawn in the order sent: autosort off).
 *
 * Use: gr_init once after pvr_init; gr_mirror before the frame's own gv_build when a puddle is
 * in view; gr_draw once a frame (it runs the whole scene); gr_nm_stats for the last scene's
 * numbers.
 */
#ifndef GAME_RENDER_H
#define GAME_RENDER_H
#include "game_view.h"
#include "game_gun.h"
#include "game_mirror.h"
#include "game_echo.h"
#include "game_torch.h"
#if GAME_BARREL
#include "game_barrel.h"
#endif

/* The last scene's normal map numbers. */
typedef struct {
    int cells;                      /* normal map cells */
    int draws;                      /* draws they took */
    unsigned ta_bytes;              /* TA bytes they sent */
    float submit_ms;                /* CPU ms of the whole submit */
} gr_nm_stats_t;

/* Compiles the headers and loads tiles, relief maps and the sky (prints VRAM free), and hands
 * the sky mesh to game_view. No input, no return; missing assets leave the level untextured,
 * without relief or without sky. */
void gr_init(void);

/* The last reflection pass's numbers. */
typedef struct {
    int verts;                      /* mirrored level and sky vertices sent */
    float ms;                       /* CPU ms of the mirrored build and its submit */
} gr_mirror_stats_t;

/* The reflection pass: builds the view of player state s mirrored in the puddles' water plane
 * into f (no muzzle light, the sky flash sky, no sky rings or stars: the background colour
 * stands in) and draws it into the reflection target in its own scene, the level untextured
 * at each tile's mean colour, the skyline with its window tile. Overwrites f. Does
 * nothing when the target is not in video memory. No return. */
void gr_mirror(gv_frame_t *f, const gm_state_t *s, const gv_sky_t *sky);

/* The echo rings to draw this scene: the rings of e as seen from player state s at now_ms. */
typedef struct {
    const ge_state_t *e;
    const gm_state_t *s;
    uint32_t now_ms;
} gr_echo_t;

/* One whole scene of frame f, the pistol gun, the additive effects fx, the puddles'
 * reflection layer (NULL or no strips: none), the torch's meshes (NULL or empty: none; built
 * with GAME_TORCH only) and the echo rings (NULL: none): wait ready, begin, opaque list (level,
 * sky, normal map flat cells, pistol), translucent list (normal map passes, the layer once a
 * reflection pass has run, the torch carve and boost over the level and under the pistol, the
 * echo rings, effects), finish. No return. */
void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx,
             const gmi_layer_t *layer, const gt_mesh_t *torch, const gr_echo_t *echo);

#if GAME_BARREL
/* The barrels the next gr_draw scenes show, as seen from player state s (b NULL: none): bodies
 * in the opaque list after the level, scorch as a multiply pass after the normal map passes and
 * under the puddles' layer, fire with the additive effects. Keeps the pointers. No return. */
void gr_barrels(const gb_state_t *b, const gm_state_t *s);
#endif

/* Vertices the last scene's echo rings sent (0: none drawn). */
int gr_echo_verts(void);

/* The last scene's normal map numbers. */
const gr_nm_stats_t *gr_nm_stats(void);

/* The last reflection pass's numbers. */
const gr_mirror_stats_t *gr_mirror_stats(void);
#endif
