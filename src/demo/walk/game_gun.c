/* game_gun.c: the walk demo's first-person pistol, its shot and the shot's effects.
 *
 * Traces a shot from the eye to the first wall, floor or ceiling and bounces it once off that
 * surface, ages the kick, effects and muzzle light, and builds the pistol and its additive
 * effects (tracer, sparks, flash) as screen-space strips. Pure maths: no drawing, no KOS calls.
 *
 * Use: gg_init once. Each frame: gg_step; gg_fire on the trigger; gg_ping_due (1 = play the
 * ricochet's landing); gg_light into gv_build; gg_build, then draw op opaque and tr additive.
 *
 *     gg_step(&gun, dt);
 *     if (trigger) {
 *         gg_fire(&gun, &player, &shot);
 *     }
 *     gg_build(&gun, &player, &op, &tr);
 */
#include <sh4zam/shz_sh4zam.h>

#include "game_gun.h"
#include "gun_data.h"
#include "level_data.h"

/* ---- constants ------------------------------------------------------------------------------ */

#define GUN_FOCAL           457.0f      /* px: the 70 degree field the pistol model is posed in */
#define GUN_DEPTH           7.0f        /* added to 1 / y: above the near plane's key
                                           (1 / 0.15 m = 6.7), so no wall hides the pistol */
#define FLASH_DEPTH         7.2f        /* above the pistol */

#define SCREEN_CX_PX        320.0f      /* centre of the 640 x 480 screen */
#define SCREEN_CY_PX        240.0f

#define AGE_MAX_S           99.0f       /* ages stop here: "long ago", never overflowing */
#define RAY_EPS             1e-4f       /* smallest ray length, slope and hit distance (m) */
#define CEIL_DEFAULT_M      4.0f        /* wall top when the eye is outside every room */
#define FLOOR_ROOM_DEFAULT  0           /* floor tags from this room when outside every room */
#define AXIS_Z              2           /* index of z in a world point or box corner */
#define BOUNCE_LIFT_M       0.02f       /* the ricochet starts this far off the surface */
#define TILT_NZ             0.1f        /* a face with |normal z| below this is upright: a wall */
#define FLOOR_SKIP_M        0.05f       /* a face wholly below this is floor (the plane z = 0) */
#define IN_FACE_EPS         1e-6f       /* edge test slack: a point on an edge is inside */

#define TRACER_HALF_M       0.06f       /* half the tracer head: 0.12 m wide, as KATAM4RI's P365 */
#define TRACER_MIN_PX       0.75f       /* the head never gets thinner than this on screen */
#define TRACER_MIN_LEN2_PX2 1e-6f       /* a tracer shorter than this on screen has no direction */
#define TRACER_ALPHA        0.70f
#define BOUNCE_ALPHA        0.55f       /* the ricochet's tracer, relative to the shot's */
#define TRACER_RGB          0xffc04du
#define TAIL_RUN            0.7f        /* the tail runs toward the hit: 0 to 70 % over GG_FX_S */

#define SPARK_LIFT_M        0.03f       /* sparks sit this far off the surface */
#define SPARK_SHRINK        0.43f       /* sparks shrink by this much as they fade */
#define SPARK_HIT_R_M       0.14f       /* spark radius at the hit */
#define SPARK_BOUNCE_R_M    0.10f       /* spark radius at the ricochet's landing */
#define SPARK_HIT_ALPHA     0.80f
#define SPARK_BOUNCE_ALPHA  0.50f
#define SPARK_ARMS          2
#define SPARK_THIN          0.22f       /* diamond width over length */
#define SPARK_RGB           0xffe9a8u

#define FLASH_RISE_M        0.02f       /* the flash sits this far above the muzzle */
#define FLASH_R_M           0.032f
#define FLASH_ARMS          3
#define FLASH_THIN          0.30f
#define FLASH_ALPHA         0.75f
#define FLASH_RGB           0xffc88cu

#define STAR_ANGLE0_RAD     0.3f        /* first arm of a star, off the screen axes */
#define CHANNEL_MAX         255.0f      /* one 8-bit colour channel */
#define CHANNEL_MAX_I       255
#define CHANNEL_MASK        0xFFu
#define RGB_MASK            0x00FFFFFFu
#define ALPHA_MASK          0xFF000000u
#define ALPHA_SHIFT         24          /* bit place of each channel in an ARGB colour */
#define RED_SHIFT           16
#define GREEN_SHIFT         8

#define TRI_VERTS           3
#define QUAD_VERTS          4

