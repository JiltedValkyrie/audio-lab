/* game_barrel.c: the barrels, their blasts and their strips (see game_barrel.h).
 *
 * Every shape is cut at the near plane as a convex polygon and sent as a zigzag strip. The
 * irregular rims of fire and scorch come from a fixed integer hash of corner and barrel, so a
 * barrel's shapes are the same every frame and every run. Fire fans face the eye; sparks fly
 * out and fall under gravity, drawn as streaks along their flight.
 *
 * Use: game_barrel.h.
 */
#include "game_barrel.h"
#include "game_move.h"
#include "level_data.h"
#include <sh4zam/shz_sh4zam.h>

#define SCREEN_CX_PX   320.0f       /* centre of the 640 x 480 screen */
#define SCREEN_CY_PX   240.0f
#define POLY_MAX       12           /* corners of a polygon after the near cut */
#define RIM            8            /* corners of a fire or scorch rim */
#define BODY_SPHERE_M  0.55f        /* a body's bounding sphere about its middle */
#define SCORCH_SPHERE_M 1.0f        /* a scorch's bounding sphere about its centre */
#define BODY_AMB       0.55f        /* body light: ambient share */
#define BODY_DIFF      0.55f        /* ... and the share from the key direction */
#define BODY_FOOT      0.72f        /* the foot of a side, of its top */
#define BODY_LID       1.18f        /* the lid, of an upward face */
#define FIRE_Z_M       0.55f        /* the fire's centre over the floor */
#define FIRE_GROW_S    0.10f        /* the fire grows over this ... */
#define FIRE_SIZE0_M   0.45f        /* ... from this rim radius ... */
#define FIRE_SIZE1_M   0.95f        /* ... to this */
#define FIRE_CORE      0.45f        /* the hot core's radius, of the fire's */
#define RIM_MIN        0.70f        /* a fire corner's radius: RIM_MIN + RIM_SPAN x hash */
#define RIM_SPAN       0.50f
#define RIM_TURN       0.30f        /* a fire corner turns by up to this, radians */
#define SCORCH_INNER   0.55f        /* the dark middle's radius, of the scorch's */
#define SCORCH_MIN     0.80f        /* a scorch corner's radius: SCORCH_MIN + SCORCH_SPAN x hash */
#define SCORCH_SPAN    0.40f
#define SCORCH_INSET_M 0.02f        /* the scorch stays this far inside its room's plan */
#define SPARKS         8
#define SPARK_V        6.0f         /* m/s: a spark's speed out and up (x its up share) */
#define SPARK_G        9.8f         /* m/s^2 */
#define SPARK_HALF_M   0.012f       /* half a streak's width */
#define SPARK_TAIL_S   0.60f        /* a streak is its velocity x its length share x this */
#define HASH_A         374761393u
#define HASH_B         668265263u
#define HASH_C         1274126177u
#define SEED_SCORCH_IN 7u
#define SEED_SCORCH_OUT 17u
#define SEED_FIRE      31u
#define SEED_CORE      41u
#define SEED_TURN      3u

#define FIRE_YARD      1.0f         /* fire size scale, yard barrels */
#define FIRE_CORRIDOR  1.0f         /* fire size scale, corridor barrels */

/* where the barrels stand, plan metres, and the size scale of their fire */
static const float gb_place[GB_COUNT][3] = {
    { 20.40f, 9.40f, FIRE_YARD },
    { 19.75f, 9.45f, FIRE_YARD },
    { 6.00f, 0.62f, FIRE_CORRIDOR },
    { 3.00f, -0.62f, FIRE_CORRIDOR },
};

/* colours, 0..255 a channel */
static const float body_rgb[3] = { 55.0f, 58.0f, 62.0f };
static const float key_dir[3] = { -0.4f, -0.6f, 0.7f };
static const float fire_mid[3] = { 235.0f, 120.0f, 35.0f };
static const float fire_rim[3] = { 80.0f, 22.0f, 4.0f };
static const float core_mid[3] = { 255.0f, 245.0f, 220.0f };
static const float core_rim[3] = { 200.0f, 85.0f, 20.0f };
static const float spark_head[3] = { 255.0f, 165.0f, 70.0f };
static const float spark_tail[3] = { 110.0f, 40.0f, 8.0f };
static const float scorch_tint[3] = { 1.00f, 0.97f, 0.94f };   /* the middle's cast, x kept */
static const float scorch_none[3] = { 255.0f, 255.0f, 255.0f };

