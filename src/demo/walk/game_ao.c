/* game_ao.c: the start-up occlusion bake of the level and the vertex colours it gives.
 * For each face of each room: its middle and normal, then for each of its vertices the sample
 * point, the boxes in reach of it (copied to a short list), one sh4der_aobake_bytes call and the
 * colour. A point that comes out closed is baked once more from deeper in its face.
 * The ray set is made once (sh4der_aobake_rays); the maths is SH4ZAM's.
 * The cut points of panel walls and the puddle patch vertices (lv_blend) cast no rays: they take
 * the blend of the corners of the face under them, the colour that face drew there. Last, the
 * puddle patches take the wet tone (lv_wet, lv_wet_vert).
 *
 * Use: gao_bake(&stats) once at start (see game_ao.h).
 */
#include "game_ao.h"
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_aobake.h"
#include "sh4der_aolook.h"
#include "level_data.h"
#if GAME_WETWALL
#include "game_wetwall.h"
#endif

#define GAO_RAYS_MAX 64

static float dirs[GAO_RAYS_MAX][3];
static sh4der_aobake_box_t near_box[GAO_NEAR_MAX];
static int next_cut;                    /* the first lv_blend entry the bake has not passed yet */

/* 1 if vertex vi is a cut point (lv_blend); vi must not go down between calls in one bake. */
static int is_cut(int vi) {
    while (next_cut < lv_blend_count && lv_blend[next_cut].v < vi) {
        ++next_cut;
    }
    return next_cut < lv_blend_count && lv_blend[next_cut].v == vi;
}

/* One 8-bit channel at bit shift sh of the blend b of three corner colours (weights sum 255). */
static uint32_t blend_channel(const lv_blend_t *b, unsigned sh) {
    uint32_t sum = 127u;

    for (int k = 0; k < 3; ++k) {
        sum += ((lv_col[b->c[k]] >> sh) & 255u) * b->w[k];
    }
    return (sum / 255u) << sh;
}

/* Writes lv_col (and bytes, if not NULL) of every cut point from its face corners, which must
 * be baked already. */
static void blend_cuts(uint8_t *bytes) {
    for (int i = 0; i < lv_blend_count; ++i) {
        const lv_blend_t *b = &lv_blend[i];

        const uint32_t r = blend_channel(b, 16u);
        const uint32_t g = blend_channel(b, 8u);

        lv_col[b->v] = 0xFF000000u | r | g | blend_channel(b, 0u);
        if (bytes) {
            uint32_t sum = 127u;

            for (int k = 0; k < 3; ++k) {
                sum += (uint32_t)bytes[b->c[k]] * b->w[k];
            }
            bytes[b->v] = (uint8_t)(sum / 255u);
        }
    }
}

/* One colour channel: a x look + l x (1 + plain), rounded and held to 0..255. */
static uint32_t channel(unsigned a, unsigned l, float look, float plain) {
    const float c = shz_fmaf((float)l, 1.0f + plain, (float)a * look);

    return (uint32_t)(shz_clampf(c, 0.0f, 255.0f) + 0.5f);
}

/* The colour of vertex vi from its light parts, less dl (NULL: none) from its Lh, and an
 * occlusion byte (255 open). */