/* build_pistol writes up to QUAD_VERTS vertices a strip and only checks the strip count */
_Static_assert(GG_OP_VERTS >= GG_OP_STRIPS * QUAD_VERTS, "pistol batch: vertices for every strip");

/* ---- state ---------------------------------------------------------------------------------- */

/* gg_init: resets g: no shot yet, kick and effects long ago, flash, ping and muzzle light off,
 * light room none. */
void gg_init(gg_state_t *g) {
    g->kick_age = AGE_MAX_S;
    g->fx_age = AGE_MAX_S;
    g->flash = 0;
    g->live = 0;
    g->ping_wait = 0;
    g->ping_age = 0.0f;
    g->lamp = 0.0f;
    g->lx = 0.0f;
    g->ly = 0.0f;
    g->lz = 0.0f;
    g->lroom = -1;
    g->rounds = GG_ROUNDS;
    g->reload = 0;
    g->reload_age = 0.0f;
    g->cues = 0;
}

/* crossed: 1 when the reload's clock passed t (s) in the step from a to b. */
static int crossed(float a, float b, float t) {
    return a < t && b >= t;
}

/* reload_step: runs g's reload by dt (s): cues the magazine and slide sounds as their times
 * pass, fills the magazine at the end. */
static void reload_step(gg_state_t *g, float dt) {
    const float a = g->reload_age;
    const float b = a + dt;
    const int dry = g->reload == 2;

    g->reload_age = b;
    g->cues |= crossed(a, b, GG_MAG_OUT_S) ? GG_CUE_MAG_OUT : 0u;
    g->cues |= crossed(a, b, GG_MAG_IN_S) ? GG_CUE_MAG_IN : 0u;
    g->cues |= dry && crossed(a, b, GG_SLIDE_S) ? GG_CUE_SLIDE : 0u;
    if (b >= (dry ? GG_RELOAD_DRY_S : GG_RELOAD_S)) {
        g->rounds = GG_ROUNDS;
        g->reload = 0;
    }
}

/* gg_step: ages everything by dt (s). Once a frame, before gg_fire; clears the flash frame,
 * runs the reload and sets cues. */
void gg_step(gg_state_t *g, float dt) {
    g->cues = 0;
    if (g->reload) {
        reload_step(g, dt);
    }
    g->kick_age += dt;
    g->fx_age += dt;
    g->flash = 0;
    g->kick_age = shz_fminf(AGE_MAX_S, g->kick_age);
    g->fx_age = shz_fminf(AGE_MAX_S, g->fx_age);
    if (g->ping_wait) {
        g->ping_age += dt;
    }
    /* the light decays per frame, not per second, and is cut at GG_LAMP_S */
    g->lamp = g->fx_age < GG_LAMP_S ? g->lamp * GG_LAMP_DECAY : 0.0f;
}

/* gg_light: copies the muzzle light of g into *out for gv_build: position (world m), strength k
 * (0 when off) and the room it lights; with GAME_TORCH, the torch field 0 (the caller sets it).
 * No side effect on g. */
void gg_light(const gg_state_t *g, gv_light_t *out) {
    out->x = g->lx;
    out->y = g->ly;
    out->z = g->lz;
    out->k = g->lamp;
    out->room = g->lroom;
#if GAME_TORCH
    out->torch = 0.0f;
#endif
}

/* gg_ping_due: 1 once, when the owed ricochet sound is due; the landing in *out (may be NULL). */
int gg_ping_due(gg_state_t *g, gg_hit_t *out) {
    if (!g->ping_wait || g->ping_age < GG_PING_S) {
        return 0;
    }
    g->ping_wait = 0;
    if (out) {
        *out = g->shot.h2;
    }
    return 1;
}

/* kick_of: the kick now, from the kick's age in g: 1 at the shot, falling linearly to 0 at
 * GG_KICK_S (s) and 0 after. No side effect. */
static float kick_of(const gg_state_t *g) {
    float k = 1.0f - g->kick_age * (1.0f / GG_KICK_S);
    return shz_fmaxf(0.0f, k);
}

/* ---- the shot ------------------------------------------------------------------------------- */

/* in_face: whether point p on the plane of face F (room vertex base v0) lies inside it: p on the
 * same side of every edge, either winding. */
static int in_face(const lv_face_t *F, int v0, shz_vec3_t p) {
    shz_vec3_t n = shz_vec3_init(F->nx, F->ny, F->nz);
    int pos = 0;
    int neg = 0;

    for (int k = 0; k < F->n; k++) {
        const lv_vert_t *a = &lv_vert[v0 + F->v + k];
        const lv_vert_t *b = &lv_vert[v0 + F->v + (k + 1) % F->n];
        shz_vec3_t e = shz_vec3_init(b->x - a->x, b->y - a->y, b->z - a->z);
        shz_vec3_t q = shz_vec3_init(p.x - a->x, p.y - a->y, p.z - a->z);
        float s = shz_vec3_dot(shz_vec3_cross(e, q), n);
        pos += s > IN_FACE_EPS;
        neg += s < -IN_FACE_EPS;
    }
    return !(pos && neg);
}