typedef struct {
    float c[3];                     /* camera space, metres */
    float rgb[3];                   /* 0..255 */
} gb_pt_t;

typedef struct {
    shz_vec3_t r, f, u;             /* camera right, forward, up */
    float e[3];                     /* the eye */
    gb_put_fn put;
    float tone;                     /* x every colour */
    uint32_t alpha;                 /* alpha byte, in place */
    int sent;
} gb_view_t;

/* 1 when plan point (x, y) lies inside a puddle's outline (lv_puddle, even-odd rule). */
static int in_puddle(float x, float y) {
    for (int i = 0; i < lv_puddle_count; ++i) {
        const lv_puddle_t *P = &lv_puddle[i];
        int in = 0;
        for (int k = 0, j = P->n - 1; k < P->n; j = k++) {
            const float *a = P->xy[k];
            const float *c = P->xy[j];
            if ((a[1] > y) != (c[1] > y)
                && x < a[0] + shz_divf((c[0] - a[0]) * (y - a[1]), c[1] - a[1])) {
                in = !in;
            }
        }
        if (in) {
            return 1;
        }
    }
    return 0;
}

/* See game_barrel.h. */
void gb_init(gb_state_t *b) {
    for (int i = 0; i < GB_COUNT; ++i) {
        b->x[i] = gb_place[i][0];
        b->y[i] = gb_place[i][1];
        b->room[i] = gm_room_at(b->x[i], b->y[i]);
        b->z[i] = b->room[i] >= 0 ? lv_room[b->room[i]].bmin[2] : 0.0f;
        b->wet[i] = (uint8_t)in_puddle(b->x[i], b->y[i]);
        b->blown[i] = 0;
        b->fuse[i] = -1.0f;
        b->age[i] = 0.0f;
    }
    b->lamp = 0.0f;
    b->lamp_b = 0;
    b->blew = 0;
}

/* See game_barrel.h. */
void gb_blow(gb_state_t *b, int i) {
    if (b->blown[i]) {
        return;
    }
    b->blown[i] = 1;
    b->fuse[i] = -1.0f;
    b->age[i] = 0.0f;
    b->lamp = GB_LAMP_PEAK;
    b->lamp_b = i;
    b->blew |= 1u << i;
    for (int j = 0; j < GB_COUNT; ++j) {
        if (b->blown[j] || b->fuse[j] >= 0.0f) {
            continue;
        }
        const float d = shz_vec2_magnitude(shz_vec2_init(b->x[j] - b->x[i], b->y[j] - b->y[i]));
        if (d < GB_CHAIN_M) {
            b->fuse[j] = GB_CHAIN_S;
        }
    }
}

/* See game_barrel.h. */
void gb_step(gb_state_t *b, float dt) {
    unsigned due = 0;
    b->blew = 0;
    b->lamp = b->lamp * GB_LAMP_DECAY;
    if (b->lamp < GB_LAMP_MIN) {
        b->lamp = 0.0f;
    }
    for (int i = 0; i < GB_COUNT; ++i) {
        if (b->blown[i]) {
            b->age[i] += dt;
        } else if (b->fuse[i] >= 0.0f) {
            b->fuse[i] -= dt;
            if (b->fuse[i] < 0.5f * dt) {        /* the frame nearest the due time */
                due |= 1u << i;
            }
        }
    }
    for (int i = 0; i < GB_COUNT; ++i) {
        if (due & (1u << i)) {
            gb_blow(b, i);
        }
    }
}

