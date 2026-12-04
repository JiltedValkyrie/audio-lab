/* game_move.c: first-person movement, collision and room id (see game_move.h).
 *
 * Walks a circle through the baked wall segments in two substeps a frame, tracks the room and
 * the rooms audible from it, finds floor tags and casts 2D rays against the walls.
 *
 * Use: gm_init, then gm_update once a frame; the queries need only level_data.h.
 */
#include "game_move.h"
#include "level_data.h"
#include <sh4zam/shz_sh4zam.h>

/* Sine and cosine of a radians into *s and *c. */
static void sincos_(float a, float *s, float *c) {
    shz_sincos_t r = shz_sincosf(a);
    *s = r.sin;
    *c = r.cos;
}

/* Square root of x. */
static float sqrt_(float x) {
    return shz_sqrtf(x);
}

#define TWO_PI 6.2831853f

/* See game_move.h. */
void gm_init(gm_state_t *s, float x, float y, float yaw) {
    s->x = x;
    s->y = y;
    s->z = 0.0f;
    s->eye = GM_EYE;
    s->yaw = yaw;
    s->pitch = 0.0f;
    s->step_acc = 0.0f;
    s->stepped = 0;
    s->room = gm_room_at(x, y);
    s->visible = s->room < 0 ? 0 : gm_visible(s->room, 2, 0);
}

/* See game_move.h. */
int gm_room_at(float x, float y) {
    for (int k = 0; k < lv_room_count; ++k) {
        int i = lv_room_order[k];
        const float *p = lv_room[i].plan;
        if (x >= p[0] && x <= p[2] && y >= p[1] && y <= p[3]) {
            return i;
        }
    }
    return -1;
}

/* See game_move.h. */
uint16_t gm_visible(int room, int hops, const uint8_t *edge_open) {
    uint16_t m = (uint16_t)(1u << room);
    uint16_t frontier = m;
    for (int h = 0; h < hops; ++h) {
        uint16_t next = 0;
        for (int e = 0; e < lv_edge_count; ++e) {
            int open = edge_open ? edge_open[e] : lv_edge[e].open;
            if (!open) {
                continue;
            }
            if (frontier & (1u << lv_edge[e].a)) {
                next |= (uint16_t)(1u << lv_edge[e].b);
            }
            if (frontier & (1u << lv_edge[e].b)) {
                next |= (uint16_t)(1u << lv_edge[e].a);
            }
        }
        frontier = (uint16_t)(next & ~m);
        m |= next;
    }
    return m;
}

/* Pushes the circle at (*px, *py) m out of every wall segment it overlaps. */
static void collide(float *px, float *py) {
    const float r = GM_RADIUS;
    const float r2 = GM_RADIUS * GM_RADIUS;
    float x = *px;
    float y = *py;
    for (int i = 0; i < lv_seg_count; ++i) {
        const lv_seg_t *g = &lv_seg[i];
        float ex = g->x1 - g->x0;
        float ey = g->y1 - g->y0;
        float qx = x - g->x0;
        float qy = y - g->y0;
        float l2 = shz_vec2_magnitude_sqr(shz_vec2_init(ex, ey));
        float t = l2 > 0.0f ? shz_vec2_dot(shz_vec2_init(qx, qy), shz_vec2_init(ex, ey)) / l2
                            : 0.0f;
        t = shz_saturatef(t);
        float dx = qx - t * ex;
        float dy = qy - t * ey;
        float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
        if (d2 >= r2) {
            continue;
        }
        if (d2 > 1e-8f) {
            float d = sqrt_(d2);
            float k = (r - d) / d;
            x += dx * k;
            y += dy * k;
        } else {
            float l = sqrt_(l2);                /* centre on the wall: push along its left normal */
            if (l > 0.0f) {
                x += -ey / l * r;
                y += ex / l * r;
            }
        }
    }
    *px = x;
    *py = y;
}

