/* DSP boot probe and loader, see knock_dsp.h. */
#include <stdio.h>
#include <string.h>
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/spu.h>
#include "aica_reg.h"
#include "knock_data.h"
#include "knock_dsp.h"

#define RING_BYTES   0x10000u       /* 32768 words, RBL = 2 */
#define RING_A       0x030000u
#define RING_B       0x0C0000u
#define FILLER_BYTES 0x080000u
#define RBP_PROBE    0x060u         /* 0x60 * 2 KB = RING_A, 0x60 * 8 KB = RING_B */
#define GUARD_BYTES  0x1000u
#define PROBE2_MS    800            /* 35280 samples: one full lap of the 32768-word ring */

#define SLICE_BYTES  0x400u         /* 1,024 B per run-time clear slice */

#define NZ_FAIL      0xFFFFFFFFu

static uint32_t ring_base;
static int dsp_good;
static int gate_open = 1;          /* B mute closes both outputs; presets and start respect it */

static uint32_t nonzero_words(uint32_t addr, uint32_t bytes) {
    enum { WIN = 4096 };                                         /* 4 KB read window, allocated for this call only */
    uint16_t *buf = memalign(32, WIN);
    if (!buf) return NZ_FAIL;                                    /* the caller checks every result for this value before it adds or compares */
    uint32_t n = 0;
    for (uint32_t o = 0; o < bytes; o += WIN) {
        spu_memread(buf, addr + o, WIN);
        for (unsigned i = 0; i < WIN / 2; ++i) n += buf[i] != 0;
    }
    free(buf);
    return n;
}

static uint32_t word_at(uint32_t addr) {
    uint16_t w[16] __attribute__((aligned(32)));
    spu_memread(w, addr & ~31u, sizeof(w));
    return w[(addr & 31u) / 2];
}

static void zero_ram(uint32_t addr, uint32_t bytes) {
    spu_memset_sq(addr, 0, bytes);
}

/* Run-time ring clear: 64 slices of 1,024 B, one spu_memset_sq each, 1 ms sleep between (about 64 ms in all). spu_memset_sq holds g2_lock (interrupts off,
 * KOS spu.c) for the whole call: about 0.2 ms per slice at 5.7 MB/s (ESTIMATE), so the 1 kHz tick and a draw thread waiting on the SQ mutex lose at most one slice. The caller has stopped the DSP program first. */
static void zero_ring_sliced(void) {
    for (uint32_t o = 0; o < RING_BYTES; o += SLICE_BYTES) {
        spu_memset_sq(ring_base + o, 0, SLICE_BYTES);
        thd_sleep(1);
    }
}

static void clear_state(void) {                 /* TEMP 128 and MEMS 32 words */
    uint32_t z[128] = {0};
    aica_dsp_write(AICA_DSP_TEMP, z, 128);
    aica_dsp_write(AICA_DSP_MEMS, z, 32);
}

static int fail(const char *why, uint32_t a, uint32_t b) {
    aica_dsp_mpro_zero();
    if (a) snd_mem_free(a);
    if (b) snd_mem_free(b);
    printf("KS: DSP probe failed (%s), reverb and encode OFF\n", why);
    return -1;
}

