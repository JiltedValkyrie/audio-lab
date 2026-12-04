/* Audio Lab mailbox, see al_mbox.h. */
#include <string.h>
#include "al_mbox.h"

#define BARRIER() __asm__ __volatile__("" ::: "memory")

static al_listener_t lis;
static volatile uint32_t lis_seq;        /* odd = write in progress */
static uint32_t lis_seen;                /* consumer: last even seq copied */

static al_event_t ring[AL_MBOX_EVENTS];
static volatile uint32_t head;           /* written by the producer only */
static volatile uint32_t tail;           /* written by the consumer only */
static volatile uint32_t dropped;

void al_mbox_reset(void) {
    memset(&lis, 0, sizeof(lis));
    lis.room = AL_ROOM_NONE;
    lis_seq = 0;
    lis_seen = 0;
    head = tail = dropped = 0;
}

void al_mbox_set_listener(const al_listener_t *l) {
    lis_seq = lis_seq + 1;               /* odd */
    BARRIER();
    lis = *l;
    BARRIER();
    lis_seq = lis_seq + 1;               /* even */
}

int al_mbox_get_listener(al_listener_t *out) {
    uint32_t s0 = lis_seq;
    if ((s0 & 1u) || s0 == lis_seen) return 0;
    BARRIER();
    al_listener_t c = lis;
    BARRIER();
    if (lis_seq != s0) return 0;
    *out = c;
    lis_seen = s0;
    return 1;
}

int al_mbox_post(const al_event_t *e) {
    uint32_t h = head;
    if (h - tail >= AL_MBOX_EVENTS) { dropped = dropped + 1; return 0; }
    ring[h & (AL_MBOX_EVENTS - 1u)] = *e;
    BARRIER();
    head = h + 1u;
    return 1;
}

int al_mbox_pop(al_event_t *out) {
    uint32_t t = tail;
    if (t == head) return 0;
    BARRIER();
    *out = ring[t & (AL_MBOX_EVENTS - 1u)];
    BARRIER();
    tail = t + 1u;
    return 1;
}

uint32_t al_mbox_dropped(void) {
    return dropped;
}
