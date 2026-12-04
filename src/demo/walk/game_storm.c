/* Storm over the yard (game_storm.h): strike timer, strike point on a ring round the yard, and
 * the flash flicker. Pure maths on SH4ZAM.
 * Use: gs_init, then gs_tick and gs_sky once a frame. */
#include "game_storm.h"
#include <sh4zam/shz_sh4zam.h>

#define GS_TWO_PI 6.28318531f

/* flash level of each frame of a flash: a bright stroke, a dip, a weaker second stroke */
static const float gs_flicker[GS_FRAMES] = { 1.0f, 0.3f, 0.6f };

/* Next random number of the storm, 0..1 (a linear congruential step on g->seed). */
static float gs_rand(gs_state_t *g) {
    g->seed = g->seed * 1664525u + 1013904223u;
    return (float)(g->seed >> 8) * (1.0f / 16777216.0f);
}

/* The time of the strike after now_ms: one random gap later. */
static uint32_t gs_next(gs_state_t *g, uint32_t now_ms) {
    const float gap = shz_lerpf((float)GS_GAP_MIN_MS, (float)GS_GAP_MAX_MS, gs_rand(g));
    return now_ms + (uint32_t)gap;
}

/* Starts the storm at yard centre (cx, cy) m, first strike one gap after now_ms (game_storm.h). */
void gs_init(gs_state_t *g, float cx, float cy, uint32_t now_ms, uint32_t seed) {
    g->seed = seed;
    g->cx = cx;
    g->cy = cy;
    g->frame = GS_FRAMES;
    g->next_ms = gs_next(g, now_ms);
}

/* Returns 1 and the strike point (m) when the next strike is due by now_ms; starts its flash. */
int gs_tick(gs_state_t *g, uint32_t now_ms, float *x, float *y) {
    if ((int32_t)(now_ms - g->next_ms) < 0) {
        return 0;
    }
    const float r = shz_lerpf(GS_RING_MIN_M, GS_RING_MAX_M, gs_rand(g));
    const shz_sincos_t sc = shz_sincosf(GS_TWO_PI * gs_rand(g));
    *x = g->cx + r * sc.cos;
    *y = g->cy + r * sc.sin;
    g->frame = 0;
    g->next_ms = gs_next(g, now_ms);
    return 1;
}

/* The flash level 0..1 of this frame; steps the flash on one frame. */
float gs_sky(gs_state_t *g) {
    if (g->frame >= GS_FRAMES) {
        return 0.0f;
    }
    const float k = gs_flicker[g->frame];
    ++g->frame;
    return GS_FLASH ? k : 0.0f;
}
