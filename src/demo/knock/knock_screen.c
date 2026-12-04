/* knock_screen.c: the Knock demo's screen (see knock_screen.h).
 *
 * Draws the ticks, the S bar and the door sliver from the cue table and the script clock, the
 * DIAG overlay and the spike screens, in one translucent list. Soft shapes are a 4 x 4 vertex
 * grid: outer ring alpha 0, inner ring alpha A, Gouraud falloff. Layout, colours and formulas
 * come from the screen mock. Maths: SH4ZAM, and KOSMOS Maths ksma_expf for the knock decays.
 * The frame is a function of (cue table, script clock, pad flags) only.
 *
 * Use: see knock_screen.h.
 */
#include <kos.h>
#include <dc/pvr.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sh4zam/shz_sh4zam.h>
#include <kosmaths/ksma_exp.h>
#include "knock_screen.h"

typedef struct {
    float r;
    float g;
    float b;
} rgb_t;

static const rgb_t BG        = {   8.0f,   8.0f,   8.0f };   /* clear colour */
static const rgb_t IDLE      = {  34.0f,  37.0f,  50.0f };   /* notch N1 */
static const rgb_t LIT_CORE  = { 205.0f, 220.0f, 255.0f };
static const rgb_t LIT_GLOW  = { 110.0f, 130.0f, 190.0f };
static const rgb_t DOOR_CORE = { 255.0f, 200.0f, 140.0f };
static const rgb_t DOOR_GLOW = { 225.0f, 165.0f, 110.0f };
static const rgb_t DIAG_LIT  = { 110.0f, 140.0f, 200.0f };
static const rgb_t DIAG_OOP  = { 150.0f, 120.0f, 200.0f };
static const rgb_t DIAG_TRK  = {  20.0f,  22.0f,  30.0f };
static const rgb_t LABEL     = { 150.0f, 160.0f, 180.0f };

#define TICK_Y0 210.0f
#define TICK_Y1 258.0f
#define S_CX    320.0f
#define S_Y0    316.0f
#define S_Y1    328.0f
#define S_K     0.7381f      /* the S bar peak drop, from the mock */
#define TAU_MS  300.0f       /* knock light decay, exponential time constant */
#define F_LO    250.0f
#define F_HI    16000.0f
#define CH_MAX  255.0f       /* colour channel and alpha full scale */
#define AGE_MAX_MS   3000u   /* knocks older than this add nothing (exp(-10)) */
#define SNAP_FROM    0.4f    /* fade level from which colours snap to the 565 grid */
#define SPIKE_FADE_MS 300.0f /* spike word fade-in */
#define W_SCALE      1000.0f /* ks_diag_t weights are x 1000 */
#define SCREEN_W     640.0f
#define FNV_BASIS    2166136261u
#define FNV_PRIME    16777619u
static const float TICK_X[3] = { 96.0f, 320.0f, 544.0f };       /* L, C, R */

/* ---- state ---- */
static const ks_cue_t *cues;
static unsigned ncues;
static float (*gains)[4];                /* per cue: L, C, R, S, scaled by the cue level */
static float log2_lo;
static float log2_hi;
static pvr_ptr_t atlas;
static pvr_poly_hdr_t hdr_col;
static pvr_poly_hdr_t hdr_txt;
static float zc;
static size_t vram_boot;
static int first_frame_done;
static ks_state_t state = KS_WAITING;
static uint32_t t_run;                   /* wall ms of the A press */
static uint32_t t_quit;                  /* wall ms of the START press */
static uint32_t last_now;                /* script time of the last frame before the quit; frozen
                                            while quitting, so the door does not ramp in the fade */
static int ran;                          /* the A press happened: side ticks and S bar fade in */
#define FADE_IN_MS  500.0f
#define FADE_OUT_MS 1000.0f
#ifdef KS_HASH
static uint32_t fnv;
#endif

/* ---- submit ---- */