/* raised: whether face F (room vertex base v0) is a ceiling, a slope or a raised floor: not
 * upright (|nz| >= TILT_NZ) and some corner above FLOOR_SKIP_M (the floor plane covers the
 * rest). */
static int raised(const lv_face_t *F, int v0) {
    if (shz_fabsf(F->nz) < TILT_NZ) {
        return 0;
    }
    for (int k = 0; k < F->n; k++) {
        if (lv_vert[v0 + F->v + k].z > FLOOR_SKIP_M) {
            return 1;
        }
    }
    return 0;
}

/* surface: the nearest raised level face (raised), in any room, either side, that the ray
 * o + t d meets with RAY_EPS < t < *best (m). On a hit sets *best and n (the face's unit normal,
 * turned to face the ray) and returns 1; else 0 and leaves both. Open sky has no face, so a
 * shot into it never hits. */
static int surface(const float o[3], const float d[3], float *best, float n[3]) {
    int hit = 0;

    for (int r = 0; r < lv_room_count; r++) {
        const lv_room_t *R = &lv_room[r];
        for (int f = R->f0; f < R->f0 + R->fn; f++) {
            const lv_face_t *F = &lv_face[f];
            float nd = shz_dot6f(F->nx, F->ny, F->nz, d[0], d[1], d[2]);
            if (shz_fabsf(nd) < RAY_EPS || !raised(F, R->v0)) {
                continue;
            }
            float t = -(shz_dot6f(F->nx, F->ny, F->nz, o[0], o[1], o[2]) + F->d) / nd;
            if (!(t > RAY_EPS && t < *best)) {
                continue;
            }
            shz_vec3_t p = shz_vec3_init(o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t);
            if (in_face(F, R->v0, p)) {
                float side = nd < 0.0f ? 1.0f : -1.0f;
                *best = t;
                n[0] = F->nx * side;
                n[1] = F->ny * side;
                n[2] = F->nz * side;
                hit = 1;
            }
        }
    }
    return hit;
}

/* trace: the first thing the ray o + t d (d unit length) meets within maxt (m): a wall (lv_seg,
 * in 2D, up to the top of room, outside every room CEIL_DEFAULT_M), the floor z = 0 or a raised
 * face (ceiling, slope; kind by the side met). Fills *h; on a miss kind GG_NONE and the point
 * maxt along the ray. Returns 1 on a hit. */
static int trace(float ox, float oy, float oz, const float d[3], float maxt, int room,
                 gg_hit_t *h) {
    float hl = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(d[0], d[1])));
    float top = room >= 0 ? lv_room[room].bmax[AXIS_Z] : CEIL_DEFAULT_M;
    float best = maxt;
    float wnx = 0.0f;
    float wny = 0.0f;
    float cn[3] = { 0.0f, 0.0f, -1.0f };
    int kind = GG_NONE;
    int wtag = 0;
    int plane = 0;                   /* 1: the hit is the floor plane z = 0 */

    if (hl > RAY_EPS) {
        float dist;
        float nx;
        float ny;
        int tag;
        if (gm_ray_n(ox, oy, d[0] / hl, d[1] / hl, maxt * hl, &dist, &tag, &nx, &ny)) {
            float t = dist / hl;     /* the 2D ray ran at unit horizontal speed */
            if (t < best && oz + d[2] * t <= top) {
                best = t;
                kind = GG_WALL;
                wnx = nx;
                wny = ny;
                wtag = tag;
            }
        }
    }
    if (d[2] < -RAY_EPS) {
        float t = -oz / d[2];
        if (t > RAY_EPS && t < best) {
            best = t;
            kind = GG_FLOOR;
            plane = 1;
        }
    }
    const float o[3] = { ox, oy, oz };
    if (surface(o, d, &best, cn)) {
        kind = cn[2] < 0.0f ? GG_CEIL : GG_FLOOR;
        plane = 0;
    }

    h->kind = kind;
    h->x = ox + d[0] * best;
    h->y = oy + d[1] * best;
    h->z = oz + d[2] * best;
    if (!kind) {
        h->nx = 0.0f;
        h->ny = 0.0f;
        h->nz = 0.0f;
        h->tag = 0;
        return 0;
    }
    if (kind == GG_WALL) {
        h->nx = wnx;
        h->ny = wny;
        h->nz = 0.0f;
        h->tag = wtag;
    } else if (plane) {
        h->nx = 0.0f;
        h->ny = 0.0f;
        h->nz = 1.0f;
        h->tag = gm_floor_tag(h->x, h->y, room >= 0 ? room : FLOOR_ROOM_DEFAULT);
    } else {                         /* a raised face: its own normal, tag 0 */
        h->nx = cn[0];
        h->ny = cn[1];
        h->nz = cn[2];
        h->tag = 0;
    }
    return 1;
}

