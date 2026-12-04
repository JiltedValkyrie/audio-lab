#include "game_gun.h"
#include "gun_data.h"
#include "level_data.h"
#ifdef GM_HOST
#include <math.h>
static void sincos_(float a, float *s, float *c) { *s = sinf(a); *c = cosf(a); }
static float sqrt_(float x) { return sqrtf(x); }
static float inv_(float x) { return 1.0f / x; }
#else
#include <sh4zam/shz_sh4zam.h>
static void sincos_(float a, float *s, float *c) { shz_sincos_t r = shz_sincosf(a); *s = r.sin; *c = r.cos; }
static float sqrt_(float x) { return shz_sqrtf(x); }
static float inv_(float x) { return shz_invf_fsrra(x); }
#endif

#define GUN_FOCAL     457.0f    /* the pistol is projected with the 70 degree field it was posed in (Cortana's mock), not the world's 75 */
#define GUN_DEPTH     7.0f      /* key added to 1 / y: above the near plane's 1 / 0.15 = 6.7, so no wall hides the pistol */
#define FLASH_DEPTH   7.2f      /* above the pistol */
#define TRACER_HALF_M 0.06f     /* KATAM4RI's P365 tracer_width 0.12 m */
#define TRACER_MIN_PX 0.75f

typedef struct { float x, y, z; } v3_t;

void gg_init(gg_state_t *g) {
    g->kick_age = 99.0f; g->fx_age = 99.0f; g->flash = 0; g->live = 0; g->ping_wait = 0; g->ping_age = 0.0f;
    g->lamp = 0.0f; g->lx = g->ly = g->lz = 0.0f; g->lroom = -1;
}

void gg_step(gg_state_t *g, float dt) {
    g->kick_age += dt; g->fx_age += dt; g->flash = 0;
    if (g->kick_age > 99.0f) g->kick_age = 99.0f;
    if (g->fx_age > 99.0f) g->fx_age = 99.0f;
    if (g->ping_wait) g->ping_age += dt;
    g->lamp = g->fx_age < GG_LAMP_S ? g->lamp * GG_LAMP_DECAY : 0.0f;       /* per frame, as costed: x 0.55 a frame, gone at 120 ms */
}

void gg_light(const gg_state_t *g, gv_light_t *out) {
    out->x = g->lx; out->y = g->ly; out->z = g->lz; out->k = g->lamp; out->room = g->lroom;
}

int gg_ping_due(gg_state_t *g, gg_hit_t *out) {
    if (!g->ping_wait || g->ping_age < GG_PING_S) return 0;
    g->ping_wait = 0;
    if (out) *out = g->shot.h2;
    return 1;
}

static float kick_of(const gg_state_t *g) {
    float k = 1.0f - g->kick_age * (1.0f / GG_KICK_S);
    return k < 0.0f ? 0.0f : k;
}

/* the first thing the ray o + t d (unit d) meets within maxt: a wall (2D ray against lv_seg), the floor z = 0, or the ceiling z = H */
static int trace(float ox, float oy, float oz, const float d[3], float maxt, float H, int room, gg_hit_t *h) {
    float hl = sqrt_(d[0] * d[0] + d[1] * d[1]), best = maxt, wnx = 0.0f, wny = 0.0f;
    int kind = GG_NONE, wtag = 0;
    if (hl > 1e-4f) {
        float dist, nx, ny; int tag;
        if (gm_ray_n(ox, oy, d[0] / hl, d[1] / hl, maxt * hl, &dist, &tag, &nx, &ny)) {
            float t = dist / hl;
            if (t < best) { best = t; kind = GG_WALL; wnx = nx; wny = ny; wtag = tag; }
        }
    }
    if (d[2] < -1e-4f) { float t = -oz / d[2]; if (t > 1e-4f && t < best) { best = t; kind = GG_FLOOR; } }
    if (d[2] > 1e-4f) { float t = (H - oz) / d[2]; if (t > 1e-4f && t < best) { best = t; kind = GG_CEIL; } }
    h->kind = kind;
    if (!kind) return 0;
    h->x = ox + d[0] * best; h->y = oy + d[1] * best; h->z = oz + d[2] * best;
    if (kind == GG_WALL) { h->nx = wnx; h->ny = wny; h->nz = 0.0f; h->tag = wtag; }
    else if (kind == GG_FLOOR) { h->nx = 0.0f; h->ny = 0.0f; h->nz = 1.0f; h->tag = gm_floor_tag(h->x, h->y, room >= 0 ? room : 0); }
    else { h->nx = 0.0f; h->ny = 0.0f; h->nz = -1.0f; h->tag = 0; }
    return 1;
}

