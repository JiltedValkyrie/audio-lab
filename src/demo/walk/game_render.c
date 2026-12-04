/* game_render.c: level drawing on the PVR (see game_render.h).
 *
 * Loads the level tiles, the relief maps and the night sky (SKY.BIN) into video memory, then each
 * frame sends the view's strips and sky strips to the opaque list and the normal map cells (flat
 * level, grey passes, wall tile). The puddles' reflection is a second scene into a small target
 * (sh4der_pl4nar) and a layer in the translucent list.
 *
 * Use: gr_init once after pvr_init, gr_mirror when a puddle is in view, then gr_draw once a
 * frame (it runs the whole scene).
 */
#include <kos.h>
#include <dc/pvr.h>
#include <stdio.h>
#include <stdlib.h>
#include "game_render.h"
#include "game_nmap.h"
#include "level_data.h"
#include "sh4der_normalmap.h"
#include "sh4der_pl4nar.h"
#if GAME_WETWALL
#include "game_wetwall.h"
#endif

/* one 64 x 64 16-bit twiddled tile, no mip levels (single-pass trilinear mips band) */
#define TILE_BYTES 8192u
/* the tiles in LV_TEX order, written by tools/level_tex.py at disc build */
#define TILE_FILE  "/cd/TILES.BIN"
/* GN_HEIGHTS heights, 64 x 64 bytes each, row 0 = v 0 (the bottom of the panel), the same rows
 * as the picture (tools/level_tex.py) */
#define HEIGHT_FILE "/cd/HEIGHT.BIN"
#define GREY_BYTES (GN_SIDE * GN_SIDE)
#define TILE_COUNT (LV_TEX_COUNT - 1)
/* the yard's night sky, written by tools/sky_pack.py at disc build: header, window tile, mesh */
#define SKY_FILE      "/cd/SKY.BIN"
#define SKY_MAGIC     0x31594B53u      /* "SKY1" read little endian */
#define SKY_HDR_BYTES 16
#define SKY_QUAD_FLAT (4 * sizeof(gv_sky_cv_t))
#define SKY_QUAD_TEX  (4 * sizeof(gv_sky_tv_t))
#define SKY_TRI       (3 * sizeof(gv_sky_cv_t))
#define SKY_RING_QUADS 64              /* sky rings first in the flat quads (level_sky.py mesh) */
#define GR_TORCH_Z     6.9f            /* torch layers' depth key: over the level (at most
                                          1 / GV_NEAR = 6.7), under the pistol (7 and up) */

static pvr_poly_hdr_t hdr;
static pvr_poly_hdr_t hdr_tr;
static pvr_poly_hdr_t hdr_tex[LV_TEX_COUNT];   /* [0] unused: tex 0 is the untextured header */
/* the normal map (translucent list): a grey add a height and map, a DESTCOLOR pass a tile */
static pvr_poly_hdr_t hdr_grey[GN_HEIGHTS][GN_MAPS];
static pvr_poly_hdr_t hdr_apply[LV_TEX_COUNT];
static pvr_ptr_t tile_mem[LV_TEX_COUNT];
static pvr_ptr_t grey_mem[GN_HEIGHTS][GN_TEXS];
static int have_tex;
static uint8_t tile_tone[LV_TEX_COUNT][3];   /* mean colour of each tile: the reflection's walls */
static gr_nm_stats_t nm_stats;
static int echo_verts;                  /* the last scene's echo ring vertices */
static pvr_poly_hdr_t hdr_sky;          /* the sky's window tile, point sampled, repeat */
static pvr_ptr_t sky_mem;
static gv_sky_mesh_t sky_mesh;
static gv_sky_mesh_t sky_mirror;        /* the sky without rings and stars, for the reflection */
static int have_sky;
static sh4der_pl4nar_target_t mirror_tgt;
static pvr_poly_hdr_t hdr_layer;
#if GAME_TORCH
static pvr_poly_hdr_t hdr_torch[2];  /* carve MULTIPLY, boost BOOST; depth over the level only */
#endif
#if GAME_BARREL
static pvr_poly_hdr_t hdr_scorch;       /* multiply: DESTCOLOR, ZERO; no depth write */
static pvr_poly_hdr_t hdr_wet_body;     /* bodies in the reflection: SRCALPHA, INVSRCALPHA */
static const gb_state_t *barrel_b;
static const gm_state_t *barrel_s;
#endif
#if GAME_WETWALL
static pvr_poly_hdr_t hdr_wet;          /* droplets: ARGB4444 x vertex colour and alpha, blended */
static pvr_ptr_t wet_mem;
static int have_wet;
#endif
static int have_mirror;
static int mirror_drawn;                /* 1 once the target holds a reflection */
static gr_mirror_stats_t mirror_stats;

