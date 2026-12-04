/* game_view.c: first-person view build (see game_view.h).
 *
 * Culls rooms and faces, clips at the near plane, lights and projects the level into strips,
 * turns muzzle-lit wall faces into normal map cells and adds the sky strips. Pure maths on
 * SH4ZAM; no PVR, so it also builds on a PC.
 *
 * Use: gv_build once a frame; game_render.c draws the result.
 */
#include "game_view.h"
#include "game_nmap.h"
#include "game_torch.h"
#include "level_data.h"
#if GAME_WETWALL
#include "game_wetwall.h"
#endif
#include <sh4zam/shz_sh4zam.h>

#define LUM_R          0.299f       /* luminance weights of red, green, blue (Rec. 601) */
#define LUM_G          0.587f
#define LUM_B          0.114f
#define TORCH_INV_R2   (1.0f / (GT_REACH_M * GT_REACH_M))

static shz_mat4x4_t g_mat;

/* Loads the 16 floats m (column-major) into XMTRX. */
static void xm_set(const float *m) {
    for (int i = 0; i < 16; ++i) {
        g_mat.elem[i] = m[i];
    }
    shz_xmtrx_load_4x4(&g_mat);
}

/* Point (x, y, z) through XMTRX into o[0..2]. */
static void xm_tf(float x, float y, float z, float *o) {
    shz_vec4_t r = shz_xmtrx_transform_vec4(shz_vec4_init(x, y, z, 1.0f));
    o[0] = r.x;
    o[1] = r.y;
    o[2] = r.z;
}

/* Sine and cosine of a radians into *s and *c. */
static void sincos_(float a, float *s, float *c) {
    shz_sincos_t r = shz_sincosf(a);
    *s = r.sin;
    *c = r.cos;
}

/* 1 / x (FSRRA). */
static float inv_(float x) {
    return shz_invf_fsrra(x);
}

/* 1 / sqrt(x) (FSRRA). */
static float inv_sqrt_(float x) {
    return shz_inv_sqrtf_fsrra(x);
}

/* camera space + colour + texture coordinates + world position */
typedef struct {
    float x;
    float y;
    float z;
    float r;
    float g;
    float b;
    float u;
    float v;
    float wx;
    float wy;
    float wz;
} cv_t;

/* The point a share t (0..1) of the way from a to b, every field interpolated. */
static cv_t lerp_cv(const cv_t *a, const cv_t *b, float t) {
    cv_t o;
    o.x = shz_lerpf(a->x, b->x, t);
    o.y = shz_lerpf(a->y, b->y, t);
    o.z = shz_lerpf(a->z, b->z, t);
    o.r = shz_lerpf(a->r, b->r, t);
    o.g = shz_lerpf(a->g, b->g, t);
    o.b = shz_lerpf(a->b, b->b, t);
    o.u = shz_lerpf(a->u, b->u, t);
    o.v = shz_lerpf(a->v, b->v, t);
    o.wx = shz_lerpf(a->wx, b->wx, t);
    o.wy = shz_lerpf(a->wy, b->wy, t);
    o.wz = shz_lerpf(a->wz, b->wz, t);
    return o;
}

/* A grey level 0..1 as a vertex colour byte, rounded; out of range is clamped. */
static uint8_t grey_byte_(float g) {
    return (uint8_t)(shz_saturatef(g) * 255.0f + 0.5f);
}

/* Projects convex polygon p (n corners round the edge, camera space, n <= 8) into out as one
 * strip in zig-zag order 0, 1, n-1, 2, ... */
static void zigzag_(gv_vert_t *out, const cv_t *p, int n) {
    int i = 1;
    int j = n - 1;
    int k = 0;
    int order[8];
    order[k++] = 0;
    while (k < n) {
        order[k++] = i++;
        if (k < n) {
            order[k++] = j--;
        }
    }
    for (k = 0; k < n; ++k) {
        const cv_t *c = &p[order[k]];
        float iz = inv_(c->z);
        gv_vert_t *o = &out[k];
        o->x = 320.0f + GV_FOCAL * c->x * iz;
        o->y = 240.0f - GV_FOCAL * c->y * iz;
        o->z = iz;
        o->argb = 0xFF000000u | ((uint32_t)c->r << 16) | ((uint32_t)c->g << 8) | (uint32_t)c->b;
        o->u = c->u;
        o->v = c->v;
    }
}

