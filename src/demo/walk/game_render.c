/* Level drawing on the PVR (game_render.h): loads the level tiles and the relief maps into video
 * memory, then each frame sends the view's strips to the opaque list and the normal map cells
 * (flat level, grey passes, wall tile) through KOS pvr_prim.
 * Use: gr_init once after pvr_init, then gr_draw once a frame (it runs the whole scene). */
#include <kos.h>
#include <dc/pvr.h>
#include <stdio.h>
#include <stdlib.h>
#include "game_render.h"
#include "game_nmap.h"
#include "level_data.h"
#include "sh4der_normalmap.h"

#define TILE_BYTES 8192u                            /* one 64 x 64 16-bit twiddled tile, no mip levels (single-pass trilinear mips band) */
#define TILE_FILE  "/cd/TILES.BIN"                   /* wall, floor, tile in LV_TEX order, written by tools/level_tex.py at disc build */
#define HEIGHT_FILE "/cd/HEIGHT.BIN"                 /* the wall tile's height, 64 x 64 bytes, row 0 = v 0 (the bottom of the panel), the same rows as the picture (tools/level_tex.py) */
#define GREY_BYTES (GN_SIDE * GN_SIDE)

static pvr_poly_hdr_t hdr, hdr_tr, hdr_tex[LV_TEX_TILE + 1];   /* [0] unused: tex 0 is the untextured header */
static pvr_poly_hdr_t hdr_grey[GN_MAPS], hdr_apply;            /* the normal map: the four grey adds and the wall tile's DESTCOLOR pass (translucent list) */
static pvr_ptr_t tile_mem[LV_TEX_TILE + 1], grey_mem[GN_MAPS];
static int have_tex;
static gr_nm_stats_t nm_stats;

static int load_tiles(void) {
    file_t fd = fs_open(TILE_FILE, O_RDONLY);
    if (fd < 0) return 0;
    uint8_t *buf = (uint8_t *)memalign(32, 3 * TILE_BYTES);
    int ok = buf && fs_read(fd, buf, 3 * TILE_BYTES) == (ssize_t)(3 * TILE_BYTES);
    fs_close(fd);
    if (ok) {
        printf("tex: VRAM free %u B before\n", (unsigned)pvr_mem_available());
        for (int t = LV_TEX_WALL; t <= LV_TEX_TILE && ok; ++t) {
            pvr_ptr_t p = pvr_mem_malloc(TILE_BYTES);
            if (!p) { ok = 0; break; }
            tile_mem[t] = p;
            pvr_txr_load(buf + (t - 1) * TILE_BYTES, p, TILE_BYTES);
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, 64, 64, p, PVR_FILTER_BILINEAR);   /* no mipmap, no bias */
            c.gen.culling = PVR_CULLING_NONE;
            pvr_poly_compile(&hdr_tex[t], &c);
        }
        printf("tex: VRAM free %u B after\n", (unsigned)pvr_mem_available());
    }
    free(buf);
    return ok;
}

/* The normal map of the walls (game_nmap.h): HEIGHT.BIN -> four grey maps in video memory, their headers, the wall tile's apply header (the settings of SH4DER-PVR's torch walk demo,
 * demo/torchwalk_ab.c ab_header / ab_header_apply2). Anything missing: no normal map, the walls stay as the textures draw them. */
static int load_nmap(void) {
    if (!have_tex) return 0;
    file_t fd = fs_open(HEIGHT_FILE, O_RDONLY);
    if (fd < 0) { printf("nmap: %s missing, no normal map\n", HEIGHT_FILE); return 0; }
    uint8_t *height = (uint8_t *)malloc(GREY_BYTES);
    uint8_t *grey = (uint8_t *)memalign(32, GN_MAPS * GREY_BYTES);
    gn_scale_t sc;
    int ok = height && grey && fs_read(fd, height, GREY_BYTES) == (ssize_t)GREY_BYTES && gn_make_maps(height, (uint8_t(*)[GREY_BYTES])grey, &sc);
    fs_close(fd);
    free(height);
    int n = 0;
    if (ok) {
        const unsigned before = (unsigned)pvr_mem_available();
        sh4der_normalmap_grey_palette(0);
        for (; n < GN_MAPS; ++n) {
            grey_mem[n] = pvr_mem_malloc(GREY_BYTES);
            if (!grey_mem[n]) break;
            pvr_txr_load(grey + n * GREY_BYTES, grey_mem[n], GREY_BYTES);
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(0) | PVR_TXRFMT_TWIDDLED, GN_SIDE, GN_SIDE, grey_mem[n], PVR_FILTER_BILINEAR);
            c.gen.culling = PVR_CULLING_NONE;
            c.gen.fog_type = PVR_FOG_DISABLE;
            c.depth.write = PVR_DEPTHWRITE_DISABLE;
            c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
            c.txr.env = PVR_TXRENV_MODULATE;
            c.blend.src = PVR_BLEND_ONE;
            c.blend.dst = PVR_BLEND_ONE;
            pvr_poly_compile(&hdr_grey[n], &c);
        }
        ok = n == GN_MAPS;
        printf("nmap: grey maps %d x %u B, VRAM free %u B before, %u B after (m_xz %d, m_yz %d x1000)\n", n, GREY_BYTES, before, (unsigned)pvr_mem_available(), (int)(sc.m_xz * 1000.0f), (int)(sc.m_yz * 1000.0f));
    }
    free(grey);
    if (!ok) {
        for (int i = 0; i < n; ++i) pvr_mem_free(grey_mem[i]);
        printf("nmap: no normal map (assets or video memory short)\n");
        return 0;
    }
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, 64, 64, tile_mem[LV_TEX_WALL], PVR_FILTER_BILINEAR);   /* the wall header's filter: no mipmap */
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.txr.env = PVR_TXRENV_MODULATE;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = PVR_BLEND_DESTCOLOR;           /* the hardware's "other colour": as a destination factor it is the SOURCE colour: picture x level + level x picture */
    pvr_poly_compile(&hdr_apply, &c);
    gn_set_ready(1, &sc);
    return 1;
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
    load_nmap();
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

