/* aica_reg.c: AICA register layer, see aica_reg.h.
 *
 * Reads and writes register words over G2, does read-modify-write for the per-voice setters,
 * keys voices on and off in one locked burst, and packs the DSP tables (MPRO, COEF, MADRS) into
 * register words written in FIFO-checked batches of 8.
 * KOS path: g2_read_32, g2_write_32, g2_write_32_raw, g2_write_block_32, g2_fifo_wait,
 * g2_lock / g2_unlock.
 *
 * Use: the functions of aica_reg.h.
 */
#include <kos.h>
#include <dc/g2bus.h>
#include "aica_reg.h"

#define G2_BATCH  8u                     /* words a FIFO check */
#define MPRO_PIECES 4u                   /* 16-bit pieces a step */
#define MPRO_STRIDE 16u                  /* bytes a step */
#define WORD_BYTES  4u                   /* one register word on G2 */

/* Register word at off, low 16 bits. */
uint32_t aica_rd(uint32_t off) {
    return g2_read_32(AICA_REG_BASE + off) & 0xFFFFu;
}

/* Writes v to the register word at off. */
void aica_wr(uint32_t off, uint32_t v) {
    g2_write_32(AICA_REG_BASE + off, v);
}

/* Word w of voice ch: the bits in mask from val, the rest kept. */
static void voice_rmw(int ch, uint32_t w, uint32_t mask, uint32_t val) {
    uint32_t o = AICA_VOICE_OFF(ch, w);
    aica_wr(o, (aica_rd(o) & ~mask) | (val & mask));
}

/* DISDL and DIPAN of voice ch. */
void aica_voice_direct(int ch, int disdl, int dipan) {
    voice_rmw(ch, AICA_V_DIRECT, 0x0F1Fu, ((uint32_t)disdl << 8) | (uint32_t)dipan);
}

/* TL of voice ch. */
void aica_voice_tl(int ch, int tl) {
    voice_rmw(ch, AICA_V_LPF, 0xFF00u, (uint32_t)tl << 8);
}

/* Low-pass on and Q of voice ch. */
void aica_voice_lpf(int ch, int on, int q) {
    voice_rmw(ch, AICA_V_LPF, 0x003Fu, (on ? 0u : 0x20u) | ((uint32_t)q & 0x1Fu));
}

/* Word 0x20 of voice ch as given. */
void aica_voice_send_raw(int ch, uint32_t word) {
    aica_wr(AICA_VOICE_OFF(ch, AICA_V_SEND), word);
}

/* Both key-on forms read every PLAY word first, then write inside one g2_lock so no IRQ or G2 DMA
 * sits between the writes. This one: KYONB on every voice, then one KYONEX write. */
int aica_keyon_single(const uint8_t *chs, unsigned n) {
    uint32_t w[AICA_KEY_MAX];
    if (!chs || n == 0 || n > AICA_KEY_MAX) {
        return -1;
    }
    for (unsigned i = 0; i < n; ++i) {
        w[i] = aica_rd(AICA_VOICE_OFF(chs[i], AICA_V_PLAY)) & ~(AICA_PLAY_KYONEX | AICA_PLAY_KYONB);
    }

    g2_ctx_t ctx = g2_lock();
    for (unsigned i = 0; i < n; ++i) {
        g2_write_32_raw(AICA_REG_BASE + AICA_VOICE_OFF(chs[i], AICA_V_PLAY),
                        w[i] | AICA_PLAY_KYONB);
    }
    g2_write_32_raw(AICA_REG_BASE + AICA_VOICE_OFF(chs[0], AICA_V_PLAY),
                    w[0] | AICA_PLAY_KYONB | AICA_PLAY_KYONEX);
    g2_fifo_wait();
    g2_unlock(ctx);
    return 0;
}

/* KYONB and KYONEX written on each voice in turn. */
int aica_keyon_each(const uint8_t *chs, unsigned n) {
    uint32_t w[AICA_KEY_MAX];
    if (!chs || n == 0 || n > AICA_KEY_MAX) {
        return -1;
    }
    for (unsigned i = 0; i < n; ++i) {
        w[i] = aica_rd(AICA_VOICE_OFF(chs[i], AICA_V_PLAY)) & ~(AICA_PLAY_KYONEX | AICA_PLAY_KYONB);
    }

    g2_ctx_t ctx = g2_lock();
    for (unsigned i = 0; i < n; ++i) {
        g2_write_32_raw(AICA_REG_BASE + AICA_VOICE_OFF(chs[i], AICA_V_PLAY),
                        w[i] | AICA_PLAY_KYONB | AICA_PLAY_KYONEX);
    }
    g2_fifo_wait();
    g2_unlock(ctx);
    return 0;
}

/* Key-off twin of aica_keyon_single: KYONB cleared on every voice, then one KYONEX write (the
 * strobe is global, so a per-voice stop strobes once a voice). */