/* Submits n bytes at p to the open list (and hashes them in a KS_HASH build). */
static void emit(const void *p, size_t n) {
#ifdef KS_HASH
    const uint8_t *b = (const uint8_t *)p;
    for (size_t i = 0; i < n; ++i) {
        fnv = (fnv ^ b[i]) * FNV_PRIME;
    }
#endif
    pvr_prim(p, n);
}

/* ARGB word of colour c (channels 0..255) at alpha a (0..1), both clamped and rounded. */
static uint32_t pack(rgb_t c, float a) {
    a = shz_clampf(a, 0.0f, 1.0f);
    uint32_t A = (uint32_t)(a * CH_MAX + 0.5f);
    uint32_t R = (uint32_t)(shz_clampf(c.r, 0.0f, CH_MAX) + 0.5f);
    uint32_t G = (uint32_t)(shz_clampf(c.g, 0.0f, CH_MAX) + 0.5f);
    uint32_t B = (uint32_t)(shz_clampf(c.b, 0.0f, CH_MAX) + 0.5f);
    return (A << 24) | (R << 16) | (G << 8) | B;
}

/* Submits one vertex at screen (x, y) pixels, depth zc, colour argb, texture (u, v); eol ends
 * the strip. */
static void vtx(float x, float y, uint32_t argb, int eol, float u, float v) {
    pvr_vertex_t p;
    memset(&p, 0, sizeof(p));
    p.flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    p.x = x;
    p.y = y;
    p.z = zc;
    p.u = u;
    p.v = v;
    p.argb = argb;
    emit(&p, sizeof(p));
}

/* Later shapes sit closer (larger z), so the draw order holds with or without autosort. */
static void next_z(void) {
    zc += 0.01f;
}

/* One opaque-coloured quad x0..x1, y0..y1 pixels in colour c. */
static void solid(float x0, float x1, float y0, float y1, rgb_t c) {
    uint32_t col = pack(c, 1.0f);
    next_z();
    emit(&hdr_col, sizeof(hdr_col));
    vtx(x0, y0, col, 0, 0, 0);
    vtx(x1, y0, col, 0, 0, 0);
    vtx(x0, y1, col, 0, 0, 0);
    vtx(x1, y1, col, 1, 0, 0);
}

/* 4 x 4 grid: columns xs[], rows ys[] pixels; inner 2 x 2 vertices colour c at alpha A, the
 * outer ring alpha 0. Three strips of 8 vertices; nothing under one alpha step. */
static void soft(const float xs[4], const float ys[4], rgb_t c, float A) {
    if (A < 1.0f / CH_MAX) {
        return;
    }
    uint32_t in = pack(c, A);
    uint32_t out = pack(c, 0.0f);
    next_z();
    for (int r = 0; r < 3; ++r) {
        emit(&hdr_col, sizeof(hdr_col));
        for (int k = 0; k < 4; ++k) {
            int inner_col = (k == 1 || k == 2);
            vtx(xs[k], ys[r], (inner_col && (r == 1 || r == 2)) ? in : out, 0, 0, 0);
            vtx(xs[k], ys[r + 1], (inner_col && (r + 1 == 1 || r + 1 == 2)) ? in : out, k == 3,
                0, 0);
        }
    }
}

/* ---- colour: the 565 grid ---- */

/* Channel v (0..255) on the nearest 5-bit level, expanded back to 0..255. */
static float snap5(float v) {
    int n = (int)(v / CH_MAX * 31.0f + 0.5f);
    if (n > 31) {
        n = 31;
    }
    return (float)((n << 3) | (n >> 2));
}

/* Channel v (0..255) on the nearest even 6-bit level, expanded back to 0..255. */
static float snap6(float v) {
    int n = 2 * (int)(v / CH_MAX * 63.0f / 2.0f + 0.5f);
    if (n > 62) {
        n = 62;
    }
    return (float)((n << 2) | (n >> 4));
}

/* Nearest 565-exact colour: R and B on the 5-bit grid, G on every second 6-bit level, so the
 * three channels step together. */
static rgb_t snap(rgb_t c) {
    rgb_t o = { snap5(c.r), snap6(c.g), snap5(c.b) };
    return o;
}

