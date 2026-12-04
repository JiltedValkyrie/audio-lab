/* game_echo.c: the echo rings diagnostic overlay (see game_echo.h).
 *
 * A ring is cut segment by segment to the room's plan box, then at the near plane; the pieces
 * that still join form one strip, two vertices a point, offset half a pixel each side across
 * the line on screen. A tick is a two-point strip up the wall at a point where a ring left or
 * entered the box.
 *
 * Use: ge_source, ge_draw (game_echo.h).
 */
#include "game_echo.h"
#include "level_data.h"
#include <sh4zam/shz_sh4zam.h>

#define SCREEN_CX_PX 320.0f         /* centre of the 640 x 480 screen */
#define SCREEN_CY_PX 240.0f
#define HALF_PX      0.5f           /* half the line width */
#define RING_RGB     0x508296u      /* ring colour at full strength (additive) */
#define TICK_RGB     0x8cafbeu      /* tick colour at full strength (additive) */
#define ALPHA_FULL   255.0f
#define MIN_LEN_PX   1e-4f          /* a line shorter than this on screen has no direction */
#define RUN_MAX      (GE_SEGS + 1)  /* points of one strip */

/* strength of each ring, shortest echo first */
static const float ge_strength[GE_RINGS] = { 1.00f, 0.65f, 0.35f };

typedef struct {
    shz_vec3_t r, f, u;             /* camera right, forward, up */
    float e[3];                     /* the eye */
    ge_put_fn put;
    int sent;                       /* vertices sent */
} ge_view_t;

/* See game_echo.h. */
void ge_source(ge_state_t *e, float x, float y, int room, float lx, float ly, uint32_t now_ms) {
    if (room < 0) {
        return;
    }
    const float *pl = lv_room[room].plan;
    float d[GE_WALLS];
    const float ix[GE_WALLS] = { 2.0f * pl[0] - x, 2.0f * pl[2] - x, x, x };
    const float iy[GE_WALLS] = { y, y, 2.0f * pl[1] - y, 2.0f * pl[3] - y };

    for (int w = 0; w < GE_WALLS; ++w) {
        d[w] = shz_vec2_magnitude(shz_vec2_init(ix[w] - lx, iy[w] - ly));
    }
    for (int i = 1; i < GE_WALLS; ++i) {
        for (int j = i; j > 0 && d[j] < d[j - 1]; --j) {
            const float t = d[j];

            d[j] = d[j - 1];
            d[j - 1] = t;
        }
    }
    int n = 0;

    for (int w = 0; w < GE_WALLS && n < GE_RINGS; ++w) {
        if (n == 0 || d[w] - e->r[n - 1] > GE_SAME_M) {
            e->r[n++] = d[w];
        }
    }
    for (; n < GE_RINGS; ++n) {
        e->r[n] = 0.0f;
    }
    for (int k = 0; k < 4; ++k) {
        e->box[k] = pl[k];
    }
    e->x = x;
    e->y = y;
    e->z = lv_room[room].bmin[2];
    e->t_ms = now_ms;
    e->live = 1;
}

/* World point p into camera space c (metres). */
static void to_cam(const ge_view_t *v, const float p[3], float c[3]) {
    const float dx = p[0] - v->e[0];
    const float dy = p[1] - v->e[1];
    const float dz = p[2] - v->e[2];

    c[0] = v->r.x * dx + v->r.y * dy + v->r.z * dz;
    c[1] = v->u.x * dx + v->u.y * dy + v->u.z * dz;
    c[2] = v->f.x * dx + v->f.y * dy + v->f.z * dz;
}

/* Cuts camera-space segment a-b at the near plane in place. Returns 0 when all of it is behind,
 * else 1; *cut_a / *cut_b say which end moved. */