int aica_keyoff_single(const uint8_t *chs, unsigned n) {
    uint32_t w[AICA_KEY_MAX];
    if (!chs || n == 0 || n > AICA_KEY_MAX) {
        return -1;
    }
    for (unsigned i = 0; i < n; ++i) {
        w[i] = aica_rd(AICA_VOICE_OFF(chs[i], AICA_V_PLAY)) & ~(AICA_PLAY_KYONEX | AICA_PLAY_KYONB);
    }

    g2_ctx_t ctx = g2_lock();
    for (unsigned i = 0; i < n; ++i) {
        g2_write_32_raw(AICA_REG_BASE + AICA_VOICE_OFF(chs[i], AICA_V_PLAY), w[i]);
    }
    g2_write_32_raw(AICA_REG_BASE + AICA_VOICE_OFF(chs[0], AICA_V_PLAY), w[0] | AICA_PLAY_KYONEX);
    g2_fifo_wait();
    g2_unlock(ctx);
    return 0;
}

/* n words from w to off, G2_BATCH at a time, each batch followed by a FIFO wait. */
void aica_dsp_write(uint32_t off, const uint32_t *w, size_t n) {
    while (n) {
        size_t k = n < G2_BATCH ? n : G2_BATCH;
        g2_write_block_32(w, AICA_REG_BASE + off, k);
        g2_fifo_wait();
        w += k;
        off += (uint32_t)(k * WORD_BYTES);
        n -= k;
    }
}

/* MPRO step s lives at AICA_DSP_MPRO + s * MPRO_STRIDE; its four 16-bit pieces sit one word
 * apart, high piece first. Writes zero to every step. */
int aica_dsp_mpro_zero(void) {
    uint32_t z[AICA_DSP_STEPS * MPRO_PIECES] = {0};
    aica_dsp_write(AICA_DSP_MPRO, z, AICA_DSP_STEPS * MPRO_PIECES);
    return 0;
}

/* Splits each 64-bit step into its four pieces and writes all AICA_DSP_STEPS steps. */
int aica_dsp_mpro_load(const uint64_t *steps, unsigned n) {
    uint32_t w[AICA_DSP_STEPS * MPRO_PIECES];
    if (n > AICA_DSP_STEPS || (n && !steps)) {
        return -1;
    }
    for (unsigned s = 0; s < AICA_DSP_STEPS; ++s) {
        uint64_t v = s < n ? steps[s] : 0;
        w[s * MPRO_PIECES + 0] = (uint32_t)(v >> 48) & 0xFFFFu;
        w[s * MPRO_PIECES + 1] = (uint32_t)(v >> 32) & 0xFFFFu;
        w[s * MPRO_PIECES + 2] = (uint32_t)(v >> 16) & 0xFFFFu;
        w[s * MPRO_PIECES + 3] = (uint32_t)v & 0xFFFFu;
    }
    aica_dsp_write(AICA_DSP_MPRO, w, AICA_DSP_STEPS * MPRO_PIECES);
    return 0;
}

/* Reads the four pieces of step back into one 64-bit value. */
uint64_t aica_dsp_mpro_read(unsigned step) {
    uint64_t v = 0;
    if (step >= AICA_DSP_STEPS) {
        return 0;
    }
    for (unsigned i = 0; i < MPRO_PIECES; ++i) {
        v = (v << 16) | aica_rd(AICA_DSP_MPRO + step * MPRO_STRIDE + i * WORD_BYTES);
    }
    return v;
}

/* Places each 13-bit value in bits 15-3 and writes them from COEF word first. */
int aica_dsp_coef_load(unsigned first, const uint16_t *v13, unsigned n) {
    uint32_t w[AICA_DSP_COEF_N];
    if (first + n > AICA_DSP_COEF_N || (n && !v13)) {
        return -1;
    }
    for (unsigned i = 0; i < n; ++i) {
        w[i] = ((uint32_t)v13[i] << 3) & 0xFFF8u;
    }
    aica_dsp_write(AICA_DSP_COEF + first * WORD_BYTES, w, n);
    return 0;
}

/* Writes the values from MADRS word first. */
int aica_dsp_madrs_load(unsigned first, const uint16_t *v, unsigned n) {
    uint32_t w[AICA_DSP_MADRS_N];
    if (first + n > AICA_DSP_MADRS_N || (n && !v)) {
        return -1;
    }
    for (unsigned i = 0; i < n; ++i) {
        w[i] = v[i];
    }
    aica_dsp_write(AICA_DSP_MADRS + first * WORD_BYTES, w, n);
    return 0;
}

/* RBL and RBP into the ring register. */
void aica_dsp_ring_set(unsigned rbp, unsigned rbl) {
    aica_wr(AICA_RING_REG, ((rbl & 3u) << 13) | (rbp & 0xFFFu));
}

/* EFSDL and EFPAN of one MIXS bus; a bus out of range writes nothing. */
void aica_fx_bus(unsigned bus, unsigned efsdl, unsigned efpan) {
    if (bus >= AICA_FX_BUSES) {
        return;
    }
    aica_wr(AICA_FX_MIX_BASE + bus * WORD_BYTES, ((efsdl & 0xFu) << 8) | (efpan & 0x1Fu));
}