/* Writes the mean colour of one RGB565 tile of TILE_BYTES at px into out (0..255 a channel). */
static void tone_of(const uint16_t *px, uint8_t out[3]) {
    const unsigned n = TILE_BYTES / 2u;
    uint32_t r = 0;
    uint32_t g = 0;
    uint32_t b = 0;
    for (unsigned i = 0; i < n; ++i) {
        r += (px[i] >> 11) & 31u;
        g += (px[i] >> 5) & 63u;
        b += px[i] & 31u;
    }
    out[0] = (uint8_t)((r * 255u / 31u + n / 2u) / n);
    out[1] = (uint8_t)((g * 255u / 63u + n / 2u) / n);
    out[2] = (uint8_t)((b * 255u / 31u + n / 2u) / n);
}

/* Loads TILES.BIN into video memory, a tile and an opaque header each texture id.
 * Returns 1 when every tile is in; 0 (file missing, short or no memory) draws untextured. */
static int load_tiles(void) {
    file_t fd = fs_open(TILE_FILE, O_RDONLY);
    if (fd < 0) {
        return 0;
    }
    uint8_t *buf = (uint8_t *)memalign(32, TILE_COUNT * TILE_BYTES);
    const ssize_t got = buf ? fs_read(fd, buf, TILE_COUNT * TILE_BYTES) : -1;
    int ok = got == (ssize_t)(TILE_COUNT * TILE_BYTES);
    fs_close(fd);
    if (!ok) {
        printf("tex: %s read %d B, need %u B (%d tiles): an older disc file?\n", TILE_FILE,
               (int)got, TILE_COUNT * TILE_BYTES, TILE_COUNT);
    }
    if (ok) {
        printf("tex: VRAM free %u B before\n", (unsigned)pvr_mem_available());
        for (int t = LV_TEX_WALL; t < LV_TEX_COUNT && ok; ++t) {
            pvr_ptr_t p = pvr_mem_malloc(TILE_BYTES);
            if (!p) {
                ok = 0;
                break;
            }
            tile_mem[t] = p;
            pvr_txr_load(buf + (t - 1) * TILE_BYTES, p, TILE_BYTES);
            tone_of((const uint16_t *)(buf + (t - 1) * TILE_BYTES), tile_tone[t]);
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, 64, 64,
                             p, PVR_FILTER_BILINEAR);                   /* no mipmap, no bias */
            c.gen.culling = PVR_CULLING_NONE;
            pvr_poly_compile(&hdr_tex[t], &c);
        }
        printf("tex: VRAM free %u B after\n", (unsigned)pvr_mem_available());
    }
    free(buf);
    return ok;
}

/* Fills the four grey palette banks (game_nmap.h GN_BANK_*): RGB565, the format of
 * sh4der_normalmap_grey_palette, which sets bank 0. Palette RAM only, no video memory. */
static void load_palettes(void) {
    uint8_t g[256];
    sh4der_normalmap_grey_palette(GN_BANK_PLUS);
    for (int bank = GN_BANK_MINUS; bank < GN_BANKS; ++bank) {
        gn_palette_grey(bank, g);
        for (int i = 0; i < 256; ++i) {
            const uint32_t v = g[i];
            pvr_set_pal_entry(bank * 256 + i, ((v >> 3) << 11) | ((v >> 2) << 5) | (v >> 3));
        }
    }
}