/* Colour a to b at t (0..1). */
static rgb_t mix(rgb_t a, rgb_t b, float t) {
    rgb_t o = { shz_lerpf(a.r, b.r, t), shz_lerpf(a.g, b.g, t), shz_lerpf(a.b, b.b, t) };
    return o;
}

/* ---- script ---- */

/* Constant-power gains g (L, C, R, S) of a knock at az10 tenths of a degree and level lvl
 * (0..1), as the mock's 1b and 1c: centre to side over 0..30 degrees, side to behind over
 * 30..180 degrees. */
static void knock_gains(int az10, float lvl, float g[4]) {
    int az = az10;
    float a = (float)(az < 0 ? -az : az) * 0.1f;
    int side = az < 0 ? 0 : 2;
    g[0] = g[1] = g[2] = g[3] = 0.0f;
    if (a > 180.0f) {
        a = 180.0f;
    }
    if (a <= 30.0f) {
        shz_sincos_t sc = shz_sincosf_deg(a / 30.0f * 90.0f);
        g[1] = sc.cos;
        g[side] = sc.sin;
    } else {
        shz_sincos_t sc = shz_sincosf_deg((a - 30.0f) / 150.0f * 90.0f);
        g[side] = sc.cos;
        g[3] = sc.sin;
    }
    for (int i = 0; i < 4; ++i) {
        g[i] = g[i] > 1e-4f ? shz_clampf(g[i], 0.0f, 1.0f) * lvl : 0.0f;
    }
}

/* Strength s of each tick and the S bar at script ms now: sum of gain x exp(-age / TAU_MS),
 * capped at 1. */
static void strengths(uint32_t now, float s[4]) {
    s[0] = s[1] = s[2] = s[3] = 0.0f;
    for (unsigned i = 0; i < ncues && cues[i].t_ms <= now; ++i) {
        if (cues[i].kind != KS_KNOCK) {
            continue;
        }
        uint32_t age = now - cues[i].t_ms;
        if (age > AGE_MAX_MS) {
            continue;
        }
        float f = ksma_expf(-(float)age / TAU_MS);
        for (int k = 0; k < 4; ++k) {
            s[k] += gains[i][k] * f;
        }
    }
    for (int k = 0; k < 4; ++k) {
        s[k] = shz_clampf(s[k], 0.0f, 1.0f);
    }
}

/* Brightness (0..1) of the ticks and the S bar at script ms now, from the KS_FADE cues. */
static float pure_level(uint32_t now) {
    float L = 1.0f;
    for (unsigned i = 0; i < ncues && cues[i].t_ms <= now; ++i) {
        if (cues[i].kind != KS_FADE) {
            continue;
        }
        float tgt = (float)cues[i].a / CH_MAX;
        if (cues[i].dur_ms == 0 || now >= cues[i].t_ms + cues[i].dur_ms) {
            L = tgt;
        } else {
            L = shz_lerpf(L, tgt, (float)(now - cues[i].t_ms) / (float)cues[i].dur_ms);
        }
    }
    return L;
}

/* log2 of x through one out-of-line call, so the endpoints and every cue take the same runtime
 * path (a compile-time folded shz_log2f differs from the runtime one). */
static __attribute__((noinline)) float log2_rt(float x) {
    return shz_log2f(x);
}

/* Door position of cutoff hz: 0 at 250 Hz, 1 at 16 kHz, log2; the differences cancel the
 * offset of shz_log2f. */
static float door_pos(int hz) {
    float h = shz_clampf((float)hz, F_LO, F_HI);
    return shz_clampf((log2_rt(h) - log2_lo) / (log2_hi - log2_lo), 0.0f, 1.0f);
}

/* Open position *u of the door at script ms tm. Returns 1, or 0 when no KS_DOOR cue has
 * started (then *u is untouched). */