/* basis: the view's right, forward and up unit vectors in the world, from yaw and pitch (rad). */
static void basis(const gm_state_t *s, shz_vec3_t *r, shz_vec3_t *f, shz_vec3_t *u) {
    shz_sincos_t yaw = shz_sincosf(s->yaw);
    shz_sincos_t pitch = shz_sincosf(s->pitch);
    float sy = yaw.sin;
    float cy = yaw.cos;
    float sp = pitch.sin;
    float cp = pitch.cos;

    r->x = cy;
    r->y = sy;
    r->z = 0.0f;
    f->x = -sy * cp;
    f->y = cy * cp;
    f->z = sp;
    u->x = sy * sp;
    u->y = -cy * sp;
    u->z = cp;
}

/* gg_muzzle: the muzzle at rest of a player in state s, world m, into out. No side effect. */
void gg_muzzle(const gm_state_t *s, float out[3]) {
    shz_vec3_t r;
    shz_vec3_t f;
    shz_vec3_t u;
    basis(s, &r, &f, &u);
    out[0] = s->x + r.x * gun_muzzle0[0] + f.x * gun_muzzle0[1] + u.x * gun_muzzle0[2];
    out[1] = s->y + r.y * gun_muzzle0[0] + f.y * gun_muzzle0[1] + u.y * gun_muzzle0[2];
    out[2] = s->z + s->eye + r.z * gun_muzzle0[0] + f.z * gun_muzzle0[1] + u.z * gun_muzzle0[2];
}

/* gg_fire: the shot from the eye along the view, when g has a round and no reload runs. Traces
 * the hit and the ricochet, owes the ricochet's sound after a wall hit, lights the muzzle,
 * starts the kick and the effects and takes the round. Copies the shot to *out when out is not
 * NULL. Returns 1 when it fired, else 0 with g unchanged. */
int gg_fire(gg_state_t *g, const gm_state_t *s, gg_shot_t *out) {
    if (g->rounds <= 0 || g->reload) {
        return 0;
    }
    shz_vec3_t r;
    shz_vec3_t f;
    shz_vec3_t u;
    basis(s, &r, &f, &u);
    float ex = s->x;
    float ey = s->y;
    float ez = s->z + s->eye;
    gg_shot_t *sh = &g->shot;

    /* the muzzle at rest, in the world */
    sh->mx = ex + r.x * gun_muzzle0[0] + f.x * gun_muzzle0[1] + u.x * gun_muzzle0[2];
    sh->my = ey + r.y * gun_muzzle0[0] + f.y * gun_muzzle0[1] + u.y * gun_muzzle0[2];
    sh->mz = ez + r.z * gun_muzzle0[0] + f.z * gun_muzzle0[1] + u.z * gun_muzzle0[2];

    float d[3] = { f.x, f.y, f.z };
    sh->h1.kind = GG_NONE;
    sh->h2.kind = GG_NONE;
    if (trace(ex, ey, ez, d, GG_RANGE_M, s->room, &sh->h1)) {
        const gg_hit_t *h = &sh->h1;
        float dn = shz_dot6f(d[0], d[1], d[2], h->nx, h->ny, h->nz);
        float rd[3] = {     /* d mirrored about the surface normal */
            d[0] - 2.0f * dn * h->nx,
            d[1] - 2.0f * dn * h->ny,
            d[2] - 2.0f * dn * h->nz,
        };
        trace(h->x + h->nx * BOUNCE_LIFT_M, h->y + h->ny * BOUNCE_LIFT_M,
              h->z + h->nz * BOUNCE_LIFT_M, rd, GG_BOUNCE_M, s->room, &sh->h2);
    }

    /* a shot inside GG_PING_S of the last one takes over its ping */
    g->ping_wait = sh->h1.kind == GG_WALL && sh->h2.kind != GG_NONE;
    g->ping_age = 0.0f;
    g->lamp = GG_LAMP_PEAK;
    g->lx = sh->mx;
    g->ly = sh->my;
    g->lz = sh->mz;
    g->lroom = s->room;
    g->kick_age = 0.0f;
    g->fx_age = 0.0f;
    g->flash = 1;
    g->live = 1;
    --g->rounds;
    if (out) {
        *out = *sh;
    }
    return 1;
}