/* See game_barrel.h. */
int gb_shot(const gb_state_t *b, const gg_shot_t *sh, gg_hit_t *out) {
    const float dx = sh->h1.x - sh->mx;
    const float dy = sh->h1.y - sh->my;
    const float dz = sh->h1.z - sh->mz;
    const float len = shz_vec3_magnitude(shz_vec3_init(dx, dy, dz));
    if (len <= 0.0f) {
        return -1;
    }
    const float inv = shz_invf(len);
    const float ux = dx * inv;
    const float uy = dy * inv;
    const float uz = dz * inv;
    const shz_vec2_t u2 = shz_vec2_init(ux, uy);
    const float a = shz_vec2_dot(u2, u2);
    float best = len;
    int hit = -1;
    for (int i = 0; i < GB_COUNT; ++i) {
        if (b->blown[i]) {
            continue;
        }
        const float ox = sh->mx - b->x[i];
        const float oy = sh->my - b->y[i];
        const float top = b->z[i] + GB_H_M;
        float t = -1.0f;
        float nx = 0.0f;
        float ny = 0.0f;
        float nz = 0.0f;
        if (a > 0.0f) {
            const shz_vec2_t o2 = shz_vec2_init(ox, oy);
            const float hb = shz_vec2_dot(o2, u2);
            const float c = shz_vec2_dot(o2, o2) - GB_R_M * GB_R_M;
            const float disc = hb * hb - a * c;
            if (disc >= 0.0f) {
                const float ts = shz_divf(-hb - shz_sqrtf(disc), a);
                const float zs = sh->mz + uz * ts;
                if (ts >= 0.0f && zs >= b->z[i] && zs <= top) {
                    t = ts;
                    nx = (ox + ux * ts) * (1.0f / GB_R_M);
                    ny = (oy + uy * ts) * (1.0f / GB_R_M);
                }
            }
        }
        if (t < 0.0f && uz < 0.0f && sh->mz > top) {
            const float tt = shz_divf(top - sh->mz, uz);
            const shz_vec2_t p2 = shz_vec2_init(ox + ux * tt, oy + uy * tt);
            if (shz_vec2_dot(p2, p2) <= GB_R_M * GB_R_M) {
                t = tt;
                nz = 1.0f;
            }
        }
        if (t >= 0.0f && t < best) {
            best = t;
            hit = i;
            out->kind = GG_WALL;
            out->tag = LV_TAG_METAL;
            out->x = sh->mx + ux * t;
            out->y = sh->my + uy * t;
            out->z = sh->mz + uz * t;
            out->nx = nx;
            out->ny = ny;
            out->nz = nz;
        }
    }
    return hit;
}

/* See game_barrel.h. */
void gb_centre(const gb_state_t *b, int i, float out[3]) {
    out[0] = b->x[i];
    out[1] = b->y[i];
    out[2] = b->z[i] + GB_MID_Z_M;
}

/* See game_barrel.h. */
void gb_light(const gb_state_t *b, gv_light_t *l) {
    if (b->lamp <= l->k) {
        return;
    }
    const int i = b->lamp_b;
    l->x = b->x[i];
    l->y = b->y[i];
    l->z = b->z[i] + GB_MID_Z_M;
    l->k = b->lamp;
    l->room = b->room[i];
}

/* See game_barrel.h. */
void gb_push(const gb_state_t *b, gm_state_t *s) {
    const float need = GM_RADIUS + GB_R_M;
    for (int i = 0; i < GB_COUNT; ++i) {
        if (b->blown[i]) {
            continue;
        }
        float dx = s->x - b->x[i];
        float dy = s->y - b->y[i];
        const float d = shz_vec2_magnitude(shz_vec2_init(dx, dy));
        if (d >= need) {
            continue;
        }
        if (d > 0.0f) {
            dx = shz_divf(dx, d);
            dy = shz_divf(dy, d);
        } else {
            dx = 1.0f;
            dy = 0.0f;
        }
        float push = need - d;
        float wall;
        int tag;
        if (gm_ray(s->x, s->y, dx, dy, push + GM_RADIUS, &wall, &tag)) {
            push = shz_fmaxf(0.0f, wall - GM_RADIUS);
        }
        s->x += dx * push;
        s->y += dy * push;
    }
}

/* See game_barrel.h. */
int gb_tr_due(const gb_state_t *b) {
    for (int i = 0; i < GB_COUNT; ++i) {
        if (b->blown[i] && (!b->wet[i] || b->age[i] < GB_FIRE_S)) {
            return 1;
        }
    }
    return 0;
}

/* A fixed 0..1 of corner k and seed (an integer hash). */
static float hash01(unsigned k, unsigned seed) {
    uint32_t h = k * HASH_A + seed * HASH_B;
    h = (h ^ (h >> 13)) * HASH_C;
    return (float)((h ^ (h >> 16)) & 0xFFFFu) * (1.0f / 65535.0f);
}

