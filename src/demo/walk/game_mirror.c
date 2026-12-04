/* game_mirror.c: the puddles' reflection layer and mirrored state (see game_mirror.h).
 *
 * Each puddle is a fan from its centre to its outline (lv_puddle), cut in camera space into
 * slabs lv_layer.ripple_m wide across the flow heading (lv_layer.flow), counted from the
 * puddle's centre and moved along the heading at lv_layer.flow_mps: a slab is one ripple strip,
 * so the strips stay put while walking and run with the water. A slab whose depth ratio is too
 * big for the screen-spot lookup is halved (sh4der_pl4nar_tri_split).
 * A screen corner on the line between its two neighbours is dropped before a piece goes out:
 * a strip triangle over such corners has no area, and the PVR draws one as a line of pixels.
 * Pure maths on SH4ZAM, no PVR, so it also builds on a PC.
 *
 * Use: gmi_layer_build once a frame, then gmi_mirror_state for the reflection pass.
 */
#include "game_mirror.h"
#include "level_data.h"
#include "sh4der_pl4nar.h"
#include "sh4der_guard.h"
#include <sh4zam/shz_sh4zam.h>

#define GMI_POLY_MAX 8              /* corners of a clipped slab piece */

/* a corner in camera space (x right, y up, w view depth, metres) with its alpha share */
typedef struct {
    float x;
    float y;
    float w;
    float keep;
} gmi_pt_t;

/* the camera of one frame and the per-puddle lookup values */
typedef struct {
    float e[3];
    float r[3];
    float f[3];
    float u[3];
    float height;                   /* eye over the layer, metres */
    float vc;                       /* the target row of the puddle's centre, 0..1 */
    float smear;                    /* 1 / stretch down the puddle */
    float shift;                    /* u step of the odd ripple strips */
    float fd[3];                    /* the flow heading in camera space */
    float d0;                       /* flow coordinate of strip 0's near edge, metres */
    uint32_t tint;
} gmi_cam_t;

/* The point a share t of the way from a to b. */
static gmi_pt_t lerp_pt_(const gmi_pt_t *a, const gmi_pt_t *b, float t) {
    gmi_pt_t o;
    o.x = shz_lerpf(a->x, b->x, t);
    o.y = shz_lerpf(a->y, b->y, t);
    o.w = shz_lerpf(a->w, b->w, t);
    o.keep = shz_lerpf(a->keep, b->keep, t);
    return o;
}

/* World point (x, y, z) into camera space with alpha share keep. */
static gmi_pt_t to_cam_(const gmi_cam_t *c, float x, float y, float z, float keep) {
    const float dx = x - c->e[0];
    const float dy = y - c->e[1];
    const float dz = z - c->e[2];
    gmi_pt_t o;
    o.x = shz_dot6f(c->r[0], c->r[1], c->r[2], dx, dy, dz);
    o.y = shz_dot6f(c->u[0], c->u[1], c->u[2], dx, dy, dz);
    o.w = shz_dot6f(c->f[0], c->f[1], c->f[2], dx, dy, dz);
    o.keep = keep;
    return o;
}

/* Clips convex polygon in (n corners) to w >= lim (above 1) or w <= lim (above 0) into out.
 * Returns the corners kept (0 when none). */
static int clip_w_(const gmi_pt_t *in, int n, gmi_pt_t *out, float lim, int above) {
    int m = 0;
    for (int k = 0; k < n; ++k) {
        const gmi_pt_t *a = &in[k];
        const gmi_pt_t *b = &in[(k + 1) % n];
        const int ia = above ? a->w >= lim : a->w <= lim;
        const int ib = above ? b->w >= lim : b->w <= lim;
        if (ia) {
            out[m++] = *a;
        }
        if (ia != ib) {
            out[m++] = lerp_pt_(a, b, (lim - a->w) / (b->w - a->w));
        }
    }
    return m;
}