int ks_dsp_boot(void) {
    uint32_t a = snd_mem_malloc(RING_BYTES);
    uint32_t f = snd_mem_malloc(FILLER_BYTES);
    uint32_t b = snd_mem_malloc(RING_BYTES);
    if (f) snd_mem_free(f);
    if (a != RING_A || f != RING_A + RING_BYTES || b != RING_B) {
        printf("KS: ring alloc gave A 0x%lX filler 0x%lX B 0x%lX\n", (unsigned long)a, (unsigned long)f, (unsigned long)b);
        return fail("allocator placement", a, b);
    }
    aica_dsp_mpro_zero();
    zero_ram(RING_A, RING_BYTES + GUARD_BYTES);
    zero_ram(RING_B, RING_BYTES + GUARD_BYTES);

    /* All 128 TEMP words hold the marker; step 0 of the probe program multiplies it by 0.5, step 1 writes the result with TABLE = 1 to RBP + MADRS[0] words.
     * Relative test (rule 4, wiki/methods/dsp-probe-safety.md) FIRST, as its own step: does TABLE = 1 add RBP (flycast dsp_interp.cpp, REPORTED), or is it absolute?
     * The offset is 0xD000 bytes: a ring window if relative, and if absolute the unused program area of the KOS driver (image 3,360 B, stack top 0xB000, queues from 0x10000),
     * so a wrong guess cannot hit live driver data. The word at 0x0D000 is read before and after. */
    uint32_t t[128];
    for (unsigned i = 0; i < 128; ++i) t[i] = KS_PROBE_TEMP;
    aica_dsp_write(AICA_DSP_TEMP, t, 128);
    const uint16_t coef = KS_PROBE_COEF;
    aica_dsp_coef_load(0, &coef, 1);
    aica_dsp_ring_set(RBP_PROBE, AICA_RING_RBL_32K);
    uint16_t madrs = KS_PROBE_REL0;
    uint32_t drv_before = word_at(KS_PROBE_REL0 * 2u);
    aica_dsp_madrs_load(0, &madrs, 1);
    aica_dsp_mpro_load(ks_probe_mpro_rel, 2);
    thd_sleep(40);
    aica_dsp_mpro_zero();
    uint32_t drv_after = word_at(KS_PROBE_REL0 * 2u);
    uint32_t set_a = nonzero_words(RING_A, RING_BYTES), set_b = nonzero_words(RING_B, RING_BYTES);
    if (set_a == NZ_FAIL || set_b == NZ_FAIL) return fail("no RAM for the read window", a, b);
    uint32_t sets = set_a + set_b;
    uint32_t wa0 = word_at(RING_A + KS_PROBE_REL0 * 2u), wb0 = word_at(RING_B + KS_PROBE_REL0 * 2u);
    printf("KS: relative test: A+0xD000 = 0x%04lX, B+0xD000 = 0x%04lX, %lu words set in both rings, driver word 0x%04lX -> 0x%04lX\n",
           (unsigned long)wa0, (unsigned long)wb0, (unsigned long)sets, (unsigned long)drv_before, (unsigned long)drv_after);
    if (drv_after != drv_before) return fail("TABLE = 1 landed at an absolute address (unused driver space), it is not RBP-relative", a, b);
    if (sets != 1 || (!wa0 && !wb0)) return fail("TABLE = 1 relative test", a, b);

    /* probe 1: ring base unit, a different offset (0xC000) after both rings are zeroed again, so the first marker cannot be read twice. */
    zero_ram(RING_A, RING_BYTES + GUARD_BYTES);
    zero_ram(RING_B, RING_BYTES + GUARD_BYTES);
    madrs = KS_PROBE_REL;
    aica_dsp_madrs_load(0, &madrs, 1);
    aica_dsp_mpro_load(ks_probe_mpro_rel, 2);
    thd_sleep(40);
    aica_dsp_mpro_zero();
    uint32_t wa = word_at(RING_A + KS_PROBE_REL * 2u), wb = word_at(RING_B + KS_PROBE_REL * 2u);
    uint32_t na = nonzero_words(RING_A, RING_BYTES), nb = nonzero_words(RING_B, RING_BYTES);
    if (na == NZ_FAIL || nb == NZ_FAIL) return fail("no RAM for the read window", a, b);
    printf("KS: probe 1 marker at A+0xC000 = 0x%04lX (%lu words set in A), at B+0xC000 = 0x%04lX (%lu in B), model 0x%04X\n",
           (unsigned long)wa, (unsigned long)na, (unsigned long)wb, (unsigned long)nb, KS_PROBE_WORD);
    uint32_t other;
    if (wa && !wb && na == 1 && nb == 0) { ring_base = RING_A; other = RING_B; printf("KS: ring base unit 2 KB, ring A 0x%lX\n", (unsigned long)ring_base); }
    else if (wb && !wa && nb == 1 && na == 0) { ring_base = RING_B; other = RING_A; printf("KS: ring base unit 8 KB, ring B 0x%lX\n", (unsigned long)ring_base); }
    else return fail("ring base marker", a, b);

    /* probe 2: ring length. Writes move with the ring counter, so one lap covers every word of a 32768-word ring and nothing outside it. */
    zero_ram(ring_base, RING_BYTES + GUARD_BYTES);
    const uint16_t madrs0 = 0;
    aica_dsp_madrs_load(0, &madrs0, 1);
    aica_dsp_ring_set(RBP_PROBE, AICA_RING_RBL_32K);
    aica_dsp_mpro_load(ks_probe_mpro, 2);
    thd_sleep(PROBE2_MS);
    aica_dsp_mpro_zero();
    uint32_t in = nonzero_words(ring_base, RING_BYTES);
    uint32_t guard = nonzero_words(ring_base + RING_BYTES, GUARD_BYTES);
    uint32_t away = nonzero_words(other, RING_BYTES);
    if (in == NZ_FAIL || guard == NZ_FAIL || away == NZ_FAIL) return fail("no RAM for the read window", a, b);
    printf("KS: probe 2 words written in ring %lu of 32768, in the 4 KB after it %lu, in the other ring %lu\n", (unsigned long)in, (unsigned long)guard, (unsigned long)away);
    if (in != 32768u || guard || away) return fail("ring length", a, b);

    zero_ram(ring_base, RING_BYTES);
    clear_state();
    snd_mem_free(other == RING_A ? a : b);
    dsp_good = 1;
    return 0;
}