/* The camera of player state s, vertices to put. */
static gb_view_t view_of(const gm_state_t *s, gb_put_fn put) {
    const shz_sincos_t yaw = shz_sincosf(s->yaw);
    const shz_sincos_t pitch = shz_sincosf(s->pitch);
    gb_view_t v = {
        .r = shz_vec3_init(yaw.cos, yaw.sin, 0.0f),
        .f = shz_vec3_init(-yaw.sin * pitch.cos, yaw.cos * pitch.cos, pitch.sin),
        .u = shz_vec3_init(yaw.sin * pitch.sin, -yaw.cos * pitch.sin, pitch.cos),
        .e = { s->x, s->y, s->z + s->eye },
        .put = put,
        .tone = 1.0f,
        .alpha = 0xFF000000u,
        .sent = 0,
    };
    return v;
}

/* World point (x, y, z) and colour rgb into camera point p. */
static void to_cam(const gb_view_t *v, float x, float y, float z, const float rgb[3],
                   gb_pt_t *p) {
    const shz_vec3_t d = shz_vec3_init(x - v->e[0], y - v->e[1], z - v->e[2]);
    p->c[0] = shz_vec3_dot(v->r, d);
    p->c[1] = shz_vec3_dot(v->u, d);
    p->c[2] = shz_vec3_dot(v->f, d);
    for (int k = 0; k < 3; ++k) {
        p->rgb[k] = rgb[k];
    }
}

/* 1 when barrel i's room is within the player's visible rooms (outside a room: always). */
static int room_seen(const gb_state_t *b, const gm_state_t *s, int i) {
    return b->room[i] < 0 || (s->visible >> b->room[i]) & 1u;
}

/* 1 when the sphere of radius rad about world point (x, y, z) may be in view. */
static int in_view(const gb_view_t *v, float x, float y, float z, float rad) {
    const float k_x = shz_inv_sqrtf(1.0f + GV_TANX * GV_TANX);
    const float k_y = shz_inv_sqrtf(1.0f + GV_TANY * GV_TANY);
    gb_pt_t p;
    to_cam(v, x, y, z, body_rgb, &p);
    if (p.c[2] + rad < GV_NEAR) {
        return 0;
    }
    if ((shz_fabsf(p.c[0]) - GV_TANX * p.c[2]) * k_x > rad) {
        return 0;
    }
    return (shz_fabsf(p.c[1]) - GV_TANY * p.c[2]) * k_y <= rad;
}

/* Colour rgb (0..255 a channel) times k as an opaque ARGB word. */
static uint32_t argb_of(const float rgb[3], float k) {
    uint32_t w = 0xFF000000u;
    for (int c = 0; c < 3; ++c) {
        const float x = shz_clampf(rgb[c] * k, 0.0f, 255.0f);
        w |= (uint32_t)(x + 0.5f) << (16 - 8 * c);
    }
    return w;
}

/* Sends camera point p as a screen vertex, colour x k; eol ends the strip. */
static void send(gb_view_t *v, const gb_pt_t *p, float k, int eol) {
    const float iz = shz_invf_fsrra(p->c[2]);
    const gv_vert_t o = {
        SCREEN_CX_PX + GV_FOCAL * p->c[0] * iz,
        SCREEN_CY_PX - GV_FOCAL * p->c[1] * iz,
        iz,
        (argb_of(p->rgb, k * v->tone) & 0x00FFFFFFu) | v->alpha,
        0.0f,
        0.0f,
    };
    v->put(&o, eol);
    ++v->sent;
}

/* Sends the convex polygon p[0..n) (n <= RIM), colours x k, cut at the near plane, as one
 * zigzag strip. Sends nothing when all of it is behind. */
static void poly(gb_view_t *v, const gb_pt_t *p, int n, float k) {
    gb_pt_t q[POLY_MAX];
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const gb_pt_t *a = &p[i];
        const gb_pt_t *b = &p[(i + 1) % n];
        const int ina = a->c[2] >= GV_NEAR;
        const int inb = b->c[2] >= GV_NEAR;
        if (ina) {
            q[m++] = *a;
        }
        if (ina != inb) {
            const float t = shz_divf(GV_NEAR - a->c[2], b->c[2] - a->c[2]);
            for (int c = 0; c < 3; ++c) {
                q[m].c[c] = shz_lerpf(a->c[c], b->c[c], t);
                q[m].rgb[c] = shz_lerpf(a->rgb[c], b->rgb[c], t);
            }
            q[m].c[2] = GV_NEAR;
            ++m;
        }
    }
    if (m < 3) {
        return;
    }
    int lo = 0;
    int hi = m - 1;
    for (int i = 0; i < m; ++i) {
        const int at = (i & 1) ? hi-- : lo++;
        send(v, &q[at], k, i == m - 1);
    }
}