static uint32_t colour_less(int vi, unsigned byte, const uint8_t *dl) {
    const lv_vlit_t *p = &lv_vlit[vi];
    const float plain = sh4der_aobake_open(byte, 0);
    const float look = sh4der_aolook_share((unsigned)lv_ao.look, plain);
    unsigned l[3] = { p->l[0], p->l[1], p->l[2] };

    for (int k = 0; k < 3 && dl; ++k) {
        l[k] = l[k] > dl[k] ? l[k] - dl[k] : 0u;
    }
    const uint32_t r = channel(p->a[0], l[0], look, plain);
    const uint32_t g = channel(p->a[1], l[1], look, plain);
    const uint32_t b = channel(p->a[2], l[2], look, plain);

    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

/* The colour of vertex vi from its light parts and an occlusion byte (255 open). */
static uint32_t colour(int vi, unsigned byte) {
    return colour_less(vi, byte, NULL);
}

/* Copies the boxes whose nearest point lies within reach of s into near_box; returns how many
 * there were (may be more than GAO_NEAR_MAX: only the first GAO_NEAR_MAX are kept). */
static unsigned gather(const float s[3], float reach) {
    const float r2 = reach * reach;
    unsigned n = 0;

    for (int i = 0; i < lv_box_count; ++i) {
        const lv_box_t *b = &lv_box[i];
        const float dx = shz_fmaxf(shz_fmaxf(b->lo[0] - s[0], s[0] - b->hi[0]), 0.0f);
        const float dy = shz_fmaxf(shz_fmaxf(b->lo[1] - s[1], s[1] - b->hi[1]), 0.0f);
        const float dz = shz_fmaxf(shz_fmaxf(b->lo[2] - s[2], s[2] - b->hi[2]), 0.0f);

        if (shz_mag_sqr3f(dx, dy, dz) >= r2) {
            continue;
        }
        if (n < GAO_NEAR_MAX) {
            for (int k = 0; k < 3; ++k) {
                near_box[n].lo[k] = b->lo[k];
                near_box[n].hi[k] = b->hi[k];
            }
        }
        ++n;
    }
    return n;
}

/* The sample point of a vertex at v on a face with middle m: GAO_INSET toward the middle, at most
 * half the way; with deep set, GAO_DEEP of the way. Writes s. */
static void sample_point(const lv_vert_t *v, const float m[3], int deep, float s[3]) {
    const float d[3] = { m[0] - v->x, m[1] - v->y, m[2] - v->z };
    const float len = shz_sqrtf(shz_mag_sqr3f(d[0], d[1], d[2]));
    float k = deep ? GAO_DEEP : 0.0f;

    if (!deep && len > 1.0e-6f) {
        k = shz_divf(shz_fminf(0.5f * len, GAO_INSET), len);
    }
    s[0] = shz_fmaf(d[0], k, v->x);
    s[1] = shz_fmaf(d[1], k, v->y);
    s[2] = shz_fmaf(d[2], k, v->z);
}

/* One 8-bit channel at bit shift sh of colour c made wet: x scale, then share of the way to
 * tint, then only strength (0..1) of the way from c to that. */
static uint32_t wet_channel(uint32_t c, unsigned sh, uint8_t tint, float scale, float share,
                            float strength) {
    const float v = (float)((c >> sh) & 255u);
    const float w = shz_lerpf(v * scale, (float)tint, share);
    const float o = shz_lerpf(v, w, strength);

    return (uint32_t)(shz_clampf(o, 0.0f, 255.0f) + 0.5f) << sh;
}

/* Turns the puddle patch vertices (lv_wet_vert) wet: the tone of lv_wet scaled by the puddle's
 * depth, by each vertex's strength. Their blended colours must be final. */
static void wet_floor(void) {
    for (int i = 0; i < lv_wet_count; ++i) {
        const lv_wet_vert_t *e = &lv_wet_vert[i];
        const float d = lv_puddle[e->p].depth;
        const float scale = 1.0f - d * (1.0f - lv_wet.scale);
        const float share = shz_fminf(1.0f, d * lv_wet.share);
        const float k = (float)e->strength * (1.0f / 255.0f);
        const uint32_t c = lv_col[e->v];
        const uint32_t r = wet_channel(c, 16u, lv_wet.tint[0], scale, share, k);
        const uint32_t g = wet_channel(c, 8u, lv_wet.tint[1], scale, share, k);
        const uint32_t b = wet_channel(c, 0u, lv_wet.tint[2], scale, share, k);

        lv_col[e->v] = 0xFF000000u | r | g | b;
    }
}

/* Bakes every vertex of face fi of room R: occlusion byte (also to bytes, if not NULL), then colour
 * into lv_col. */
static void bake_face(const lv_room_t *R, int fi, unsigned rays, gao_stats_t *st, uint8_t *bytes) {
    const lv_face_t *F = &lv_face[fi];
    const float n[1][3] = { { F->nx, F->ny, F->nz } };
    const float reach = lv_ao.reach + SH4DER_AOBAKE_PUSH;
    float m[3] = { 0.0f, 0.0f, 0.0f };

    for (int k = 0; k < F->n; ++k) {
        const lv_vert_t *v = &lv_vert[R->v0 + F->v + k];

        m[0] += v->x;
        m[1] += v->y;
        m[2] += v->z;
    }
    const float inv = shz_divf(1.0f, (float)F->n);

    m[0] *= inv;
    m[1] *= inv;
    m[2] *= inv;
    for (int k = 0; k < F->n; ++k) {
        const int vi = R->v0 + F->v + k;
        uint8_t byte = 0;

        if (is_cut(vi)) {
            continue;
        }
        for (int deep = 0; deep < 2 && byte == 0; ++deep) {
            float s[1][3];

            sample_point(&lv_vert[vi], m, deep, s[0]);
            const unsigned nn = gather(s[0], reach);
            const unsigned used = nn < GAO_NEAR_MAX ? nn : GAO_NEAR_MAX;
            const sh4der_aobake_occl_t occl = { 0, 0u, near_box, used, 0, 0.0f };

            if (nn > GAO_NEAR_MAX) {
                ++st->overflow;
            }
            if (deep) {
                ++st->deep;
            }
            st->near_max = nn > st->near_max ? nn : st->near_max;
            st->tests += (unsigned long)used * rays;
            sh4der_aobake_bytes(&occl, (const float (*)[3])s, n, 1u, (const float (*)[3])dirs,
                                rays, lv_ao.reach, SH4DER_AOBAKE_PUSH, &byte, 0);
        }
        lv_col[vi] = colour(vi, byte);
        if (bytes) {
            bytes[vi] = byte;
        }
        ++st->verts;
    }
}

/* Bakes the occlusion of the whole level into lv_col (see game_ao.h). */
void gao_bake(gao_stats_t *st, uint8_t *bytes) {
    gao_stats_t local = { 0u, 0u, 0ul, 0u, 0u, 0u };
    const unsigned rays = lv_ao.rays < GAO_RAYS_MAX ? (unsigned)lv_ao.rays : GAO_RAYS_MAX;

    if (!st) {
        st = &local;
    }
    *st = local;
    st->boxes = (unsigned)lv_box_count;
    if (!lv_ao.on) {
        for (int i = 0; i < lv_vert_count; ++i) {
            lv_col[i] = colour(i, 255u);
            if (bytes) {
                bytes[i] = 255;
            }
        }
        st->verts = (unsigned)lv_vert_count;
        blend_cuts(bytes);
        wet_floor();
#if GAME_WETWALL
        gww_darken();
#endif
        return;
    }
    sh4der_aobake_rays(dirs, rays);
    next_cut = 0;
    for (int ri = 0; ri < lv_room_count; ++ri) {
        const lv_room_t *R = &lv_room[ri];

        for (int fi = R->f0; fi < R->f0 + R->fn; ++fi) {
            bake_face(R, fi, rays, st, bytes);
        }
    }
    blend_cuts(bytes);
    wet_floor();
#if GAME_WETWALL
    gww_darken();
#endif
}

/* Writes every colour of lv_col again from bytes (see game_ao.h), less's Lh shares taken off. */
void gao_recolour(const uint8_t *bytes, const lv_flick_t *less, int n) {
    int next = 0;

    next_cut = 0;
    for (int vi = 0; vi < lv_vert_count; ++vi) {
        if (is_cut(vi)) {
            continue;
        }
        while (less && next < n && less[next].v < vi) {
            ++next;
        }
        const uint8_t *dl = less && next < n && less[next].v == vi ? less[next].d : NULL;

        lv_col[vi] = colour_less(vi, bytes ? bytes[vi] : 255u, dl);
    }
    blend_cuts(NULL);
    wet_floor();
#if GAME_WETWALL
    gww_darken();
#endif
}