static int near_cut(float a[3], float b[3], int *cut_a, int *cut_b) {
    *cut_a = a[2] < GV_NEAR;
    *cut_b = b[2] < GV_NEAR;
    if (*cut_a && *cut_b) {
        return 0;
    }
    if (*cut_a || *cut_b) {
        float *in = *cut_a ? b : a;
        float *out = *cut_a ? a : b;
        const float t = (GV_NEAR - in[2]) / (out[2] - in[2]);

        for (int i = 0; i < 3; ++i) {
            out[i] = shz_lerpf(in[i], out[i], t);
        }
        out[2] = GV_NEAR;
    }
    return 1;
}

/* Sends the n camera-space points of run as one strip of colour argb, 2 vertices a point. */
static void flush(ge_view_t *v, float (*run)[3], int n, uint32_t argb) {
    float p[RUN_MAX][3];

    if (n < 2) {
        return;
    }
    for (int i = 0; i < n; ++i) {
        const float iz = shz_invf_fsrra(run[i][2]);

        p[i][0] = SCREEN_CX_PX + GV_FOCAL * run[i][0] * iz;
        p[i][1] = SCREEN_CY_PX - GV_FOCAL * run[i][1] * iz;
        p[i][2] = iz;
    }
    for (int i = 0; i < n; ++i) {
        const int a = i > 0 ? i - 1 : 0;
        const int b = i < n - 1 ? i + 1 : n - 1;
        const float dx = p[b][0] - p[a][0];
        const float dy = p[b][1] - p[a][1];
        const float l = shz_vec2_magnitude(shz_vec2_init(dx, dy));
        const float k = l > MIN_LEN_PX ? HALF_PX / l : 0.0f;
        gv_vert_t o = { p[i][0] - dy * k, p[i][1] + dx * k, p[i][2], argb, 0.0f, 0.0f };

        v->put(&o, 0);
        o.x = p[i][0] + dy * k;
        o.y = p[i][1] - dx * k;
        v->put(&o, i == n - 1);
        v->sent += 2;
    }
}

/* Clips the plan segment a-b (x, y) to box (x0, y0, x1, y1). Returns 0 when none of it is
 * inside, else 1 with the kept part t0..t1 (0..1 along a-b). */
static int box_clip(const float *a, const float *b, const float *box, float *t0, float *t1) {
    const float d[2] = { b[0] - a[0], b[1] - a[1] };

    *t0 = 0.0f;
    *t1 = 1.0f;
    for (int ax = 0; ax < 2; ++ax) {
        const float lo = box[ax] - a[ax];
        const float hi = box[ax + 2] - a[ax];

        if (shz_fabsf(d[ax]) < MIN_LEN_PX) {
            if (lo > 0.0f || hi < 0.0f) {
                return 0;
            }
            continue;
        }
        float ta = lo / d[ax];
        float tb = hi / d[ax];

        if (ta > tb) {
            const float t = ta;

            ta = tb;
            tb = t;
        }
        *t0 = shz_fmaxf(*t0, ta);
        *t1 = shz_fminf(*t1, tb);
    }
    return *t0 < *t1;
}

/* A tick up the wall foot at plan point (x, y), floor z, colour argb. */
static void tick(ge_view_t *v, float x, float y, float z, uint32_t argb) {
    const float lo[3] = { x, y, z };
    const float hi[3] = { x, y, z + GE_TICK_M };
    float run[2][3];
    int ca;
    int cb;

    to_cam(v, lo, run[0]);
    to_cam(v, hi, run[1]);
    if (near_cut(run[0], run[1], &ca, &cb)) {
        flush(v, run, 2, argb);
    }
}