/* Compiles the translucent header of one normal map pass over texture mem (format fmt): the
 * grey adds (ONE x ONE) or the tile's DESTCOLOR pass, the settings of SH4DER-PVR's torch walk
 * demo (demo/torchwalk_ab.c ab_header / ab_header_apply2). */
static void nm_header(pvr_poly_hdr_t *h, int fmt, pvr_ptr_t mem, int src, int dst) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, fmt | PVR_TXRFMT_TWIDDLED, GN_SIDE, GN_SIDE, mem,
                     PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.txr.env = PVR_TXRENV_MODULATE;
    c.blend.src = src;
    c.blend.dst = dst;
    pvr_poly_compile(h, &c);
}

/* The normal map (game_nmap.h): each height of HEIGHT.BIN -> its two grey maps in video memory
 * and a header a map (the - copies through the inverted banks); a DESTCOLOR header a tile with a
 * height. Reads one height at a time. Anything missing: no normal map, the level stays as the
 * textures draw it. Returns 1 when the maps are in video memory. */
static int load_nmap(void) {
    if (!have_tex) {
        return 0;
    }
    if (lv_height_count != GN_HEIGHTS) {
        printf("nmap: level has %d heights, the code %d: no normal map\n", lv_height_count,
               GN_HEIGHTS);
        return 0;
    }
    file_t fd = fs_open(HEIGHT_FILE, O_RDONLY);
    if (fd < 0) {
        printf("nmap: %s missing, no normal map\n", HEIGHT_FILE);
        return 0;
    }
    uint8_t *height = (uint8_t *)malloc(GREY_BYTES);
    uint8_t *grey = (uint8_t *)memalign(32, GN_TEXS * GREY_BYTES);
    gn_scale_t sc[GN_HEIGHTS];
    const unsigned before = (unsigned)pvr_mem_available();
    int ok = height && grey;
    int n = 0;
    for (int h = 0; h < GN_HEIGHTS && ok; ++h) {
        ok = fs_read(fd, height, GREY_BYTES) == (ssize_t)GREY_BYTES
             && gn_make_maps(height, gn_dial[h].relief, (uint8_t(*)[GREY_BYTES])grey, &sc[h]);
        for (int m = 0; m < GN_TEXS && ok; ++m) {
            pvr_ptr_t p = pvr_mem_malloc(GREY_BYTES);
            if (!p) {
                ok = 0;
                break;
            }
            grey_mem[h][m] = p;
            ++n;
            pvr_txr_load(grey + m * GREY_BYTES, p, GREY_BYTES);
        }
    }
    fs_close(fd);
    free(height);
    free(grey);
    printf("nmap: grey maps %d x %u B, VRAM free %u B before, %u B after\n", n, GREY_BYTES,
           before, (unsigned)pvr_mem_available());
    for (int h = 0; h < GN_HEIGHTS && ok; ++h) {
        printf("nmap: height %d m_xz %d m_yz %d (x1000), gain %d soft %d (x100)\n", h,
               (int)(sc[h].m_xz * 1000.0f), (int)(sc[h].m_yz * 1000.0f),
               (int)(gn_dial[h].gain * 100.0f), gn_dial[h].soft);
    }
    if (!ok) {
        for (int i = 0; i < n; ++i) {
            pvr_mem_free(grey_mem[i / GN_TEXS][i % GN_TEXS]);
        }
        printf("nmap: no normal map (assets or video memory short)\n");
        return 0;
    }
    load_palettes();
    for (int h = 0; h < GN_HEIGHTS; ++h) {
        for (int m = 0; m < GN_MAPS; ++m) {
            const int bank = gn_dial[h].soft * 2 + (m & 1);
            nm_header(&hdr_grey[h][m], PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(bank),
                      grey_mem[h][m / 2], PVR_BLEND_ONE, PVR_BLEND_ONE);
        }
    }
    /* the hardware's "other colour": as a destination factor it is the SOURCE colour:
     * picture x level + level x picture */
    for (int t = LV_TEX_WALL; t < LV_TEX_COUNT; ++t) {
        if (lv_tex_height[t] >= 0) {
            nm_header(&hdr_apply[t], PVR_TXRFMT_RGB565, tile_mem[t], PVR_BLEND_DESTCOLOR,
                      PVR_BLEND_DESTCOLOR);
        }
    }
    gn_set_ready(1, sc);
    return 1;
}

