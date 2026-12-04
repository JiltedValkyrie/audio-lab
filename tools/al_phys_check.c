/* al_phys_check.c: host check for the physics sound events (al_phys).
 *
 * Checks src/core/al_phys.c with the real mailbox (al_mbox.c) on the host; says nothing about the
 * chip or the physics library.
 * 1. Strength byte: 0 under 0.5 N.s, 255 from 1000 N.s, against the exact log2 at most BYTE_TOL
 *    steps off over 0.5..1000 N.s; the trim of the byte against the trim of the exact byte.
 * 2. Impact: event fields, the frame swap (x, z, y), the material map, the 1 N.s floor, the
 *    100 ms per-body limit (and its clock wrap), shots past the limit, a slot outside 0..63.
 * 3. Blast: the one-shot id equals the walk demo's WALK_SND_BLAST, the strength in arg.
 * 4. Roll: one body holds it, a body outside 0..63 ignored, start and end at once, updates
 *    throttled, speed units.
 * 5. A full ring: the post fails and the limit is not started.
 *
 * Use: gcc -O2 -DAL_HOST -Isrc/core -Isrc/demo/walk -Itools plus the SH4ZAM includes and software
 *      sources tools/al_phys_check.c src/core/al_phys.c src/core/al_mbox.c -lpthread -lm
 *      -o <scratch>/al_phys_check (tools/checks.py does this); exit 0 = PASS.
 */
#include <math.h>
#include <stdio.h>
#include "al_mbox.h"
#include "al_phys.h"
#include "level_data.h"
#include "walk_sounds.h"

#define BYTE_TOL  2                     /* byte steps between shz_log2f and the exact log2 */
#define TRIM_TOL  1                     /* TL units between the two trims */
#define SWEEP_K   1.0005                /* strength factor a sweep step */

static int fails;

#define CHECK(c, what)                         \
    do {                                       \
        if (!(c)) {                            \
            printf("  FAIL: %s\n", what);      \
            ++fails;                           \
        }                                      \
    } while (0)

/* The walk demo's material map. */
static const uint8_t walk_tag[AL_PHYS_MAT_N] = {
    LV_TAG_METAL, LV_TAG_WOOD, LV_TAG_CONCRETE, LV_TAG_CARPET, LV_TAG_CARPET, LV_TAG_TILE,
    LV_TAG_CARPET
};

/* Exact byte of j N.s, as the formula states it. */
static int exact_byte(double j) {
    if (j < 0.5) {
        return 0;
    }
    int b = (int)floor(255.0 * log2(j / 0.5) / log2(2000.0) + 0.5);
    return b < 1 ? 1 : (b > 255 ? 255 : b);
}

/* Pops one event into *e; returns 1, or 0 when the ring is empty. */
static int pop(al_event_t *e) {
    return al_mbox_pop(e);
}

/* Empties the ring. */
static void drain(void) {
    al_event_t e;
    while (pop(&e)) {
    }
}

