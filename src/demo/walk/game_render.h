/* PVR submit of a game_view frame: one opaque polygon header, then the strips.
 * Two polygon headers (opaque, additive translucent), 32 B each. VRAM: 0 B textures. TA: 32 B header + 32 B per vertex (corridor view worst about 40 KB, hall alone about 20 KB, MEASURED on the host by game_view).
 * KOS path: pvr_poly_cxt_col + pvr_poly_compile (header), pvr_prim (header), pvr_dr_target / pvr_dr_commit (store-queue direct render) for vertices. */
#ifndef GAME_RENDER_H
#define GAME_RENDER_H
#include "game_view.h"
#include "game_gun.h"
void gr_init(void);
void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx);   /* a whole scene: wait ready, begin, opaque list (level, then the pistol), additive translucent list (effects, only when there are some), finish */
#endif