/* Polygon p (n corners) as one strip of texture id tex into f; dropped and counted when a cap
 * is full. */
static void emit(gv_frame_t *f, const cv_t *p, int n, int tex) {
    if (f->nv + n > GV_MAX_VERTS || f->ns >= GV_MAX_STRIPS) {
        ++f->dropped;
        return;
    }
    zigzag_(&f->v[f->nv], p, n);
    f->nv += n;
    f->strip_tex[f->ns] = (uint8_t)tex;
    f->strip_len[f->ns++] = (uint16_t)n;
}

#if GAME_WETWALL
/* Polygon p (n corners round the edge, camera space, lit colour, world position) of wet face wi
 * as one droplet strip into f, in the zig-zag order of zigzag_: the same screen place and depth,
 * the droplet texture place and colour (game_wetwall.h). Left out when every corner's alpha is
 * 0; dropped and counted when a cap is full. */
static void wet_emit_(gv_frame_t *f, const cv_t *p, int n, int wi) {
    if (f->wnv + n > GWW_MAX_VERTS || f->wns >= GWW_MAX_STRIPS) {
        ++f->wet_dropped;
        return;
    }
    const gww_face_t *w = gww_face(wi);
    gv_vert_t *out = &f->wv[f->wnv];
    uint32_t any = 0;
    int i = 1;
    int j = n - 1;
    for (int k = 0; k < n; ++k) {
        const int c = k == 0 ? 0 : (k & 1) ? i++ : j--;
        const float pw[3] = { p[c].wx, p[c].wy, p[c].wz };
        const float rgb[3] = { p[c].r, p[c].g, p[c].b };
        const float iz = inv_(p[c].z);
        out[k].x = 320.0f + GV_FOCAL * p[c].x * iz;
        out[k].y = 240.0f - GV_FOCAL * p[c].y * iz;
        out[k].z = iz;
        gww_vert(w, pw, rgb, &out[k].u, &out[k].v, &out[k].argb);
        any |= out[k].argb >> 24;
    }
    if (!any) {
        return;
    }
    f->wnv += n;
    f->wet_len[f->wns++] = (uint16_t)n;
}
#endif

/* The unit world axis, with its sign, nearest to direction d: writes out. */
static void snap_axis_(const float d[3], float out[3]) {
    int a = 0;
    for (int k = 1; k < 3; ++k) {
        if (shz_fabsf(d[k]) > shz_fabsf(d[a])) {
            a = k;
        }
    }
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    out[a] = d[a] < 0.0f ? -1.0f : 1.0f;
}

/* The world directions of a face's +u (t) and +v (b), from the texture coordinates of its first
 * three vertices V and snapped to the box projection's axes (tools/level_bake.py face_tex, the
 * lane floors with u and v swapped included). Returns 0 when those vertices give no frame. */
static int face_frame_(const lv_vert_t *V, float t[3], float b[3]) {
    const float e1[3] = { V[1].x - V[0].x, V[1].y - V[0].y, V[1].z - V[0].z };
    const float e2[3] = { V[2].x - V[0].x, V[2].y - V[0].y, V[2].z - V[0].z };
    const float du1 = (float)(V[1].u - V[0].u);
    const float dv1 = (float)(V[1].v - V[0].v);
    const float du2 = (float)(V[2].u - V[0].u);
    const float dv2 = (float)(V[2].v - V[0].v);
    const float det = du1 * dv2 - du2 * dv1;
    if (det == 0.0f) {
        return 0;
    }
    const float s = det < 0.0f ? -1.0f : 1.0f;
    float gu[3];
    float gv[3];
    for (int k = 0; k < 3; ++k) {
        gu[k] = s * (e1[k] * dv2 - e2[k] * dv1);
        gv[k] = s * (e2[k] * du1 - e1[k] * du2);
    }
    snap_axis_(gu, t);
    snap_axis_(gv, b);
    return 1;
}

/* The muzzle strength 0..1 at a corner: strength x (1 - d / GV_LIGHT_R)^2, d its distance to the
 * muzzle lc (both camera space, metres); 0 beyond GV_LIGHT_R. */
