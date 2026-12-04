/* game_wetwall.c: the wet wall over the yard's flood (see game_wetwall.h).
 *
 * Finds the walls the puddles' outlines run along, darkens and cools their vertex colours at
 * load, and gives the droplet pass its texture, texture places and colours. Pure maths on
 * SH4ZAM (the fade is sh4der_distfade.h's); no PVR, so it also builds on a PC.
 *
 * Use: see game_wetwall.h.
 */
#include "game_wetwall.h"
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_distfade.h"
#include "level_data.h"

#define GWW_UPRIGHT     0.1f              /* a face with |nz| under this is a wall */
#define GWW_ON_WALL     0.05f             /* outline corner this near a wall plane: on it, m */
#define GWW_TAPER_M     0.5f              /* wetness fades out this far past the span, m */
#define GWW_FOOT_M      1.0f              /* the foot darkening fades out by this height, m */
#define GWW_DARK_SCALE  0.72f             /* wet wall colour x this ... */
#define GWW_FOOT_SCALE  0.52f             /* ... and x this at the foot */
#define GWW_DARK_SHARE  0.12f             /* then this share of the way to the cool tint */
#define GWW_TINT_R      38.0f             /* the cool tint 0..255 */
#define GWW_TINT_G      50.0f
#define GWW_TINT_B      68.0f
#define GWW_LIFT        2.0f              /* droplet colour: lit wall x this (texel 0.5 = wall) */
#define GWW_DROP_R      0.86f             /* and x this cool tint */
#define GWW_DROP_G      0.93f
#define GWW_DROP_B      1.00f
#define GWW_BEADS       48                /* texture: beads a repeat */
#define GWW_RUNS        5                 /* runs a repeat */
#define GWW_SEED        0x2F6B1D35u

const gww_pins_t gww_pins = {
    0.8f,                                 /* wetness */
    0.0f,                                 /* scroll x, m/s */
    0.02f,                                /* scroll y, m/s, down */
    0.6f,                                 /* droplet scale, m */
    45.0f,                                /* fade distance, m */
    10.0f                                 /* fade range, m */
};

const gww_layer_fade_t gww_fade_overrides[] = {
    { GWW_LAYER_WET, 12.0f, 4.0f },
};
const int gww_fade_override_count =
    (int)(sizeof(gww_fade_overrides) / sizeof(gww_fade_overrides[0]));

static gww_face_t faces[GWW_MAX_FACES];
static int face_count = -1;
static int face_lo;                       /* lowest and highest wet lv_face index */
static int face_hi;
static sh4der_distfade_t fade;
static float u_off;                       /* scroll offsets, texture repeats 0..1 */
static float v_off;
static uint32_t last_ms;
static int have_ms;

/* 1 when outline corner (x, y) lies on the plane of face F. */
static int on_plane_(const lv_face_t *F, float x, float y) {
    return shz_fabsf(shz_fmaf(F->nx, x, shz_fmaf(F->ny, y, F->d))) < GWW_ON_WALL;
}

/* The span along the wall of face F (axis ax, ay) that puddle P's outline edges on its plane
 * cover: writes lo, hi; returns 0 when no edge lies on it. */
static int span_on_(const lv_face_t *F, const lv_puddle_t *P, float ax, float ay, float *lo,
                    float *hi) {
    int any = 0;
    for (int i = 0; i < P->n; ++i) {
        const float *a = P->xy[i];
        const float *b = P->xy[(i + 1) % P->n];
        if (!on_plane_(F, a[0], a[1]) || !on_plane_(F, b[0], b[1])) {
            continue;
        }
        const float sa = shz_fmaf(ax, a[0], ay * a[1]);
        const float sb = shz_fmaf(ax, b[0], ay * b[1]);
        const float l = shz_fminf(sa, sb);
        const float h = shz_fmaxf(sa, sb);
        *lo = any ? shz_fminf(*lo, l) : l;
        *hi = any ? shz_fmaxf(*hi, h) : h;
        any = 1;
    }
    return any;
}

/* Adds face fi of room R to the list when it is upright, not in it yet and meets puddle P's
 * span on its plane widened by the taper. */