static int door_state(uint32_t tm, float *u) {
    const ks_cue_t *d = NULL;
    for (unsigned i = 0; i < ncues && cues[i].t_ms <= tm; ++i) {
        if (cues[i].kind == KS_DOOR) {
            d = &cues[i];
        }
    }
    if (!d) {
        return 0;
    }
    float k = (d->dur_ms == 0 || tm >= d->t_ms + d->dur_ms)
            ? 1.0f
            : (float)(tm - d->t_ms) / (float)d->dur_ms;
    *u = shz_lerpf(door_pos(d->a), door_pos(d->b), k);
    return 1;
}

/* ---- PURE: ticks and S bar ---- */

/* Ticks and S bar at script ms now. Lt[i]: brightness of tick i, LS: of the S bar (0 = not
 * drawn, 1 = full), each with the same fade rules: lerp to BG, snap to the 565 grid from
 * SNAP_FROM, glow weight L^3 x smoothstep(L, 0.6, 1). */
static void draw_pure(uint32_t now, const float Lt[3], float LS) {
    float s[4];
    strengths(now, s);
    for (int i = 0; i < 3; ++i) {
        float L = Lt[i];
        if (L <= 0.0f) {
            continue;
        }
        float gf = shz_powif(L, 3) * shz_smoothstepf(L, 0.6f, 1.0f);     /* glow weight */
        float x = TICK_X[i];
        float sv = s[i];
        float xs[4] = { x - 24.0f, x - 2.0f, x + 2.0f, x + 24.0f };
        float ys[4] = { 198.0f, TICK_Y0, TICK_Y1, 270.0f };
        soft(xs, ys, LIT_GLOW, 0.55f * sv * shz_smoothstepf(sv, 0.3f, 1.0f) * gf);
        rgb_t col = mix(IDLE, LIT_CORE, sv);
        int do_snap;
        if (L < 1.0f) {
            col = mix(BG, col, L);
            do_snap = (L >= SNAP_FROM);
        } else {
            do_snap = (sv <= 0.001f || sv >= SNAP_FROM);
            if (sv <= 0.001f) {
                col = IDLE;
            }
        }
        solid(x - 2.0f, x + 2.0f, TICK_Y0, TICK_Y1, do_snap ? snap(col) : col);
    }
    float L = LS;
    if (L <= 0.0f) {
        return;
    }
    float gf = shz_powif(L, 3) * shz_smoothstepf(L, 0.6f, 1.0f);
    float sS = s[3];
    rgb_t raw = mix(BG, IDLE, 0.9f);
    rgb_t idle = (L < 1.0f) ? mix(BG, raw, L) : raw;
    float xi[4] = { S_CX - 170.0f, S_CX - 100.0f, S_CX + 100.0f, S_CX + 170.0f };
    float yi[4] = { S_Y0 - 22.0f, S_Y0, S_Y1, S_Y1 + 22.0f };
    soft(xi, yi, (L >= SNAP_FROM) ? snap(idle) : idle, 1.0f - sS);
    float xg[4] = { S_CX - 200.0f, S_CX - 90.0f, S_CX + 90.0f, S_CX + 200.0f };
    float yg[4] = { S_Y0 - 34.0f, S_Y0, S_Y1, S_Y1 + 34.0f };
    soft(xg, yg, LIT_GLOW, 0.6f * S_K * sS * shz_smoothstepf(sS, 0.3f, 1.0f) * gf);
    float xc[4] = { S_CX - 140.0f, S_CX - 80.0f, S_CX + 80.0f, S_CX + 140.0f };
    float yc[4] = { S_Y0 + 2.0f - 14.0f, S_Y0 + 2.0f, S_Y1 - 2.0f, S_Y1 - 2.0f + 14.0f };
    soft(xc, yc, LIT_CORE, 0.7f * S_K * sS * L);
}

/* ---- door sliver ---- */

/* Half width, pixels, of the sliver's core at open position t (0..1) and fade level L; under
 * SNAP_FROM it eases to 3 px at L = 0.15 (0.61 = 0.35 + 0.65 x 0.4). */
static float core_hw(float t, float L) {
    float full = 1.5f + 8.5f * t;
    if (L >= SNAP_FROM) {
        return full * (0.35f + 0.65f * L);
    }
    return 1.5f + (full * 0.61f - 1.5f) * shz_clampf(L - 0.15f, 0.0f, 1.0f) / 0.25f;
}