static float corner_strength_(const cv_t *c, const float lc[3], float strength) {
    const float d2 = shz_mag_sqr3f(c->x - lc[0], c->y - lc[1], c->z - lc[2]);
    if (d2 >= GV_LIGHT_R * GV_LIGHT_R) {
        return 0.0f;
    }
    float fall = 1.0f;
    if (d2 > 1e-6f) {
        fall = 1.0f - d2 * inv_sqrt_(d2) * (1.0f / GV_LIGHT_R);
    }
    return strength * fall * fall;
}

/* A face of the muzzle's room whose tile has a height becomes a normal map cell (game_nmap.h)
 * instead of a strip. p, n: its polygon, corners in order round the edge (camera space, baked +
 * muzzle colour, world position); F, V: the face and its first vertex; lc: the muzzle, camera
 * space; strength: the light 0..1; lw, ew: muzzle and eye, world.
 * Each corner takes its own strength and map weights, the sum held to GN_CAP at that corner;
 * a height with a white dial also holds it so the corner's lit colour times 1 + sum stays under
 * that share of full white.
 * Returns 1 when the cell was added; 0 (no height, nothing would change a byte, or the cell list
 * is full) leaves the face to the caller as a strip. */
static int add_cell(gv_frame_t *f, const cv_t *p, int n, const lv_face_t *F, const lv_vert_t *V,
                    const float lc[3], float strength, const float lw[3], const float ew[3]) {
    const int hgt = lv_tex_height[F->tex];
    float t[3];
    float b[3];
    if (n > GV_NM_VERTS || hgt < 0 || hgt >= GN_HEIGHTS || !face_frame_(V, t, b)) {
        return 0;
    }
    const float nrm[3] = { F->nx, F->ny, F->nz };
    const gn_scale_t *sc = gn_scale(hgt);
    const float gain = gn_dial[hgt].gain;
    const float white = gn_dial[hgt].white * 255.0f;
    uint8_t g[GN_MAPS][GV_NM_VERTS];
    unsigned used = 0;
    for (int k = 0; k < n; ++k) {
        const float sv = corner_strength_(&p[k], lc, strength);
        const float pt[3] = { p[k].wx, p[k].wy, p[k].wz };
        float w[GN_MAPS];
        gn_point_weights(sc, gain, pt, ew, lw, t, b, nrm, w);
        const float sum = sv * (w[GN_XZP] + w[GN_XZN] + w[GN_YZP] + w[GN_YZN]);
        /* the brightest texel at this corner: 2 x level = 1 + sum, held to 1 + cap */
        float cap = GN_CAP;
        const float top = shz_fmaxf(p[k].r, shz_fmaxf(p[k].g, p[k].b));
        if (white > 0.0f && top > 1.0f) {
            cap = shz_clampf(shz_divf(white, top) - 1.0f, 0.0f, GN_CAP);
        }
        const float hold = sum > cap ? shz_divf(cap, sum) : 1.0f;
        for (int m = 0; m < GN_MAPS; ++m) {
            g[m][k] = grey_byte_(sv * w[m] * hold);
            used |= g[m][k] ? 1u << m : 0u;
        }
    }
    if (!used) {
        return 0;
    }
    if (f->ncell >= GV_NM_CELLS) {
        ++f->cells_dropped;
        return 0;
    }
    gv_cell_t *cl = &f->cell[f->ncell++];
    cl->n = (uint8_t)n;
    cl->tex = F->tex;
    cl->hgt = (uint8_t)hgt;
    cl->np = 0;
    for (int m = 0; m < GN_MAPS; ++m) {
        if (!(used & (1u << m))) {
            continue;
        }
        cl->map[cl->np] = (uint8_t)m;
        for (int k = 0; k < n; ++k) {
            cl->g[cl->np][k] = g[m][k];
        }
        ++cl->np;
    }
    for (int k = 0; k < n; ++k) {
        const float iz = inv_(p[k].z);
        cl->v[k].x = 320.0f + GV_FOCAL * p[k].x * iz;
        cl->v[k].y = 240.0f - GV_FOCAL * p[k].y * iz;
        cl->v[k].z = iz;
        cl->v[k].u = p[k].u;
        cl->v[k].v = p[k].v;
        cl->v[k].argb = 0xFF000000u | ((uint32_t)p[k].r << 16) | ((uint32_t)p[k].g << 8)
                        | (uint32_t)p[k].b;
        unsigned s = 0;
        for (int i = 0; i < cl->np; ++i) {
            s += cl->g[i][k];
        }
        /* half less half the passes' greys: on a flat texel (map grey half) they add it back */
        cl->flat[k] = grey_byte_(0.5f - (float)s * (0.5f / 255.0f));
    }
    return 1;
}

