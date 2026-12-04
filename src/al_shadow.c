/* Audio Lab shadow registers, see al_shadow.h. KOS path: g2_lock, g2_write_32_raw, g2_fifo_wait, g2_unlock. No G2 read anywhere in this file.
 * AL_HOST builds it for the host check (tools/al_host_check.c): the G2 calls become host functions that record the writes. */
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

static const uint8_t slot_off[AL_SH_SLOTS] = { 0x18, AICA_V_SEND, AICA_V_DIRECT, AICA_V_LPF, 0x2C, 0x40, 0x44 };

static uint16_t sh[AL_SH_VOICES][AL_SH_SLOTS];
static uint8_t dirty[AL_SH_VOICES];      /* bit per slot: to be written */
static uint8_t known[AL_SH_VOICES];      /* bit per slot: the chip holds sh[][] */

static inline int bad(int ch) { return (unsigned)ch >= AL_SH_VOICES; }

static void put(int ch, unsigned s, uint16_t v) {
    uint8_t b = (uint8_t)(1u << s);
    if ((known[ch] & b) && sh[ch][s] == v) return;
    sh[ch][s] = v;
    dirty[ch] |= b;
}

void al_sh_kos_start(int ch) {
    if (bad(ch)) return;
    for (unsigned s = 0; s < AL_SH_SLOTS; ++s) sh[ch][s] = 0;
    sh[ch][AL_SH_LPF] = 0x0024u;         /* KOS aica.c play(): CHNREG8(ch, 40) = 0x24; TL byte comes from vol, always set by us before use */
    sh[ch][AL_SH_DIRECT] = 0x0F00u;      /* CHNREG8(ch, 37) = 0xf; pan byte always set by us before use */
    known[ch] = 0;
    dirty[ch] = 0;
}

void al_sh_send(int ch, uint16_t word) { if (!bad(ch)) put(ch, AL_SH_SEND, word); }
void al_sh_direct(int ch, int disdl, int dipan) { if (!bad(ch)) put(ch, AL_SH_DIRECT, (uint16_t)((((unsigned)disdl & 0xFu) << 8) | ((unsigned)dipan & 0x1Fu))); }
void al_sh_tl(int ch, int tl) { if (!bad(ch)) put(ch, AL_SH_LPF, (uint16_t)((sh[ch][AL_SH_LPF] & 0x00FFu) | (((unsigned)tl & 0xFFu) << 8))); }
void al_sh_lpf(int ch, int on, int q) { if (!bad(ch)) put(ch, AL_SH_LPF, (uint16_t)((sh[ch][AL_SH_LPF] & 0xFFC0u) | (on ? 0u : 0x20u) | ((unsigned)q & 0x1Fu))); }
void al_sh_flv(int ch, uint16_t flv) { if (!bad(ch)) put(ch, AL_SH_FLV, flv); }
void al_sh_rates(int ch, uint16_t r40, uint16_t r44) { if (!bad(ch)) { put(ch, AL_SH_R40, r40); put(ch, AL_SH_R44, r44); } }
void al_sh_pitch(int ch, uint16_t word) { if (!bad(ch)) put(ch, AL_SH_PITCH, word); }

uint16_t al_sh_get(int ch, unsigned slot) { return bad(ch) || slot >= AL_SH_SLOTS ? 0 : sh[ch][slot]; }

/* one voice's dirty words into the open batch; n counts writes in the batch, total counts all */
static void voice_out(int ch, g2_ctx_t *ctx, unsigned *n, unsigned *total) {
    uint8_t d = dirty[ch];
    for (unsigned s = 0; d; ++s) {
        if (!(d & (1u << s))) continue;
        d &= (uint8_t)~(1u << s);
        unsigned words = s == AL_SH_FLV ? 5u : 1u;
        for (unsigned k = 0; k < words; ++k) {
            if (*n == BATCH) { FIFO_WAIT(); UNLOCK(*ctx); *ctx = LOCK(); *n = 0; }
            WR(AICA_VOICE_OFF(ch, slot_off[s] + 4u * k), sh[ch][s]);
            ++*n;
            ++*total;
        }
    }
    known[ch] |= dirty[ch];
    dirty[ch] = 0;
}

unsigned al_sh_flush_voice(int ch) {
    if (bad(ch) || !dirty[ch]) return 0;
    unsigned n = 0, total = 0;
    g2_ctx_t ctx = LOCK();
    voice_out(ch, &ctx, &n, &total);
    FIFO_WAIT();
    UNLOCK(ctx);
    return total;
}

unsigned al_sh_flush(void) {
    unsigned n = 0, total = 0;
    int ch = 0;
    while (ch < AL_SH_VOICES && !dirty[ch]) ++ch;
    if (ch == AL_SH_VOICES) return 0;
    g2_ctx_t ctx = LOCK();
    for (; ch < AL_SH_VOICES; ++ch)
        if (dirty[ch]) voice_out(ch, &ctx, &n, &total);
    FIFO_WAIT();
    UNLOCK(ctx);
    return total;
}
