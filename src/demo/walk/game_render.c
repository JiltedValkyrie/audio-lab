#include <kos.h>
#include <dc/pvr.h>
#include "game_render.h"

static pvr_poly_hdr_t hdr, hdr_tr;

void gr_init(void) {
    pvr_set_bg_color(8.0f / 255.0f, 8.0f / 255.0f, 8.0f / 255.0f);
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;           /* the back faces are culled on the CPU, the clipped polygons keep any winding */
    pvr_poly_compile(&hdr, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);     /* tracer, sparks, flash: additive, tested against the level, no depth write */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_tr, &cxt);
}

static inline void put(float x, float y, float z, uint32_t argb, int eol) {
    pvr_vertex_t *v = (pvr_vertex_t *)pvr_dr_target();
    v->flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v->x = x; v->y = y; v->z = z; v->u = 0.0f; v->v = 0.0f; v->argb = argb; v->oargb = 0;
    pvr_dr_commit(v);
}

static void strips(const gv_vert_t *v, const uint16_t *len, int ns) {
    int o = 0;
    for (int s = 0; s < ns; ++s) {
        int n = len[s];
        for (int k = 0; k < n; ++k) put(v[o + k].x, v[o + k].y, v[o + k].z, v[o + k].argb, k == n - 1);
        o += n;
    }
}

void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx) {
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr, sizeof(hdr));
    strips(f->v, f->strip_len, f->ns);
    strips(gun->v, gun->strip_len, gun->ns);          /* after the level, own depth keys above it */
    pvr_list_finish();
    if (fx->ns) {
        pvr_list_begin(PVR_LIST_TR_POLY);
        pvr_prim(&hdr_tr, sizeof(hdr_tr));
        strips(fx->v, fx->strip_len, fx->ns);
        pvr_list_finish();
    }
    pvr_scene_finish();
}