static void try_face_(const lv_room_t *R, int fi, const lv_puddle_t *P) {
    const lv_face_t *F = &lv_face[fi];
    if (shz_fabsf(F->nz) >= GWW_UPRIGHT || face_count >= GWW_MAX_FACES
        || gww_face_of(fi) >= 0) {
        return;
    }
    const float inv = shz_inv_sqrtf(shz_fmaf(F->nx, F->nx, F->ny * F->ny));
    const float nx = F->nx * inv;
    const float ny = F->ny * inv;
    const float ax = -ny;
    const float ay = nx;
    float lo;
    float hi;
    if (!span_on_(F, P, ax, ay, &lo, &hi)) {
        return;
    }
    float fl = 1e9f;
    float fh = -1e9f;
    for (int k = 0; k < F->n; ++k) {
        const lv_vert_t *V = &lv_vert[R->v0 + F->v + k];
        const float s = shz_fmaf(ax, V->x, ay * V->y);
        fl = shz_fminf(fl, s);
        fh = shz_fmaxf(fh, s);
    }
    if (fh <= lo - GWW_TAPER_M || fl >= hi + GWW_TAPER_M) {
        return;
    }
    gww_face_t *w = &faces[face_count++];
    w->face = fi;
    w->v = R->v0 + F->v;
    w->n = F->n;
    w->nx = nx;
    w->ny = ny;
    w->ax = ax;
    w->ay = ay;
    w->lo = lo;
    w->hi = hi;
    face_lo = fi < face_lo ? fi : face_lo;
    face_hi = fi > face_hi ? fi : face_hi;
}

/* See game_wetwall.h. */
int gww_init(void) {
    if (face_count >= 0) {
        return face_count;
    }
    face_count = 0;
    face_lo = lv_face_count;
    face_hi = -1;
    for (int p = 0; p < lv_puddle_count; ++p) {
        const lv_puddle_t *P = &lv_puddle[p];
        if (P->room < 0 || P->room >= lv_room_count) {
            continue;
        }
        const lv_room_t *R = &lv_room[P->room];
        for (int fi = R->f0; fi < R->f0 + R->fn; ++fi) {
            try_face_(R, fi, P);
        }
    }
    return face_count;
}

/* See game_wetwall.h. */
const gww_face_t *gww_face(int i) {
    return &faces[i];
}

/* See game_wetwall.h. */
int gww_face_of(int fi) {
    if (fi < face_lo || fi > face_hi) {
        return -1;
    }
    for (int i = 0; i < face_count; ++i) {
        if (faces[i].face == fi) {
            return i;
        }
    }
    return -1;
}

/* See game_wetwall.h. */
float gww_weight(const gww_face_t *w, float a) {
    const float out = shz_fmaxf(w->lo - a, a - w->hi);
    return gww_pins.wetness * shz_saturatef(1.0f - out * (1.0f / GWW_TAPER_M));
}

/* One channel v 0..255 made wet: x scale, then GWW_DARK_SHARE of the way to tint, then only
 * strength 0..1 of the way from v to that. Returns 0..255. */
static float wet_(float v, float scale, float tint, float strength) {
    const float w = shz_lerpf(v * scale, tint, GWW_DARK_SHARE);
    return shz_clampf(shz_lerpf(v, w, strength), 0.0f, 255.0f);
}

/* See game_wetwall.h. */
uint32_t gww_wet_colour(uint32_t c, float z, float s) {
    const float foot = shz_saturatef(1.0f - z * (1.0f / GWW_FOOT_M));
    const float scale = shz_lerpf(GWW_DARK_SCALE, GWW_FOOT_SCALE, foot);
    const uint32_t r = (uint32_t)(wet_((float)((c >> 16) & 255u), scale, GWW_TINT_R, s) + 0.5f);
    const uint32_t g = (uint32_t)(wet_((float)((c >> 8) & 255u), scale, GWW_TINT_G, s) + 0.5f);
    const uint32_t b = (uint32_t)(wet_((float)(c & 255u), scale, GWW_TINT_B, s) + 0.5f);
    return (c & 0xFF000000u) | (r << 16) | (g << 8) | b;
}

