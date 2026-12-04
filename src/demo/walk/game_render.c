#include <kos.h>
#include <dc/pvr.h>
#include "game_render.h"

static pvr_poly_hdr_t hdr;

void gr_init(void) {
    pvr_set_bg_color(8.0f / 255.0f, 8.0f / 255.0f, 8.0f / 255.0f);
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;           /* the back faces are culled on the CPU, the clipped polygons keep any winding */
    pvr_poly_compile(&hdr, &cxt);
}

static inline void put(float x, float y, float z, uint32_t argb, int eol) {
    pvr_vertex_t *v = (pvr_vertex_t *)pvr_dr_target();
    v->flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v->x = x; v->y = y; v->z = z; v->u = 0.0f; v->v = 0.0f; v->argb = argb; v->oargb = 0;
    pvr_dr_commit(v);
}

void gr_draw(const gv_frame_t *f) {
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr, sizeof(hdr));
    int o = 0;
    for (int s = 0; s < f->ns; ++s) {
        int n = f->strip_len[s];
        for (int k = 0; k < n; ++k) {
            const gv_vert_t *v = &f->v[o + k];
            put(v->x, v->y, v->z, v->argb, k == n - 1);
        }
        o += n;
    }
    pvr_list_finish();
    pvr_scene_finish();
}
