/* al_host_check.c: host check for the Audio Lab shadow registers and mailbox.
 *
 * Checks al_shadow.c and al_mbox.c on the host; says nothing about the chip.
 * 1. Register diff: a fake AICA register file; the old Knock path (aica_reg.c read-modify-write
 *    setters) and the shadow path run the same random voice settings from the same start state
 *    (KOS START bytes + garbage elsewhere); every voice word must end the same.
 * 2. Batch rule: never more than 8 writes between FIFO waits, every write inside a lock, locks
 *    balanced.
 * 3. Mailbox: event ring order, wrap, full-ring drop count; listener never torn under two host
 *    threads.
 *
 * Use: gcc -O2 -DAL_HOST -Isrc/core -Itools tools/al_host_check.c src/core/al_shadow.c
 *      src/core/al_mbox.c -o <scratch>/al_host_check -lpthread (tools/checks.py does this);
 *      exit 0 = PASS.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aica_reg.h"
#include "al_shadow.h"
#include "al_mbox.h"

typedef int g2_ctx_t;
static uint16_t reg[2][0x2000];          /* [0] old path, [1] shadow path; word = byte offset / 4 */
static int locked;
static int in_batch;
static int max_batch;
static int writes_outside;
static int fails;

/* Host G2 lock: counts a nested lock as a failure, starts a batch. Returns the context 7. */
g2_ctx_t al_host_lock(void) {
    if (locked) {
        ++fails;
    }
    locked = 1;
    in_batch = 0;
    return 7;
}

/* Host G2 unlock of context c: counts an unbalanced unlock as a failure. */
void al_host_unlock(g2_ctx_t c) {
    if (!locked || c != 7) {
        ++fails;
    }
    locked = 0;
}

/* Host register write of v at byte offset off into the shadow path's file; counts the batch. */
void al_host_write(uint32_t off, uint32_t v) {
    if (!locked) {
        ++writes_outside;
    }
    if (++in_batch > max_batch) {
        max_batch = in_batch;
    }
    reg[1][off / 4] = (uint16_t)v;
}

/* Host FIFO wait: ends the batch. */
void al_host_fifo_wait(void) {
    in_batch = 0;
}

/* Old path register read at byte offset off. */
static uint32_t rd(uint32_t off) {
    return reg[0][off / 4];
}

/* Old path register write of v at byte offset off. */
static void wr(uint32_t off, uint32_t v) {
    reg[0][off / 4] = (uint16_t)v;
}

/* Old path read-modify-write of voice ch word w: the mask bits take val. */
static void rmw(int ch, uint32_t w, uint32_t mask, uint32_t val) {
    uint32_t o = AICA_VOICE_OFF(ch, w);
    wr(o, (rd(o) & ~mask) | (val & mask));
}

/* Old path direct level d and pan p of voice ch. */
static void old_direct(int ch, int d, int p) {
    rmw(ch, AICA_V_DIRECT, 0x0F1Fu, ((uint32_t)d << 8) | (uint32_t)p);
}

/* Old path TL of voice ch. */
static void old_tl(int ch, int tl) {
    rmw(ch, AICA_V_LPF, 0xFF00u, (uint32_t)tl << 8);
}

/* Old path filter switch on and resonance q of voice ch. */
static void old_lpf(int ch, int on, int q) {
    rmw(ch, AICA_V_LPF, 0x003Fu, (on ? 0u : 0x20u) | ((uint32_t)q & 0x1Fu));
}

/* Old path filter of voice c: flv 0 = off, else every FLV word flv and the rates 0. */
static void old_filter(int c, uint16_t flv) {
    if (!flv) {
        old_lpf(c, 0, 0);
        return;
    }
    old_lpf(c, 1, 4);
    for (uint32_t w = 0x2C; w <= 0x3C; w += 4) {
        wr(AICA_VOICE_OFF(c, w), flv);
    }
    wr(AICA_VOICE_OFF(c, 0x40), 0);
    wr(AICA_VOICE_OFF(c, 0x44), 0);
}

/* Shadow path filter of voice c, as old_filter. */
static void new_filter(int c, uint16_t flv) {
    if (!flv) {
        al_sh_lpf(c, 0, 0);
        return;
    }
    al_sh_lpf(c, 1, 4);
    al_sh_flv(c, flv);
    al_sh_rates(c, 0, 0);
}