/* gg_reload: starts a reload of g unless its magazine is full or one runs; from empty it also
 * runs the slide. Returns 1 when it started. */
int gg_reload(gg_state_t *g) {
    if (g->reload || g->rounds >= GG_ROUNDS) {
        return 0;
    }
    g->reload = g->rounds > 0 ? 1 : 2;
    g->reload_age = 0.0f;
    return 1;
}

/* ---- screen builders ------------------------------------------------------------------------ */

/* argb_a: rgb with alpha a (0..1, rounded and clamped to 0..255). */
static uint32_t argb_a(float a, uint32_t rgb) {
    int ia = (int)(a * CHANNEL_MAX + 0.5f);
    if (ia < 0) {
        ia = 0;
    }
    if (ia > CHANNEL_MAX_I) {
        ia = CHANNEL_MAX_I;
    }
    return ((uint32_t)ia << ALPHA_SHIFT) | (rgb & RGB_MASK);
}

/* put_tr: appends one untextured vertex (screen px, depth key w) to the additive batch. The
 * caller (strip_tr) has checked there is room. */
static void put_tr(gg_batch_tr_t *b, float x, float y, float w, uint32_t argb) {
    gv_vert_t *o = &b->v[b->nv++];
    o->x = x;
    o->y = y;
    o->z = w;
    o->argb = argb;
    o->u = 0.0f;
    o->v = 0.0f;
}

/* strip_tr: appends a triangle (n 3) or a quad listed round its edge (n 4, sent in strip order
 * 0 1 3 2). Drops the shape when the batch is full. */
static void strip_tr(gg_batch_tr_t *b, const float (*p)[3], int n, uint32_t argb) {
    static const uint8_t ord3[TRI_VERTS] = { 0, 1, 2 };
    static const uint8_t ord4[QUAD_VERTS] = { 0, 1, 3, 2 };
    if (b->nv + n > GG_TR_VERTS || b->ns >= GG_TR_STRIPS) {
        return;
    }
    const uint8_t *o = n == TRI_VERTS ? ord3 : ord4;
    for (int i = 0; i < n; ++i) {
        put_tr(b, p[o[i]][0], p[o[i]][1], p[o[i]][2], argb);
    }
    b->strip_len[b->ns++] = (uint16_t)n;
}

/* to_screen: a camera-space point (x right, y up, z forward, m) to p = { x px, y px, 1 / z }. */
static void to_screen(float cx, float cy, float cz, float focal, float *p) {
    float iz = shz_invf_fsrra(cz);
    p[0] = SCREEN_CX_PX + focal * cx * iz;
    p[1] = SCREEN_CY_PX - focal * cy * iz;
    p[2] = iz;
}

/* diamond: a thin additive diamond centred at (px, py): tips r_px apart along angle ang (rad),
 * width `thin` times that. */
static void diamond(gg_batch_tr_t *b, float px, float py, float w, float r_px, float ang,
                    float thin, uint32_t argb) {
    shz_sincos_t a = shz_sincosf(ang);
    float dx = a.cos * r_px;
    float dy = a.sin * r_px;
    float nx = -dy * thin;
    float ny = dx * thin;
    float q[QUAD_VERTS][3] = {
        { px + dx, py + dy, w },
        { px + nx, py + ny, w },
        { px - dx, py - dy, w },
        { px - nx, py - ny, w },
    };
    strip_tr(b, q, QUAD_VERTS, argb);
}

/* star: appends `arms` diamonds to b, centred at (px, py) with depth key w, tips r_px (px) apart,
 * width `thin` times that, spread evenly over half a turn from STAR_ANGLE0_RAD. Drops a diamond
 * when the batch is full. */
static void star(gg_batch_tr_t *b, float px, float py, float w, float r_px, int arms, float thin,
                 uint32_t argb) {
    for (int i = 0; i < arms; ++i) {
        float ang = STAR_ANGLE0_RAD + SHZ_F_PI * (float)i / (float)arms;
        diamond(b, px, py, w, r_px, ang, thin, argb);
    }
}

/* world_to_cam: the world point p seen from the eye e into c (camera space, m). Returns 1 when
 * it is in front of the near plane. Written out by hand: a call to shz_dot6f here changes how GCC
 * inlines and fuses it, and the tracer moves by a bit. */