/* Runs every check. Returns 0 on PASS, 1 on FAIL. */
int main(void) {
    al_phys_t p;
    al_event_t e;
    al_mbox_reset();
    al_phys_init(&p, walk_tag);
    printf("al_phys: state %u B\n", (unsigned)sizeof(al_phys_t));

    int worst = 0;
    int trim_worst = 0;
    unsigned n = 0;
    for (double j = 0.5; j <= 1000.0; j *= SWEEP_K) {
        int b = al_phys_strength_byte((float)j);
        int x = exact_byte(j);
        int d = b > x ? b - x : x - b;
        worst = d > worst ? d : worst;
        int t = al_phys_trim((uint8_t)b, 255) - al_phys_trim((uint8_t)x, 255);
        t = t < 0 ? -t : t;
        trim_worst = t > trim_worst ? t : trim_worst;
        ++n;
    }
    printf("  byte over 0.5..1000 N.s, %u points: at most %d steps off the exact log2 "
           "(limit %d); trim at most %d TL off (limit %d)\n", n, worst, BYTE_TOL, trim_worst,
           TRIM_TOL);
    CHECK(worst <= BYTE_TOL, "byte against the exact log2");
    CHECK(trim_worst <= TRIM_TOL, "trim against the exact byte's trim");
    CHECK(al_phys_strength_byte(0.49f) == 0 && al_phys_strength_byte(-1.0f) == 0, "under 0.5 N.s");
    CHECK(al_phys_strength_byte(0.5f) >= 1, "0.5 N.s gives a byte");
    CHECK(al_phys_strength_byte(1000.0f) >= 254 && al_phys_strength_byte(5000.0f) == 255,
          "saturates at 1000 N.s");
    printf("  bytes: 8 N.s %u, 4 N.s %u, 50 N.s %u, 120 N.s %u, 600 N.s %u; trim 8 N.s against 600:"
           " %d TL\n", al_phys_strength_byte(8.0f), al_phys_strength_byte(4.0f),
           al_phys_strength_byte(50.0f), al_phys_strength_byte(120.0f),
           al_phys_strength_byte(600.0f),
           al_phys_trim(al_phys_strength_byte(8.0f), al_phys_strength_byte(600.0f)));
    CHECK(al_phys_trim(0, 200) == 0 && al_phys_trim(200, 200) == 0, "trim of 0 and of ref");
    CHECK(al_phys_trim(72, 200) == 45 && al_phys_trim(255, 127) == -45, "trim slope");

    CHECK(al_phys_impact(&p, 2, 1.0f, 2.0f, 3.0f, 8.0f, AL_PHYS_MAT_METAL, 0, 500u) == 1,
          "shot posted");
    CHECK(pop(&e) && e.type == AL_EV_IMPACT && e.arg == LV_TAG_METAL
          && (e.id & 0xFFu) == AL_PHYS_ID_SHOT && (e.id >> 8) == al_phys_strength_byte(8.0f)
          && e.x == 1.0f && e.y == 3.0f && e.z == 2.0f && e.t_ms == 500u, "shot event fields");
    unsigned map_bad = 0;
    for (int m = 0; m < AL_PHYS_MAT_N; ++m) {
        al_phys_impact(&p, 10 + m, 0.0f, 0.0f, 0.0f, 2.0f, m, 1, 600u);
        map_bad += !(pop(&e) && e.arg == walk_tag[m] && (e.id & 0xFFu) == AL_PHYS_ID_CONTACT);
    }
    al_phys_impact(&p, 20, 0.0f, 0.0f, 0.0f, 2.0f, 9, 1, 600u);
    map_bad += !(pop(&e) && e.arg == LV_TAG_CONCRETE);
    CHECK(map_bad == 0, "material map, outside 0..6 as STONE");

    CHECK(al_phys_impact(&p, 0, 0.0f, 0.0f, 0.0f, 0.9f, AL_PHYS_MAT_WOOD, 1, 1000u) == 0,
          "body hit under 1 N.s silent");
    CHECK(al_phys_impact(&p, 0, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 1000u) == 1,
          "first body hit");
    CHECK(al_phys_impact(&p, 0, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 1099u) == 0,
          "same body within 100 ms");
    CHECK(al_phys_impact(&p, 1, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 1050u) == 1,
          "other body within 100 ms");
    CHECK(al_phys_impact(&p, 0, 0.0f, 0.0f, 0.0f, 8.0f, AL_PHYS_MAT_WOOD, 0, 1060u) == 1,
          "shot within 100 ms");
    CHECK(al_phys_impact(&p, 0, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 1159u) == 0,
          "the shot starts the 100 ms");
    CHECK(al_phys_impact(&p, 0, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 1160u) == 1,
          "after 100 ms");
    CHECK(al_phys_impact(&p, 5, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 0xFFFFFFF0u) == 1
          && al_phys_impact(&p, 5, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 0x40u) == 0
          && al_phys_impact(&p, 5, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 0x60u) == 1,
          "limit across the 2^32 ms clock wrap");
    CHECK(al_phys_impact(&p, 70, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 2000u) == 1
          && al_phys_impact(&p, 70, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 2000u) == 1,
          "slot outside 0..63: no limit");
    drain();

    CHECK(AL_PHYS_BLAST_SND == WALK_SND_BLAST, "blast id is the walk demo's");
    CHECK(al_phys_blast(4.0f, 5.0f, 6.0f, 600.0f, 3000u) == 1, "blast posted");
    CHECK(pop(&e) && e.type == AL_EV_ONESHOT && e.id == AL_PHYS_BLAST_SND
          && e.arg == al_phys_strength_byte(600.0f) && e.x == 4.0f && e.y == 6.0f && e.z == 5.0f,
          "blast event fields");

    CHECK(al_phys_roll(&p, 3, 0.0f, 0.0f, 0.0f, 0.0f, 0u) == 0, "end with no roll");
    CHECK(al_phys_roll(&p, -1, 0.0f, 0.0f, 0.0f, 1.0f, 1u) == 0
          && al_phys_roll(&p, 64, 0.0f, 0.0f, 0.0f, 1.0f, 2u) == 0
          && al_phys_roll(&p, 70000, 0.0f, 0.0f, 0.0f, 1.0f, 3u) == 0 && p.roll_body == -1,
          "roll body outside 0..63 ignored");
    CHECK(al_phys_roll(&p, 3, 1.0f, 2.0f, 3.0f, 1.0f, 10u) == 1, "roll start");
    CHECK(pop(&e) && e.type == AL_EV_ROLL && e.id == 3 && e.arg == 20 && e.y == 3.0f,
          "roll start fields");
    CHECK(al_phys_roll(&p, 4, 0.0f, 0.0f, 0.0f, 2.0f, 20u) == 0, "a second body ignored");
    CHECK(al_phys_roll(&p, 3, 0.0f, 0.0f, 0.0f, 2.0f, 75u) == 0, "update held under 66 ms");
    CHECK(al_phys_roll(&p, 3, 0.0f, 0.0f, 0.0f, 20.0f, 76u) == 1 && pop(&e) && e.arg == 255,
          "update after 66 ms, speed held to 255");
    CHECK(al_phys_roll(&p, 3, 0.0f, 0.0f, 0.0f, 0.0f, 77u) == 1 && pop(&e) && e.arg == 0,
          "end at once");
    CHECK(al_phys_roll(&p, 4, 0.0f, 0.0f, 0.0f, 0.01f, 78u) == 1 && pop(&e) && e.id == 4
          && e.arg == 1, "next body starts; least speed 1 unit");
    al_phys_roll(&p, 4, 0.0f, 0.0f, 0.0f, 0.0f, 79u);
    drain();

    unsigned posted = 0;
    while (al_phys_blast(0.0f, 0.0f, 0.0f, 1.0f, 4000u)) {
        ++posted;
    }
    CHECK(al_phys_impact(&p, 30, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 4000u) == 0,
          "full ring: impact not posted");
    drain();
    CHECK(al_phys_impact(&p, 30, 0.0f, 0.0f, 0.0f, 2.0f, AL_PHYS_MAT_WOOD, 1, 4001u) == 1,
          "a dropped impact does not start the limit");
    printf("  ring took %u events before full\n", posted);
    drain();

    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