/* See game_move.h. */
void gm_update(gm_state_t *s, const gm_input_t *in, float dt) {
    s->yaw += in->turn * GM_TURN * dt;
    if (s->yaw > TWO_PI) {
        s->yaw -= TWO_PI;
    } else if (s->yaw < -TWO_PI) {
        s->yaw += TWO_PI;
    }
    s->pitch += in->look * GM_TURN * 0.5f * dt;
    s->pitch = shz_clampf(s->pitch, -1.0f, 1.0f);
    /* the eye eases toward the held height at a steady rate */
    float to = in->crouch ? GM_EYE_LOW : GM_EYE;
    float rate = (GM_EYE - GM_EYE_LOW) / GM_CROUCH_S * dt;
    s->eye += shz_clampf(to - s->eye, -rate, rate);
    float speed = in->crouch ? GM_SPEED * GM_CROUCH_V : GM_SPEED;
    float sn;
    float cs;
    sincos_(s->yaw, &sn, &cs);
    /* facing (-sin yaw, cos yaw): yaw 0 = +y, CCW positive; right = (cos yaw, sin yaw) */
    float vx = shz_vec2_cross(shz_vec2_init(in->sx, in->sy), shz_vec2_init(sn, cs)) * speed;
    float vy = shz_vec2_dot(shz_vec2_init(in->sx, in->sy), shz_vec2_init(sn, cs)) * speed;
    float len2 = shz_vec2_magnitude_sqr(shz_vec2_init(in->sx, in->sy));
    if (len2 > 1.0f) {
        float k = 1.0f / sqrt_(len2);
        vx *= k;
        vy *= k;
    }
    float ox = s->x;
    float oy = s->y;
    float nx = ox + vx * dt;
    float ny = oy + vy * dt;
    int sub = 2;
    float hx = (nx - ox) / sub;
    float hy = (ny - oy) / sub;
    float x = ox;
    float y = oy;
    for (int i = 0; i < sub; ++i) {
        x += hx;
        y += hy;
        collide(&x, &y);
    }
    s->x = x;
    s->y = y;
    float mx = x - ox;
    float my = y - oy;
    s->step_acc += sqrt_(shz_vec2_magnitude_sqr(shz_vec2_init(mx, my)));
    if (s->step_acc >= GM_STEP_M) {
        s->step_acc -= GM_STEP_M;
        s->stepped = 1;
    }
    int r = gm_room_at(x, y);
    if (r != s->room) {
        s->room = r;
        s->visible = r < 0 ? 0 : gm_visible(r, 2, 0);
    }
}

/* 1 if plan point (x, y) m lies left of or on the line a -> b, else 0. */
static int left_of(const float *a, const float *b, float x, float y) {
    const shz_vec2_t edge = shz_vec2_init(b[0] - a[0], b[1] - a[1]);

    return shz_vec2_cross(edge, shz_vec2_init(x - a[0], y - a[1])) >= 0.0f;
}

/* 1 if plan point (x, y) m lies inside a puddle of room room (lv_puddle), else 0. An outline is
 * star-shaped about its centre, so it is the fan of triangles centre, corner k, corner k + 1. */
static int in_puddle(float x, float y, int room) {
    for (int i = 0; i < lv_puddle_count; ++i) {
        const lv_puddle_t *p = &lv_puddle[i];

        if (p->room != room) {
            continue;
        }
        for (int k = 0; k < p->n; ++k) {
            const float *a = p->xy[k];
            const float *b = p->xy[(k + 1) % p->n];

            if (left_of(p->c, a, x, y) && left_of(a, b, x, y) && left_of(b, p->c, x, y)) {
                return 1;
            }
        }
    }
    return 0;
}

/* See game_move.h. */
int gm_floor_tag(float x, float y, int room) {
    if (in_puddle(x, y, room)) {
        return LV_TAG_WATER;
    }
    int tag = 0;
    float best = 1e30f;
    for (int i = 0; i < lv_floor_count; ++i) {
        if (lv_floor[i].room != room) {
            continue;
        }
        float dx = lv_floor[i].x - x;
        float dy = lv_floor[i].y - y;
        float d = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
        if (d < best) {
            best = d;
            tag = lv_floor[i].tag;
        }
    }
    return tag;
}

/* See game_move.h. */
int gm_ray(float x, float y, float dx, float dy, float maxd, float *dist, int *tag) {
    float nx;
    float ny;
    return gm_ray_n(x, y, dx, dy, maxd, dist, tag, &nx, &ny);
}

/* See game_move.h. */
int gm_ray_n(float x, float y, float dx, float dy, float maxd, float *dist, int *tag,
             float *nx, float *ny) {
    float best = maxd;
    float bx = 0.0f;
    float by = 0.0f;
    int hit = 0;
    for (int i = 0; i < lv_seg_count; ++i) {
        const lv_seg_t *g = &lv_seg[i];
        float ex = g->x1 - g->x0;
        float ey = g->y1 - g->y0;
        float den = shz_vec2_cross(shz_vec2_init(dx, dy), shz_vec2_init(ex, ey));
        if (shz_fabsf(den) < 1e-6f) {                         /* parallel */
            continue;
        }
        float qx = g->x0 - x;
        float qy = g->y0 - y;
        float t = shz_vec2_cross(shz_vec2_init(qx, qy), shz_vec2_init(ex, ey)) / den;
        float u = shz_vec2_cross(shz_vec2_init(qx, qy), shz_vec2_init(dx, dy)) / den;
        if (t > 0.0f && t < best && u >= 0.0f && u <= 1.0f) {
            best = t;
            *tag = g->tag;
            hit = 1;
            bx = ey;
            by = -ex;
        }
    }
    if (hit) {
        /* the wall's unit normal on the side the ray came from */
        float l = sqrt_(shz_vec2_magnitude_sqr(shz_vec2_init(bx, by)));
        bx /= l;
        by /= l;
        if (shz_vec2_dot(shz_vec2_init(bx, by), shz_vec2_init(dx, dy)) > 0.0f) {
            bx = -bx;
            by = -by;
        }
        *dist = best;
        *nx = bx;
        *ny = by;
    }
    return hit;
}
