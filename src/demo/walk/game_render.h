/* PVR submit of a game_view frame: one opaque polygon header, then the strips.
 * Two polygon headers (opaque, additive translucent), 32 B each. VRAM: 3 wall/floor/tile textures 24,576 B (no mips) + the normal map's 4 grey maps 16,384 B. TA: 32 B header + 32 B per vertex (corridor view worst about 40 KB, hall alone about 20 KB, MEASURED on the host by game_view).
 * KOS path: pvr_poly_cxt_col / pvr_poly_cxt_txr + pvr_poly_compile (headers), pvr_prim (header), pvr_dr_target / pvr_dr_commit (store-queue direct render) for vertices;
 * pvr_mem_malloc + pvr_txr_load for the textures; the normal map cells go through sh4der_normalmap_send_header / send_fan (pinned SH4DER-PVR).
 * The translucent list is drawn in the order it is sent: game_app.c starts the PVR with autosort off (the normal map's passes must keep their order). */
#ifndef GAME_RENDER_H
#define GAME_RENDER_H
#include "game_view.h"
#include "game_gun.h"
typedef struct { int cells, draws; unsigned ta_bytes; float submit_ms; } gr_nm_stats_t;   /* last scene: normal map cells, draws they took, TA bytes, CPU ms of the whole submit */
void gr_init(void);
void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx);   /* a whole scene: wait ready, begin, opaque list (level, normal map flat cells, then the pistol), translucent list (normal map passes, then the additive effects), finish */
const gr_nm_stats_t *gr_nm_stats(void);
#endif
