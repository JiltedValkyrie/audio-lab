#include "game_move.h"
#include "level_data.h"
#ifdef GM_HOST
#include <math.h>
static void sincos_(float a, float *s, float *c) { *s = sinf(a); *c = cosf(a); }
static float sqrt_(float x) { return sqrtf(x); }
#else
#include <sh4zam/shz_sh4zam.h>
static void sincos_(float a, float *s, float *c) { shz_sincos_t r = shz_sincosf(a); *s = r.sin; *c = r.cos; }
static float sqrt_(float x) { return shz_sqrtf(x); }
#endif

#define TWO_PI 6.2831853f

void gm_init(gm_state_t *s, float x, float y, float yaw) {
    s->x = x; s->y = y; s->z = 0.0f; s->yaw = yaw; s->pitch = 0.0f; s->step_acc = 0.0f; s->stepped = 0;
    s->room = gm_room_at(x, y);
    s->visible = s->room < 0 ? 0 : gm_visible(s->room, 2, 0);
}

int gm_room_at(float x, float y) {
    for (int k = 0; k < lv_room_count; ++k) {
        int i = lv_room_order[k]; const float *p = lv_room[i].plan;
        if (x >= p[0] && x <= p[2] && y >= p[1] && y <= p[3]) return i;
    }
    return -1;
}

uint16_t gm_visible(int room, int hops, const uint8_t *edge_open) {
    uint16_t m = (uint16_t)(1u << room), frontier = m;
    for (int h = 0; h < hops; ++h) {
        uint16_t next = 0;
        for (int e = 0; e < lv_edge_count; ++e) {
            int open = edge_open ? edge_open[e] : lv_edge[e].open;
            if (!open) continue;
            if (frontier & (1u << lv_edge[e].a)) next |= (uint16_t)(1u << lv_edge[e].b);
            if (frontier & (1u << lv_edge[e].b)) next |= (uint16_t)(1u << lv_edge[e].a);
        }
        frontier = (uint16_t)(next & ~m); m |= next;
    }
    return m;
}

/* push the circle out of every wall segment it overlaps */
static void collide(float *px, float *py) {
    const float r = GM_RADIUS, r2 = GM_RADIUS * GM_RADIUS;
    float x = *px, y = *py;
    for (int i = 0; i < lv_seg_count; ++i) {
        const lv_seg_t *g = &lv_seg[i];
        float ex = g->x1 - g->x0, ey = g->y1 - g->y0;
        float qx = x - g->x0, qy = y - g->y0;
        float l2 = ex * ex + ey * ey;
        float t = l2 > 0.0f ? (qx * ex + qy * ey) / l2 : 0.0f;
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        float dx = qx - t * ex, dy = qy - t * ey;
        float d2 = dx * dx + dy * dy;
        if (d2 >= r2) continue;
        if (d2 > 1e-8f) { float d = sqrt_(d2), k = (r - d) / d; x += dx * k; y += dy * k; }
        else { float l = sqrt_(l2); if (l > 0.0f) { x += -ey / l * r; y += ex / l * r; } }   /* centre on the wall: push along its left normal */
    }
    *px = x; *py = y;
}

void gm_update(gm_state_t *s, const gm_input_t *in, float dt) {
    s->yaw += in->turn * GM_TURN * dt;
    if (s->yaw > TWO_PI) s->yaw -= TWO_PI; else if (s->yaw < -TWO_PI) s->yaw += TWO_PI;
    s->pitch += in->look * GM_TURN * 0.5f * dt;
    if (s->pitch > 1.0f) s->pitch = 1.0f; else if (s->pitch < -1.0f) s->pitch = -1.0f;
    float sn, cs; sincos_(s->yaw, &sn, &cs);
    /* facing (-sin yaw, cos yaw): yaw 0 = +y, CCW positive; right = (cos yaw, sin yaw) */
    float vx = (in->sx * cs - in->sy * sn) * GM_SPEED, vy = (in->sx * sn + in->sy * cs) * GM_SPEED;
    float len2 = in->sx * in->sx + in->sy * in->sy;
    if (len2 > 1.0f) { float k = 1.0f / sqrt_(len2); vx *= k; vy *= k; }
    float ox = s->x, oy = s->y, nx = ox + vx * dt, ny = oy + vy * dt;
    int sub = 2; float hx = (nx - ox) / sub, hy = (ny - oy) / sub, x = ox, y = oy;
    for (int i = 0; i < sub; ++i) { x += hx; y += hy; collide(&x, &y); }
    s->x = x; s->y = y;
    float mx = x - ox, my = y - oy;
    s->step_acc += sqrt_(mx * mx + my * my);
    if (s->step_acc >= GM_STEP_M) { s->step_acc -= GM_STEP_M; s->stepped = 1; }
    int r = gm_room_at(x, y);
    if (r != s->room) { s->room = r; s->visible = r < 0 ? 0 : gm_visible(r, 2, 0); }
}

int gm_floor_tag(float x, float y, int room) {
    int tag = 0; float best = 1e30f;
    for (int i = 0; i < lv_floor_count; ++i) {
        if (lv_floor[i].room != room) continue;
        float dx = lv_floor[i].x - x, dy = lv_floor[i].y - y, d = dx * dx + dy * dy;
        if (d < best) { best = d; tag = lv_floor[i].tag; }
    }
    return tag;
}

int gm_ray(float x, float y, float dx, float dy, float maxd, float *dist, int *tag) {
    float nx, ny;
    return gm_ray_n(x, y, dx, dy, maxd, dist, tag, &nx, &ny);
}

int gm_ray_n(float x, float y, float dx, float dy, float maxd, float *dist, int *tag, float *nx, float *ny) {
    float best = maxd, bx = 0.0f, by = 0.0f; int hit = 0;
    for (int i = 0; i < lv_seg_count; ++i) {
        const lv_seg_t *g = &lv_seg[i];
        float ex = g->x1 - g->x0, ey = g->y1 - g->y0;
        float den = dx * ey - dy * ex;
        if (den > -1e-6f && den < 1e-6f) continue;                 /* parallel */
        float qx = g->x0 - x, qy = g->y0 - y;
        float t = (qx * ey - qy * ex) / den, u = (qx * dy - qy * dx) / den;
        if (t > 0.0f && t < best && u >= 0.0f && u <= 1.0f) { best = t; *tag = g->tag; hit = 1; bx = ey; by = -ex; }
    }
    if (hit) {
        float l = sqrt_(bx * bx + by * by);                         /* the wall's unit normal on the side the ray came from */
        bx /= l; by /= l;
        if (bx * dx + by * dy > 0.0f) { bx = -bx; by = -by; }
        *dist = best; *nx = bx; *ny = by;
    }
    return hit;
}