/* Flow coordinate of camera point p: metres along the heading past strip 0's near edge. */
static float flow_at_(const gmi_cam_t *c, const gmi_pt_t *p) {
    return shz_dot6f(c->fd[0], c->fd[1], c->fd[2], p->x, p->y, p->w) - c->d0;
}

/* Clips convex polygon in (n corners) to flow coordinate >= lim (above 1) or <= lim (above 0)
 * into out. Returns the corners kept (0 when none). */
static int clip_d_(const gmi_cam_t *c, const gmi_pt_t *in, int n, gmi_pt_t *out, float lim,
                   int above) {
    int m = 0;
    for (int k = 0; k < n; ++k) {
        const gmi_pt_t *a = &in[k];
        const gmi_pt_t *b = &in[(k + 1) % n];
        const float da = flow_at_(c, a);
        const float db = flow_at_(c, b);
        const int ia = above ? da >= lim : da <= lim;
        const int ib = above ? db >= lim : db <= lim;
        if (ia) {
            out[m++] = *a;
        }
        if (ia != ib) {
            out[m++] = lerp_pt_(a, b, shz_divf(lim - da, db - da));
        }
    }
    return m;
}

/* One layer vertex of camera point p: screen spot, depth, lookup, alpha. odd: the ripple strip
 * steps aside. */
static gv_vert_t vert_(const gmi_cam_t *c, const gmi_pt_t *p, int odd) {
    const float iw = shz_invf_fsrra(p->w);
    const float dist = shz_sqrtf(shz_mag_sqr3f(p->x, p->y, p->w));
    const float fres = sh4der_pl4nar_fresnel(c->height / dist, SH4DER_PL4NAR_F0_WATER);
    const float a = shz_fminf(lv_layer.alpha_max, fres * lv_layer.gain) * p->keep;
    gv_vert_t o;
    o.x = 320.0f + GV_FOCAL * p->x * iw;
    o.y = 240.0f - GV_FOCAL * p->y * iw;
    o.z = iw;
    o.u = o.x * (1.0f / 640.0f) + (odd ? c->shift : 0.0f);
    o.v = c->vc + (1.0f - o.y * (1.0f / 480.0f) - c->vc) * c->smear;
    o.argb = ((uint32_t)(shz_saturatef(a) * 255.0f + 0.5f) << 24) | c->tint;
    return o;
}

/* 1 when screen corner b makes area with its neighbours a and c (SH4DER-PVR's pixel test at
 * SH4DER_GUARD_MIN_AREA2_PX, non-finite points fail), 0 when it lies on the line a-c. */
static int corner_ok_(const gv_vert_t *a, const gv_vert_t *b, const gv_vert_t *c) {
    return sh4der_tri_area_px_ok(a->x, a->y, b->x, b->y, c->x, c->y, SH4DER_GUARD_MIN_AREA2_PX);
}

/* Appends polygon p (n corners round the edge, at most GMI_POLY_MAX) as one strip in zig-zag
 * order 0, 1, m-1, 2, ...: first the screen corners that fail corner_ok_ with their two
 * neighbours are dropped, again until every corner passes; under 3 left, nothing is sent.
 * Counts a drop when the layer is full. */
static void emit_(gmi_layer_t *L, const gmi_cam_t *c, const gmi_pt_t *p, int n, int odd) {
    gv_vert_t q[GMI_POLY_MAX];
    for (int k = 0; k < n; ++k) {
        q[k] = vert_(c, &p[k], odd);
    }
    int m = n;
    int k = 0;
    while (m >= 3 && k < m) {
        if (corner_ok_(&q[(k + m - 1) % m], &q[k], &q[(k + 1) % m])) {
            ++k;
            continue;
        }
        for (int j = k; j + 1 < m; ++j) {
            q[j] = q[j + 1];
        }
        --m;
        k = 0;
    }
    if (m < 3) {
        return;
    }
    if (L->nv + m > GMI_MAX_VERTS || L->ns >= GMI_MAX_STRIPS) {
        ++L->dropped;
        return;
    }
    int i = 1;
    int j = m - 1;
    gv_vert_t *o = &L->v[L->nv];
    o[0] = q[0];
    for (int t = 1; t < m; ++t) {
        o[t] = (t & 1) ? q[i++] : q[j--];
    }
    L->nv += m;
    L->len[L->ns++] = (uint16_t)m;
}