/* KOS aica.c play() on voice ch: byte 36 = pan, 37 = 0xf, 40 = 0x24, 41 = vol, on both register
 * files. */
static void kos_start(int ch, unsigned pan, unsigned vol) {
    for (int k = 0; k < 2; ++k) {
        reg[k][AICA_VOICE_OFF(ch, 0x24) / 4] = (uint16_t)(0x0F00u | (pan & 0x1Fu));
        reg[k][AICA_VOICE_OFF(ch, 0x28) / 4] = (uint16_t)(((vol & 0xFFu) << 8) | 0x24u);
    }
    al_sh_kos_start(ch);
}

/* Random number 0..n-1. */
static unsigned rnd(unsigned n) {
    return (unsigned)rand() % n;
}

/* 1 if any word of voice ch differs between the two files (printed for the first failures),
 * else 0. what and it name the step. */
static int diff_voice(int ch, const char *what, long it) {
    for (unsigned w = 0; w < 0x80; w += 4) {
        uint32_t o = AICA_VOICE_OFF(ch, w) / 4;
        if (reg[0][o] != reg[1][o]) {
            if (fails < 10) {
                printf("  DIFF %s iter %ld voice %d word 0x%02X old 0x%04X new 0x%04X\n",
                       what, it, ch, w, reg[0][o], reg[1][o]);
            }
            return 1;
        }
    }
    return 0;
}

/* Register diff, batch rule and dirty-word count; adds to fails. */
static void check_registers(void) {
    srand(12345);
    for (unsigned i = 0; i < 0x2000; ++i) {
        reg[0][i] = reg[1][i] = (uint16_t)rand();
    }
    const int ch3[3] = { 0, 1, 2 };
    /* A voice never started holds boot value 0 (KOS aica_init, arm/aica.c lines 38-39): the old
     * path kept that low byte, the shadow writes 0x24 (al_sh_kos_start at alloc). Idle voice,
     * rewritten at its first START: counted apart. */
    int started[3] = { 0, 0, 0 };
    long iters = 200000;
    long boot_off = 0;
    for (int v = 0; v < 3; ++v) {
        al_sh_kos_start(ch3[v]);
    }
    for (long it = 0; it < iters; ++it) {
        int nv = 1 + (int)rnd(3);
        for (int v = 0; v < nv; ++v) {
            kos_start(ch3[v], rnd(32), rnd(256));
            started[v] = 1;
        }
        for (int v = 0; v < nv; ++v) {
            int c = ch3[v];
            int d = (int)rnd(16);
            int p = (int)rnd(32);
            int tl = (int)rnd(256);
            uint16_t send = (uint16_t)((rnd(16) << 4) | rnd(16));
            uint16_t flv = rnd(3) ? (uint16_t)rnd(0x2000) : 0;
            old_direct(c, d, p);
            wr(AICA_VOICE_OFF(c, AICA_V_SEND), send);
            old_tl(c, tl);
            old_filter(c, flv);
            al_sh_direct(c, d, p);
            al_sh_send(c, send);
            al_sh_tl(c, tl);
            new_filter(c, flv);
        }
        al_sh_flush();
        for (int v = 0; v < nv; ++v) {
            fails += diff_voice(ch3[v], "prepare", it);
        }
        if (rnd(4) == 0) {                                      /* voices_off: TL ramp, then 0 */
            static const uint8_t ramp[6] = { 0x18, 0x30, 0x50, 0x80, 0xC0, 0xFF };
            for (int r = 0; r < 6; ++r) {
                for (int v = 0; v < 3; ++v) {
                    old_tl(ch3[v], ramp[r]);
                    al_sh_tl(ch3[v], ramp[r]);
                }
                al_sh_flush();
                for (int v = 0; v < 3; ++v) {
                    if (started[v]) {
                        fails += diff_voice(ch3[v], "ramp", it);
                    }
                }
            }
            for (int v = 0; v < 3; ++v) {
                old_tl(ch3[v], 0);
                al_sh_tl(ch3[v], 0);
            }
            al_sh_flush();
            for (int v = 0; v < 3; ++v) {
                if (started[v]) {
                    fails += diff_voice(ch3[v], "off", it);
                } else {
                    ++boot_off;
                }
            }
        }
    }
    printf("registers: %ld random prepares on 3 voices, voice words old vs shadow on every started "
           "voice: %s (voices_off on a voice not yet started: %ld times, TL low byte 0x24 instead "
           "of boot value, idle voice)\n",
           iters, fails ? "DIFFER" : "identical", boot_off);
    printf("batch: most writes between FIFO waits %d (limit 8), writes outside a lock %d, "
           "lock errors %s\n", max_batch, writes_outside, fails ? "see above" : "0");
    if (max_batch > 8 || writes_outside) {
        ++fails;
    }

    /* unchanged value after a flush: no write; changed: one write. 64 voices all dirty: count */
    for (int c = 0; c < AL_SH_VOICES; ++c) {
        al_sh_kos_start(c);
        al_sh_tl(c, 1);
    }
    unsigned all = al_sh_flush();
    for (int c = 0; c < AL_SH_VOICES; ++c) {
        al_sh_tl(c, 1);
    }
    unsigned none = al_sh_flush();
    al_sh_tl(5, 2);
    unsigned one = al_sh_flush();
    printf("dirty: 64 voices TL first time %u writes (expect 64), same TL again %u (expect 0), "
           "one change %u (expect 1)\n", all, none, one);
    if (all != 64 || none || one != 1) {
        ++fails;
    }
}