/* One ring of radius rad about e's source: the pieces inside the box, then its ticks. */
static void ring(ge_view_t *v, const ge_state_t *e, float rad, uint32_t ring_argb,
                 uint32_t tick_argb) {
    float run[RUN_MAX][3];
    float wall[GE_TICKS][2];
    int n = 0;
    int nw = 0;
    int open_end = 0;
    const float z = e->z + GE_LIFT_M;

    for (int i = 0; i < GE_SEGS; ++i) {
        const shz_sincos_t sa = shz_sincosf(SHZ_F_PI * 2.0f * (float)i / (float)GE_SEGS);
        const shz_sincos_t sb = shz_sincosf(SHZ_F_PI * 2.0f * (float)(i + 1) / (float)GE_SEGS);
        const float a[2] = { e->x + rad * sa.cos, e->y + rad * sa.sin };
        const float b[2] = { e->x + rad * sb.cos, e->y + rad * sb.sin };
        float t0;
        float t1;

        if (!box_clip(a, b, e->box, &t0, &t1)) {
            flush(v, run, n, ring_argb);
            n = 0;
            open_end = 0;
            continue;
        }
        const float pa[3] = { shz_lerpf(a[0], b[0], t0), shz_lerpf(a[1], b[1], t0), z };
        const float pb[3] = { shz_lerpf(a[0], b[0], t1), shz_lerpf(a[1], b[1], t1), z };

        if (t0 > 0.0f && nw < GE_TICKS) {
            wall[nw][0] = pa[0];
            wall[nw][1] = pa[1];
            ++nw;
        }
        if (t1 < 1.0f && nw < GE_TICKS) {
            wall[nw][0] = pb[0];
            wall[nw][1] = pb[1];
            ++nw;
        }
        float ca[3];
        float cb[3];
        int cut_a;
        int cut_b;

        to_cam(v, pa, ca);
        to_cam(v, pb, cb);
        if (!near_cut(ca, cb, &cut_a, &cut_b)) {
            flush(v, run, n, ring_argb);
            n = 0;
            open_end = 0;
            continue;
        }
        if (!(open_end && n > 0 && t0 == 0.0f && !cut_a)) {
            flush(v, run, n, ring_argb);
            n = 0;
            for (int k = 0; k < 3; ++k) {
                run[n][k] = ca[k];
            }
            ++n;
        }
        for (int k = 0; k < 3; ++k) {
            run[n][k] = cb[k];
        }
        ++n;
        open_end = t1 == 1.0f && !cut_b;
    }
    flush(v, run, n, ring_argb);
    for (int i = 0; i < nw; ++i) {
        tick(v, wall[i][0], wall[i][1], e->z, tick_argb);
    }
}

/* rgb with alpha a (0..1) on top. */
static uint32_t with_alpha(uint32_t rgb, float a) {
    return ((uint32_t)(shz_clampf(a, 0.0f, 1.0f) * ALPHA_FULL) << 24) | rgb;
}

/* See game_echo.h. */
int ge_draw(const ge_state_t *e, const gm_state_t *s, uint32_t now_ms, ge_put_fn put) {
    if (!e->live || now_ms - e->t_ms >= GE_FADE_MS) {
        return 0;
    }
    const float fade = 1.0f - (float)(now_ms - e->t_ms) * (1.0f / (float)GE_FADE_MS);
    const shz_sincos_t yaw = shz_sincosf(s->yaw);
    const shz_sincos_t pitch = shz_sincosf(s->pitch);
    ge_view_t v = {
        .r = shz_vec3_init(yaw.cos, yaw.sin, 0.0f),
        .f = shz_vec3_init(-yaw.sin * pitch.cos, yaw.cos * pitch.cos, pitch.sin),
        .u = shz_vec3_init(yaw.sin * pitch.sin, -yaw.cos * pitch.sin, pitch.cos),
        .e = { s->x, s->y, s->z + GM_EYE },
        .put = put,
        .sent = 0,
    };

    for (int k = 0; k < GE_RINGS; ++k) {
        const float a = ge_strength[k] * fade;

        if (e->r[k] <= 0.0f) {
            continue;
        }
        ring(&v, e, e->r[k], with_alpha(RING_RGB, a), with_alpha(TICK_RGB, a));
    }
    return v.sent;
}
