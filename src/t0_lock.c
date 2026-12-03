/* T0 lock null test (F-AUD-T0): do two voices key on in the same sample?
 * Voice P plays a 3675 Hz tone (12 samples a cycle, PCM16, loop), voice N plays the same tone negated. Both at the same level, both centre.
 * Locked: P + N cancel and the output is near silent. One sample apart is 30 deg at this pitch: residual 2 sin(15 deg) = 0.52 of P, 5.7 dB under REF.
 * Phases (3 s each, 1 s silence between, the list runs twice):
 *   REF    P alone                           level reference
 *   NULL1  P + N, ONE KYONEX write           Q64 method (aica_keyon_single)
 *   NULL2  P + N, a KYONEX write per voice   how KOS aica_sync_play keys (aica_keyon_each)
 *   CAL    P + N1, N1 = N shifted 1 sample   the known 1-sample error; what an unlocked pair sounds like
 * Pass: NULL1 and NULL2 at least 20 dB under CAL (offset under 0.1 sample). A NULL level near CAL means one sample (or more) of offset. Judge by recording the line out and comparing levels.
 * Cost: RAM ~4 KB (3 x 2400 B staging, freed after load), AICA RAM 7200 B (3 samples), AICA channels 2 of 64, no stream, no disc read, no PVR.
 * KOS path: snd_init, snd_mem_malloc + spu_memload (sample RAM), snd_sfx_chn_alloc, snd_sh4_to_aica with AICA_CMD_CHAN + AICA_CH_START_DELAY (voice set up, not keyed), snd_sfx_stop.
 * Direct path: aica_keyon_single / aica_keyon_each (src/aica_reg.c). Controller via maple, text via bfont on the framebuffer.
 * NOT RUN. Never boot an emulator for this: only a console says anything about key-on timing. */
#include <stdbool.h>
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/aica_comm.h>
#include <dc/spu.h>
#include <dc/biosfont.h>
#include <dc/maple/controller.h>
#include "aica_reg.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#define TONE_LEN    1200                    /* samples: 100 cycles of 12; 2400 B, a multiple of 32 */
#define TONE_BYTES  (TONE_LEN * 2)
#define PHASE_MS    3000
#define GAP_MS      1000
#define CYCLES      2
#define VOL         255
#define PAN_CENTRE  128

/* 20000 * sin(k * 30 deg), rounded. Exactly antisymmetric, so -tone is an exact negation (no -32768). */
static const int16_t tone12[12] = { 0, 10000, 17321, 20000, 17321, 10000, 0, -10000, -17321, -20000, -17321, -10000 };

static uint32_t base_p, base_n, base_n1;    /* sound RAM offsets */
static int chn_p = -1, chn_n = -1;

static uint32_t sample_load(int sign, int shift) {
    int16_t *buf = memalign(32, TONE_BYTES);
    if (!buf) return 0;
    for (int i = 0; i < TONE_LEN; ++i) buf[i] = (int16_t)(sign * tone12[(i + shift) % 12]);
    uint32_t at = snd_mem_malloc(TONE_BYTES);
    if (at) spu_memload(at, buf, TONE_BYTES);
    free(buf);
    return at;
}

/* Set a voice up without keying it. The ARM driver writes the registers when it gets to the queue entry; the caller waits for that. */
static void voice_setup(int chn, uint32_t base) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    aica_wr(AICA_VOICE_OFF(chn, AICA_V_SA_LO), 0xFFFF);     /* poison the SA word (a stopped voice, bases are 32-byte aligned): a stale match from the last phase cannot pass voice_ready */
    memset(tmp, 0, sizeof(tmp));
    cmd->cmd = AICA_CMD_CHAN;
    cmd->timestamp = 0;
    cmd->size = AICA_CMDSTR_CHANNEL_SIZE;
    cmd->cmd_id = chn;
    ch->cmd = AICA_CH_CMD_START | AICA_CH_START_DELAY;
    ch->base = base;
    ch->type = AICA_SM_16BIT;
    ch->length = TONE_LEN;
    ch->loop = 1;
    ch->loopstart = 0;
    ch->loopend = TONE_LEN;
    ch->freq = 44100;                       /* OCT 0, FNS 0: the sample plays at its own rate */
    ch->vol = VOL;
    ch->pan = PAN_CENTRE;
    snd_sh4_to_aica(tmp, cmd->size);
}

/* The ARM driver has set a voice up once its SA words match and KYONB is still 0. Both reads are G2 reads (stall, fine here). */
static bool voice_ready(int chn, uint32_t base) {
    uint32_t play = aica_rd(AICA_VOICE_OFF(chn, AICA_V_PLAY));
    return (play & AICA_PLAY_KYONB) == 0 &&
           (play & 0x7F) == ((base >> 16) & 0x7F) &&
           aica_rd(AICA_VOICE_OFF(chn, AICA_V_SA_LO)) == (base & 0xFFFF);
}