static int world_to_cam(const shz_vec3_t *r, const shz_vec3_t *f, const shz_vec3_t *u,
                        const float e[3], const float p[3], float *c) {
    float dx = p[0] - e[0];
    float dy = p[1] - e[1];
    float dz = p[2] - e[2];
    c[0] = r->x * dx + r->y * dy + r->z * dz;
    c[1] = u->x * dx + u->y * dy + u->z * dz;
    c[2] = f->x * dx + f->y * dy + f->z * dz;
    return c[2] >= GV_NEAR;
}

/* tracer: a camera-facing triangle from a to b (camera space), the end behind the eye cut at the
 * near plane, as KATAM4RI's tracer does. The head (at b) is TRACER_HALF_M wide each side. */
static void tracer(gg_batch_tr_t *bt, const float a_in[3], const float b_in[3], uint32_t argb) {
    float a[3] = { a_in[0], a_in[1], a_in[2] };
    float b[3] = { b_in[0], b_in[1], b_in[2] };
    if (a[2] < GV_NEAR && b[2] < GV_NEAR) {
        return;
    }
    if (a[2] < GV_NEAR || b[2] < GV_NEAR) {
        float *in = a[2] < GV_NEAR ? b : a;
        float *out = a[2] < GV_NEAR ? a : b;
        float t = (GV_NEAR - in[2]) / (out[2] - in[2]);
        for (int i = 0; i < 3; ++i) {
            out[i] = shz_lerpf(in[i], out[i], t);
        }
        out[2] = GV_NEAR;
    }

    float pa[3];
    float pb[3];
    to_screen(a[0], a[1], a[2], GV_FOCAL, pa);
    to_screen(b[0], b[1], b[2], GV_FOCAL, pb);
    float half = TRACER_HALF_M * GV_FOCAL * pb[2];
    half = shz_fmaxf(TRACER_MIN_PX, half);
    float dx = pb[0] - pa[0];
    float dy = pb[1] - pa[1];
    float l2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
    if (l2 < TRACER_MIN_LEN2_PX2) {
        return;
    }
    /* half over the length: the side offset. Kept as a square root then fsrra: the one-step
     * inverse square root rounds differently and moves the tracer by a bit. */
    float k = half * shz_invf_fsrra(shz_sqrtf(l2));
    float q[TRI_VERTS][3] = {
        { pa[0], pa[1], pa[2] },
        { pb[0] - dy * k, pb[1] + dx * k, pb[2] },
        { pb[0] + dy * k, pb[1] - dx * k, pb[2] },
    };
    strip_tr(bt, q, TRI_VERTS, argb);
}

/* ease_in: 0..1 to 0..1, slow start, fast end (a fall); t clamped first. */
static float ease_in(float t) {
    const float u = shz_saturatef(t);
    return u * u;
}

/* ease_out: 0..1 to 0..1, fast start, slow end; t clamped first. */
static float ease_out(float t) {
    const float u = 1.0f - shz_saturatef(t);
    return 1.0f - u * u;
}

/* mag_of: how far the magazine is out, 0 seated to 1 out of frame, from g's reload clock: it
 * falls (ease_in), stays out, then the new one comes up and seats faster as it goes (ease_in). */
static float mag_of(const gg_state_t *g) {
    const float t = g->reload_age;

    if (!g->reload || t < GG_MAG_OUT_S || t >= GG_MAG_IN_S) {
        return 0.0f;
    }
    if (t < GG_MAG_UP_S) {
        return ease_in((t - GG_MAG_OUT_S) * (1.0f / (GG_MAG_GONE_S - GG_MAG_OUT_S)));
    }
    return 1.0f - ease_in((t - GG_MAG_UP_S) * (1.0f / (GG_MAG_IN_S - GG_MAG_UP_S)));
}

/* slide_of: how far the slide is locked back, 0 home to 1: back while the magazine is empty,
 * snapping home (ease_in) over GG_SLIDE_RUN_S once a reload from empty lets it go. */
static float slide_of(const gg_state_t *g) {
    if (g->rounds > 0) {
        return 0.0f;
    }
    if (g->reload != 2 || g->reload_age < GG_SLIDE_S) {
        return 1.0f;
    }
    return 1.0f - ease_in((g->reload_age - GG_SLIDE_S) * (1.0f / GG_SLIDE_RUN_S));
}

/* lift_of: how far the pistol is lifted for the reload, 0 held to 1: up over GG_LIFT_S from the
 * start, down over GG_LIFT_S to exactly 0 at GG_LIFT_END_* (both ease_out). */