/* Sends barrel i's body: the sides facing the eye, foot darker, and the lid when the eye is
 * over it. */
static void body(gb_view_t *v, const gb_state_t *b, int i) {
    const shz_vec3_t key = shz_vec3_normalize(shz_vec3_init(key_dir[0], key_dir[1],
                                                            key_dir[2]));
    const float z0 = b->z[i];
    const float z1 = z0 + GB_H_M;
    float rx[GB_SIDES];
    float ry[GB_SIDES];
    for (int k = 0; k < GB_SIDES; ++k) {
        const shz_sincos_t sc = shz_sincosf(SHZ_F_PI * 2.0f * (float)k / (float)GB_SIDES);
        rx[k] = b->x[i] + GB_R_M * sc.cos;
        ry[k] = b->y[i] + GB_R_M * sc.sin;
    }
    for (int k = 0; k < GB_SIDES; ++k) {
        const int n = (k + 1) % GB_SIDES;
        const shz_sincos_t sc = shz_sincosf(SHZ_F_PI * 2.0f * ((float)k + 0.5f)
                                            / (float)GB_SIDES);
        const float face = sc.cos * (b->x[i] - v->e[0]) + sc.sin * (b->y[i] - v->e[1]);
        if (face > 0.0f) {
            continue;
        }
        const float lit = shz_vec3_dot(shz_vec3_init(sc.cos, sc.sin, 0.0f), key);
        const float top = BODY_AMB + BODY_DIFF * shz_fmaxf(0.0f, lit);
        const float foot = top * BODY_FOOT;
        float c_top[3];
        float c_foot[3];
        for (int c = 0; c < 3; ++c) {
            c_top[c] = body_rgb[c] * top;
            c_foot[c] = body_rgb[c] * foot;
        }
        gb_pt_t q[4];
        to_cam(v, rx[k], ry[k], z0, c_foot, &q[0]);
        to_cam(v, rx[n], ry[n], z0, c_foot, &q[1]);
        to_cam(v, rx[n], ry[n], z1, c_top, &q[2]);
        to_cam(v, rx[k], ry[k], z1, c_top, &q[3]);
        poly(v, q, 4, 1.0f);
    }
    if (v->e[2] <= z1) {
        return;
    }
    const float lid = (BODY_AMB + BODY_DIFF * shz_fmaxf(0.0f, key.z)) * BODY_LID;
    float c_lid[3];
    for (int c = 0; c < 3; ++c) {
        c_lid[c] = body_rgb[c] * lid;
    }
    gb_pt_t q[GB_SIDES];
    for (int k = 0; k < GB_SIDES; ++k) {
        to_cam(v, rx[k], ry[k], z1, c_lid, &q[k]);
    }
    poly(v, q, GB_SIDES, 1.0f);
}

/* See game_barrel.h. */
int gb_draw_body(const gb_state_t *b, const gm_state_t *s, gb_put_fn put) {
    gb_view_t v = view_of(s, put);
    for (int i = 0; i < GB_COUNT; ++i) {
        if (!b->blown[i] && room_seen(b, s, i)
            && in_view(&v, b->x[i], b->y[i], b->z[i] + GB_MID_Z_M, BODY_SPHERE_M)) {
            body(&v, b, i);
        }
    }
    return v.sent;
}

/* See game_barrel.h. */
int gb_draw_mirror(const gb_state_t *b, const gm_state_t *m, gb_put_fn put) {
    gb_view_t v = view_of(m, put);
    v.tone = GB_MIRROR_TONE;
    v.alpha = (uint32_t)(GB_MIRROR_ALPHA * 255.0f + 0.5f) << 24;
    for (int i = 0; i < GB_COUNT; ++i) {
        if (b->wet[i] && !b->blown[i] && room_seen(b, m, i)
            && in_view(&v, b->x[i], b->y[i], b->z[i] + GB_MID_Z_M, BODY_SPHERE_M)) {
            body(&v, b, i);
        }
    }
    return v.sent;
}

/* Sends barrel i's scorch: a dark irregular octagon, then a band out to an irregular rim that
 * keeps the floor, as one strip when all of it is before the near plane. */