static bool wait_ready(int chn, uint32_t base) {
    for (int i = 0; i < 100; ++i) {          /* 100 ms */
        if (voice_ready(chn, base)) return true;
        thd_sleep(1);
    }
    return false;
}

static void both_stop(void) {
    snd_sfx_stop(chn_p);
    snd_sfx_stop(chn_n);
    thd_sleep(60);                           /* the ARM driver writes the stops; none of it lands while we key */
}

static bool quit_pressed(void) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    return st && (st->buttons & CONT_START);
}

/* returns false when START was pressed */
static bool wait_ms(int ms) {
    for (int t = 0; t < ms; t += 20) {
        if (quit_pressed()) return false;
        thd_sleep(20);
    }
    return true;
}

static void text(int row, const char *s) {
    bfont_draw_str_ex(vram_s + (24 + row * 28) * 640 + 24, 640, 0xFFFF, 0x0000, 16, true, s);
}

static void screen(const char *phase, const char *expect, int cycle) {
    char line[64];
    text(0, "T0 LOCK NULL TEST          ");
    snprintf(line, sizeof(line), "cycle %d of %d          ", cycle + 1, CYCLES);
    text(1, line);
    snprintf(line, sizeof(line), "%-30s", phase);
    text(3, line);
    snprintf(line, sizeof(line), "%-30s", expect);
    text(4, line);
    text(6, "START quits               ");
}

typedef struct {
    const char *name, *expect;
    uint32_t *base_n;                        /* which sample voice N plays; NULL = P alone */
    bool single;                             /* one KYONEX write (else one per voice) */
} phase_t;

static const phase_t phases[] = {
    { "REF: P alone",                 "level reference",                      NULL,     true  },
    { "NULL1: P+N, one KYONEX",       "quiet if locked",                      &base_n,  true  },
    { "NULL2: P+N, KYONEX each",      "quiet if locked",                      &base_n,  false },
    { "CAL: P+N1, 1 sample apart",    "5.7 dB under REF (known error)",       &base_n1, true  },
};

static bool run_phase(const phase_t *ph, int cycle) {
    screen(ph->name, ph->expect, cycle);
    printf("T0: cycle %d %s\n", cycle + 1, ph->name);

    voice_setup(chn_p, base_p);
    if (ph->base_n) voice_setup(chn_n, *ph->base_n);
    bool ok = wait_ready(chn_p, base_p) && (!ph->base_n || wait_ready(chn_n, *ph->base_n));
    if (!ok) {
        printf("T0: voice setup did not land in 100 ms, phase skipped (reason: SA words never matched)\n");
        both_stop();
        return wait_ms(GAP_MS);
    }
    thd_sleep(20);                           /* margin: the driver writes the rest of the voice after the SA words */

    uint8_t chs[2] = { (uint8_t)chn_p, (uint8_t)chn_n };
    unsigned n = ph->base_n ? 2 : 1;
    int rc = ph->single ? aica_keyon_single(chs, n) : aica_keyon_each(chs, n);
    if (rc) printf("T0: key-on refused (rc %d)\n", rc);

    bool go = wait_ms(PHASE_MS);
    both_stop();
    if (!go) return false;
    return wait_ms(GAP_MS);
}

int main(void) {
    vid_set_mode(DM_640x480, PM_RGB565);
    bfont_set_encoding(BFONT_CODE_ISO8859_1);

    if (snd_init() < 0) { printf("T0: snd_init failed\n"); return 1; }
    base_p = sample_load(+1, 0);
    base_n = sample_load(-1, 0);
    base_n1 = sample_load(-1, 1);
    chn_p = snd_sfx_chn_alloc();
    chn_n = snd_sfx_chn_alloc();
    printf("T0: sound RAM free %lu KB, P at 0x%lX, N at 0x%lX, N1 at 0x%lX, channels %d and %d\n",
           (unsigned long)(snd_mem_available() / 1024), (unsigned long)base_p, (unsigned long)base_n, (unsigned long)base_n1, chn_p, chn_n);
    if (!base_p || !base_n || !base_n1 || chn_p < 0 || chn_n < 0) {
        printf("T0: sample or channel allocation failed, test not run\n");
        text(0, "T0: allocation failed");
        thd_sleep(3000);
        return 1;
    }

    bool go = true;
    for (int cycle = 0; go && cycle < CYCLES; ++cycle)
        for (unsigned i = 0; go && i < sizeof(phases) / sizeof(phases[0]); ++i)
            go = run_phase(&phases[i], cycle);

    text(0, go ? "T0 DONE                    " : "T0 STOPPED                 ");
    printf("T0: %s\n", go ? "done" : "stopped by START");
    both_stop();
    snd_sfx_chn_free(chn_p);
    snd_sfx_chn_free(chn_n);
    snd_mem_free(base_p);
    snd_mem_free(base_n);
    snd_mem_free(base_n1);
    thd_sleep(1500);
    return 0;
}