/* ---- mailbox */
static volatile int stop;
static long torn;
static long fresh;

/* Writer thread: sets the listener to one counter in every field, at uneven gaps, until stop. */
static void *producer(void *arg) {
    (void)arg;
    al_listener_t l;
    memset(&l, 0, sizeof(l));
    for (uint32_t i = 1; !stop; ++i) {
        for (volatile unsigned w = (i * 2654435761u) >> 22; w; --w) {   /* 0..1023 spins */
        }
        float f = (float)i;
        l.x = f;
        l.y = f;
        l.z = f;
        l.yaw = f;
        l.room = (uint16_t)i;
        l.visible = (uint16_t)i;
        l.fires = (uint16_t)i;
        al_mbox_set_listener(&l);
    }
    return NULL;
}

/* Ring order, drop count, wrap, and the listener under a concurrent writer; adds to fails. */
static void check_mailbox(void) {
    al_mbox_reset();
    al_event_t e;
    al_event_t o;
    memset(&e, 0, sizeof(e));
    int bad = 0;
    for (unsigned i = 0; i < 40; ++i) {
        e.id = (uint16_t)i;
        if (!al_mbox_post(&e) && i < AL_MBOX_EVENTS) {
            bad = 1;
        }
    }
    if (al_mbox_dropped() != 8) {
        bad = 1;
    }
    for (unsigned i = 0; i < AL_MBOX_EVENTS; ++i) {
        if (!al_mbox_pop(&o) || o.id != i) {
            bad = 1;
        }
    }
    if (al_mbox_pop(&o)) {
        bad = 1;
    }
    long n = 0;                                                 /* wrap: events in bursts */
    for (uint32_t k = 0, want = 0; k < 100000;) {
        unsigned burst = 1 + rnd(AL_MBOX_EVENTS);
        for (unsigned b = 0; b < burst && k < 100000; ++b, ++k) {
            e.t_ms = k;
            al_mbox_post(&e);
        }
        while (al_mbox_pop(&o)) {
            if (o.t_ms != want) {
                bad = 1;
            }
            ++want;
            ++n;
        }
    }
    printf("ring: 40 posts into 32 -> dropped %lu (expect 8), order kept, %ld events through the "
           "wrap: %s\n", (unsigned long)al_mbox_dropped(), n, bad ? "FAIL" : "ok");
    fails += bad;

    pthread_t th;
    pthread_create(&th, NULL, producer, NULL);
    al_listener_t c;
    for (long i = 0; i < 20000000; ++i) {
        if (!al_mbox_get_listener(&c)) {
            continue;
        }
        ++fresh;
        if (c.x != c.y || c.y != c.z || c.z != c.yaw || (uint16_t)c.x != c.room
            || c.room != c.visible || c.visible != c.fires) {
            ++torn;
        }
    }
    stop = 1;
    pthread_join(th, NULL);
    printf("listener: %ld fresh copies under a concurrent writer, torn %ld (expect 0)\n",
           fresh, torn);
    if (torn || !fresh) {
        ++fails;
    }
}

/* Runs both checks. Returns 0 on PASS, 1 on FAIL. */
int main(void) {
    check_registers();
    check_mailbox();
    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
