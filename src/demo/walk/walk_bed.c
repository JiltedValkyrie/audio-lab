/* Walk demo bed levels by position, see walk_bed.h. Maths: SH4ZAM (shz_sincosf, shz_log2f), its portable C path on the host check. */
#ifdef AL_HOST
#include "al_host_kos.h"
#endif
#include <sh4zam/shz_sh4zam.h>
#include "al_rooms.h"
#include "level_data.h"
#include "walk_bed.h"

#define TL_PER_LOG2 8.0274f         /* power halved = -3.0103 dB = 8.03 TL units at the working 0.375 dB a unit */
#define SEND_TL     8               /* one IMXL step = 3 dB = 8 TL units */
#define OUT_NEAR_M  1.5f          /* outdoor sound as loud as inside up to this far from opening */
#define OUT_TL_HOP  2.6667f       /* each further opening on the way: 1 dB */
#define OUT_HYST_M  0.5f          /* another opening wins only when this much closer */
#define P_FLOOR     0.0001f         /* -40 dB of power: below it the bed is silent. The target then jumps one step (about TL 187 -> 255, already about -70 dB);
                                       al_bed's 1 TL/ms slew turns that jump into a 68 ms fade */

/* Nearest point of the opening's floor span to (x, y), metres: written to (*nx, *ny). */
static void seg_near(const lv_edge_t *e, float x, float y, float *nx, float *ny) {
    float dx = e->x1 - e->x0, dy = e->y1 - e->y0, L2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
    float u = L2 > 0.0f ? shz_vec2_dot(shz_vec2_init(x - e->x0, y - e->y0), shz_vec2_init(dx, dy)) / L2 : 0.0f;
    u = shz_saturatef(u);
    *nx = shz_lerpf(e->x0, e->x1, u);
    *ny = shz_lerpf(e->y0, e->y1, u);
}

/* distance from (x, y) to the opening's floor span */
static float seg_dist(const lv_edge_t *e, float x, float y) {
    float nx;
    float ny;
    seg_near(e, x, y, &nx, &ny);
    return shz_vec2_magnitude(shz_vec2_init(x - nx, y - ny));
}

/* signed distance to the opening's line, + toward room b (its plan centre) */
static float side_b(const lv_edge_t *e, float x, float y) {
    float nx = -(e->y1 - e->y0), ny = e->x1 - e->x0, L = shz_vec2_magnitude(shz_vec2_init(nx, ny));
    if (L <= 0.0f) return 0.0f;
    nx /= L; ny /= L;
    const float *pb = lv_room[e->b].plan;
    if (shz_vec2_dot(shz_vec2_init((pb[0] + pb[2]) * 0.5f - e->x0, (pb[1] + pb[3]) * 0.5f - e->y0), shz_vec2_init(nx, ny)) < 0.0f) { nx = -nx; ny = -ny; }
    return shz_vec2_dot(shz_vec2_init(x - e->x0, y - e->y0), shz_vec2_init(nx, ny));
}