static float lift_of(const gg_state_t *g) {
    if (!g->reload) {
        return 0.0f;
    }
    const float t = g->reload_age;
    const float end = g->reload == 2 ? GG_LIFT_END_DRY_S : GG_LIFT_END_S;
    const float down = ease_out((t - (end - GG_LIFT_S)) * (1.0f / GG_LIFT_S));
    return ease_out(t * (1.0f / GG_LIFT_S)) * (1.0f - down);
}

/* bump_of: the seated magazine's bump, metres up: a hump of GG_BUMP_M over GG_BUMP_S from the
 * seat, 0 otherwise. */
static float bump_of(const gg_state_t *g) {
    const float u = (g->reload_age - GG_MAG_IN_S) * (1.0f / GG_BUMP_S);

    if (!g->reload || u <= 0.0f || u >= 1.0f) {
        return 0.0f;
    }
    return 4.0f * GG_BUMP_M * u * (1.0f - u);
}

/* in_run: 1 when quad q is in the run r (first quad, count). */
static int in_run(int q, const int r[2]) {
    return q >= r[0] && q < r[0] + r[1];
}

/* build_pistol: the pistol's quads into op, posed between rest and full kick, lifted, the slide
 * and the magazine moved by the reload, and warmed by the muzzle light. */
static void build_pistol(const gg_state_t *g, gg_batch_op_t *op) {
    static const uint8_t ord[QUAD_VERTS] = { 0, 1, 3, 2 };     /* quad edge order to strip order */
    float k = kick_of(g);
    const float mk = mag_of(g);
    const float sk = slide_of(g);
    const float lk = lift_of(g);
    const float bk = bump_of(g);

    for (int q = 0; q < gun_quad_count && op->ns < GG_OP_STRIPS; ++q) {
        const gun_quad_t *c = &gun_quad[q];
        uint32_t cargb = c->argb;
        float off[3] = { GG_LIFT_X * lk, 0.0f, GG_LIFT_Z * lk + bk };
        if (in_run(q, gun_mag_q)) {
            off[0] += gun_mag_drop[0] * mk;
            off[1] += gun_mag_drop[1] * mk;
            off[2] += gun_mag_drop[2] * mk;
        } else if (in_run(q, gun_slide_q)) {
            off[0] += gun_slide_back[0] * sk;
            off[1] += gun_slide_back[1] * sk;
            off[2] += gun_slide_back[2] * sk;
        }
        /* the flash lights the pistol: each channel scaled by 1 + GG_LAMP_VIEW x lamp x the
         * light's colour, clamped to CHANNEL_MAX */
        if (g->lamp > 0.0f) {
            float sr = 1.0f + GG_LAMP_VIEW * g->lamp * GV_LIGHT_R_C;
            float sg = 1.0f + GG_LAMP_VIEW * g->lamp * GV_LIGHT_G_C;
            float sb = 1.0f + GG_LAMP_VIEW * g->lamp * GV_LIGHT_B_C;
            float r = (float)((cargb >> RED_SHIFT) & CHANNEL_MASK) * sr;
            float gg = (float)((cargb >> GREEN_SHIFT) & CHANNEL_MASK) * sg;
            float b = (float)(cargb & CHANNEL_MASK) * sb;
            cargb = (cargb & ALPHA_MASK)
                  | ((uint32_t)shz_fminf(CHANNEL_MAX, r) << RED_SHIFT)
                  | ((uint32_t)shz_fminf(CHANNEL_MAX, gg) << GREEN_SHIFT)
                  | (uint32_t)shz_fminf(CHANNEL_MAX, b);
        }
        for (int i = 0; i < QUAD_VERTS; ++i) {
            const float *a = c->p0[ord[i]];
            const float *b = c->p1[ord[i]];
            float x = shz_lerpf(a[0], b[0], k) + off[0];
            float y = shz_lerpf(a[1], b[1], k) + off[1];
            float z = shz_lerpf(a[2], b[2], k) + off[2];
            float iy = shz_invf_fsrra(y);     /* the model's y is its depth */
            gv_vert_t *o = &op->v[op->nv++];
            o->x = SCREEN_CX_PX + GUN_FOCAL * x * iy;
            o->y = SCREEN_CY_PX - GUN_FOCAL * z * iy;
            o->z = iy + GUN_DEPTH;
            o->argb = cargb;
            o->u = 0.0f;
            o->v = 0.0f;
        }
        op->strip_len[op->ns++] = QUAD_VERTS;
    }
}

/* build_shot_fx: the tracer to the hit (on a miss to the shot's reach), the ricochet's tracer
 * and the sparks at both landings into tr, fading out over GG_FX_S. */
