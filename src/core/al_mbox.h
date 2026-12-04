/* Audio Lab mailbox: the game loop (main thread) posts listener state and sound events, the audio thread (sole AICA writer) reads them.
 * One producer, one consumer, one CPU: no lock, a compiler barrier only (the SH-4 does not reorder its own stores as seen by another thread on the same core).
 * Listener: sequence counter, odd while a write is in progress. The reader never spins on it (a higher-priority reader spinning would starve the writer):
 * a torn read returns 0 and the caller keeps its previous copy for one more tick.
 * Events: ring of AL_MBOX_EVENTS; a full ring drops the NEWEST event and counts it (al_mbox_dropped).
 * Wake: every post and listener write signals one KOS semaphore; the consumer blocks in
 * al_mbox_wait until a signal or its next deadline (no fixed-period poll). al_mbox_wake
 * signals it from any thread (stop). A post and al_mbox_wake give up the CPU after the signal
 * (thd_pass), so the audio thread runs at once instead of at the next scheduler tick; the
 * per-frame listener write does not.
 * Units: metres, Blender axes (x right, y forward, z up), yaw radians about +z, 0 = facing +y, counter-clockwise positive. Time: the producer's ms clock.
 * Cost: static RAM 684 B (24 B listener + 32 x 20 B events + seq, indices, counter; sh-elf-size bss 684), code 412 B, no heap, AICA RAM 0, DSP steps 0, VRAM 0.
 */
#ifndef AL_MBOX_H
#define AL_MBOX_H

#include <stdint.h>

#define AL_MBOX_EVENTS  32u              /* power of two */
#define AL_ROOM_NONE    0xFFFFu
#define AL_WAIT_FOREVER 0xFFFFFFFFu      /* al_mbox_wait: no deadline, a signal only */

typedef struct {
    float x, y, z;                       /* listener ear position, metres */
    float yaw;                           /* radians, see above */
    uint16_t room;                       /* index into the baked room table (rooms_bake order), AL_ROOM_NONE outside every room */
    uint16_t visible;                    /* bit per room index 0..15: rooms the listener can hear into through an open portal. LIMIT 16 rooms: a level with more needs a wider mask */
    uint16_t fires;                      /* shots fired since start, wraps */
    uint16_t pad;
} al_listener_t;                         /* 24 B */

enum {
    AL_EV_NONE = 0,
    AL_EV_STEP,                          /* footstep: arg = surface tag, pos = foot */
    AL_EV_FIRE,                          /* shot: arg = weapon, pos = muzzle */
    AL_EV_IMPACT,                        /* shot hit: arg = surface tag, pos = hit point */
    AL_EV_DOOR,                          /* portal opened or closed: arg = 1 open / 0 closed, id = portal index */
    AL_EV_ONESHOT                        /* any other sound: id = sound index */
};

typedef struct {
    uint8_t type;                        /* AL_EV_* */
    uint8_t arg;
    uint16_t id;
    float x, y, z;                       /* world position, metres */
    uint32_t t_ms;                       /* producer time when posted */
} al_event_t;                            /* 20 B */

/* producer (main thread only) */
void al_mbox_set_listener(const al_listener_t *l);
int  al_mbox_post(const al_event_t *e);          /* 1 posted, 0 ring full (event dropped and counted) */

/* consumer (audio thread only) */
int  al_mbox_get_listener(al_listener_t *out);   /* 1 = fresh consistent copy, 0 = torn or unchanged since the last call (keep yours) */
int  al_mbox_pop(al_event_t *out);               /* 1 = one event out, 0 = ring empty */
uint32_t al_mbox_dropped(void);
void al_mbox_wait(uint32_t ms);
                                     /* block until a post, a listener write, al_mbox_wake or ms
                                        pass; 0 = return at once, AL_WAIT_FOREVER = no deadline */

/* any thread */
void al_mbox_wake(void);                         /* end one al_mbox_wait now (a stop request) */

void al_mbox_reset(void);                        /* before either thread starts */

#endif