/* Triangle t, halved at its deepest edge (sh4der_pl4nar_tri_split) up to depth more times. */
static void split_(gmi_layer_t *L, const gmi_cam_t *c, const gmi_pt_t *t, int depth, int odd) {
    const float w[3] = { t[0].w, t[1].w, t[2].w };
    const int k = depth > 0 ? sh4der_pl4nar_tri_split(w, SH4DER_PL4NAR_SPLIT_RATIO) : -1;
    if (k < 0) {
        emit_(L, c, t, 3, odd);
        return;
    }
    const gmi_pt_t mid = lerp_pt_(&t[k], &t[(k + 1) % 3], 0.5f);
    const gmi_pt_t a[3] = { t[k], mid, t[(k + 2) % 3] };
    const gmi_pt_t b[3] = { mid, t[(k + 1) % 3], t[(k + 2) % 3] };
    split_(L, c, a, depth - 1, odd);
    split_(L, c, b, depth - 1, odd);
}

/* A slab piece p (n corners): one strip when its depth ratio is small, else its fan triangles
 * halved. */
static void piece_(gmi_layer_t *L, const gmi_cam_t *c, const gmi_pt_t *p, int n, int odd) {
    float lo = p[0].w;
    float hi = p[0].w;
    for (int k = 1; k < n; ++k) {
        lo = shz_fminf(p[k].w, lo);
        hi = shz_fmaxf(p[k].w, hi);
    }
    if (hi <= SH4DER_PL4NAR_SPLIT_RATIO * lo) {
        emit_(L, c, p, n, odd);
        return;
    }
    for (int k = 1; k + 1 < n; ++k) {
        const gmi_pt_t t[3] = { p[0], p[k], p[k + 1] };
        split_(L, c, t, GMI_SPLIT_DEPTH, odd);
    }
}

/* Fan triangle t of one puddle: dropped when wholly behind the near plane or outside one side
 * plane, else cut at the near plane and into ripple slabs across the flow. */
static void fan_tri_(gmi_layer_t *L, const gmi_cam_t *c, const gmi_pt_t *t) {
    unsigned out = 15u;
    float hi = t[0].w;
    for (int k = 0; k < 3; ++k) {
        out &= (t[k].x > GV_TANX * t[k].w ? 1u : 0u) | (t[k].x < -GV_TANX * t[k].w ? 2u : 0u)
               | (t[k].y > GV_TANY * t[k].w ? 4u : 0u) | (t[k].y < -GV_TANY * t[k].w ? 8u : 0u);
        hi = shz_fmaxf(t[k].w, hi);
    }
    if (out || hi < GV_NEAR) {
        return;
    }
    gmi_pt_t p[GMI_POLY_MAX];
    const int n = clip_w_(t, 3, p, GV_NEAR, 1);
    if (n < 3) {
        return;
    }
    float lo = flow_at_(c, &p[0]);
    hi = lo;
    for (int k = 1; k < n; ++k) {
        const float d = flow_at_(c, &p[k]);
        lo = shz_fminf(d, lo);
        hi = shz_fmaxf(d, hi);
    }
    const float band = lv_layer.ripple_m;
    const float inv = shz_invf(band);
    const int j0 = (int)shz_floorf(lo * inv);
    const int j1 = (int)shz_floorf(hi * inv);
    for (int j = j0; j <= j1; ++j) {
        gmi_pt_t a[GMI_POLY_MAX];
        gmi_pt_t b[GMI_POLY_MAX];
        const int na = clip_d_(c, p, n, a, (float)j * band, 1);
        const int nb = na >= 3 ? clip_d_(c, a, na, b, (float)(j + 1) * band, 0) : 0;
        if (nb >= 3) {
            piece_(L, c, b, nb, j & 1);
        }
    }
}