static void scorch(gb_view_t *v, const gb_state_t *b, int i) {
    const float *pl = b->room[i] >= 0 ? lv_room[b->room[i]].plan : NULL;
    const float z = b->z[i] + GB_SCORCH_LIFT_M;
    float dark[3];
    for (int c = 0; c < 3; ++c) {
        dark[c] = 255.0f * GB_SCORCH_KEEP * scorch_tint[c];
    }
    gb_pt_t in[RIM];
    gb_pt_t out[RIM];
    int all_in = 1;
    for (int k = 0; k < RIM; ++k) {
        const shz_sincos_t sc = shz_sincosf(SHZ_F_PI * 2.0f * (float)k / (float)RIM);
        const float hi = hash01((unsigned)k, SEED_SCORCH_IN + (unsigned)i);
        const float ho = hash01((unsigned)k, SEED_SCORCH_OUT + (unsigned)i);
        const float ri = GB_SCORCH_R_M * SCORCH_INNER * (SCORCH_MIN + SCORCH_SPAN * hi);
        const float ro = GB_SCORCH_R_M * (SCORCH_MIN + SCORCH_SPAN * ho);
        float xi = b->x[i] + ri * sc.cos;
        float yi = b->y[i] + ri * sc.sin;
        float xo = b->x[i] + ro * sc.cos;
        float yo = b->y[i] + ro * sc.sin;
        if (pl) {
            xi = shz_clampf(xi, pl[0] + SCORCH_INSET_M, pl[2] - SCORCH_INSET_M);
            yi = shz_clampf(yi, pl[1] + SCORCH_INSET_M, pl[3] - SCORCH_INSET_M);
            xo = shz_clampf(xo, pl[0] + SCORCH_INSET_M, pl[2] - SCORCH_INSET_M);
            yo = shz_clampf(yo, pl[1] + SCORCH_INSET_M, pl[3] - SCORCH_INSET_M);
        }
        to_cam(v, xi, yi, z, dark, &in[k]);
        to_cam(v, xo, yo, z, scorch_none, &out[k]);
        all_in = all_in && in[k].c[2] >= GV_NEAR && out[k].c[2] >= GV_NEAR;
    }
    poly(v, in, RIM, 1.0f);
    if (all_in) {
        for (int k = 0; k <= RIM; ++k) {
            send(v, &in[k % RIM], 1.0f, 0);
            send(v, &out[k % RIM], 1.0f, k == RIM);
        }
        return;
    }
    for (int k = 0; k < RIM; ++k) {
        const int n = (k + 1) % RIM;
        const gb_pt_t q[4] = { in[k], out[k], out[n], in[n] };
        poly(v, q, 4, 1.0f);
    }
}

/* See game_barrel.h. */
int gb_draw_scorch(const gb_state_t *b, const gm_state_t *s, gb_put_fn put) {
    gb_view_t v = view_of(s, put);
    for (int i = 0; i < GB_COUNT; ++i) {
        if (b->blown[i] && !b->wet[i] && room_seen(b, s, i)
            && in_view(&v, b->x[i], b->y[i], b->z[i], SCORCH_SPHERE_M)) {
            scorch(&v, b, i);
        }
    }
    return v.sent;
}

/* Sends a fan of RIM triangles about centre c facing the eye (right r, up w), rim radius rad
 * jittered by seed, mid colour to rim colour, x fade. */
static void fan(gb_view_t *v, shz_vec3_t c, shz_vec3_t r, shz_vec3_t w, float rad,
                unsigned seed, const float mid[3], const float rim[3], float fade) {
    gb_pt_t ring[RIM];
    for (int k = 0; k < RIM; ++k) {
        const float h = hash01((unsigned)k, seed);
        const float turn = RIM_TURN * hash01((unsigned)k, seed + SEED_TURN);
        const shz_sincos_t sc = shz_sincosf(SHZ_F_PI * 2.0f * (float)k / (float)RIM + turn);
        const float d = rad * (RIM_MIN + RIM_SPAN * h);
        const shz_vec3_t p = shz_vec3_add(c, shz_vec3_add(shz_vec3_scale(r, d * sc.cos),
                                                          shz_vec3_scale(w, d * sc.sin)));
        to_cam(v, p.x, p.y, p.z, rim, &ring[k]);
    }
    gb_pt_t mid_pt;
    to_cam(v, c.x, c.y, c.z, mid, &mid_pt);
    for (int k = 0; k < RIM; ++k) {
        const gb_pt_t q[3] = { mid_pt, ring[k], ring[(k + 1) % RIM] };
        poly(v, q, 3, fade);
    }
}