/* Loads SKY.BIN: the window tile into video memory with its opaque header, the mesh into main
 * RAM (kept for game_view), and the background colour. Returns 1 when the sky is in; 0 (file
 * missing or short, wrong magic, no memory) leaves the plain background and no sky. */
static int load_sky(void) {
    file_t fd = fs_open(SKY_FILE, O_RDONLY);
    if (fd < 0) {
        printf("sky: %s missing, no sky\n", SKY_FILE);
        return 0;
    }
    uint32_t head[SKY_HDR_BYTES / 4];
    int ok = fs_read(fd, head, SKY_HDR_BYTES) == SKY_HDR_BYTES && head[0] == SKY_MAGIC;
    const int nflat = (int)(head[2] & 0xFFFFu);
    const int ntex = (int)(head[2] >> 16);
    const int ntri = (int)(head[3] & 0xFFFFu);
    const size_t mesh_bytes = nflat * SKY_QUAD_FLAT + ntex * SKY_QUAD_TEX + ntri * SKY_TRI;
    uint8_t *tile = ok ? (uint8_t *)memalign(32, TILE_BYTES) : NULL;
    uint8_t *mesh = ok ? (uint8_t *)memalign(32, mesh_bytes) : NULL;
    ok = ok && tile && mesh && fs_read(fd, tile, TILE_BYTES) == (ssize_t)TILE_BYTES
         && fs_read(fd, mesh, mesh_bytes) == (ssize_t)mesh_bytes;
    fs_close(fd);
    if (ok) {
        sky_mem = pvr_mem_malloc(TILE_BYTES);
        ok = sky_mem != NULL;
    }
    if (!ok) {
        printf("sky: %s short, wrong or no memory: no sky\n", SKY_FILE);
        free(tile);
        free(mesh);
        return 0;
    }
    pvr_txr_load(tile, sky_mem, TILE_BYTES);
    free(tile);
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, 64, 64,
                     sky_mem, PVR_FILTER_NONE);
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_sky, &c);
    sky_mesh.nflat = nflat;
    sky_mesh.ntex = ntex;
    sky_mesh.ntri = ntri;
    sky_mesh.flat = (const gv_sky_cv_t *)mesh;
    sky_mesh.tex = (const gv_sky_tv_t *)(mesh + nflat * SKY_QUAD_FLAT);
    sky_mesh.tri = (const gv_sky_cv_t *)(mesh + nflat * SKY_QUAD_FLAT + ntex * SKY_QUAD_TEX);
    gv_sky_mesh(&sky_mesh);
    sky_mirror = sky_mesh;
    if (nflat >= SKY_RING_QUADS) {
        sky_mirror.flat += SKY_RING_QUADS * 4;
        sky_mirror.nflat -= SKY_RING_QUADS;
    }
    sky_mirror.ntri = 0;
    const uint32_t bg = head[1];
    pvr_set_bg_color((float)((bg >> 16) & 255u) / 255.0f, (float)((bg >> 8) & 255u) / 255.0f,
                     (float)(bg & 255u) / 255.0f);
    printf("sky: %d flat, %d textured, %d stars, mesh %u B, VRAM free %u B after\n", nflat, ntex,
           ntri, (unsigned)mesh_bytes, (unsigned)pvr_mem_available());
    return 1;
}

