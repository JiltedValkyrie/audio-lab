/* al_sched.h: Audio Lab schedule sampler, a baked envelope table read at a time.
 *
 * A schedule is a const table of events in time order over a loop: each with a start, a rise, a
 * hold, a fall, a strength and a direction. al_sched_at gives the strength 0..1 at a time plus a
 * time ahead (smoothstep rise and fall, 0 between events) and the event's direction. Pure: the
 * table and the time come in, nothing is kept; the caller owns the clock and its zero. A binary
 * search finds the event, so any number of reads a frame cost the same. Header only, SH4ZAM for
 * the smoothstep, no libm, no KOS: builds on the host. Layout (8 B entry, little-endian, no
 * padding) and limits: wiki/modules/walk-gust.md.
 *
 * Use: g = al_sched_at(&table, t_ms, ahead_ms, &dir); degrees = dir x 360 / 256.
 */
#ifndef AL_SCHED_H
#define AL_SCHED_H

#include <stddef.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define AL_SCHED_START_MS 10u       /* unit of al_sched_entry_t.start */
#define AL_SCHED_EDGE_MS  20u       /* unit of rise, hold and fall */

/* One event of a schedule: 8 B, no padding. */
typedef struct {
    uint16_t start;                      /* AL_SCHED_START_MS units from the loop start */
    uint8_t rise;                        /* AL_SCHED_EDGE_MS units, 0 to full strength, 1..255 */
    uint8_t hold;                        /* AL_SCHED_EDGE_MS units at full strength, 0..255 */
    uint8_t fall;                        /* AL_SCHED_EDGE_MS units, full strength to 0, 1..255 */
    uint8_t strength;                    /* 0..255 = 0..1 */
    uint8_t dir;                         /* direction, 256 steps a turn */
    uint8_t pad;                         /* 0 */
} al_sched_entry_t;

_Static_assert(sizeof(al_sched_entry_t) == 8u, "al_sched_entry_t is 8 B");

/* A schedule: events in time order, none overlapping, none crossing the loop end. */
typedef struct {
    uint32_t loop_ms;                    /* loop length, ms, 1..655,350 */
    uint32_t count;                      /* events, at least 1 */
    const al_sched_entry_t *e;
} al_sched_t;

/* Start of event k of T, loop ms. */
static inline uint32_t al_sched_start(const al_sched_t *T, uint32_t k) {
    return (uint32_t)T->e[k].start * AL_SCHED_START_MS;
}

/* End of event k of T (the end of its fall), loop ms. */
static inline uint32_t al_sched_end(const al_sched_t *T, uint32_t k) {
    const al_sched_entry_t *E = &T->e[k];
    return al_sched_start(T, k) + ((uint32_t)E->rise + E->hold + E->fall) * AL_SCHED_EDGE_MS;
}

/* Strength of schedule T at t_ms + ahead_ms (ms on the caller's clock, the sum taken modulo 2^32,
 * then modulo loop_ms), 0..1. *dir (may be NULL) gets the event's direction, or the last event's
 * between events. The edges are SH4ZAM's smoothstep (fast reciprocal; its error:
 * wiki/modules/walk-gust.md). No side effect besides *dir. */
/* kosmos:node
   id: al.sched.at
   title: Schedule sample
   call: al_sched_at
   stage: pure
   arg: T runtime
   arg: t_ms int "Time ms" default=0
   arg: ahead_ms int "Lookahead ms" default=0
   out: dir int "Direction"
   out: return float "Strength"
*/
static inline float al_sched_at(const al_sched_t *T, uint32_t t_ms, uint32_t ahead_ms,
                                uint8_t *dir) {
    uint32_t t = (t_ms + ahead_ms) % T->loop_ms;
    uint32_t lo = 0;
    uint32_t hi = T->count;
    while (lo < hi) {                                   /* first event not ended at t */
        uint32_t mid = (lo + hi) / 2u;
        if (al_sched_end(T, mid) <= t) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    if (lo >= T->count || t < al_sched_start(T, lo)) {
        if (dir) {
            *dir = T->e[lo ? lo - 1u : T->count - 1u].dir;
        }
        return 0.0f;
    }
    const al_sched_entry_t *E = &T->e[lo];
    if (dir) {
        *dir = E->dir;
    }
    float s = (float)E->strength * (1.0f / 255.0f);
    uint32_t in = t - al_sched_start(T, lo);
    uint32_t rise = (uint32_t)E->rise * AL_SCHED_EDGE_MS;
    uint32_t hold = (uint32_t)E->hold * AL_SCHED_EDGE_MS;
    if (in < rise) {
        return s * shz_smoothstepf((float)in, 0.0f, (float)rise);
    }
    if (in < rise + hold) {
        return s;
    }
    float left = (float)(al_sched_end(T, lo) - t);     /* ms to the end of the fall */
    return s * shz_smoothstepf(left, 0.0f, (float)E->fall * (float)AL_SCHED_EDGE_MS);
}

#endif