static void build_shot_fx(const gg_state_t *g, const gm_state_t *s, gg_batch_tr_t *tr) {
    float fade = 1.0f - g->fx_age * (1.0f / GG_FX_S);
    const gg_shot_t *sh = &g->shot;
    shz_vec3_t r;
    shz_vec3_t f;
    shz_vec3_t u;
    basis(s, &r, &f, &u);
    float e[3] = { s->x, s->y, s->z + s->eye };
    if (!(fade > 0.0f)) {
        return;
    }

    float m[3] = { sh->mx, sh->my, sh->mz };
    float hit1[3] = { sh->h1.x, sh->h1.y, sh->h1.z };
    float hit2[3] = { sh->h2.x, sh->h2.y, sh->h2.z };
    float c1[3];
    float c2[3];
    float run = g->fx_age * (1.0f / GG_FX_S) * TAIL_RUN;
    float tail[3] = {
        shz_lerpf(m[0], hit1[0], run),
        shz_lerpf(m[1], hit1[1], run),
        shz_lerpf(m[2], hit1[2], run),
    };
    float ct[3];
    /* the tracer ends are not tested against the near plane here: tracer() cuts them itself */
    world_to_cam(&r, &f, &u, e, tail, ct);
    world_to_cam(&r, &f, &u, e, hit1, c1);
    tracer(tr, ct, c1, argb_a(TRACER_ALPHA * fade, TRACER_RGB));
    if (sh->h1.kind == GG_NONE) {     /* a miss: the tracer runs to the shot's reach, no spark */
        return;
    }
    if (sh->h2.kind != GG_NONE) {
        world_to_cam(&r, &f, &u, e, hit2, c2);
        tracer(tr, c1, c2, argb_a(TRACER_ALPHA * BOUNCE_ALPHA * fade, TRACER_RGB));
    }

    float size = 1.0f - SPARK_SHRINK * (1.0f - fade);
    float p1[3] = {
        hit1[0] + sh->h1.nx * SPARK_LIFT_M,
        hit1[1] + sh->h1.ny * SPARK_LIFT_M,
        hit1[2] + sh->h1.nz * SPARK_LIFT_M,
    };
    float cs[3];
    float ps[3];
    if (world_to_cam(&r, &f, &u, e, p1, cs)) {
        to_screen(cs[0], cs[1], cs[2], GV_FOCAL, ps);
        star(tr, ps[0], ps[1], ps[2], SPARK_HIT_R_M * size * GV_FOCAL * ps[2], SPARK_ARMS,
             SPARK_THIN, argb_a(SPARK_HIT_ALPHA * fade, SPARK_RGB));
    }
    if (sh->h2.kind != GG_NONE) {
        float p2[3] = {
            hit2[0] + sh->h2.nx * SPARK_LIFT_M,
            hit2[1] + sh->h2.ny * SPARK_LIFT_M,
            hit2[2] + sh->h2.nz * SPARK_LIFT_M,
        };
        if (world_to_cam(&r, &f, &u, e, p2, cs)) {
            to_screen(cs[0], cs[1], cs[2], GV_FOCAL, ps);
            star(tr, ps[0], ps[1], ps[2], SPARK_BOUNCE_R_M * size * GV_FOCAL * ps[2], SPARK_ARMS,
                 SPARK_THIN, argb_a(SPARK_BOUNCE_ALPHA * fade, SPARK_RGB));
        }
    }
}

/* build_flash: the frame of the shot only: FLASH_ARMS thin diamonds at the muzzle, at full kick. */
static void build_flash(gg_batch_tr_t *tr) {
    float mx = gun_muzzle1[0];
    float my = gun_muzzle1[1] + FLASH_RISE_M;
    float mz = gun_muzzle1[2];
    float ps[3];
    to_screen(mx, mz, my, GUN_FOCAL, ps);     /* model axes: y is depth, z is up */
    star(tr, ps[0], ps[1], ps[2] + FLASH_DEPTH, FLASH_R_M * GUN_FOCAL * ps[2], FLASH_ARMS,
         FLASH_THIN, argb_a(FLASH_ALPHA, FLASH_RGB));
}

/* gg_build: this frame's pistol into op (opaque) and its effects into tr (additive), both emptied
 * first; s gives the eye for the effects. Reads g only; a batch that fills drops the rest. */
void gg_build(const gg_state_t *g, const gm_state_t *s, gg_batch_op_t *op, gg_batch_tr_t *tr) {
    op->nv = 0;
    op->ns = 0;
    tr->nv = 0;
    tr->ns = 0;
    build_pistol(g, op);
    if (!g->live) {
        return;
    }
    build_shot_fx(g, s, tr);
    if (g->flash) {
        build_flash(tr);
    }
}