/* Metres the strips have moved along the flow at now_ms (ms), wrapped to two strips. */
static float flow_phase_(uint32_t now_ms) {
    const float span = 2.0f * lv_layer.ripple_m;
    if (lv_layer.flow_mps <= 0.0f) {
        return 0.0f;
    }
    const uint32_t period = (uint32_t)(shz_divf(span * 1000.0f, lv_layer.flow_mps) + 0.5f);
    if (period == 0u) {
        return 0.0f;
    }
    return (float)(now_ms % period) * shz_divf(span, (float)period);
}

/* See game_mirror.h. */
void gmi_mirror_state(const gm_state_t *s, gm_state_t *m) {
    *m = *s;
    m->z = 2.0f * lv_layer.lift - s->z - 2.0f * s->eye;
    m->pitch = -s->pitch;
}

/* See game_mirror.h. */
int gmi_layer_build(gmi_layer_t *L, const gm_state_t *s, uint32_t now_ms) {
    L->nv = 0;
    L->ns = 0;
    L->dropped = 0;
    if (!GMI_ON || s->room < 0) {
        return 0;
    }
    const shz_sincos_t yw = shz_sincosf(s->yaw);
    const shz_sincos_t pt = shz_sincosf(s->pitch);
    const float z = lv_layer.lift + GMI_LAYER_RISE;
    const uint32_t g = (uint32_t)lv_layer.tint;
    gmi_cam_t c;
    c.e[0] = s->x;
    c.e[1] = s->y;
    c.e[2] = s->z + s->eye;
    c.r[0] = yw.cos;
    c.r[1] = yw.sin;
    c.r[2] = 0.0f;
    c.f[0] = -yw.sin * pt.cos;
    c.f[1] = yw.cos * pt.cos;
    c.f[2] = pt.sin;
    c.u[0] = yw.sin * pt.sin;
    c.u[1] = -yw.cos * pt.sin;
    c.u[2] = pt.cos;
    c.height = c.e[2] - z;
    c.shift = (float)lv_layer.ripple_texels * (1.0f / (float)GMI_TEX_W);
    c.tint = (g << 16) | (g << 8) | g;
    c.fd[0] = shz_dot6f(c.r[0], c.r[1], 0.0f, lv_layer.flow[0], lv_layer.flow[1], 0.0f);
    c.fd[1] = shz_dot6f(c.u[0], c.u[1], 0.0f, lv_layer.flow[0], lv_layer.flow[1], 0.0f);
    c.fd[2] = shz_dot6f(c.f[0], c.f[1], 0.0f, lv_layer.flow[0], lv_layer.flow[1], 0.0f);
    const float phase = flow_phase_(now_ms);
    for (int i = 0; i < lv_puddle_count; ++i) {
        const lv_puddle_t *P = &lv_puddle[i];
        const gmi_pt_t mid = to_cam_(&c, P->c[0], P->c[1], z, 1.0f);
        c.vc = 0.0f;
        c.smear = 1.0f;
        c.d0 = shz_dot6f(c.fd[0], c.fd[1], c.fd[2], mid.x, mid.y, mid.w) + phase;
        if (mid.w > GV_NEAR) {
            c.vc = 1.0f - (240.0f - GV_FOCAL * mid.y * shz_invf_fsrra(mid.w)) * (1.0f / 480.0f);
            c.smear = shz_invf_fsrra(lv_layer.smear);
        }
        for (int k = 0; k < P->n; ++k) {
            const int k1 = (k + 1) % P->n;
            const gmi_pt_t t[3] = {
                mid,
                to_cam_(&c, P->xy[k][0], P->xy[k][1], z, lv_layer.rim),
                to_cam_(&c, P->xy[k1][0], P->xy[k1][1], z, lv_layer.rim)
            };
            fan_tri_(L, &c, t);
        }
    }
    return L->ns;
}