void walk_bed_eval(float x, float y, int room, walk_bed_t *o) {
    float p[AL_BEDS] = { 0 }, pmax[AL_BEDS] = { 0 };
    uint8_t base[AL_BEDS];
    for (unsigned i = 0; i < AL_BEDS; ++i) {
        base[i] = AL_BED_SILENT;
        o->flv[i] = AL_BED_OPEN;
        o->pan[i] = AL_BED_CENTRE;
    }
    for (unsigned r = 0; r < AL_ROOMS; ++r) if (al_bed_rooms[r].bed < AL_BEDS) base[al_bed_rooms[r].bed] = al_bed_rooms[r].tl;   /* one TL a bed (tools/game_rooms.py asserts it) */
    o->ra = room; o->rb = -1; o->t = 0.0f; o->rev_n = 0;
    o->out_dx = 0.0f;
    o->out_dy = 0.0f;
    if (room < 0 || room >= (int)AL_ROOMS) {
        for (unsigned i = 0; i < AL_BEDS; ++i) o->tl[i] = AL_BED_SILENT;
        return;
    }
    int best = -1;
    float bd = WALK_BED_BAND_M;
    for (int k = 0; k < lv_edge_count; ++k) {
        const lv_edge_t *e = &lv_edge[k];
        if (e->a != room && e->b != room) continue;
        float d = seg_dist(e, x, y);
        if (d < bd) { bd = d; best = k; }
        if (d < WALK_BED_BAND_M && o->rev_n + 1 < WALK_REV_N) {      /* reverb: every opening in reach */
            int n = e->a == room ? e->b : e->a;
            float s = side_b(e, x, y);
            float tn = ((e->a == room ? s : -s) + WALK_BED_BAND_M) / (2.0f * WALK_BED_BAND_M);   /* t toward the neighbour */
            tn = shz_clampf(tn, 0.0f, 0.5f);
            shz_sincos_t sc = shz_sincosf(tn * SHZ_F_PI * 0.5f);
            o->rev_room[o->rev_n + 1] = n;                               /* [0] = the room, set after the loop */
            o->rev_w[o->rev_n + 1] = sc.cos > 1e-6f ? (sc.sin * sc.sin) / (sc.cos * sc.cos) : 1e12f;   /* t is clamped to 0.5: guard only */
            ++o->rev_n;
        }
    }
    o->rev_room[0] = room; o->rev_w[0] = 1.0f; ++o->rev_n;
    float ga = 1.0f, gb = 0.0f;
    int ra = room, rb = -1;
    if (best >= 0) {
        const lv_edge_t *e = &lv_edge[best];
        float t = (side_b(e, x, y) + WALK_BED_BAND_M) / (2.0f * WALK_BED_BAND_M);
        t = shz_saturatef(t);
        shz_sincos_t sc = shz_sincosf(t * SHZ_F_PI * 0.5f);
        ga = sc.cos; gb = sc.sin;
        ra = e->a; rb = e->b;
        o->ra = ra; o->rb = rb; o->t = t;
    }
    const int rr[2] = { ra, rb };
    const float gg[2] = { ga * ga, gb * gb };
    for (int k = 0; k < 2; ++k) {
        if (rr[k] < 0) continue;
        const al_bed_room_t *B = &al_bed_rooms[rr[k]];
        if (B->bed >= AL_BEDS) continue;
        p[B->bed] += gg[k];
        if (gg[k] > pmax[B->bed]) { pmax[B->bed] = gg[k]; o->flv[B->bed] = B->flv; }   /* cutoff of the louder side */
    }
    for (unsigned i = 0; i < AL_BEDS; ++i) {
        if (p[i] < P_FLOOR || base[i] == AL_BED_SILENT) { o->tl[i] = AL_BED_SILENT; continue; }
        float tl = (float)base[i] - TL_PER_LOG2 * shz_log2f(shz_fminf(p[i], 1.0f));
        o->tl[i] = tl >= 254.5f ? AL_BED_SILENT : (uint8_t)(tl + 0.5f);
    }
}

/* ------------------------------------------------------------------------------------------------
 * Outdoor beds
 * ---------------------------------------------------------------------------------------------- */

/* TL of power share p (0..1] added to base tl; AL_BED_SILENT under P_FLOOR or past TL 254. */
static uint8_t tl_of(float base_tl, float p) {
    if (p < P_FLOOR) {
        return AL_BED_SILENT;
    }
    float tl = base_tl - TL_PER_LOG2 * shz_log2f(shz_fminf(p, 1.0f));
    return tl >= 254.5f ? AL_BED_SILENT : (uint8_t)(tl + 0.5f);
}

/* Power share of the outdoor room at the listener: 1 inside it, 0 outside, and across the band
 * of an opening of it the band's equal-power share (the t of walk_bed_eval). */