/* The open-top room's neighbours through open edges, as a room bit mask. */
static uint16_t sky_neighbours_(int room) {
    uint16_t m = 0;
    for (int e = 0; e < lv_edge_count; ++e) {
        if (!lv_edge[e].open) {
            continue;
        }
        if (lv_edge[e].a == room) {
            m |= (uint16_t)(1u << lv_edge[e].b);
        }
        if (lv_edge[e].b == room) {
            m |= (uint16_t)(1u << lv_edge[e].a);
        }
    }
    return m;
}

/* One channel v lit by the flash: scaled by 1 + w x tint, never past GV_SKY_CAP from the flash. */
static float sky_channel_(float v, float w, float tint) {
    return shz_fmaxf(v, shz_fminf(GV_SKY_CAP, v * (1.0f + w * tint)));
}

/* Lights corner c of a face with up part nz by the sky flash at level k: each channel scaled
 * by 1 + GV_SKY_GAIN x k x share x tint, share 1 on a floor down to GV_SKY_WALL upright.
 * Scaling keeps the dark of joints and patches dark. */
static void add_sky_(cv_t *c, float nz, float k) {
    const float up = GV_SKY_WALL + (1.0f - GV_SKY_WALL) * shz_fmaxf(nz, 0.0f);
    const float w = GV_SKY_GAIN * k * up;

    c->r = sky_channel_(c->r, w, GV_SKY_R_C);
    c->g = sky_channel_(c->g, w, GV_SKY_G_C);
    c->b = sky_channel_(c->b, w, GV_SKY_B_C);
}

static const gv_sky_mesh_t *g_sky;

/* See game_view.h. */
void gv_sky_mesh(const gv_sky_mesh_t *m) {
    g_sky = m;
}

/* One sky corner at world (x, y, z): camera space from the loaded view matrix, colour argb,
 * texture coordinates u v. */
static cv_t sky_corner_(float x, float y, float z, uint32_t argb, float u, float v) {
    cv_t c;
    float o[3];
    xm_tf(x, y, z, o);
    c.x = o[0];
    c.y = o[1];
    c.z = o[2];
    c.r = (float)((argb >> 16) & 255u);
    c.g = (float)((argb >> 8) & 255u);
    c.b = (float)(argb & 255u);
    c.u = u;
    c.v = v;
    c.wx = x;
    c.wy = y;
    c.wz = z;
    return c;
}

/* Sky polygon p (n corners round the edge, camera space) of kind GV_SKY_FLAT or GV_SKY_TEX into
 * the sky strips: dropped when behind the eye, outside one side plane, or (whole in front)
 * outside screen rectangle rect; clipped at the near plane otherwise. */
static void sky_poly_(gv_frame_t *f, const cv_t *p, int n, int kind, const float *rect) {
    int behind = 0;
    unsigned all = 15u;
    for (int k = 0; k < n; ++k) {
        const cv_t *c = &p[k];
        behind += c->z < GV_NEAR;
        all &= (c->x > GV_TANX * c->z ? 1u : 0u) | (c->x < -GV_TANX * c->z ? 2u : 0u)
               | (c->y > GV_TANY * c->z ? 4u : 0u) | (c->y < -GV_TANY * c->z ? 8u : 0u);
    }
    if (behind == n || all) {
        return;
    }
    cv_t q[8];
    int nq = 0;
    if (!behind) {
        float x0 = 1e9f;
        float y0 = 1e9f;
        float x1 = -1e9f;
        float y1 = -1e9f;
        for (int k = 0; k < n; ++k) {
            const float iz = inv_(p[k].z);
            const float px = 320.0f + GV_FOCAL * p[k].x * iz;
            const float py = 240.0f - GV_FOCAL * p[k].y * iz;
            x0 = shz_fminf(px, x0);
            x1 = shz_fmaxf(px, x1);
            y0 = shz_fminf(py, y0);
            y1 = shz_fmaxf(py, y1);
        }
        if (x1 < rect[0] || x0 > rect[2] || y1 < rect[1] || y0 > rect[3]) {
            return;
        }
        for (int k = 0; k < n; ++k) {
            q[nq++] = p[k];
        }
    } else {
        for (int k = 0; k < n; ++k) {
            const cv_t *a = &p[k];
            const cv_t *b = &p[(k + 1) % n];
            const int ia = a->z >= GV_NEAR;
            const int ib = b->z >= GV_NEAR;
            if (ia) {
                q[nq++] = *a;
            }
            if (ia != ib) {
                q[nq++] = lerp_cv(a, b, (GV_NEAR - a->z) / (b->z - a->z));
            }
        }
    }
    if (nq < 3) {
        return;
    }
    if (f->snv + nq > GV_SKY_VERTS || f->sns >= GV_SKY_STRIPS) {
        ++f->sky_dropped;
        return;
    }
    zigzag_(&f->sv[f->snv], q, nq);
    f->snv += nq;
    f->sky_kind[f->sns] = (uint8_t)kind;
    f->sky_len[f->sns++] = (uint16_t)nq;
}

