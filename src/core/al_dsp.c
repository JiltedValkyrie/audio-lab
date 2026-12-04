/* al_dsp.c: Audio Lab DSP boot probe and loader, see al_dsp.h.
 *
 * Holds the ring's base, the probe result and the gate. The boot probe allocates two candidate
 * rings, writes markers with two-step DSP programs and reads sound RAM back to check placement,
 * the TABLE = 1 base, the ring base unit and the ring length; then it frees the unused ring. The
 * loader stops the program, clears the ring in slices, loads the tables and restarts it.
 * KOS path: snd_mem_malloc / snd_mem_free, spu_memread, spu_memset_sq, thd_sleep; DSP registers
 * through aica_reg.c.
 *
 * Use: the functions of al_dsp.h.
 */
#include <stdio.h>
#include <string.h>
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/spu.h>
#include "aica_reg.h"
#include "al_dsp_data.h"
#include "al_dsp.h"

#define RING_BYTES   0x10000u       /* 32768 words, RBL = 2 */
#define RING_A       0x030000u
#define RING_B       0x0C0000u
#define FILLER_BYTES 0x080000u
#define RBP_PROBE    0x060u         /* RING_A in the small base unit, RING_B in the large */
#define GUARD_BYTES  0x1000u
#define PROBE2_MS    800            /* one full lap of the 32768-word ring */
#define RING_WORDS   32768u
#define PROBE_MS     40             /* a marker probe's run time */
#define TEMP_WORDS   128
#define MEMS_WORDS   32
#define OUT_FULL     15u            /* output level: full */
#define FADE_STEP_MS 5

#define SLICE_BYTES  0x400u         /* run-time clear slice */

#define NZ_FAIL      0xFFFFFFFFu

static uint32_t ring_base;
static int dsp_good;
static int gate_open = 1;          /* the mute closes both outputs; start and tables respect it */

/* Count of non-zero 16-bit words in sound RAM addr..addr + bytes, read through a window on the
 * heap. NZ_FAIL when the window cannot be allocated; every caller checks for it first. */
static uint32_t nonzero_words(uint32_t addr, uint32_t bytes) {
    enum { WIN = 4096 };
    uint16_t *buf = memalign(32, WIN);
    if (!buf) {
        return NZ_FAIL;
    }
    uint32_t n = 0;
    for (uint32_t o = 0; o < bytes; o += WIN) {
        spu_memread(buf, addr + o, WIN);
        for (unsigned i = 0; i < WIN / 2; ++i) {
            n += buf[i] != 0;
        }
    }
    free(buf);
    return n;
}

/* The 16-bit word at sound RAM address addr (read as its aligned 32 B line). */
static uint32_t word_at(uint32_t addr) {
    uint16_t w[16] __attribute__((aligned(32)));
    spu_memread(w, addr & ~31u, sizeof(w));
    return w[(addr & 31u) / 2];
}

/* Zeroes sound RAM addr..addr + bytes in one call. */
static void zero_ram(uint32_t addr, uint32_t bytes) {
    spu_memset_sq(addr, 0, bytes);
}

/* Run-time ring clear in SLICE_BYTES slices with a 1 ms sleep between: spu_memset_sq holds
 * g2_lock (interrupts off) for a whole call, so a slice keeps that short. The caller has stopped
 * the DSP program first. */
static void zero_ring_sliced(void) {
    for (uint32_t o = 0; o < RING_BYTES; o += SLICE_BYTES) {
        spu_memset_sq(ring_base + o, 0, SLICE_BYTES);
        thd_sleep(1);
    }
}

/* Zeroes the DSP's TEMP and MEMS words. */
static void clear_state(void) {
    uint32_t z[TEMP_WORDS] = {0};
    aica_dsp_write(AICA_DSP_TEMP, z, TEMP_WORDS);
    aica_dsp_write(AICA_DSP_MEMS, z, MEMS_WORDS);
}

/* Probe failure: zeroes the program, frees the rings a and b (0 = none), prints why. Returns -1. */
static int fail(const char *why, uint32_t a, uint32_t b) {
    aica_dsp_mpro_zero();
    if (a) {
        snd_mem_free(a);
    }
    if (b) {
        snd_mem_free(b);
    }
    printf("KS: DSP probe failed (%s), reverb and encode OFF\n", why);
    return -1;
}

/* Places the two rings, then the relative test, probe 1 (base unit) and probe 2 (length); keeps
 * the ring that passed. Returns 0, or -1 through fail(). */