/* An opaque grey vertex colour from one byte. */
static uint32_t grey(uint8_t v) {
    return 0xFF000000u | ((uint32_t)v << 16) | ((uint32_t)v << 8) | (uint32_t)v;
}

/* One cell of a pass as a fan, each corner with that pass's colour. which: -1 flat level,
 * 0..np-1 a grey pass, np the picture. Returns the vertices sent. */
static unsigned send_cell(const gv_cell_t *c, int which) {
    sh4der_normalmap_vert_t t[GV_NM_VERTS];
    for (int k = 0; k < c->n; ++k) {
        t[k].x = c->v[k].x; t[k].y = c->v[k].y; t[k].z = c->v[k].z; t[k].u = c->v[k].u; t[k].v = c->v[k].v;
        if (which < 0) {
            t[k].argb = grey(c->flat[k]);
        } else if (which < c->np) {
            t[k].argb = grey(c->g[which][k]);
        } else {
            t[k].argb = c->v[k].argb;
        }
    }
    return sh4der_normalmap_send_fan(t, c->n);
}

const gr_nm_stats_t *gr_nm_stats(void) { return &nm_stats; }

void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx) {
    pvr_wait_ready();
    const uint64_t t0 = timer_us_gettime64();
    nm_stats.cells = f->ncell; nm_stats.draws = 0; nm_stats.ta_bytes = 0;
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (int t = LV_TEX_NONE; t <= LV_TEX_TILE; ++t) level_pass(f, t);
    if (f->ncell && sh4der_normalmap_send_header(&hdr)) {            /* the normal map cells' flat level: grey, kept at half */
        nm_stats.ta_bytes += 32;
        for (int i = 0; i < f->ncell; ++i) { nm_stats.ta_bytes += 32 * send_cell(&f->cell[i], -1); ++nm_stats.draws; }
    }
    pvr_prim(&hdr, sizeof(hdr));
    strips(gun->v, gun->strip_len, gun->ns);          /* after the level, own depth keys above it */
    pvr_list_finish();
    if (f->ncell || fx->ns) {
        pvr_list_begin(PVR_LIST_TR_POLY);
        for (int m = 0; m < GN_MAPS && f->ncell; ++m) {              /* the grey passes, map by map: one header a map */
            int sent_hdr = 0, bad = 0;
            for (int i = 0; i < f->ncell && !bad; ++i) {
                const gv_cell_t *c = &f->cell[i];
                for (int p = 0; p < c->np; ++p) {
                    if (c->map[p] != m) continue;
                    if (!sent_hdr) { if (!sh4der_normalmap_send_header(&hdr_grey[m])) { bad = 1; break; } sent_hdr = 1; nm_stats.ta_bytes += 32; }
                    nm_stats.ta_bytes += 32 * send_cell(c, p); ++nm_stats.draws;
                }
            }
        }
        if (f->ncell && sh4der_normalmap_send_header(&hdr_apply)) {   /* last: the wall tile, DESTCOLOR x its colour */
            nm_stats.ta_bytes += 32;
            for (int i = 0; i < f->ncell; ++i) {
                const gv_cell_t *c = &f->cell[i];
                nm_stats.ta_bytes += 32 * send_cell(c, c->np);
                ++nm_stats.draws;
            }
        }
        if (fx->ns) {
            pvr_prim(&hdr_tr, sizeof(hdr_tr));
            strips(fx->v, fx->strip_len, fx->ns);
        }
        pvr_list_finish();
    }
    pvr_scene_finish();
    nm_stats.submit_ms = (float)(timer_us_gettime64() - t0) * 1e-3f;
}