/* Sends barrel i's fire at age t (s): outer fan, hot core, spark streaks. */
static void fire(gb_view_t *v, const gb_state_t *b, int i, float t) {
    const float fade = 1.0f - t * (1.0f / GB_FIRE_S);
    const float grow = shz_fminf(1.0f, t * (1.0f / FIRE_GROW_S));
    const float size = gb_place[i][2] * shz_lerpf(FIRE_SIZE0_M, FIRE_SIZE1_M, grow);
    const shz_vec3_t c = shz_vec3_init(b->x[i], b->y[i], b->z[i] + FIRE_Z_M);
    const shz_vec3_t q = shz_vec3_sub(c, shz_vec3_init(v->e[0], v->e[1], v->e[2]));
    const shz_vec3_t r = shz_vec3_normalize(shz_vec3_cross(q, shz_vec3_init(0.0f, 0.0f, 1.0f)));
    const shz_vec3_t w = shz_vec3_normalize(shz_vec3_cross(r, q));
    fan(v, c, r, w, size, SEED_FIRE + (unsigned)i, fire_mid, fire_rim, fade);
    fan(v, c, r, w, size * FIRE_CORE, SEED_CORE + (unsigned)i, core_mid, core_rim, fade);
    for (int k = 0; k < SPARKS; ++k) {
        const shz_sincos_t sc = shz_sincosf(SHZ_F_PI * 2.0f * ((float)k + 0.3f * (float)(k % 3))
                                            / (float)SPARKS);
        const float up = 0.35f + 0.25f * (float)(k % 3);
        const shz_vec3_t v0 = shz_vec3_init(sc.cos * SPARK_V, sc.sin * SPARK_V, up * SPARK_V);
        const shz_vec3_t vel = shz_vec3_init(v0.x, v0.y, v0.z - SPARK_G * t);
        const shz_vec3_t head = shz_vec3_add(c, shz_vec3_init(v0.x * t, v0.y * t,
                                                              v0.z * t - 0.5f * SPARK_G * t * t));
        const float share = 0.05f + 0.05f * (float)(k % 4);
        const shz_vec3_t tail = shz_vec3_sub(head, shz_vec3_scale(vel, share * SPARK_TAIL_S));
        const shz_vec3_t side = shz_vec3_scale(
            shz_vec3_normalize(shz_vec3_cross(shz_vec3_normalize(vel), q)), SPARK_HALF_M);
        const shz_vec3_t p[4] = {
            shz_vec3_sub(head, side), shz_vec3_add(head, side),
            shz_vec3_add(tail, side), shz_vec3_sub(tail, side),
        };
        gb_pt_t s[4];
        to_cam(v, p[0].x, p[0].y, p[0].z, spark_head, &s[0]);
        to_cam(v, p[1].x, p[1].y, p[1].z, spark_head, &s[1]);
        to_cam(v, p[2].x, p[2].y, p[2].z, spark_tail, &s[2]);
        to_cam(v, p[3].x, p[3].y, p[3].z, spark_tail, &s[3]);
        poly(v, s, 4, fade);
    }
}

/* See game_barrel.h. */
int gb_draw_fire(const gb_state_t *b, const gm_state_t *s, gb_put_fn put) {
    gb_view_t v = view_of(s, put);
    int pick[GB_FIRES];
    int n = 0;
    for (int i = 0; i < GB_COUNT; ++i) {
        if (!b->blown[i] || b->age[i] >= GB_FIRE_S || !room_seen(b, s, i)) {
            continue;
        }
        if (n < GB_FIRES) {
            pick[n++] = i;
            continue;
        }
        int old = 0;
        for (int k = 1; k < GB_FIRES; ++k) {
            if (b->age[pick[k]] > b->age[pick[old]]) {
                old = k;
            }
        }
        if (b->age[i] < b->age[pick[old]]) {
            pick[old] = i;
        }
    }
    for (int k = 0; k < n; ++k) {
        fire(&v, b, pick[k], b->age[pick[k]]);
    }
    return v.sent;
}
