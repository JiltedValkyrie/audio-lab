/* al_phys.c: Audio Lab physics sound events, see al_phys.h.
 *
 * Builds the mailbox events of physics impacts, blasts and rolls: frame swap, log strength byte
 * through SH4ZAM, material to surface tag, per-body impact limit and roll throttle. No KOS calls
 * besides al_mbox_post: builds on the host for the checks.
 *
 * Use: the functions of al_phys.h, on the producer thread.
 */
#include <sh4zam/shz_sh4zam.h>
#include "al_mbox.h"
#include "al_phys.h"

#define J_MIN_NS     0.5f                /* strength of byte 1, N.s */
#define STEPS_OCT    23.2541507f         /* 255 / log2(1000 / 0.5): byte steps an octave */
#define BYTE_TOP     255.0f
#define TRIM_Q7      45                  /* TL units a byte step, x 128 */
#define ROLL_UNITS   20.0f               /* roll arg units a m/s */
#define ROLL_TOP     255.0f

/* Event e at physics x, y, z: the mailbox position (x, z, y) and the time now_ms. */
static void place(al_event_t *e, float x, float y, float z, uint32_t now_ms) {
    e->x = x;
    e->y = z;
    e->z = y;
    e->t_ms = now_ms;
}

/* p cleared, tag kept, see al_phys.h. */
void al_phys_init(al_phys_t *p, const uint8_t *tag) {
    p->tag = tag;
    p->hit_seen = 0;
    for (unsigned i = 0; i < AL_PHYS_BODIES; ++i) {
        p->hit_ms[i] = 0;
    }
    p->roll_body = -1;
    p->roll_ms = 0;
}

/* Log strength byte, see al_phys.h. */
uint8_t al_phys_strength_byte(float strength_ns) {
    if (!(strength_ns >= J_MIN_NS)) {
        return 0;
    }
    float b = STEPS_OCT * shz_log2f(strength_ns * (1.0f / J_MIN_NS));
    return (uint8_t)(shz_clampf(b, 1.0f, BYTE_TOP) + 0.5f);
}

/* TL trim of a strength byte against ref, see al_phys.h. */
int al_phys_trim(uint8_t byte, uint8_t ref) {
    if (byte == 0) {
        return 0;
    }
    return ((int)ref - (int)byte) * TRIM_Q7 / 128;
}

/* Impact post with the per-body limit, see al_phys.h. */
int al_phys_impact(al_phys_t *p, int body, float x, float y, float z, float strength_ns,
                   int material, int contact, uint32_t now_ms) {
    int slot = body >= 0 && (unsigned)body < AL_PHYS_BODIES;
    uint64_t bit = slot ? (uint64_t)1 << body : 0;
    if (contact) {
        if (!(strength_ns >= AL_PHYS_HIT_MIN_NS)) {
            return 0;
        }
        if ((p->hit_seen & bit) && now_ms - p->hit_ms[body] < AL_PHYS_HIT_GAP_MS) {
            return 0;
        }
    }
    if (material < 0 || material >= AL_PHYS_MAT_N) {
        material = AL_PHYS_MAT_STONE;
    }
    al_event_t e;
    e.type = AL_EV_IMPACT;
    e.arg = p->tag[material];
    e.id = (uint16_t)((contact ? AL_PHYS_ID_CONTACT : AL_PHYS_ID_SHOT)
                      | ((unsigned)al_phys_strength_byte(strength_ns) << 8));
    place(&e, x, y, z, now_ms);
    if (!al_mbox_post(&e)) {
        return 0;
    }
    if (slot) {
        p->hit_seen |= bit;
        p->hit_ms[body] = now_ms;
    }
    return 1;
}

/* Blast post, see al_phys.h. */
int al_phys_blast(float x, float y, float z, float strength_ns, uint32_t now_ms) {
    al_event_t e;
    e.type = AL_EV_ONESHOT;
    e.arg = al_phys_strength_byte(strength_ns);
    e.id = AL_PHYS_BLAST_SND;
    place(&e, x, y, z, now_ms);
    return al_mbox_post(&e);
}

/* Roll post with the one-body hold and the update throttle, see al_phys.h. */
int al_phys_roll(al_phys_t *p, int body, float x, float y, float z, float speed_ms,
                 uint32_t now_ms) {
    int end = !(speed_ms > 0.0f);
    if (body < 0 || (unsigned)body >= AL_PHYS_BODIES) {
        return 0;
    }
    if (p->roll_body < 0) {
        if (end) {
            return 0;
        }
    } else if (body != p->roll_body) {
        return 0;
    } else if (!end && now_ms - p->roll_ms < AL_PHYS_ROLL_GAP_MS) {
        return 0;
    }
    al_event_t e;
    e.type = AL_EV_ROLL;
    e.arg = end ? 0 : (uint8_t)(shz_clampf(speed_ms * ROLL_UNITS, 1.0f, ROLL_TOP) + 0.5f);
    e.id = (uint16_t)body;
    place(&e, x, y, z, now_ms);
    int ok = al_mbox_post(&e);
    if (end) {
        p->roll_body = -1;
    } else if (ok) {
        p->roll_body = body;
        p->roll_ms = now_ms;
    }
    return ok;
}