int al_dsp_boot(void) {
    uint32_t a = snd_mem_malloc(RING_BYTES);
    uint32_t f = snd_mem_malloc(FILLER_BYTES);
    uint32_t b = snd_mem_malloc(RING_BYTES);
    if (f) {
        snd_mem_free(f);
    }
    if (a != RING_A || f != RING_A + RING_BYTES || b != RING_B) {
        printf("KS: ring alloc gave A 0x%lX filler 0x%lX B 0x%lX\n", (unsigned long)a,
               (unsigned long)f, (unsigned long)b);
        return fail("allocator placement", a, b);
    }
    aica_dsp_mpro_zero();
    zero_ram(RING_A, RING_BYTES + GUARD_BYTES);
    zero_ram(RING_B, RING_BYTES + GUARD_BYTES);

    /* Relative test first, as its own step: every TEMP word holds the marker; step 0 of the probe
     * program halves it, step 1 writes it with TABLE = 1 to RBP + MADRS[0] words. The offset is a
     * ring window if TABLE = 1 adds RBP, and unused driver space if it is absolute. The driver
     * word there is read before and after. */
    uint32_t t[TEMP_WORDS];
    for (unsigned i = 0; i < TEMP_WORDS; ++i) {
        t[i] = AL_PROBE_TEMP;
    }
    aica_dsp_write(AICA_DSP_TEMP, t, TEMP_WORDS);
    const uint16_t coef = AL_PROBE_COEF;
    aica_dsp_coef_load(0, &coef, 1);
    aica_dsp_ring_set(RBP_PROBE, AICA_RING_RBL_32K);
    uint16_t madrs = AL_PROBE_REL0;
    uint32_t drv_before = word_at(AL_PROBE_REL0 * 2u);
    aica_dsp_madrs_load(0, &madrs, 1);
    aica_dsp_mpro_load(al_probe_mpro_rel, 2);
    thd_sleep(PROBE_MS);
    aica_dsp_mpro_zero();
    uint32_t drv_after = word_at(AL_PROBE_REL0 * 2u);
    uint32_t set_a = nonzero_words(RING_A, RING_BYTES);
    uint32_t set_b = nonzero_words(RING_B, RING_BYTES);
    if (set_a == NZ_FAIL || set_b == NZ_FAIL) {
        return fail("no RAM for the read window", a, b);
    }
    uint32_t sets = set_a + set_b;
    uint32_t wa0 = word_at(RING_A + AL_PROBE_REL0 * 2u);
    uint32_t wb0 = word_at(RING_B + AL_PROBE_REL0 * 2u);
    printf("KS: relative test: A+0xD000 = 0x%04lX, B+0xD000 = 0x%04lX, %lu words set in both "
           "rings, driver word 0x%04lX -> 0x%04lX\n",
           (unsigned long)wa0, (unsigned long)wb0, (unsigned long)sets, (unsigned long)drv_before,
           (unsigned long)drv_after);
    if (drv_after != drv_before) {
        return fail("TABLE = 1 landed at an absolute address (unused driver space), it is not "
                    "RBP-relative", a, b);
    }
    if (sets != 1 || (!wa0 && !wb0)) {
        return fail("TABLE = 1 relative test", a, b);
    }

    /* Probe 1, ring base unit: another offset after both rings are zeroed again, so the first
     * marker cannot be read twice. */
    zero_ram(RING_A, RING_BYTES + GUARD_BYTES);
    zero_ram(RING_B, RING_BYTES + GUARD_BYTES);
    madrs = AL_PROBE_REL;
    aica_dsp_madrs_load(0, &madrs, 1);
    aica_dsp_mpro_load(al_probe_mpro_rel, 2);
    thd_sleep(PROBE_MS);
    aica_dsp_mpro_zero();
    uint32_t wa = word_at(RING_A + AL_PROBE_REL * 2u);
    uint32_t wb = word_at(RING_B + AL_PROBE_REL * 2u);
    uint32_t na = nonzero_words(RING_A, RING_BYTES);
    uint32_t nb = nonzero_words(RING_B, RING_BYTES);
    if (na == NZ_FAIL || nb == NZ_FAIL) {
        return fail("no RAM for the read window", a, b);
    }
    printf("KS: probe 1 marker at A+0xC000 = 0x%04lX (%lu words set in A), at B+0xC000 = 0x%04lX "
           "(%lu in B), model 0x%04X\n",
           (unsigned long)wa, (unsigned long)na, (unsigned long)wb, (unsigned long)nb,
           AL_PROBE_WORD);
    uint32_t other;
    if (wa && !wb && na == 1 && nb == 0) {
        ring_base = RING_A;
        other = RING_B;
        printf("KS: ring base unit 2 KB, ring A 0x%lX\n", (unsigned long)ring_base);
    } else if (wb && !wa && nb == 1 && na == 0) {
        ring_base = RING_B;
        other = RING_A;
        printf("KS: ring base unit 8 KB, ring B 0x%lX\n", (unsigned long)ring_base);
    } else {
        return fail("ring base marker", a, b);
    }

    /* Probe 2, ring length: writes move with the ring counter, so one lap covers every word of
     * the ring and nothing outside it. */
    zero_ram(ring_base, RING_BYTES + GUARD_BYTES);
    const uint16_t madrs0 = 0;
    aica_dsp_madrs_load(0, &madrs0, 1);
    aica_dsp_ring_set(RBP_PROBE, AICA_RING_RBL_32K);
    aica_dsp_mpro_load(al_probe_mpro, 2);
    thd_sleep(PROBE2_MS);
    aica_dsp_mpro_zero();
    uint32_t in = nonzero_words(ring_base, RING_BYTES);
    uint32_t guard = nonzero_words(ring_base + RING_BYTES, GUARD_BYTES);
    uint32_t away = nonzero_words(other, RING_BYTES);
    if (in == NZ_FAIL || guard == NZ_FAIL || away == NZ_FAIL) {
        return fail("no RAM for the read window", a, b);
    }
    printf("KS: probe 2 words written in ring %lu of 32768, in the 4 KB after it %lu, in the "
           "other ring %lu\n",
           (unsigned long)in, (unsigned long)guard, (unsigned long)away);
    if (in != RING_WORDS || guard || away) {
        return fail("ring length", a, b);
    }

    zero_ram(ring_base, RING_BYTES);
    clear_state();
    snd_mem_free(other == RING_A ? a : b);
    dsp_good = 1;
    return 0;
}

