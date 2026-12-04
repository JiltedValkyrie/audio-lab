#include <kos.h>
#include <dc/pvr.h>
#include <stdio.h>
#include <stdlib.h>
#include "game_render.h"
#include "level_data.h"

#define TILE_CHAIN 0x2AB0u                           /* one 64 x 64 16-bit twiddled tile with its mip chain down to 1 x 1: 10,928 B */
#define TILE_FILE  "/cd/TILES.BIN"                   /* wall, floor, tile in LV_TEX order, written by tools/level_tex.py at disc build */

static pvr_poly_hdr_t hdr, hdr_tr, hdr_tex[LV_TEX_TILE + 1];   /* [0] unused: tex 0 is the untextured header */
static int have_tex;

static int load_tiles(void) {
    file_t fd = fs_open(TILE_FILE, O_RDONLY);
    if (fd < 0) return 0;
    uint8_t *buf = (uint8_t *)memalign(32, 3 * TILE_CHAIN);
    int ok = buf && fs_read(fd, buf, 3 * TILE_CHAIN) == (ssize_t)(3 * TILE_CHAIN);
    fs_close(fd);
    if (ok) {
        printf("tex: VRAM free %u B before\n", (unsigned)pvr_mem_available());
        for (int t = LV_TEX_WALL; t <= LV_TEX_TILE && ok; ++t) {
            pvr_ptr_t p = pvr_mem_malloc(TILE_CHAIN);
            if (!p) { ok = 0; break; }
            pvr_txr_load(buf + (t - 1) * TILE_CHAIN, p, TILE_CHAIN);
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, 64, 64, p, PVR_FILTER_TRILINEAR1);
            c.gen.culling = PVR_CULLING_NONE;
            c.txr.mipmap = true;
            c.txr.mipmap_bias = PVR_MIPBIAS_NORMAL;
            pvr_poly_compile(&hdr_tex[t], &c);
        }
        printf("tex: VRAM free %u B after\n", (unsigned)pvr_mem_available());
    }
    free(buf);
    return ok;
}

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
    have_tex = load_tiles();
    if (!have_tex) printf("tex: %s missing or short, level draws untextured\n", TILE_FILE);
}

static inline void put(const gv_vert_t *s, int eol) {
    pvr_vertex_t *v = (pvr_vertex_t *)pvr_dr_target();
    v->flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v->x = s->x; v->y = s->y; v->z = s->z; v->u = s->u; v->v = s->v; v->argb = s->argb; v->oargb = 0;
    pvr_dr_commit(v);
}

static void strips(const gv_vert_t *v, const uint16_t *len, int ns) {
    int o = 0;
    for (int s = 0; s < ns; ++s) {
        int n = len[s];
        for (int k = 0; k < n; ++k) put(&v[o + k], k == n - 1);
        o += n;
    }
}

/* the level strips of one texture id; tex 0 (and every strip when the tiles did not load) goes with the plain header */
static void level_pass(const gv_frame_t *f, int tex) {
    int o = 0, any = 0;
    for (int s = 0; s < f->ns; ++s) {
        int n = f->strip_len[s];
        int t = have_tex ? f->strip_tex[s] : 0;
        if (t == tex) {
            if (!any) { pvr_prim(tex ? &hdr_tex[tex] : &hdr, sizeof(hdr)); any = 1; }
            for (int k = 0; k < n; ++k) put(&f->v[o + k], k == n - 1);
        }
        o += n;
    }
}

void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx) {
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (int t = LV_TEX_NONE; t <= LV_TEX_TILE; ++t) level_pass(f, t);
    pvr_prim(&hdr, sizeof(hdr));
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
