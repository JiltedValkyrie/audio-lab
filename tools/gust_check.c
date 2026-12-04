/* gust_check.c: host check for the schedule sampler and the walk demo's gust schedule.
 *
 * Checks src/core/al_sched.h, src/demo/walk/walk_gust.c and gust_data.c on the host; says nothing
 * about the chip.
 * 1. Table bounds: 8 B entries, gusts in time order, a quiet gap of at least GAP_MIN_MS between
 *    gusts and around the loop seam, 40 to 60 gusts, a loop of at least 5 minutes.
 * 2. A 1 ms sweep over one loop and across the wrap: strength in 0..1, no step over STEP_MAX a
 *    ms; the binary search gives the same direction as a plain scan of the table and the same
 *    strength within SCAN_TOL; the direction changes only at a gust's start.
 * 3. A read ahead equals the later plain read (8, 33 and 133 ms ahead).
 * 4. The 2^32 ms clock wrap: the loop time jumps there; both sides must lie in a quiet gap.
 * 5. walk_gust_tl: silent stays silent, the span's ends at strength 0 and 1, held to 0..254.
 *
 * Use: gcc -O2 -DAL_HOST -Isrc/core -Isrc/demo/walk plus the SH4ZAM includes and software sources
 *      tools/gust_check.c src/demo/walk/walk_gust.c src/demo/walk/gust_data.c -lm
 *      -o <scratch>/gust_check
 *      (tools/checks.py does this); exit 0 = PASS.
 */
#include <stdio.h>
#include "al_bed.h"
#include "al_sched.h"
#include "walk_gust.h"

#define GAP_MIN_MS  1500u
#define COUNT_MIN   40u
#define COUNT_MAX   60u
#define LOOP_MIN_MS 300000u
#define STEP_MAX    0.004f          /* largest strength change a ms: 1.5 / the shortest edge */
#define AHEAD_N     3u
#define SCAN_TOL    0.00001f        /* float rounding between the two shapes */

static const uint32_t ahead_ms[AHEAD_N] = { 8u, 33u, 133u };
static int fails;

#define CHECK(c, what)                         \
    do {                                       \
        if (!(c)) {                            \
            printf("  FAIL: %s\n", what);      \
            ++fails;                           \
        }                                      \
    } while (0)

/* Absolute value of x. */
static float absf(float x) {
    return x < 0.0f ? -x : x;
}

/* Strength and direction at loop time t by a plain scan of T (the reference for the search). */
static float scan_at(const al_sched_t *T, uint32_t t, uint8_t *dir) {
    uint32_t k = 0;
    while (k < T->count && al_sched_end(T, k) <= t) {
        ++k;
    }
    if (k >= T->count || t < al_sched_start(T, k)) {
        *dir = T->e[k ? k - 1u : T->count - 1u].dir;
        return 0.0f;
    }
    const al_sched_entry_t *E = &T->e[k];
    *dir = E->dir;
    float s = (float)E->strength / 255.0f;
    float in = (float)(t - al_sched_start(T, k));
    float rise = (float)E->rise * (float)AL_SCHED_EDGE_MS;
    float hold = (float)E->hold * (float)AL_SCHED_EDGE_MS;
    float fall = (float)E->fall * (float)AL_SCHED_EDGE_MS;
    float x = 1.0f;
    if (in < rise) {
        x = in / rise;
    } else if (in >= rise + hold) {
        x = 1.0f - (in - rise - hold) / fall;
    }
    return s * x * x * (3.0f - 2.0f * x);
}