/* 1 when the boot probe passed. */
int al_dsp_ok(void) {
    return dsp_good;
}

/* Loads a room's COEF and MADRS words. */
static void load_tables(const uint16_t *coef, const uint16_t *madrs) {
    aica_dsp_coef_load(0, coef, AL_DSP_STEPS);
    aica_dsp_madrs_load(0, madrs, AL_DSP_MADRS);
}

/* Both DSP outputs to level (0..15). */
static void outputs(unsigned level) {
    aica_fx_bus(0, level, 0x1Fu);        /* EFREG 0 = Lt, full left */
    aica_fx_bus(1, level, 0x0Fu);        /* EFREG 1 = Rt, full right */
}

/* Outputs closed, program and state cleared, ring cleared, tables and program loaded, outputs
 * open. Opens the gate. */
void al_dsp_start(const uint16_t *coef, const uint16_t *madrs) {
    if (!dsp_good) {
        return;
    }
    gate_open = 1;
    outputs(0);
    aica_dsp_mpro_zero();
    clear_state();
    zero_ring_sliced();
    aica_dsp_ring_set(RBP_PROBE, AICA_RING_RBL_32K);
    load_tables(coef, madrs);
    aica_dsp_mpro_load(al_mpro, AL_DSP_STEPS);
    outputs(OUT_FULL);
}

/* Opens the outputs, or fades them and keeps them closed. */
void al_dsp_gate(int open) {
    if (!dsp_good) {
        return;
    }
    if (open) {
        gate_open = 1;
        outputs(OUT_FULL);
    } else {
        gate_open = 0;
        al_dsp_fade();
    }
}

/* Steps both outputs from 14 to 0, FADE_STEP_MS apart. */
void al_dsp_fade(void) {
    if (!dsp_good) {
        return;
    }
    for (int s = 14; s >= 0; --s) {
        outputs((unsigned)s);
        thd_sleep(FADE_STEP_MS);
    }
}

/* Program stopped (the old tail must not write back into cleared slices), ring and state
 * cleared, tables and program loaded, outputs back to the gate. */
void al_dsp_tables(const uint16_t *coef, const uint16_t *madrs) {
    if (!dsp_good) {
        return;
    }
    aica_dsp_mpro_zero();
    zero_ring_sliced();
    clear_state();
    load_tables(coef, madrs);
    aica_dsp_mpro_load(al_mpro, AL_DSP_STEPS);
    outputs(gate_open ? OUT_FULL : 0);
}

/* COEF words while the program runs. */
void al_dsp_coef_live(unsigned first, const uint16_t *v13, unsigned n) {
    if (!dsp_good) {
        return;
    }
    aica_dsp_coef_load(first, v13, n);
}

/* Outputs closed and program zeroed (no gate or probe check). */
void al_dsp_stop(void) {
    outputs(0);
    aica_dsp_mpro_zero();
}