static void basis(const gm_state_t *s, v3_t *r, v3_t *f, v3_t *u) {
    float sy, cy, sp, cp; sincos_(s->yaw, &sy, &cy); sincos_(s->pitch, &sp, &cp);
    r->x = cy; r->y = sy; r->z = 0.0f;
    f->x = -sy * cp; f->y = cy * cp; f->z = sp;
    u->x = sy * sp; u->y = -cy * sp; u->z = cp;
}

void gg_fire(gg_state_t *g, const gm_state_t *s, gg_shot_t *out) {
    v3_t r, f, u; basis(s, &r, &f, &u);
    float ex = s->x, ey = s->y, ez = s->z + GM_EYE;
    float H = s->room >= 0 ? lv_room[s->room].bmax[2] : 4.0f;
    gg_shot_t *sh = &g->shot;
    sh->mx = ex + r.x * gun_muzzle0[0] + f.x * gun_muzzle0[1] + u.x * gun_muzzle0[2];       /* the muzzle at rest, in the world */
    sh->my = ey + r.y * gun_muzzle0[0] + f.y * gun_muzzle0[1] + u.y * gun_muzzle0[2];
    sh->mz = ez + r.z * gun_muzzle0[0] + f.z * gun_muzzle0[1] + u.z * gun_muzzle0[2];
    float d[3] = { f.x, f.y, f.z };
    sh->h1.kind = sh->h2.kind = GG_NONE;
    if (trace(ex, ey, ez, d, GG_RANGE_M, H, s->room, &sh->h1)) {
        const gg_hit_t *h = &sh->h1;
        float dn = d[0] * h->nx + d[1] * h->ny + d[2] * h->nz;
        float rd[3] = { d[0] - 2.0f * dn * h->nx, d[1] - 2.0f * dn * h->ny, d[2] - 2.0f * dn * h->nz };
        trace(h->x + h->nx * 0.02f, h->y + h->ny * 0.02f, h->z + h->nz * 0.02f, rd, GG_BOUNCE_M, H, s->room, &sh->h2);
    }
    g->ping_wait = sh->h1.kind == GG_WALL && sh->h2.kind != GG_NONE; g->ping_age = 0.0f;     /* a shot inside the 60 ms of the last one takes over its ping */
    g->lamp = GG_LAMP_PEAK; g->lx = sh->mx; g->ly = sh->my; g->lz = sh->mz; g->lroom = s->room;
    g->kick_age = 0.0f; g->fx_age = 0.0f; g->flash = 1; g->live = 1;
    if (out) *out = *sh;
}

/* ---- screen builders ------------------------------------------------------------------------------------------ */

static uint32_t argb_a(float a, uint32_t rgb) {
    int ia = (int)(a * 255.0f + 0.5f); if (ia < 0) ia = 0; if (ia > 255) ia = 255;
    return ((uint32_t)ia << 24) | (rgb & 0xFFFFFFu);
}

static void put_tr(gg_batch_tr_t *b, float x, float y, float w, uint32_t argb) {
    gv_vert_t *o = &b->v[b->nv++]; o->x = x; o->y = y; o->z = w; o->argb = argb; o->u = o->v = 0.0f;
}

/* a 3-vertex strip, or 4 for a quad listed round its edge (0, 1, 2, 3) sent in strip order */
static void strip_tr(gg_batch_tr_t *b, const float (*p)[3], int n, uint32_t argb) {
    static const uint8_t ord3[3] = { 0, 1, 2 }, ord4[4] = { 0, 1, 3, 2 };
    if (b->nv + n > GG_TR_VERTS || b->ns >= GG_TR_STRIPS) return;
    const uint8_t *o = n == 3 ? ord3 : ord4;
    for (int i = 0; i < n; ++i) put_tr(b, p[o[i]][0], p[o[i]][1], p[o[i]][2], argb);
    b->strip_len[b->ns++] = (uint16_t)n;
}