int ks_dsp_ok(void) { return dsp_good; }

static void load_tables(const uint16_t *coef, const uint16_t *madrs) {
    aica_dsp_coef_load(0, coef, KS_STEPS);
    aica_dsp_madrs_load(0, madrs, KS_MADRS);
}

static void load_preset(unsigned p) {
    load_tables(ks_coef[p], ks_madrs[p]);
}

static void outputs(unsigned level) {
    aica_fx_bus(0, level, 0x1Fu);        /* EFREG 0 = Lt, full left */
    aica_fx_bus(1, level, 0x0Fu);        /* EFREG 1 = Rt, full right */
}

void ks_dsp_start(unsigned preset) {
    if (!dsp_good) return;
    gate_open = 1;
    outputs(0);
    aica_dsp_mpro_zero();
    clear_state();
    zero_ring_sliced();
    aica_dsp_ring_set(RBP_PROBE, AICA_RING_RBL_32K);
    load_preset(preset);
    aica_dsp_mpro_load(ks_mpro, KS_STEPS);
    outputs(15);
}

void ks_dsp_gate(int open) {
    if (!dsp_good) return;
    if (open) { gate_open = 1; outputs(15); }
    else { gate_open = 0; ks_dsp_fade(); }
}

void ks_dsp_fade(void) {
    if (!dsp_good) return;
    for (int s = 14; s >= 0; --s) {
        outputs((unsigned)s);
        thd_sleep(5);
    }
}

void ks_dsp_preset(unsigned preset) {
    if (!dsp_good) return;
    aica_dsp_mpro_zero();                    /* program stopped: during the 64 ms sliced clear the old tail must not write back into cleared slices */
    zero_ring_sliced();
    clear_state();
    load_preset(preset);
    aica_dsp_mpro_load(ks_mpro, KS_STEPS);
    outputs(gate_open ? 15 : 0);
}

void ks_dsp_tables(const uint16_t *coef, const uint16_t *madrs) {
    if (!dsp_good) return;
    aica_dsp_mpro_zero();                    /* same order as ks_dsp_preset */
    zero_ring_sliced();
    clear_state();
    load_tables(coef, madrs);
    aica_dsp_mpro_load(ks_mpro, KS_STEPS);
    outputs(gate_open ? 15 : 0);
}

void ks_dsp_coef_live(unsigned first, const uint16_t *v13, unsigned n) {
    if (!dsp_good) return;
    aica_dsp_coef_load(first, v13, n);
}

void ks_dsp_stop(void) {
    outputs(0);
    aica_dsp_mpro_zero();
}