/* See game_wetwall.h. */
void gww_darken(void) {
    gww_init();
    for (int i = 0; i < face_count; ++i) {
        const gww_face_t *w = &faces[i];
        for (int k = 0; k < w->n; ++k) {
            const lv_vert_t *V = &lv_vert[w->v + k];
            const float s = gww_weight(w, shz_fmaf(w->ax, V->x, w->ay * V->y));
            lv_col[w->v + k] = gww_wet_colour(lv_col[w->v + k], V->z, s);
        }
    }
}

/* The fraction of x, 0..1. */
static float frac_(float x) {
    return x - shz_floorf(x);
}

/* See game_wetwall.h. */
int gww_frame(const float eye[3], uint32_t now_ms) {
    float d;
    float f;
    const int ignored = gww_layer_fade_pick(gww_fade_overrides, gww_fade_override_count,
                                            GWW_LAYER_WET, gww_pins.fade_distance,
                                            gww_pins.fade_range, &d, &f);
    const float centre[3] = { eye[0], eye[2], eye[1] };      /* the fade's ground is its x, z */
    sh4der_distfade_make(&fade, centre, d, f);
    const float dt = have_ms ? (float)(now_ms - last_ms) * 0.001f : 0.0f;
    const float per = shz_divf(dt, gww_pins.droplet_scale);
    u_off = frac_(shz_fmaf(gww_pins.scroll_x, per, u_off));
    v_off = frac_(shz_fmaf(gww_pins.scroll_y, per, v_off));
    last_ms = now_ms;
    have_ms = 1;
    return ignored;
}

/* See game_wetwall.h. */
void gww_vert(const gww_face_t *w, const float p[3], const float rgb[3], float *u, float *v,
              uint32_t *argb) {
    const float a = shz_fmaf(w->ax, p[0], w->ay * p[1]);
    const float inv = shz_invf(gww_pins.droplet_scale);
    const float g[3] = { p[0], p[2], p[1] };
    const float k = gww_weight(w, a) * sh4der_distfade_k(&fade, g);
    const uint32_t al = (uint32_t)(shz_saturatef(k) * 255.0f + 0.5f);
    const uint32_t r = (uint32_t)(shz_fminf(255.0f, rgb[0] * (GWW_LIFT * GWW_DROP_R)) + 0.5f);
    const uint32_t gg = (uint32_t)(shz_fminf(255.0f, rgb[1] * (GWW_LIFT * GWW_DROP_G)) + 0.5f);
    const uint32_t b = (uint32_t)(shz_fminf(255.0f, rgb[2] * (GWW_LIFT * GWW_DROP_B)) + 0.5f);
    *u = shz_fmaf(a, inv, -u_off);
    *v = -shz_fmaf(p[2], inv, v_off);
    *argb = (al << 24) | (r << 16) | (gg << 8) | b;
}

/* See game_wetwall.h. */
int gww_layer_fade_pick(const gww_layer_fade_t *ov, int count, int layer, float shared_d,
                        float shared_f, float *d, float *f) {
    int ignored = 0;
    int seen[GWW_LAYER_COUNT] = { 0 };
    *d = shared_d >= 0.0f ? shared_d : 0.0f;
    *f = shared_f;
    for (int i = 0; ov && i < count; ++i) {
        const gww_layer_fade_t *e = &ov[i];
        if (i >= GWW_LAYER_FADE_MAX || e->layer < 0 || e->layer >= GWW_LAYER_COUNT
            || !(e->distance >= 0.0f) || seen[e->layer]) {
            ++ignored;
            continue;
        }
        seen[e->layer] = 1;
        if (e->layer == layer) {
            *d = e->distance;
            *f = e->feather;
        }
    }
    if (!(*f >= 0.0f)) {
        *f = 0.0f;
    }
    if (*f > *d) {
        *f = *d;
    }
    return ignored;
}