/* a camera-space point (x right, y up, z forward) to screen pixels and depth key */
static void to_screen(float cx, float cy, float cz, float focal, float *p) {
    float iz = inv_(cz);
    p[0] = 320.0f + focal * cx * iz; p[1] = 240.0f - focal * cy * iz; p[2] = iz;
}

/* a thin diamond centred at (px, py) in pixels: tips r_px apart along the angle a, sides `thin` of that, additive */
static void diamond(gg_batch_tr_t *b, float px, float py, float w, float r_px, float ang, float thin, uint32_t argb) {
    float sa, ca; sincos_(ang, &sa, &ca);
    float dx = ca * r_px, dy = sa * r_px, nx = -dy * thin, ny = dx * thin;
    float q[4][3] = { { px + dx, py + dy, w }, { px + nx, py + ny, w }, { px - dx, py - dy, w }, { px - nx, py - ny, w } };
    strip_tr(b, q, 4, argb);
}

static void star(gg_batch_tr_t *b, float px, float py, float w, float r_px, int arms, float thin, uint32_t argb) {
    for (int i = 0; i < arms; ++i) diamond(b, px, py, w, r_px, 0.3f + 3.14159265f * (float)i / (float)arms, thin, argb);
}

static int world_to_cam(const v3_t *r, const v3_t *f, const v3_t *u, const float e[3], const float p[3], float *c) {
    float dx = p[0] - e[0], dy = p[1] - e[1], dz = p[2] - e[2];
    c[0] = r->x * dx + r->y * dy + r->z * dz;
    c[1] = u->x * dx + u->y * dy + u->z * dz;
    c[2] = f->x * dx + f->y * dy + f->z * dz;
    return c[2] >= GV_NEAR;
}

/* a camera-facing triangle from a to b (camera space), the far end cut at the near plane as KATAM4RI's tracer does */
static void tracer(gg_batch_tr_t *bt, const float a_in[3], const float b_in[3], uint32_t argb) {
    float a[3] = { a_in[0], a_in[1], a_in[2] }, b[3] = { b_in[0], b_in[1], b_in[2] };
    if (a[2] < GV_NEAR && b[2] < GV_NEAR) return;
    if (a[2] < GV_NEAR || b[2] < GV_NEAR) {
        float *in = a[2] < GV_NEAR ? b : a, *out = a[2] < GV_NEAR ? a : b;
        float t = (GV_NEAR - in[2]) / (out[2] - in[2]);
        for (int i = 0; i < 3; ++i) out[i] = in[i] + (out[i] - in[i]) * t;
        out[2] = GV_NEAR;
    }
    float pa[3], pb[3]; to_screen(a[0], a[1], a[2], GV_FOCAL, pa); to_screen(b[0], b[1], b[2], GV_FOCAL, pb);
    float half = TRACER_HALF_M * GV_FOCAL * pb[2]; if (half < TRACER_MIN_PX) half = TRACER_MIN_PX;
    float dx = pb[0] - pa[0], dy = pb[1] - pa[1], l2 = dx * dx + dy * dy;
    if (l2 < 1e-6f) return;
    float k = half * inv_(sqrt_(l2));
    float q[3][3] = { { pa[0], pa[1], pa[2] }, { pb[0] - dy * k, pb[1] + dx * k, pb[2] }, { pb[0] + dy * k, pb[1] - dx * k, pb[2] } };
    strip_tr(bt, q, 3, argb);
}