static float share_inside(const walk_bed_t *o, int room) {
    if (o->rb >= 0 && (o->ra == al_out_room || o->rb == al_out_room)) {
        shz_sincos_t sc = shz_sincosf(o->t * SHZ_F_PI * 0.5f);
        return o->rb == al_out_room ? sc.sin * sc.sin : sc.cos * sc.cos;
    }
    return room == al_out_room ? 1.0f : 0.0f;
}

/* Cutoff of the outside bed after k doublings of distance past OUT_NEAR_M (plus one a further
 * opening): row 0 up to the first doubling, then one row a doubling, held past the last row. */
static int out_cur = -1;                 /* opening the outside beds came through last update */

/* Forgets the opening walk_out_eval chose last: the next call takes the nearest. No input, no
 * return. */
void walk_out_reset(void) {
    out_cur = -1;
}

static uint16_t out_flv(float k) {
    float row = shz_fmaxf(k - 1.0f, 0.0f);
    if (row >= (float)(AL_OUT_FLV_N - 1u)) {
        return al_out_flv[AL_OUT_FLV_N - 1u];
    }
    unsigned r = (unsigned)row;
    float f = shz_lerpf((float)al_out_flv[r], (float)al_out_flv[r + 1u], row - (float)r);
    return (uint16_t)(f + 0.5f);
}

/* Outdoor beds of listener (x, y) metres facing yaw radians in room (-1 = none), after
 * walk_bed_eval. Inside bed: the outdoor room's power share, centre. Outside bed: the rest, by
 * the area-source law over the path through the nearest reachable opening (OUT_NEAR_M, 3 dB a
 * doubling, OUT_TL_HOP a further opening), cutoff from al_out_flv, panned to the opening's
 * nearest point. Writes o->tl, o->flv, o->pan of the outdoor beds only; no table: no change. */
void walk_out_eval(float x, float y, float yaw, int room, walk_bed_t *o) {
    if (al_out_room < 0 || room < 0 || room >= (int)AL_ROOMS) {
        return;
    }
    if (al_out_edge_count != lv_edge_count) {
        return;
    }
    int best = -1;
    float best_d = 0.0f;
    for (int k = 0; k < lv_edge_count; ++k) {          /* the opening it comes through: */
        const lv_edge_t *e = &lv_edge[k];               /* shortest walk to the yard */
        if ((e->a != room && e->b != room) || !al_out_edge[k].reach) {
            continue;
        }
        float d = seg_dist(e, x, y) + al_out_edge[k].path_m;
        if (best < 0 || d < best_d) {
            best = k;
            best_d = d;
        }
    }
    if (best >= 0 && out_cur >= 0 && out_cur < lv_edge_count && out_cur != best) {
        const lv_edge_t *c = &lv_edge[out_cur];        /* keep the last opening unless */
        if ((c->a == room || c->b == room) && al_out_edge[out_cur].reach) {   /* clearly beaten */
            float dc = seg_dist(c, x, y) + al_out_edge[out_cur].path_m;
            if (dc <= best_d + OUT_HYST_M) {
                best = out_cur;
                best_d = dc;
            }
        }
    }
    out_cur = best;
    float in = share_inside(o, room);
    float out = 1.0f - in;
    float doublings = shz_log2f(shz_fmaxf(best_d, OUT_NEAR_M) / OUT_NEAR_M);
    unsigned hops = best >= 0 ? al_out_edge[best].hops : 0u;
    uint8_t pan = AL_BED_CENTRE;
    if (best >= 0) {
        float nx;
        float ny;
        seg_near(&lv_edge[best], x, y, &nx, &ny);
        pan = (uint8_t)al_pan_index(nx - x, ny - y, yaw);
        o->out_dx = nx - x;
        o->out_dy = ny - y;
    }
    for (unsigned s = 0; s < AL_OUT_SRC; ++s) {
        const al_out_src_t *S = &al_out_src[s];
        if (S->in_bed >= AL_BEDS || S->out_bed >= AL_BEDS) {
            continue;
        }
        o->tl[S->in_bed] = tl_of((float)S->tl, in);
        o->flv[S->in_bed] = AL_BED_OPEN;
        o->pan[S->in_bed] = AL_BED_CENTRE;
        if (best < 0) {
            o->tl[S->out_bed] = AL_BED_SILENT;
            continue;
        }
        float tl = (float)S->tl + TL_PER_LOG2 * doublings;          /* area source: 3 dB a */
        tl += OUT_TL_HOP * (float)hops;                                 /* doubling, 1 dB a hop */
        o->tl[S->out_bed] = tl_of(tl, out);
        o->flv[S->out_bed] = out_flv(doublings + (float)hops);
        o->pan[S->out_bed] = pan;
    }
}