/* Door sliver at open position t (0..1) and fade level L: glow, then core. */
static void draw_door(float t, float L) {
    float chw = core_hw(t, L);
    float ghw = 6.0f + 84.0f * t;
    float ga = (0.5f + 0.25f * t) * shz_powif(L, 3) * shz_smoothstepf(L, 0.6f, 1.0f);
    float xg[4] = { S_CX - chw - ghw, S_CX - chw, S_CX + chw, S_CX + chw + ghw };
    float yg[4] = { 40.0f, 170.0f, 310.0f, 440.0f };
    soft(xg, yg, DOOR_GLOW, ga);
    rgb_t col = mix(BG, DOOR_CORE, L);
    if (L >= 1.0f) {
        col = DOOR_CORE;
    } else if (L >= SNAP_FROM) {
        col = snap(col);
    }
    float xc[4] = { S_CX - chw - 1.0f, S_CX - chw, S_CX + chw, S_CX + chw + 1.0f };
    float yc[4] = { 60.0f, 130.0f, 350.0f, 420.0f };
    soft(xc, yc, col, 1.0f);
}

/* ---- DIAG: font atlas, 5 x 7 glyphs in 8 x 8 cells, 64 x 64 PAL4 ---- */
static const char GLYPH_CHARS[] = " -?CDEFLNORtHAISTMGVU0123456789BKP=";
static const char *const GLYPH_ROWS[][7] = {
    { ".....", ".....", ".....", ".....", ".....", ".....", "....." },   /* space */
    { ".....", ".....", ".....", "#####", ".....", ".....", "....." },   /* - */
    { ".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.." },   /* ? */
    { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." },   /* C */
    { "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####." },   /* D */
    { "#####", "#....", "#....", "####.", "#....", "#....", "#####" },   /* E */
    { "#####", "#....", "#....", "####.", "#....", "#....", "#...." },   /* F */
    { "#....", "#....", "#....", "#....", "#....", "#....", "#####" },   /* L */
    { "#...#", "##..#", "##..#", "#.#.#", "#..##", "#..##", "#...#" },   /* N */
    { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." },   /* O */
    { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" },   /* R */
    { ".#...", ".#...", "####.", ".#...", ".#...", ".#..#", "..##." },   /* t */
    { "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" },   /* H */
    { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" },   /* A */
    { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####" },   /* I */
    { ".####", "#....", "#....", ".###.", "....#", "....#", "####." },   /* S */
    { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." },   /* T */
    { "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#" },   /* M */
    { ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###." },   /* G */
    { "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.." },   /* V */
    { "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." },   /* U */
    { ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###." },   /* 0 */
    { "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###." },   /* 1 */
    { ".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####" },   /* 2 */
    { "####.", "....#", "....#", ".###.", "....#", "....#", "####." },   /* 3 */
    { "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#." },   /* 4 */
    { "#####", "#....", "####.", "....#", "....#", "#...#", ".###." },   /* 5 */
    { ".###.", "#....", "#....", "####.", "#...#", "#...#", ".###." },   /* 6 */
    { "#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..." },   /* 7 */
    { ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###." },   /* 8 */
    { ".###.", "#...#", "#...#", ".####", "....#", "....#", ".###." },   /* 9 */
    { "####.", "#...#", "#...#", "####.", "#...#", "#...#", "####." },   /* B */
    { "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#" },   /* K */
    { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." },   /* P */
    { ".....", ".....", "#####", ".....", "#####", ".....", "....." },   /* = */
};

/* Builds the glyph atlas on the stack, uploads it to VRAM (atlas), sets palette bank 1 and
 * compiles hdr_txt. Returns 0, or -1 when VRAM is short. */
static int build_atlas(void) {
    uint8_t px[64 * 64 / 2];                                    /* staging, gone after upload */
    memset(px, 0, sizeof(px));
    for (unsigned g = 0; g < sizeof(GLYPH_CHARS) - 1; ++g) {
        unsigned ox = (g % 8) * 8 + 1;
        unsigned oy = (g / 8) * 8;
        for (unsigned r = 0; r < 7; ++r) {
            for (unsigned c = 0; c < 5; ++c) {
                if (GLYPH_ROWS[g][r][c] == '#') {
                    unsigned x = ox + c;
                    unsigned y = oy + r;
                    px[(x + y * 64) >> 1] |= (x & 1) ? 0x10 : 0x01;   /* even pixel: low nibble */
                }
            }
        }
    }
    atlas = pvr_mem_malloc(sizeof(px));
    if (!atlas) {
        return -1;
    }
    pvr_txr_load_ex(px, atlas, 64, 64, PVR_TXRLOAD_4BPP);
    pvr_set_pal_format(PVR_PAL_ARGB4444);
    pvr_set_pal_entry(16, 0x0000);          /* bank 1: index 0 clear, index 1 white; tinted */
    pvr_set_pal_entry(17, 0xFFFF);
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(1), 64, 64,
                     atlas, PVR_FILTER_NONE);
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_txt, &cxt);
    return 0;
}

/* String s at (x, y) pixels, glyph cells 8 x scale pixels, colour c; unknown characters and
 * spaces leave a gap. */
static void text(float x, float y, int scale, const char *s, rgb_t c) {
    uint32_t col = pack(c, 1.0f);
    float cell = 8.0f * (float)scale;
    for (; *s; ++s, x += cell) {
        const char *p = strchr(GLYPH_CHARS, *s);
        if (!p || *s == ' ') {
            continue;
        }
        unsigned g = (unsigned)(p - GLYPH_CHARS);
        float u0 = (float)(g % 8) / 8.0f;
        float v0 = (float)(g / 8) / 8.0f;
        float u1 = u0 + 1.0f / 8.0f;
        float v1 = v0 + 1.0f / 8.0f;
        next_z();
        emit(&hdr_txt, sizeof(hdr_txt));
        vtx(x, y, col, 0, u0, v0);
        vtx(x + cell, y, col, 0, u1, v0);
        vtx(x, y + cell, col, 0, u0, v1);
        vtx(x + cell, y + cell, col, 1, u1, v1);
    }
}

/* DIAG overlay of d at script ms now_ms: meters and toggle labels unless blind, and the encoder
 * label. */
static void draw_diag(const ks_diag_t *d, uint32_t now_ms) {
    int meters = !d->blind;
    if (meters) {
        static const float MX[3] = { 28.0f, 50.0f, 72.0f };
        int have = 0;
        uint32_t tk = 0;
        for (unsigned i = 0; i < ncues && cues[i].t_ms <= now_ms; ++i) {
            if (cues[i].kind == KS_KNOCK) {
                tk = cues[i].t_ms;
                have = 1;
            }
        }
        float dec = have ? ksma_expf(-(float)(now_ms - tk) / TAU_MS) : 0.0f;
        float lt = shz_clampf(shz_fabsf((float)d->lt_w) / W_SCALE * dec, 0.0f, 1.0f);
        float rt = shz_clampf(shz_fabsf((float)d->rt_w) / W_SCALE * dec, 0.0f, 1.0f);
        float v[3] = { lt, rt, shz_fabsf(lt - rt) * 0.5f };
        for (int i = 0; i < 3; ++i) {
            solid(MX[i] - 7.0f, MX[i] + 7.0f, 300.0f, 440.0f, DIAG_TRK);
            float h = 140.0f * shz_clampf(v[i], 0.0f, 1.0f);
            if (h >= 0.5f) {
                solid(MX[i] - 7.0f, MX[i] + 7.0f, 440.0f - h, 440.0f, i == 2 ? DIAG_OOP : DIAG_LIT);
            }
        }
        text(20.0f, 448.0f, 1, "Lt", LABEL);
        text(42.0f, 448.0f, 1, "Rt", LABEL);
        text(62.0f, 448.0f, 1, "L-R", LABEL);
    }
    text(36.0f, 30.0f, 2,
         d->blind ? "ENCODER ?" : (d->encoder_id == 0 ? "ENCODER ON" : "ENCODER OFF"), LABEL);
    if (meters) {                           /* the engine's split toggles: only while set */
        if (d->chain_off) {
            text(36.0f, 52.0f, 2, "CHAIN OFF", LABEL);
        }
        if (d->fades_off) {
            text(36.0f, 74.0f, 2, "FADES OFF", LABEL);
        }
    }
}

/* ---- spike mode: the engine's self-timed blocks; hides every other screen ---- */
static const rgb_t SPIKE_COL = { 170.0f, 180.0f, 200.0f };
static uint8_t spike_seen;
static uint32_t spike_t0;

/* Spike screen of d at fade level f (0..1): the gate lines, a block word, or on END the word
 * and the result rows. Nothing moves; only the fade in. */
static void draw_spike(const ks_diag_t *d, float f) {
    static const char *const WORD[6] = { "", "TIMING", "LEVEL", "CUTOFF", "ROOMS", "END" };
    static const char *const UNIT[3] = { "NS", "US", "MS" };
    rgb_t c = mix(BG, SPIKE_COL, f);
    if (d->spike == KS_SPIKE_GATE) {        /* the gate before the calibration blocks */
        static const char *const L[3] = { "CALIBRATION BLOCKS", "A = RUN   B = SKIP", "SOFT 47 S" };
        static const int SC[3] = { 3, 2, 2 };
        static const float Y[3] = { 180.0f, 252.0f, 300.0f };
        for (int i = 0; i < 3; ++i) {
            rgb_t ci = i == 2 ? mix(BG, SPIKE_COL, f * 0.6f) : c;       /* duration line dimmer */
            float lw = 8.0f * (float)SC[i] * (float)strlen(L[i]);
            text((SCREEN_W - lw) * 0.5f, Y[i], SC[i], L[i], ci);
        }
        return;
    }
    const char *w = WORD[d->spike > 5 ? 0 : d->spike];
    float wx = (SCREEN_W - 32.0f * (float)strlen(w)) * 0.5f;
    text(wx, d->spike == 5 ? 50.0f : 224.0f, 4, w, c);
    if (d->spike != 5) {
        return;
    }
    for (int i = 0; i < KS_SPIKE_RES; ++i) {
        char buf[12];
        int n = 0;
        int32_t v = d->spike_num[i];
        uint32_t u = v < 0 ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
        char tmp[11];
        int k = 0;
        do {
            tmp[k++] = (char)('0' + u % 10u);
            u /= 10u;
        } while (u && k < 10);
        if (v < 0) {
            buf[n++] = '-';
        }
        while (k) {
            buf[n++] = tmp[--k];
        }
        buf[n] = 0;
        float y = 130.0f + 40.0f * (float)i;
        text(150.0f, y, 3, buf, c);
        text(150.0f + 24.0f * 11.0f + 24.0f, y, 3,
             UNIT[d->spike_unit[i] > 2 ? 0 : d->spike_unit[i]], c);
    }
}

/* ---- public ---- */

/* See knock_screen.h: keeps table, computes each knock's gains, compiles the headers, builds the
 * atlas. Returns 0, or -1 (bad arguments, no RAM, no VRAM). */
int ks_screen_init(const ks_cue_t *table, unsigned n) {
    if (!table || n > KS_MAX_CUES) {
        return -1;
    }
    cues = table;
    ncues = n;
    gains = malloc((n ? n : 1u) * sizeof *gains);
    if (!gains) {
        return -1;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (cues[i].kind == KS_KNOCK) {
            knock_gains(cues[i].a, (float)cues[i].level / CH_MAX, gains[i]);
        }
    }
    log2_lo = log2_rt(F_LO);
    log2_hi = log2_rt(F_HI);
    pvr_set_bg_color(BG.r / CH_MAX, BG.g / CH_MAX, BG.b / CH_MAX);
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_col, &cxt);
    if (build_atlas() < 0) {
        free(gains);
        gains = NULL;
        return -1;
    }
    vram_boot = pvr_mem_available();
    first_frame_done = 0;
    state = KS_WAITING;
    ran = 0;
    t_run = t_quit = 0;
    last_now = 0;
    printf("KS: VRAM free %lu bytes at boot\n", (unsigned long)vram_boot);
    return 0;
}

/* See knock_screen.h. Main thread only, so the state is plain statics. QUITTING is final until
 * the next ks_screen_init; WAITING puts back the centre tick alone. */
void ks_screen_state(ks_state_t st, uint32_t wall_ms) {
    if (st == state || state == KS_QUITTING) {
        return;
    }
    if (st == KS_RUNNING && state == KS_WAITING) {
        ran = 1;
        t_run = wall_ms;
    }
    if (st == KS_QUITTING) {
        t_quit = wall_ms;
    }
    if (st == KS_WAITING) {
        ran = 0;
    }
    state = st;
}

/* See knock_screen.h. WAITING: the centre tick alone. After A: side ticks and S bar fade in over
 * FADE_IN_MS. QUITTING: all fades to black over FADE_OUT_MS with the script clock frozen. Only
 * the DIAG overlay reads encoder state. */
void ks_screen_frame(uint32_t now_ms, uint32_t wall_ms, const ks_diag_t *diag) {
#ifdef KS_HASH
    fnv = FNV_BASIS;
#endif
    zc = 1.0f;
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);       /* nothing opaque: the lists still close in order */
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);

    if (diag && diag->spike) {              /* spike mode hides every other screen */
        if (diag->spike != spike_seen) {
            spike_seen = diag->spike;
            spike_t0 = wall_ms;
        }
        draw_spike(diag, shz_clampf((float)(wall_ms - spike_t0) / SPIKE_FADE_MS, 0.0f, 1.0f));
    } else {
        spike_seen = 0;
        if (state == KS_QUITTING) {
            now_ms = last_now;
        } else {
            last_now = now_ms;
        }
        float fin = !ran ? 0.0f : shz_clampf((float)(wall_ms - t_run) / FADE_IN_MS, 0.0f, 1.0f);
        float lq = (state == KS_QUITTING)
                 ? shz_clampf(1.0f - (float)(wall_ms - t_quit) / FADE_OUT_MS, 0.0f, 1.0f)
                 : 1.0f;
        float Lsc = pure_level(now_ms) * lq;
        float Lt[3] = { Lsc * fin, Lsc, Lsc * fin };
        draw_pure(now_ms, Lt, Lsc * fin);

        float u;
        float dl = 1.0f;
        int door_on = door_state(now_ms, &u);
        for (unsigned i = 0; i < ncues && cues[i].t_ms <= now_ms; ++i) {
            if (cues[i].kind != KS_END) {
                continue;
            }
            door_state(cues[i].t_ms, &u);                       /* frozen at the fade-out start */
            dl = cues[i].dur_ms == 0
               ? 0.0f
               : 1.0f - (float)(now_ms - cues[i].t_ms) / (float)cues[i].dur_ms;
            dl = shz_clampf(dl, 0.0f, 1.0f);
            break;
        }
        dl *= lq;
        if (door_on && dl > 0.0f) {
            draw_door(u, dl);
        }

        if (diag && diag->diag) {
            draw_diag(diag, now_ms);
        }
    }

    pvr_list_finish();
    pvr_scene_finish();
    if (!first_frame_done) {
        size_t now_free = pvr_mem_available();
        printf("KS: VRAM free %lu bytes after the first translucent frame, boot value %lu, %s\n",
               (unsigned long)now_free, (unsigned long)vram_boot,
               now_free == vram_boot ? "equal" : "DIFFERENT");
        first_frame_done = 1;
    }
}

/* See knock_screen.h. */
void ks_screen_shutdown(void) {
    if (atlas) {
        pvr_mem_free(atlas);
        atlas = 0;
    }
    free(gains);
    gains = NULL;
}

#ifdef KS_HASH
/* See knock_screen.h. */
uint32_t ks_screen_last_hash(void) {
    return fnv;
}
#endif