void gg_build(const gg_state_t *g, const gm_state_t *s, gg_batch_op_t *op, gg_batch_tr_t *tr) {
    op->nv = op->ns = 0; tr->nv = tr->ns = 0;
    float k = kick_of(g);
    for (int q = 0; q < gun_quad_count && op->ns < GG_OP_STRIPS; ++q) {
        const gun_quad_t *c = &gun_quad[q];
        uint32_t cargb = c->argb;
        if (g->lamp > 0.0f) {                                       /* the flash lights the pistol: warm, x (1 + view x lamp) */
            float sr = 1.0f + GG_LAMP_VIEW * g->lamp * GV_LIGHT_R_C, sg = 1.0f + GG_LAMP_VIEW * g->lamp * GV_LIGHT_G_C, sb = 1.0f + GG_LAMP_VIEW * g->lamp * GV_LIGHT_B_C;
            float r = (float)((cargb >> 16) & 255) * sr, gg = (float)((cargb >> 8) & 255) * sg, b = (float)(cargb & 255) * sb;
            cargb = (cargb & 0xFF000000u) | ((uint32_t)(r > 255.0f ? 255.0f : r) << 16) | ((uint32_t)(gg > 255.0f ? 255.0f : gg) << 8) | (uint32_t)(b > 255.0f ? 255.0f : b);
        }
        static const uint8_t ord[4] = { 0, 1, 3, 2 };
        for (int i = 0; i < 4; ++i) {
            const float *a = c->p0[ord[i]], *b = c->p1[ord[i]];
            float x = a[0] + (b[0] - a[0]) * k, y = a[1] + (b[1] - a[1]) * k, z = a[2] + (b[2] - a[2]) * k;
            float iy = inv_(y);
            gv_vert_t *o = &op->v[op->nv++];
            o->x = 320.0f + GUN_FOCAL * x * iy; o->y = 240.0f - GUN_FOCAL * z * iy; o->z = iy + GUN_DEPTH; o->argb = cargb; o->u = o->v = 0.0f;
        }
        op->strip_len[op->ns++] = 4;
    }
    if (!g->live) return;
    float fade = 1.0f - g->fx_age * (1.0f / GG_FX_S);
    const gg_shot_t *sh = &g->shot;
    v3_t r, f, u; basis(s, &r, &f, &u);
    float e[3] = { s->x, s->y, s->z + GM_EYE };
    if (fade > 0.0f) {
        float m[3] = { sh->mx, sh->my, sh->mz }, hit1[3] = { sh->h1.x, sh->h1.y, sh->h1.z }, hit2[3] = { sh->h2.x, sh->h2.y, sh->h2.z };
        float c1[3], c2[3];
        int ok1 = sh->h1.kind != GG_NONE;
        if (ok1) {
            float run = g->fx_age * (1.0f / GG_FX_S) * 0.7f;                    /* the tail runs toward the hit: 0 to 70 % */
            float tail[3] = { m[0] + (hit1[0] - m[0]) * run, m[1] + (hit1[1] - m[1]) * run, m[2] + (hit1[2] - m[2]) * run }, ct[3];
            world_to_cam(&r, &f, &u, e, tail, ct); world_to_cam(&r, &f, &u, e, hit1, c1);
            tracer(tr, ct, c1, argb_a(0.70f * fade, 0xffc04du));
            if (sh->h2.kind != GG_NONE) {
                world_to_cam(&r, &f, &u, e, hit2, c2);
                tracer(tr, c1, c2, argb_a(0.70f * 0.55f * fade, 0xffc04du));
            }
            float size = 1.0f - 0.43f * (1.0f - fade);
            float p1[3] = { hit1[0] + sh->h1.nx * 0.03f, hit1[1] + sh->h1.ny * 0.03f, hit1[2] + sh->h1.nz * 0.03f }, cs[3], ps[3];
            if (world_to_cam(&r, &f, &u, e, p1, cs)) { to_screen(cs[0], cs[1], cs[2], GV_FOCAL, ps); star(tr, ps[0], ps[1], ps[2], 0.14f * size * GV_FOCAL * ps[2], 2, 0.22f, argb_a(0.80f * fade, 0xffe9a8u)); }
            if (sh->h2.kind != GG_NONE) {
                float p2[3] = { hit2[0] + sh->h2.nx * 0.03f, hit2[1] + sh->h2.ny * 0.03f, hit2[2] + sh->h2.nz * 0.03f };
                if (world_to_cam(&r, &f, &u, e, p2, cs)) { to_screen(cs[0], cs[1], cs[2], GV_FOCAL, ps); star(tr, ps[0], ps[1], ps[2], 0.10f * size * GV_FOCAL * ps[2], 2, 0.22f, argb_a(0.50f * fade, 0xffe9a8u)); }
            }
        }
    }
    if (g->flash) {                                                              /* the frame of the shot: 3 thin diamonds at the muzzle, at full kick */
        float mx = gun_muzzle1[0], my = gun_muzzle1[1] + 0.02f, mzz = gun_muzzle1[2], ps[3];
        to_screen(mx, mzz, my, GUN_FOCAL, ps);
        star(tr, ps[0], ps[1], ps[2] + FLASH_DEPTH, 0.032f * GUN_FOCAL * ps[2], 3, 0.30f, argb_a(0.75f, 0xffc88cu));
    }
}