/* Reverb mix from the weights: a room with no preset (the junction) hands its weight to its neighbours with one, equally. Weights summed per delay class;
 * the class stays while its share is at least 0.5 - WALK_REV_HYST, else the largest class wins (the hall door: swap past the middle, back past it the other way).
 * COEF = weighted mean over the class's rooms (13-bit signed words). Send: one IMXL step for the class (its highest), each room's lower step carried as
 * feed-voice TL (8 TL = 3 dB a step), weighted: continuous, no 3 dB jump when the heaviest room changes. Returns the class, -1 = no preset in reach (keep the reverb). */
static int s13(uint16_t v) { return (v & 0x1000u) ? (int)v - 0x2000 : (int)v; }

int walk_rev_mix(const walk_bed_t *o, int cur_cls, uint16_t coef[AL_DSP_STEPS], uint8_t *send, uint8_t *feed_tl) {
    float w[AL_ROOMS] = { 0 };
    for (unsigned k = 0; k < o->rev_n; ++k) {
        int r = o->rev_room[k];
        if (r < 0 || r >= (int)AL_ROOMS) continue;
        if (al_rooms[r].has) { w[r] += o->rev_w[k]; continue; }
        int nb[8], n = 0;
        for (int e = 0; e < lv_edge_count && n < 8; ++e) {
            int m = lv_edge[e].a == r ? lv_edge[e].b : lv_edge[e].b == r ? lv_edge[e].a : -1;
            if (m >= 0 && al_rooms[m].has) nb[n++] = m;
        }
        for (int i = 0; i < n; ++i) w[nb[i]] += o->rev_w[k] / (float)n;
    }
    float cw[3] = { 0 }, tot = 0.0f;
    for (unsigned r = 0; r < AL_ROOMS; ++r) if (w[r] > 0.0f) { cw[al_rooms[r].cls] += w[r]; tot += w[r]; }
    if (tot <= 0.0f) return -1;
    int cls = 0;
    for (int c = 1; c < 3; ++c) if (cw[c] > cw[cls]) cls = c;
    if (cur_cls >= 0 && cur_cls < 3 && cw[cur_cls] >= (0.5f - WALK_REV_HYST) * tot) cls = cur_cls;
    float sum = 0.0f, tlacc = 0.0f;
    uint8_t top = 0;
    for (unsigned r = 0; r < AL_ROOMS; ++r) if (al_rooms[r].has && al_rooms[r].cls == cls && al_rooms[r].send > top) top = al_rooms[r].send;
    float acc[AL_DSP_STEPS] = { 0 };
    for (unsigned r = 0; r < AL_ROOMS; ++r) {
        if (w[r] <= 0.0f || al_rooms[r].cls != cls) continue;
        sum += w[r];
        tlacc += w[r] * (float)(SEND_TL * (top - al_rooms[r].send));
        for (unsigned i = 0; i < AL_DSP_STEPS; ++i) acc[i] += w[r] * (float)s13(al_rooms[r].coef[i]);
    }
    *send = top;
    *feed_tl = (uint8_t)(tlacc / sum + 0.5f);
    for (unsigned i = 0; i < AL_DSP_STEPS; ++i) {
        float v = acc[i] / sum;
        coef[i] = (uint16_t)((int)(v < 0.0f ? v - 0.5f : v + 0.5f) & 0x1FFF);
    }
    return cls;
}