/* The sky strips of the whole backdrop, culled to screen rectangle rect (the open-top room's
 * portal rectangle). Needs the view matrix loaded. A quad's strip order (bottom left, bottom
 * right, top left, top right) is walked round the edge as 0, 1, 3, 2. */
static void sky_build_(gv_frame_t *f, const float *rect) {
    static const int round_[4] = { 0, 1, 3, 2 };
    const gv_sky_mesh_t *m = g_sky;
    cv_t p[4];
    for (int i = 0; i < m->nflat; ++i) {
        for (int k = 0; k < 4; ++k) {
            const gv_sky_cv_t *s = &m->flat[i * 4 + round_[k]];
            p[k] = sky_corner_(s->x, s->y, s->z, s->argb, 0.0f, 0.0f);
        }
        sky_poly_(f, p, 4, GV_SKY_FLAT, rect);
    }
    for (int i = 0; i < m->ntex; ++i) {
        for (int k = 0; k < 4; ++k) {
            const gv_sky_tv_t *s = &m->tex[i * 4 + round_[k]];
            p[k] = sky_corner_(s->x, s->y, s->z, 0xFFFFFFFFu, s->u, s->v);
        }
        sky_poly_(f, p, 4, GV_SKY_TEX, rect);
    }
    for (int i = 0; i < m->ntri; ++i) {
        for (int k = 0; k < 3; ++k) {
            const gv_sky_cv_t *s = &m->tri[i * 3 + k];
            p[k] = sky_corner_(s->x, s->y, s->z, s->argb, 0.0f, 0.0f);
        }
        sky_poly_(f, p, 3, GV_SKY_FLAT, rect);
    }
}

#if GAME_TORCH
/* The torch at corner c, d2 its squared distance to the eye (m^2), z its camera depth (m), tk
 * the near add (gv_light_t torch): first the baked luminance into f's sample when the corner is
 * near and in front, then the amber add k (1 - d2 / reach^2), clamped to full. */
static void torch_(gv_frame_t *f, cv_t *c, float d2, float z, float tk) {
    if (z > 0.0f && d2 < GT_SAMPLE_M * GT_SAMPLE_M) {
        f->lum_sum += shz_dot6f(c->r, c->g, c->b, LUM_R, LUM_G, LUM_B) * (1.0f / 255.0f);
        ++f->lum_n;
    }
    const float w = 255.0f * sh4der_torch_near_at(d2, 1.0f, tk, TORCH_INV_R2);
    if (w > 0.0f) {
        c->r = shz_fminf(255.0f, c->r + w);
        c->g = shz_fminf(255.0f, c->g + w * GT_TINT_G);
        c->b = shz_fminf(255.0f, c->b + w * GT_TINT_B);
    }
}
#endif