/* Runs every check. Returns 0 on PASS, 1 on FAIL. */
int main(void) {
    const al_sched_t *T = &walk_gust;
    printf("gust schedule: %lu gusts over %lu ms, entry %u B\n", (unsigned long)T->count,
           (unsigned long)T->loop_ms, (unsigned)sizeof(al_sched_entry_t));
    CHECK(sizeof(al_sched_entry_t) == 8u, "entry size");
    CHECK(T->count >= COUNT_MIN && T->count <= COUNT_MAX, "gust count");
    CHECK(T->loop_ms >= LOOP_MIN_MS, "loop length");
    unsigned order_bad = 0;
    for (uint32_t k = 0; k + 1u < T->count; ++k) {
        if (al_sched_end(T, k) + GAP_MIN_MS > al_sched_start(T, k + 1u)) {
            ++order_bad;
        }
    }
    uint32_t last = al_sched_end(T, T->count - 1u);
    printf("  order and gaps: %u bad; first start %lu ms, last end %lu ms\n", order_bad,
           (unsigned long)al_sched_start(T, 0), (unsigned long)last);
    CHECK(order_bad == 0, "gusts in order with the quiet gap");
    CHECK(last + GAP_MIN_MS <= T->loop_ms, "no gust crosses the loop seam");
    CHECK(al_sched_start(T, 0) >= GAP_MIN_MS, "quiet gap after the seam");

    float prev = 0.0f;
    float step = 0.0f;
    float lo = 1.0f;
    float hi = 0.0f;
    float sum = 0.0f;
    unsigned in_gust = 0;
    unsigned differ = 0;
    unsigned ahead_differ = 0;
    unsigned dir_early = 0;
    uint8_t prev_d = 0;
    uint32_t span = T->loop_ms + 2000u;                 /* past the wrap */
    for (uint32_t t = 0; t < span; ++t) {
        uint8_t d = 0;
        uint8_t ds = 0;
        float g = al_sched_at(T, t, 0u, &d);
        float gs = scan_at(T, t % T->loop_ms, &ds);
        if (absf(gs - g) > SCAN_TOL || ds != d) {
            ++differ;
        }
        if (t > 0u && d != prev_d) {
            int at_start = 0;
            for (uint32_t k = 0; k < T->count; ++k) {
                at_start |= al_sched_start(T, k) == t % T->loop_ms;
            }
            dir_early += !at_start;
        }
        prev_d = d;
        for (unsigned a = 0; a < AHEAD_N; ++a) {
            if (t >= ahead_ms[a] && al_sched_at(T, t - ahead_ms[a], ahead_ms[a], NULL) != g) {
                ++ahead_differ;
            }
        }
        if (t > 0u && absf(g - prev) > step) {
            step = absf(g - prev);
        }
        prev = g;
        lo = g < lo ? g : lo;
        hi = g > hi ? g : hi;
        if (t < T->loop_ms) {
            sum += g;
            in_gust += g > 0.0f;
        }
    }
    printf("  1 ms sweep: strength %.3f..%.3f, mean %.3f, in a gust %.1f %% of the time, "
           "largest step a ms %.5f (limit %.3f)\n", lo, hi, sum / (float)T->loop_ms,
           100.0f * (float)in_gust / (float)T->loop_ms, step, STEP_MAX);
    CHECK(lo >= 0.0f && hi <= 1.0f, "strength in 0..1");
    CHECK(step <= STEP_MAX, "no step over the limit");
    printf("  search against a plain scan: %u differ; ahead 8 / 33 / 133 ms against the later "
           "read: %u differ\n", differ, ahead_differ);
    CHECK(differ == 0, "search equals scan");
    printf("  direction changes away from a gust's start: %u\n", dir_early);
    CHECK(dir_early == 0, "direction changes at a gust's start");
    CHECK(ahead_differ == 0, "ahead equals the later read");

    uint32_t wrap = UINT32_MAX % T->loop_ms;
    float gw0 = al_sched_at(T, UINT32_MAX, 0u, NULL);
    float gw1 = al_sched_at(T, UINT32_MAX, 1u, NULL);
    printf("  clock wrap at 2^32 ms: loop time %lu ms -> 0 ms, strength %.3f -> %.3f\n",
           (unsigned long)wrap, gw0, gw1);
    CHECK(wrap >= last && gw0 == 0.0f && gw1 == 0.0f, "clock wrap lands in a quiet gap");

    uint8_t s0 = walk_gust_tl(AL_BED_SILENT, 1.0f, 16u);
    uint8_t c0 = walk_gust_tl(100, 0.0f, 16u);
    uint8_t c5 = walk_gust_tl(100, 0.5f, 16u);
    uint8_t c1 = walk_gust_tl(100, 1.0f, 16u);
    uint8_t r1 = walk_gust_tl(100, 1.0f, 8u);
    uint8_t top = walk_gust_tl(250, 0.0f, 16u);
    uint8_t bot = walk_gust_tl(3, 1.0f, 16u);
    printf("  TL 100, wind span 16: g 0 -> %u, 0.5 -> %u, 1 -> %u; rain span 8, g 1 -> %u; "
           "silent -> %u; 250 g 0 -> %u; 3 g 1 -> %u\n", c0, c5, c1, r1, s0, top, bot);
    CHECK(s0 == AL_BED_SILENT, "silent stays silent");
    CHECK(c0 == 108 && c5 == 100 && c1 == 92 && r1 == 96, "span ends");
    CHECK(top == 254 && bot == 0, "held to 0..254");

    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