#if GAME_WETWALL
/* Makes the droplet texture into video memory and its header: translucent, the equal depth of
 * the wall under it, no depth write. Returns 1 when it is in; 0 (no wet wall in the level, or
 * memory short) draws no droplets. */
static int load_wet(void) {
    if (gww_init() <= 0) {
        return 0;
    }
    uint16_t *buf = (uint16_t *)memalign(32, GWW_TEX_BYTES);
    wet_mem = buf ? pvr_mem_malloc(GWW_TEX_BYTES) : NULL;
    if (!wet_mem) {
        free(buf);
        printf("wet: no memory, no droplets\n");
        return 0;
    }
    gww_make_texture(buf, GWW_TEX_SIDE);
    pvr_txr_load(buf, wet_mem, GWW_TEX_BYTES);
    free(buf);
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED,
                     GWW_TEX_SIDE, GWW_TEX_SIDE, wet_mem, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    pvr_poly_compile(&hdr_wet, &c);
    printf("wet: %d faces, texture %d B, VRAM free %u B after\n", gww_init(), GWW_TEX_BYTES,
           (unsigned)pvr_mem_available());
    return 1;
}
#endif

#if GAME_TORCH
/* The torch's two headers: sh4der_torch_headers' blends (carve: ZERO, DESTCOLOR; boost:
 * DESTCOLOR, ONE), translucent, no depth write, but a depth test, so at GR_TORCH_Z they cover
 * the level and the sky and leave the pistol as it is. */
static void torch_headers(void) {
    static const int src_of[2] = { PVR_BLEND_ZERO, PVR_BLEND_DESTCOLOR };
    static const int dst_of[2] = { PVR_BLEND_DESTCOLOR, PVR_BLEND_ONE };
    for (int k = 0; k < 2; ++k) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.gen.fog_type = PVR_FOG_DISABLE;
        c.depth.comparison = PVR_DEPTHCMP_GREATER;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        c.blend.src = src_of[k];
        c.blend.dst = dst_of[k];
        pvr_poly_compile(&hdr_torch[k], &c);
    }
}
#endif

/* See game_render.h. */
void gr_init(void) {
    pvr_set_bg_color(8.0f / 255.0f, 8.0f / 255.0f, 8.0f / 255.0f);
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;           /* back faces culled on the CPU */
    pvr_poly_compile(&hdr, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);     /* tracer, sparks, flash: additive */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_tr, &cxt);
#if GAME_TORCH
    torch_headers();
#endif
#if GAME_BARREL
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);     /* scorch: the floor times its colour */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.fog_type = PVR_FOG_DISABLE;
    cxt.blend.src = PVR_BLEND_DESTCOLOR;
    cxt.blend.dst = PVR_BLEND_ZERO;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_scorch, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);     /* bodies in the reflection: blended */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.fog_type = PVR_FOG_DISABLE;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_wet_body, &cxt);
#endif
    have_tex = load_tiles();
    if (!have_tex) {
        printf("tex: %s missing or short, level draws untextured\n", TILE_FILE);
    }
    load_nmap();
    have_sky = load_sky();
#if GAME_WETWALL
    have_wet = load_wet();
#endif
    if (GMI_ON) {
        have_mirror = sh4der_pl4nar_target_init(&mirror_tgt, GMI_TEX_W, GMI_TEX_H)
                      && sh4der_pl4nar_layer_header(&mirror_tgt, &hdr_layer, 0);
        printf("mirror: target %u B, VRAM free %u B after\n", (unsigned)mirror_tgt.bytes,
               (unsigned)pvr_mem_available());
    }
}

/* Sends vertex s through the store queues (direct render); eol ends the strip. */
static inline void put(const gv_vert_t *s, int eol) {
    pvr_vertex_t *v = (pvr_vertex_t *)pvr_dr_target();
    v->flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v->x = s->x;
    v->y = s->y;
    v->z = s->z;
    v->u = s->u;
    v->v = s->v;
    v->argb = s->argb;
    v->oargb = 0;
    pvr_dr_commit(v);
}