/* See game_view.h. */
void gv_build(gv_frame_t *f, const gm_state_t *s, const gv_light_t *light, const gv_sky_t *sky) {
    f->nv = f->ns = 0;
    f->faces_in = f->faces_back = f->faces_clip = f->faces_side = f->rooms_drawn = f->dropped
        = 0;
    f->ncell = f->cells_dropped = 0;
    f->snv = 0;
#if GAME_TORCH
    f->lum_sum = 0.0f;
    f->lum_n = 0;
#endif
    f->sns = 0;
    f->sky_dropped = 0;
#if GAME_WETWALL
    f->wnv = f->wns = f->wet_dropped = 0;
#endif
    if (s->room < 0) {
        return;
    }
    float sy;
    float cy;
    float sp;
    float cp;
    sincos_(s->yaw, &sy, &cy);
    sincos_(s->pitch, &sp, &cp);
    float ex = s->x;
    float ey = s->y;
    float ez = s->z + s->eye;
    float rx = cy;                                              /* right */
    float ry = sy;
    float rz = 0.0f;
    float fx = -sy * cp;                                        /* forward */
    float fy = cy * cp;
    float fz = sp;
    float ux = sy * sp;                                         /* up */
    float uy = -cy * sp;
    float uz = cp;
    /* column-major view matrix: camera x = r.(p-e), y = u.(p-e), z = f.(p-e) */
    float m[16] = { rx, ux, fx, 0, ry, uy, fy, 0, rz, uz, fz, 0,
                    -shz_dot6f(rx, ry, rz, ex, ey, ez), -shz_dot6f(ux, uy, uz, ex, ey, ez),
                    -shz_dot6f(fx, fy, fz, ex, ey, ez), 1 };
    xm_set(m);
    /* Portal narrowing: a screen rectangle a room, grown through the open edges; the player's
     * room sees the whole screen, a neighbour the box of the opening between them. */
    float rr[16][4];
    uint16_t vis = 0;
    rr[s->room][0] = 0.0f;
    rr[s->room][1] = 0.0f;
    rr[s->room][2] = 640.0f;
    rr[s->room][3] = 480.0f;
    vis = (uint16_t)(1u << s->room);
    for (int pass = 0; pass < 4; ++pass) {
        int grown = 0;
        for (int e = 0; e < lv_edge_count; ++e) {
            const lv_edge_t *E = &lv_edge[e];
            if (!E->open) {
                continue;
            }
            for (int dir = 0; dir < 2; ++dir) {
                int from = dir ? E->b : E->a;
                int to = dir ? E->a : E->b;
                if (!(vis & (1u << from))) {
                    continue;
                }
                float nr[4] = { rr[from][0], rr[from][1], rr[from][2], rr[from][3] };
                float bx0 = 1e9f;
                float by0 = 1e9f;
                float bx1 = -1e9f;
                float by1 = -1e9f;
                int ok = 1;
                int behind = 0;
                for (int c = 0; c < 4; ++c) {
                    float o[3];
                    xm_tf((c & 1) ? E->x1 : E->x0, (c & 1) ? E->y1 : E->y0, (c & 2) ? E->h : 0.0f,
                          o);
                    if (o[2] < GV_NEAR) {
                        behind = 1;
                        continue;
                    }
                    float iz = inv_(o[2]);
                    float px = 320.0f + GV_FOCAL * o[0] * iz;
                    float py = 240.0f - GV_FOCAL * o[1] * iz;
                    bx0 = shz_fminf(px, bx0);
                    bx1 = shz_fmaxf(px, bx1);
                    by0 = shz_fminf(py, by0);
                    by1 = shz_fmaxf(py, by1);
                }
                if (!behind) {
                    nr[0] = shz_fmaxf(bx0, nr[0]);
                    nr[1] = shz_fmaxf(by0, nr[1]);
                    nr[2] = shz_fminf(bx1, nr[2]);
                    nr[3] = shz_fminf(by1, nr[3]);
                    ok = nr[0] < nr[2] && nr[1] < nr[3];
                }
                if (!ok) {
                    continue;
                }
                if (!(vis & (1u << to))) {
                    for (int k = 0; k < 4; ++k) {
                        rr[to][k] = nr[k];
                    }
                    vis |= (uint16_t)(1u << to);
                    grown = 1;
                } else {
                    if (nr[0] < rr[to][0]) {
                        rr[to][0] = nr[0];
                        grown = 1;
                    }
                    if (nr[1] < rr[to][1]) {
                        rr[to][1] = nr[1];
                        grown = 1;
                    }
                    if (nr[2] > rr[to][2]) {
                        rr[to][2] = nr[2];
                        grown = 1;
                    }
                    if (nr[3] > rr[to][3]) {
                        rr[to][3] = nr[3];
                        grown = 1;
                    }
                }
            }
        }
        if (!grown) {
            break;
        }
    }
    if (g_sky && sky && sky->room >= 0 && (vis & (1u << sky->room))) {
        sky_build_(f, rr[sky->room]);
    }
    uint16_t nbr = 0;                          /* rooms an open edge from the muzzle's: dimmer */
    if (light && light->k > 0.0f && light->room >= 0) {
        for (int e = 0; e < lv_edge_count; ++e) {
            if (!lv_edge[e].open) {
                continue;
            }
            if (lv_edge[e].a == light->room) {
                nbr |= (uint16_t)(1u << lv_edge[e].b);
            }
            if (lv_edge[e].b == light->room) {
                nbr |= (uint16_t)(1u << lv_edge[e].a);
            }
        }
    }
    const int sky_on = sky && sky->k > 0.0f && sky->room >= 0;
    const uint16_t sky_nbr = sky_on ? sky_neighbours_(sky->room) : 0;
    for (int ri = 0; ri < lv_room_count; ++ri) {
        if (!(vis & (1u << ri))) {
            continue;
        }
        float sk = 0.0f;                                            /* the sky flash in this room */
        if (sky_on && ri == sky->room) {
            sk = sky->k;
        } else if (sky_on && (sky_nbr & (1u << ri))) {
            sk = sky->k * GV_SKY_NEAR;
        }
        const lv_room_t *R = &lv_room[ri];
        /* behind the near plane: skipped whole (box half-extent sum, at least the radius) */
        float cx = (R->bmin[0] + R->bmax[0]) * 0.5f - ex;
        float cyy = (R->bmin[1] + R->bmax[1]) * 0.5f - ey;
        float cz = (R->bmin[2] + R->bmax[2]) * 0.5f - ez;
        float rad = (R->bmax[0] - R->bmin[0] + R->bmax[1] - R->bmin[1] + R->bmax[2] - R->bmin[2])
                    * 0.5f;
        if (shz_dot6f(fx, fy, fz, cx, cyy, cz) + rad < GV_NEAR) {
            continue;
        }
        ++f->rooms_drawn;
        /* its own room whole, the rooms through open edges less, no ray */
        const float lk = !light || light->k <= 0.0f ? 0.0f
                         : light->room == ri ? light->k
                         : (nbr & (1u << ri)) ? light->k * GV_LIGHT_NEAR : 0.0f;
        const int lit = lk > 0.0f;
        const int nm = lit && light->room == ri && gn_ready();   /* cells: the muzzle's own room */
#if GAME_TORCH
        const float tk = light ? light->torch : 0.0f;
#endif
        float lc[3] = { 0.0f, 0.0f, 0.0f };
        float lw[3] = { 0.0f, 0.0f, 0.0f };
        float ew[3] = { ex, ey, ez };
        if (nm) {
            xm_tf(light->x, light->y, light->z, lc);
            lw[0] = light->x;
            lw[1] = light->y;
            lw[2] = light->z;
        }
        for (int fi = R->f0; fi < R->f0 + R->fn; ++fi) {
            const lv_face_t *F = &lv_face[fi];
            ++f->faces_in;
            if (shz_dot6f(F->nx, F->ny, F->nz, ex, ey, ez) + F->d <= 0.0f) {
                ++f->faces_back;
                continue;
            }
            cv_t p[4];
            int behind = 0;
            unsigned all = 15;
            for (int k = 0; k < F->n; ++k) {
                const lv_vert_t *V = &lv_vert[R->v0 + F->v + k];
                float o[3];
                xm_tf(V->x, V->y, V->z, o);
                p[k].x = o[0];
                p[k].y = o[1];
                p[k].z = o[2];
                p[k].wx = V->x;
                p[k].wy = V->y;
                p[k].wz = V->z;
                const uint32_t col = lv_col[R->v0 + F->v + k];      /* baked at start (game_ao.c) */
                p[k].r = (float)((col >> 16) & 255);
                p[k].g = (float)((col >> 8) & 255);
                p[k].b = (float)(col & 255);
                p[k].u = (float)V->u * (1.0f / 256.0f);
                p[k].v = (float)V->v * (1.0f / 256.0f);
#if GAME_TORCH
                if (tk > 0.0f) {
                    torch_(f, &p[k], shz_mag_sqr3f(V->x - ex, V->y - ey, V->z - ez), o[2], tk);
                }
#endif
                if (lit) {                       /* added to the baked colour: k (1 - d/R)^2 n.l */
                    float dx = light->x - V->x;
                    float dy = light->y - V->y;
                    float dz = light->z - V->z;
                    float d2 = shz_mag_sqr3f(dx, dy, dz);
                    if (d2 < GV_LIGHT_R * GV_LIGHT_R && d2 > 1e-4f) {
                        float iv = inv_sqrt_(d2);
                        float nl = shz_dot6f(F->nx, F->ny, F->nz, dx, dy, dz) * iv;
                        float fall = 1.0f - d2 * iv * (1.0f / GV_LIGHT_R);
                        if (nl > 0.0f) {
                            float w = 255.0f * lk * fall * fall * nl;
                            p[k].r += w * GV_LIGHT_R_C;
                            p[k].g += w * GV_LIGHT_G_C;
                            p[k].b += w * GV_LIGHT_B_C;
                            p[k].r = shz_fminf(255.0f, p[k].r);
                            p[k].g = shz_fminf(255.0f, p[k].g);
                            p[k].b = shz_fminf(255.0f, p[k].b);
                        }
                    }
                }
                if (sk > 0.0f) {
                    add_sky_(&p[k], F->nz, sk);
                }
                behind += o[2] < GV_NEAR;
                all &= (o[0] > GV_TANX * o[2] ? 1u : 0u) | (o[0] < -GV_TANX * o[2] ? 2u : 0u)
                       | (o[1] > GV_TANY * o[2] ? 4u : 0u) | (o[1] < -GV_TANY * o[2] ? 8u : 0u);
            }
            if (behind == F->n) {
                continue;
            }
            if (all) {                                           /* wholly outside one side plane */
                ++f->faces_side;
                continue;
            }
            if (!behind) {
                float x0 = 1e9f;                     /* the face's screen box against the room's */
                float y0 = 1e9f;
                float x1 = -1e9f;
                float y1 = -1e9f;
                for (int k = 0; k < F->n; ++k) {
                    float iz = inv_(p[k].z);
                    float px = 320.0f + GV_FOCAL * p[k].x * iz;
                    float py = 240.0f - GV_FOCAL * p[k].y * iz;
                    x0 = shz_fminf(px, x0);
                    x1 = shz_fmaxf(px, x1);
                    y0 = shz_fminf(py, y0);
                    y1 = shz_fmaxf(py, y1);
                }
                if (x1 < rr[ri][0] || x0 > rr[ri][2] || y1 < rr[ri][1] || y0 > rr[ri][3]) {
                    ++f->faces_side;
                    continue;
                }
                if (!(nm && add_cell(f, p, F->n, F, &lv_vert[R->v0 + F->v], lc,
                                     light->k * (1.0f / GV_LIGHT_PEAK), lw, ew))) {
                    emit(f, p, F->n, F->tex);
                }
#if GAME_WETWALL
                const int wi = gww_face_of(fi);
                if (wi >= 0) {
                    wet_emit_(f, p, F->n, wi);
                }
#endif
                continue;
            }
            cv_t q[8];                                          /* clip against z = GV_NEAR */
            int nq = 0;
            ++f->faces_clip;
            for (int k = 0; k < F->n; ++k) {
                const cv_t *a = &p[k];
                const cv_t *b = &p[(k + 1) % F->n];
                int ia = a->z >= GV_NEAR;
                int ib = b->z >= GV_NEAR;
                if (ia) {
                    q[nq++] = *a;
                }
                if (ia != ib) {
                    q[nq++] = lerp_cv(a, b, (GV_NEAR - a->z) / (b->z - a->z));
                }
            }
            if (nq >= 3 && !(nm && add_cell(f, q, nq, F, &lv_vert[R->v0 + F->v], lc,
                                            light->k * (1.0f / GV_LIGHT_PEAK), lw, ew))) {
                emit(f, q, nq, F->tex);
            }
#if GAME_WETWALL
            const int wi = gww_face_of(fi);
            if (nq >= 3 && wi >= 0) {
                wet_emit_(f, q, nq, wi);
            }
#endif
        }
    }
}