/* The twiddled index of texel (x, y): y's bits on the even bits, x's on the odd. */
static unsigned twiddle_(unsigned x, unsigned y) {
    unsigned t = 0;
    for (unsigned i = 0; i < 8u; ++i) {
        t |= ((y >> i) & 1u) << (2u * i);
        t |= ((x >> i) & 1u) << (2u * i + 1u);
    }
    return t;
}

/* The next number of the generator, 0..1. */
static float rnd_(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return (float)(*s >> 8) * (1.0f / 16777216.0f);
}

/* Lays texel (x, y) (wrapped) of a side-wide texture to grey level g and alpha a (0..1) when a is
 * above what is there. */
static void put_(uint16_t *out, int side, int x, int y, float g, float a) {
    const unsigned m = (unsigned)side - 1u;
    const unsigned i = twiddle_((unsigned)x & m, (unsigned)y & m);
    const uint16_t av = (uint16_t)(shz_saturatef(a) * 15.0f + 0.5f);
    if (av <= (out[i] >> 12)) {
        return;
    }
    const uint16_t gv = (uint16_t)(shz_saturatef(g) * 15.0f + 0.5f);
    out[i] = (uint16_t)((av << 12) | (gv << 8) | (gv << 4) | gv);
}

/* One bead of radius r (texture repeats) at (cx, cy): a dark rim, a mid body, a bright spot up
 * and to the left, a one-texel soft edge. */
static void bead_(uint16_t *out, int side, float cx, float cy, float r) {
    const float s = (float)side;
    const float rp = shz_fmaxf(r * s, 0.6f);
    const int x0 = (int)shz_floorf(cx * s - rp - 1.0f);
    const int y0 = (int)shz_floorf(cy * s - rp - 1.0f);
    const int n = (int)(2.0f * rp + 3.0f);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const float dx = (float)(x0 + i) + 0.5f - cx * s;
            const float dy = (float)(y0 + j) + 0.5f - cy * s;
            const float d = shz_sqrtf(shz_fmaf(dx, dx, dy * dy));
            const float edge = shz_saturatef(rp + 0.5f - d);
            if (edge <= 0.0f) {
                continue;
            }
            const float t = shz_divf(d, rp);
            const float hx = dx + 0.35f * rp;
            const float hy = dy + 0.35f * rp;
            const float h = shz_saturatef(1.0f - shz_divf(shz_sqrtf(shz_fmaf(hx, hx, hy * hy)),
                                                           0.35f * rp + 0.5f));
            const float g = shz_lerpf(shz_lerpf(0.58f, 0.22f, t * t), 1.0f, h);
            put_(out, side, x0 + i, y0 + j, g, edge * shz_lerpf(0.62f, 0.95f, h));
        }
    }
}

/* One run from (cx, top) down len (texture repeats): a thin dark trail, clearer toward its top,
 * with a bead at its foot. */
static void run_(uint16_t *out, int side, float cx, float top, float len) {
    const float s = (float)side;
    const int x = (int)shz_floorf(cx * s);
    const int y0 = (int)shz_floorf(top * s);
    const int n = (int)(len * s);
    for (int j = 0; j < n; ++j) {
        const float t = shz_divf((float)j, (float)n);
        put_(out, side, x, y0 + j, 0.2f, 0.5f * t);
    }
    bead_(out, side, cx + 0.5f / s, top + len, 0.014f);
}

/* See game_wetwall.h. */
void gww_make_texture(uint16_t *out, int side) {
    static const float size[3] = { 0.008f, 0.013f, 0.020f };
    uint32_t seed = GWW_SEED;
    for (int i = 0; i < side * side; ++i) {
        out[i] = 0;
    }
    for (int i = 0; i < GWW_RUNS; ++i) {
        const float cx = rnd_(&seed);
        const float top = rnd_(&seed);
        run_(out, side, cx, top, shz_lerpf(0.15f, 0.35f, rnd_(&seed)));
    }
    for (int i = 0; i < GWW_BEADS; ++i) {
        const float cx = rnd_(&seed);
        const float cy = rnd_(&seed);
        const float pick = rnd_(&seed);
        bead_(out, side, cx, cy, size[pick < 0.6f ? 0 : pick < 0.9f ? 1 : 2]);
    }
}
