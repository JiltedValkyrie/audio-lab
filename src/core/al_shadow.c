/* al_shadow.c: Audio Lab shadow registers, see al_shadow.h.
 *
 * Holds the copy of each owned voice word with a dirty and a known bit per word, and writes the
 * dirty words to the chip in batches of BATCH. No G2 read anywhere in this file. AL_HOST builds
 * it for the host check (tools/al_host_check.c): the G2 calls become host functions that record
 * the writes.
 * KOS path: g2_lock, g2_write_32_raw, g2_fifo_wait, g2_unlock.
 *
 * Use: the functions of al_shadow.h.
 */
#include <stdint.h>
#include "al_shadow.h"
#include "aica_reg.h"

#ifdef AL_HOST
typedef int g2_ctx_t;
g2_ctx_t al_host_lock(void);
void al_host_unlock(g2_ctx_t c);
void al_host_write(uint32_t off, uint32_t v);
void al_host_fifo_wait(void);
#define LOCK()        al_host_lock()
#define UNLOCK(c)     al_host_unlock(c)
#define WR(off, v)    al_host_write((off), (v))
#define FIFO_WAIT()   al_host_fifo_wait()
#else
#include <kos.h>
#include <dc/g2bus.h>
#define LOCK()        g2_lock()
#define UNLOCK(c)     g2_unlock(c)
#define WR(off, v)    g2_write_32_raw(AICA_REG_BASE + (off), (v))
#define FIFO_WAIT()   g2_fifo_wait()
#endif

#define BATCH 8u
#define FLV_WORDS 5u                     /* FLV0..4 take the one value */

static const uint8_t slot_off[AL_SH_SLOTS] = {
    0x18, AICA_V_SEND, AICA_V_DIRECT, AICA_V_LPF, 0x2C, 0x40, 0x44
};

static uint16_t sh[AL_SH_VOICES][AL_SH_SLOTS];
static uint8_t dirty[AL_SH_VOICES];      /* bit per slot: to be written */
static uint8_t known[AL_SH_VOICES];      /* bit per slot: the chip holds sh[][] */

/* 1 when ch is not a voice. */
static inline int bad(int ch) {
    return (unsigned)ch >= AL_SH_VOICES;
}

/* Stores v in slot s of voice ch and marks it dirty, unless the chip is known to hold v. */
static void put(int ch, unsigned s, uint16_t v) {
    uint8_t b = (uint8_t)(1u << s);
    if ((known[ch] & b) && sh[ch][s] == v) {
        return;
    }
    sh[ch][s] = v;
    dirty[ch] |= b;
}

/* Resets voice ch's copy to what KOS writes at a START and marks every word not known. */
void al_sh_kos_start(int ch) {
    if (bad(ch)) {
        return;
    }
    for (unsigned s = 0; s < AL_SH_SLOTS; ++s) {
        sh[ch][s] = 0;
    }
    sh[ch][AL_SH_LPF] = 0x0024u;         /* KOS aica.c play(): CHNREG8(ch, 40) = 0x24; the TL
                                            byte comes from vol, always set here before use */
    sh[ch][AL_SH_DIRECT] = 0x0F00u;      /* CHNREG8(ch, 37) = 0xf; the pan byte is always set
                                            here before use */
    known[ch] = 0;
    dirty[ch] = 0;
}

/* Send word of voice ch. */
void al_sh_send(int ch, uint16_t word) {
    if (!bad(ch)) {
        put(ch, AL_SH_SEND, word);
    }
}

/* Direct level and pan of voice ch. */
void al_sh_direct(int ch, int disdl, int dipan) {
    if (!bad(ch)) {
        put(ch, AL_SH_DIRECT,
            (uint16_t)((((unsigned)disdl & 0xFu) << 8) | ((unsigned)dipan & 0x1Fu)));
    }
}

/* TL of voice ch, filter bits kept. */
void al_sh_tl(int ch, int tl) {
    if (!bad(ch)) {
        put(ch, AL_SH_LPF,
            (uint16_t)((sh[ch][AL_SH_LPF] & 0x00FFu) | (((unsigned)tl & 0xFFu) << 8)));
    }
}

/* Low-pass on and Q of voice ch, TL kept. */
void al_sh_lpf(int ch, int on, int q) {
    if (!bad(ch)) {
        put(ch, AL_SH_LPF,
            (uint16_t)((sh[ch][AL_SH_LPF] & 0xFFC0u) | (on ? 0u : 0x20u) | ((unsigned)q & 0x1Fu)));
    }
}

/* Cutoff of voice ch, all five FLV words. */
void al_sh_flv(int ch, uint16_t flv) {
    if (!bad(ch)) {
        put(ch, AL_SH_FLV, flv);
    }
}

/* Envelope rate words of voice ch. */
void al_sh_rates(int ch, uint16_t r40, uint16_t r44) {
    if (!bad(ch)) {
        put(ch, AL_SH_R40, r40);
        put(ch, AL_SH_R44, r44);
    }
}

/* Pitch word of voice ch. */
void al_sh_pitch(int ch, uint16_t word) {
    if (!bad(ch)) {
        put(ch, AL_SH_PITCH, word);
    }
}

/* The copy of slot of voice ch; 0 out of range. */
uint16_t al_sh_get(int ch, unsigned slot) {
    return bad(ch) || slot >= AL_SH_SLOTS ? 0 : sh[ch][slot];
}

/* Writes voice ch's dirty words into the open batch, closing it and opening another every BATCH
 * writes. ctx: the open lock; n: writes in this batch; total: all writes. Marks them known. */
static void voice_out(int ch, g2_ctx_t *ctx, unsigned *n, unsigned *total) {
    uint8_t d = dirty[ch];
    for (unsigned s = 0; d; ++s) {
        if (!(d & (1u << s))) {
            continue;
        }
        d &= (uint8_t)~(1u << s);
        unsigned words = s == AL_SH_FLV ? FLV_WORDS : 1u;
        for (unsigned k = 0; k < words; ++k) {
            if (*n == BATCH) {
                FIFO_WAIT();
                UNLOCK(*ctx);
                *ctx = LOCK();
                *n = 0;
            }
            WR(AICA_VOICE_OFF(ch, slot_off[s] + 4u * k), sh[ch][s]);
            ++*n;
            ++*total;
        }
    }
    known[ch] |= dirty[ch];
    dirty[ch] = 0;
}

/* Writes voice ch's dirty words in one lock; returns the G2 writes. */
unsigned al_sh_flush_voice(int ch) {
    if (bad(ch) || !dirty[ch]) {
        return 0;
    }
    unsigned n = 0;
    unsigned total = 0;
    g2_ctx_t ctx = LOCK();
    voice_out(ch, &ctx, &n, &total);
    FIFO_WAIT();
    UNLOCK(ctx);
    return total;
}

/* Writes every voice's dirty words, locking only when there are any; returns the G2 writes. */
unsigned al_sh_flush(void) {
    unsigned n = 0;
    unsigned total = 0;
    int ch = 0;
    while (ch < AL_SH_VOICES && !dirty[ch]) {
        ++ch;
    }
    if (ch == AL_SH_VOICES) {
        return 0;
    }
    g2_ctx_t ctx = LOCK();
    for (; ch < AL_SH_VOICES; ++ch) {
        if (dirty[ch]) {
            voice_out(ch, &ctx, &n, &total);
        }
    }
    FIFO_WAIT();
    UNLOCK(ctx);
    return total;
}