/* Sends ns strips of vertices v, strip k len[k] long, under the header already sent. */
static void strips(const gv_vert_t *v, const uint16_t *len, int ns) {
    int o = 0;
    for (int s = 0; s < ns; ++s) {
        int n = len[s];
        for (int k = 0; k < n; ++k) {
            put(&v[o + k], k == n - 1);
        }
        o += n;
    }
}

/* The sky strips of kind under header h, the header sent once when any. */
static void sky_pass(const gv_frame_t *f, int kind, const pvr_poly_hdr_t *h) {
    int o = 0;
    int any = 0;
    for (int s = 0; s < f->sns; ++s) {
        const int n = f->sky_len[s];
        if (f->sky_kind[s] == kind) {
            if (!any) {
                pvr_prim(h, sizeof(*h));
                any = 1;
            }
            for (int k = 0; k < n; ++k) {
                put(&f->sv[o + k], k == n - 1);
            }
        }
        o += n;
    }
}

/* The level strips of texture id tex, one header first when any; tex 0 (and every strip when
 * the tiles did not load) goes with the plain header. */
static void level_pass(const gv_frame_t *f, int tex) {
    int o = 0;
    int any = 0;
    for (int s = 0; s < f->ns; ++s) {
        int n = f->strip_len[s];
        int t = have_tex ? f->strip_tex[s] : 0;
        if (t == tex) {
            if (!any) {
                pvr_prim(tex ? &hdr_tex[tex] : &hdr, sizeof(hdr));
                any = 1;
            }
            for (int k = 0; k < n; ++k) {
                put(&f->v[o + k], k == n - 1);
            }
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
        t[k].x = c->v[k].x;
        t[k].y = c->v[k].y;
        t[k].z = c->v[k].z;
        t[k].u = c->v[k].u;
        t[k].v = c->v[k].v;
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

/* The grey pass of map m over the cells of height h: one header, sent only when a cell uses it.
 * Adds to the normal map stats. */
static void grey_pass(const gv_frame_t *f, int h, int m) {
    int sent = 0;
    for (int i = 0; i < f->ncell; ++i) {
        const gv_cell_t *c = &f->cell[i];
        if (c->hgt != h) {
            continue;
        }
        for (int p = 0; p < c->np; ++p) {
            if (c->map[p] != m) {
                continue;
            }
            if (!sent) {
                if (!sh4der_normalmap_send_header(&hdr_grey[h][m])) {
                    return;
                }
                sent = 1;
                nm_stats.ta_bytes += 32;
            }
            nm_stats.ta_bytes += 32 * send_cell(c, p);
            ++nm_stats.draws;
        }
    }
}

/* The last pass of the cells of tile t: the tile, DESTCOLOR x its colour, one header when a cell
 * uses it. Adds to the normal map stats. */
static void apply_pass(const gv_frame_t *f, int t) {
    int sent = 0;
    for (int i = 0; i < f->ncell; ++i) {
        const gv_cell_t *c = &f->cell[i];
        if (c->tex != t) {
            continue;
        }
        if (!sent) {
            if (!sh4der_normalmap_send_header(&hdr_apply[t])) {
                return;
            }
            sent = 1;
            nm_stats.ta_bytes += 32;
        }
        nm_stats.ta_bytes += 32 * send_cell(c, c->np);
        ++nm_stats.draws;
    }
}

/* See game_render.h. */
const gr_nm_stats_t *gr_nm_stats(void) {
    return &nm_stats;
}

/* See game_render.h. */
const gr_mirror_stats_t *gr_mirror_stats(void) {
    return &mirror_stats;
}

/* Scales n screen vertices (640 x 480 pixels) to the reflection target's pixels. */
static void to_target(gv_vert_t *v, int n) {
    for (int i = 0; i < n; ++i) {
        v[i].x *= (float)GMI_TEX_W * (1.0f / 640.0f);
        v[i].y *= (float)GMI_TEX_H * (1.0f / 480.0f);
    }
}

#if GAME_BARREL
/* Sends vertex s scaled from the screen's pixels to the reflection target's; eol ends the
 * strip. */
static void put_target(const gv_vert_t *s, int eol) {
    gv_vert_t t = *s;
    t.x *= (float)GMI_TEX_W * (1.0f / 640.0f);
    t.y *= (float)GMI_TEX_H * (1.0f / 480.0f);
    put(&t, eol);
}
#endif

/* Multiplies the colour of every textured strip of f by its tile's mean colour, so the
 * reflection's walls draw untextured at about the tone the screen shows. No return. */
static void tone_strips(gv_frame_t *f) {
    int o = 0;
    for (int s = 0; s < f->ns; ++s) {
        const int n = f->strip_len[s];
        const int t = have_tex ? f->strip_tex[s] : LV_TEX_NONE;
        const uint8_t *k = tile_tone[t];
        for (int i = 0; i < n && t != LV_TEX_NONE; ++i) {
            const uint32_t c = f->v[o + i].argb;
            const uint32_t r = ((c >> 16) & 255u) * k[0] / 255u;
            const uint32_t g = ((c >> 8) & 255u) * k[1] / 255u;
            const uint32_t b = (c & 255u) * k[2] / 255u;
            f->v[o + i].argb = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
        o += n;
    }
}

/* See game_render.h. */
void gr_mirror(gv_frame_t *f, const gm_state_t *s, const gv_sky_t *sky) {
    mirror_stats.verts = 0;
    if (!have_mirror) {
        return;
    }
    const uint64_t t0 = timer_us_gettime64();
    gm_state_t m;
    gmi_mirror_state(s, &m);
    if (have_sky) {
        gv_sky_mesh(&sky_mirror);
    }
    gv_build(f, &m, NULL, sky);
    if (have_sky) {
        gv_sky_mesh(&sky_mesh);
    }
    to_target(f->v, f->nv);
    to_target(f->sv, f->snv);
    tone_strips(f);
    pvr_wait_ready();
    if (!sh4der_pl4nar_target_begin(&mirror_tgt)) {
        return;
    }
    pvr_list_begin(PVR_LIST_OP_POLY);
    if (f->ns) {                                      /* the level untextured: no speckle */
        pvr_prim(&hdr, sizeof(hdr));
        strips(f->v, f->strip_len, f->ns);
    }
    if (have_sky && f->sns) {
        sky_pass(f, GV_SKY_FLAT, &hdr);
        sky_pass(f, GV_SKY_TEX, &hdr_sky);
    }
    pvr_list_finish();
#if GAME_BARREL
    int wet = 0;
    if (barrel_b) {                                   /* bodies standing in the water */
        pvr_list_begin(PVR_LIST_TR_POLY);
        pvr_prim(&hdr_wet_body, sizeof(hdr_wet_body));
        wet = gb_draw_mirror(barrel_b, &m, put_target);
        pvr_list_finish();
    }
#endif
    sh4der_pl4nar_target_end();
    mirror_drawn = 1;
    mirror_stats.verts = f->nv + f->snv;
#if GAME_BARREL
    mirror_stats.verts += wet;
#endif
    mirror_stats.ms = (float)(timer_us_gettime64() - t0) * 1e-3f;
}

/* See game_render.h. */
void gr_draw(const gv_frame_t *f, const gg_batch_op_t *gun, const gg_batch_tr_t *fx,
             const gmi_layer_t *layer, const gt_mesh_t *torch, const gr_echo_t *echo) {
#if GAME_TORCH
    const int lit = torch && torch->nc + torch->nb;
#else
    const int lit = 0;

    (void)torch;
#endif
#if GAME_BARREL
    const int bt = barrel_b && gb_tr_due(barrel_b);
#else
    const int bt = 0;
#endif
#if GAME_WETWALL
    const int wet = have_wet && f->wns;
#else
    const int wet = 0;
#endif
    const int lay = mirror_drawn && layer && layer->ns;
    echo_verts = 0;
    pvr_wait_ready();
    const uint64_t t0 = timer_us_gettime64();
    nm_stats.cells = f->ncell;
    nm_stats.draws = 0;
    nm_stats.ta_bytes = 0;
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (int t = LV_TEX_NONE; t < LV_TEX_COUNT; ++t) {
        level_pass(f, t);
    }
    if (have_sky && f->sns) {                         /* far behind the level: depth hides it */
        sky_pass(f, GV_SKY_FLAT, &hdr);
        sky_pass(f, GV_SKY_TEX, &hdr_sky);
    }
    if (f->ncell && sh4der_normalmap_send_header(&hdr)) {    /* cells' flat level: grey, at half */
        nm_stats.ta_bytes += 32;
        for (int i = 0; i < f->ncell; ++i) {
            nm_stats.ta_bytes += 32 * send_cell(&f->cell[i], -1);
            ++nm_stats.draws;
        }
    }
    pvr_prim(&hdr, sizeof(hdr));
#if GAME_BARREL
    if (barrel_b) {                                   /* plain opaque, the same header */
        gb_draw_body(barrel_b, barrel_s, put);
    }
#endif
    strips(gun->v, gun->strip_len, gun->ns);          /* after the level, own depth keys above it */
    pvr_list_finish();
    if (f->ncell || fx->ns || lay || lit || echo || bt || wet) {
        pvr_list_begin(PVR_LIST_TR_POLY);
        for (int k = 0; k < GN_HEIGHTS * GN_MAPS && f->ncell; ++k) {
            grey_pass(f, k / GN_MAPS, k % GN_MAPS);
        }
        for (int t = LV_TEX_WALL; t < LV_TEX_COUNT && f->ncell; ++t) {
            apply_pass(f, t);
        }
#if GAME_WETWALL
        if (wet) {                                    /* on the walls, over their relief */
            pvr_prim(&hdr_wet, sizeof(hdr_wet));
            strips(f->wv, f->wet_len, f->wns);
        }
#endif
#if GAME_BARREL
        if (bt) {                                     /* on the floor, under the puddles' layer */
            pvr_prim(&hdr_scorch, sizeof(hdr_scorch));
            gb_draw_scorch(barrel_b, barrel_s, put);
        }
#endif
        if (lay) {                                    /* over the puddles, under the effects */
            pvr_prim(&hdr_layer, sizeof(hdr_layer));
            strips(layer->v, layer->len, layer->ns);
        }
#if GAME_TORCH
        if (lit) {                                    /* over the level, under the pistol */
            sh4der_torch_draw(&hdr_torch[0], torch->v, torch->nc, GR_TORCH_Z);
            sh4der_torch_draw(&hdr_torch[1], &torch->v[torch->nc], torch->nb, GR_TORCH_Z);
        }
#endif
        if (echo) {                                   /* diagnostic, over the layer */
            pvr_prim(&hdr_tr, sizeof(hdr_tr));
            echo_verts = ge_draw(echo->e, echo->s, echo->now_ms, put);
        }
#if GAME_BARREL
        if (bt) {                                     /* fire: additive, before the shot's fx */
            pvr_prim(&hdr_tr, sizeof(hdr_tr));
            gb_draw_fire(barrel_b, barrel_s, put);
        }
#endif
        if (fx->ns) {
            pvr_prim(&hdr_tr, sizeof(hdr_tr));
            strips(fx->v, fx->strip_len, fx->ns);
        }
        pvr_list_finish();
    }
    pvr_scene_finish();
    nm_stats.submit_ms = (float)(timer_us_gettime64() - t0) * 1e-3f;
}

#if GAME_BARREL
/* See game_render.h. */
void gr_barrels(const gb_state_t *b, const gm_state_t *s) {
    barrel_b = b;
    barrel_s = s;
}
#endif

/* See game_render.h. */
int gr_echo_verts(void) {
    return echo_verts;
}
