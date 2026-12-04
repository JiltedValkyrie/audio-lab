/* al_mbox.h: Audio Lab mailbox between the game loop and the audio thread.
 *
 * The game loop (main thread) writes the listener and posts sound events; the audio thread (the
 * only AICA writer) reads them. One producer, one consumer, one CPU: no lock, compiler barriers
 * only. The listener carries a sequence counter, odd while a write is in progress: a torn read
 * returns 0 and the reader keeps its last copy (it never spins). Events go through a ring of
 * AL_MBOX_EVENTS; a full ring drops the newest event and counts it. Every post and listener write
 * signals one KOS semaphore, and the audio thread blocks in al_mbox_wait until a signal or its
 * next deadline. Units: metres, x right, y forward, z up; yaw in radians about +z, 0 = facing +y,
 * counter-clockwise positive; time is the producer's ms clock. Costs: wiki/modules/audio-wake.md.
 *
 * Use: al_mbox_reset before either thread starts. Producer: al_mbox_set_listener each frame,
 * al_mbox_post per sound. Consumer: al_mbox_wait, then al_mbox_get_listener and al_mbox_pop until
 * it returns 0. Stop: al_mbox_wake from any thread.
 */
#ifndef AL_MBOX_H
#define AL_MBOX_H

#include <stdint.h>

#define AL_MBOX_EVENTS  32u              /* power of two */
#define AL_ROOM_NONE    0xFFFFu
#define AL_WAIT_FOREVER 0xFFFFFFFFu      /* al_mbox_wait: no deadline, a signal only */

/* The listener: ear position and facing, its room and the rooms it hears into. */
typedef struct {
    float x;                             /* ear position, m */
    float y;
    float z;
    float yaw;                           /* rad, see the header */
    uint16_t room;                       /* baked room table index; AL_ROOM_NONE: outside */
    uint16_t visible;                    /* bit per room 0..15 heard through an open portal;
                                            a level with more than 16 rooms needs a wider mask */
    uint16_t fires;                      /* shots fired since start, wraps */
    uint16_t pad;
} al_listener_t;

enum {
    AL_EV_NONE = 0,
    AL_EV_STEP,                          /* footstep: arg = surface tag, pos = foot */
    AL_EV_FIRE,                          /* shot: arg = weapon, pos = muzzle */
    AL_EV_IMPACT,                        /* hit: arg = surface tag, pos = hit point; id low byte
                                            = variant, high byte = strength (al_phys.h, 0 = not
                                            given) */
    AL_EV_DOOR,                          /* portal opened or closed: arg 1 open, 0 closed;
                                            id = portal index */
    AL_EV_ONESHOT,                       /* any other sound: id = sound index; arg = strength
                                            (al_phys.h, 0 = not given) */
    AL_EV_ROLL                           /* roll: id = body, arg = speed in 0.05 m/s (0 = end),
                                            pos = its centre */
};

/* A sound event. */
typedef struct {
    uint8_t type;                        /* AL_EV_* */
    uint8_t arg;
    uint16_t id;
    float x;                             /* world position, m */
    float y;
    float z;
    uint32_t t_ms;                       /* producer time when posted */
} al_event_t;

/* Producer (main thread only): copies *l as the listener and wakes the consumer. */
void al_mbox_set_listener(const al_listener_t *l);

/* Producer: posts *e. Returns 1, or 0 when the ring is full (the event is dropped and counted).
 * Wakes the consumer and gives up the CPU. */
int al_mbox_post(const al_event_t *e);

/* Consumer (audio thread only): a fresh consistent copy of the listener into *out. Returns 1, or
 * 0 when torn or unchanged since the last call (keep the last copy). */
int al_mbox_get_listener(al_listener_t *out);

/* Consumer: the oldest event into *out. Returns 1, or 0 when the ring is empty. */
int al_mbox_pop(al_event_t *out);

/* Events dropped on a full ring since the last reset. */
uint32_t al_mbox_dropped(void);

/* Consumer: blocks until a post, a listener write, al_mbox_wake or ms (ms) pass; 0 returns at
 * once, AL_WAIT_FOREVER waits with no deadline. Drops the signals that piled up. */
void al_mbox_wait(uint32_t ms);

/* Any thread but the consumer: ends one al_mbox_wait now (a stop request). */
void al_mbox_wake(void);

/* Empties the mailbox; before either thread starts. */
void al_mbox_reset(void);

#endif
