/* game_flick.c: the flickering corridor lamp (see game_flick.h).
 *
 * The step of a listed vertex is its colour with the lamp on less its colour with the lamp off,
 * both from game_ao's colour pass (the same occlusion, blends and wet floor). A level q of the
 * lamp shows on - step x (255 - q) / 255; the on colour comes back from the shown colour and
 * the last level exactly, so no copy of it is kept.
 *
 * Use: gfl_init, gfl_start, then gfl_tick once a frame.
 */
#include "game_flick.h"
#include "game_ao.h"
#include "level_data.h"
#include <sh4zam/shz_sh4zam.h>

/* lamp level of each frame of a burst: full, a dip, nearly back, a deeper dip, full */
static const uint8_t gfl_burst[GFL_FRAMES] = { 255u, 115u, 217u, 89u, 255u };

/* Next random number of the timer, 0..1 (a linear congruential step on g->seed). */
static float gfl_rand(gfl_state_t *g) {
    g->seed = g->seed * 1664525u + 1013904223u;
    return (float)(g->seed >> 8) * (1.0f / 16777216.0f);
}

/* The start of the burst after now_ms: one random gap later. */
static uint32_t gfl_next(gfl_state_t *g, uint32_t now_ms) {
    const float gap = shz_lerpf((float)GFL_GAP_MIN_MS, (float)GFL_GAP_MAX_MS, gfl_rand(g));
    return now_ms + (uint32_t)gap;
}

/* The part of step d taken off at lamp level q (0..255), rounded. */
static uint32_t taken(uint32_t d, unsigned q) {
    return (d * (GFL_FULL - q) + 127u) / 255u;
}

/* x held to a colour byte, 0..255. */
static uint32_t byte_cap(uint32_t x) {
    return x < 255u ? x : 255u;
}

/* Moves the listed colours from lamp level from to level to, and paints the diffuser at to. */
static void show(unsigned from, unsigned to) {
    for (int i = 0; i < lv_flick_count; ++i) {
        const uint32_t c = lv_col[lv_flick[i].v];
        uint32_t o = 0xFF000000u;

        for (int k = 0; k < 3; ++k) {
            const unsigned sh = 16u - 8u * (unsigned)k;
            const uint32_t d = lv_flick_d[i][k];
            const uint32_t on = ((c >> sh) & 255u) + taken(d, from);

            o |= (on - taken(d, to)) << sh;
        }
        lv_col[lv_flick[i].v] = o;
    }
    for (int i = 0; i < lv_fixture_count; ++i) {
        const lv_fixture_t *f = &lv_fixture[i];

        if (f->lamp) {
            const uint32_t r = (f->rgb[0] * to + 127u) / 255u;
            const uint32_t g = (f->rgb[1] * to + 127u) / 255u;
            const uint32_t b = (f->rgb[2] * to + 127u) / 255u;

            lv_col[f->v] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
}

/* See game_flick.h. */
int gfl_init(const uint8_t *bytes) {
    for (int i = 0; i < lv_flick_count; ++i) {
        const uint32_t c = lv_col[lv_flick[i].v];

        for (int k = 0; k < 3; ++k) {
            lv_flick_d[i][k] = (uint8_t)((c >> (16u - 8u * (unsigned)k)) & 255u);
        }
    }
    if (lv_flick_count) {
        gao_recolour(bytes, lv_flick, lv_flick_count);
    }
    for (int i = 0; i < lv_flick_count; ++i) {
        const uint32_t c = lv_col[lv_flick[i].v];

        for (int k = 0; k < 3; ++k) {
            const uint32_t off = (c >> (16u - 8u * (unsigned)k)) & 255u;
            const uint32_t on = lv_flick_d[i][k];

            lv_flick_d[i][k] = (uint8_t)(on > off ? on - off : 0u);
        }
    }
    if (lv_flick_count) {
        gao_recolour(bytes, NULL, 0);
    }
    for (int i = 0; i < lv_fixture_count; ++i) {
        const lv_fixture_t *f = &lv_fixture[i];

        if (!f->lamp) {
            const uint32_t c = lv_col[f->v];
            const uint32_t r = byte_cap(((c >> 16) & 255u) + f->rgb[0]);
            const uint32_t g = byte_cap(((c >> 8) & 255u) + f->rgb[1]);
            const uint32_t b = byte_cap((c & 255u) + f->rgb[2]);

            lv_col[f->v] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
    show(GFL_FULL, GFL_FULL);
    return lv_flick_count;
}

/* See game_flick.h. */
void gfl_start(gfl_state_t *g, uint32_t now_ms, uint32_t seed) {
    g->seed = seed;
    g->frame = GFL_FRAMES;
    g->level = GFL_FULL;
    g->next_ms = gfl_next(g, now_ms);
}

/* See game_flick.h. */
unsigned gfl_tick(gfl_state_t *g, uint32_t now_ms) {
    unsigned want = GFL_FULL;

    if (!lv_flick_count) {
        return want;
    }
    if (g->frame >= GFL_FRAMES && (int32_t)(now_ms - g->next_ms) >= 0) {
        g->frame = 0;
        g->next_ms = gfl_next(g, now_ms);
    }
    if (g->frame < GFL_FRAMES) {
        want = gfl_burst[g->frame];
        ++g->frame;
    }
    if (want != g->level) {
        show(g->level, want);
        g->level = want;
    }
    return want;
}
