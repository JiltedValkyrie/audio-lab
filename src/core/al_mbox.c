/* al_mbox.c: Audio Lab mailbox, see al_mbox.h.
 *
 * Holds the listener copy with its sequence counter, the event ring with its head and tail, the
 * drop counter and the wake semaphore. Builds on the host against the counter stand-in in
 * tools/al_host_kos.h (AL_HOST).
 * KOS path: sem_signal, sem_wait, sem_wait_timed, sem_trywait, thd_pass.
 *
 * Use: the functions of al_mbox.h; nothing to set up beyond al_mbox_reset.
 */
#include <string.h>
#ifdef AL_HOST
#include "al_host_kos.h"
#else
#include <kos/sem.h>
#include <kos/thread.h>
#endif
#include "al_mbox.h"

#define BARRIER() __asm__ __volatile__("" ::: "memory")

static al_listener_t lis;
static volatile uint32_t lis_seq;        /* odd = write in progress */
static uint32_t lis_seen;                /* consumer: last even seq copied */

static al_event_t ring[AL_MBOX_EVENTS];
static volatile uint32_t head;           /* written by the producer only */
static volatile uint32_t tail;           /* written by the consumer only */
static volatile uint32_t dropped;
static semaphore_t wake = SEM_INITIALIZER(0);

/* Empties the listener, the ring and the drop count, and drops pending wake signals. */
void al_mbox_reset(void) {
    memset(&lis, 0, sizeof(lis));
    lis.room = AL_ROOM_NONE;
    lis_seq = 0;
    lis_seen = 0;
    head = tail = dropped = 0;
    while (sem_trywait(&wake) == 0) {
    }
}

/* Copies *l between two counter steps (odd while it runs) and signals the consumer. */
void al_mbox_set_listener(const al_listener_t *l) {
    lis_seq = lis_seq + 1;               /* odd */
    BARRIER();
    lis = *l;
    BARRIER();
    lis_seq = lis_seq + 1;               /* even */
    sem_signal(&wake);                   /* no thd_pass: once a frame, the frame's wait yields */
}

/* A copy taken only when the counter is even, new, and the same after the copy. Returns 1 with
 * *out filled, else 0. */
int al_mbox_get_listener(al_listener_t *out) {
    uint32_t s0 = lis_seq;
    if ((s0 & 1u) || s0 == lis_seen) {
        return 0;
    }
    BARRIER();
    al_listener_t c = lis;
    BARRIER();
    if (lis_seq != s0) {
        return 0;
    }
    *out = c;
    lis_seen = s0;
    return 1;
}

/* Stores *e at the head, then publishes it. Returns 1, or 0 (counted) when full. */
int al_mbox_post(const al_event_t *e) {
    uint32_t h = head;
    if (h - tail >= AL_MBOX_EVENTS) {
        dropped = dropped + 1;
        return 0;
    }
    ring[h & (AL_MBOX_EVENTS - 1u)] = *e;
    BARRIER();
    head = h + 1u;
    sem_signal(&wake);
    thd_pass();
    return 1;
}

/* Copies the event at the tail into *out, then frees its slot. Returns 1, or 0 when empty. */
int al_mbox_pop(al_event_t *out) {
    uint32_t t = tail;
    if (t == head) {
        return 0;
    }
    BARRIER();
    *out = ring[t & (AL_MBOX_EVENTS - 1u)];
    BARRIER();
    tail = t + 1u;
    return 1;
}

/* The drop count. */
uint32_t al_mbox_dropped(void) {
    return dropped;
}

/* Blocks the consumer until a signal or ms milliseconds (scheduler-tick resolution), then drops
 * the signals that piled up meanwhile: the caller drains the whole mailbox on every return. */
void al_mbox_wait(uint32_t ms) {
    if (ms == AL_WAIT_FOREVER) {
        sem_wait(&wake);
    } else if (ms > 0u) {
        sem_wait_timed(&wake, ms);
    }
    while (sem_trywait(&wake) == 0) {
    }
}

/* Ends one al_mbox_wait of the consumer now and gives up the CPU so it runs at once. Any
 * thread but the consumer. */
void al_mbox_wake(void) {
    sem_signal(&wake);
    thd_pass();
}
