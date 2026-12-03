/* T0 lock null test (F-AUD-T0): do two voices key on in the same sample?
 * Voice P plays a 1 kHz tone (PCM16 loop, 441 samples = 10 cycles exactly), voice N plays the same tone negated. Both at the same level, both centre.
 * Locked: P + N cancel and the output is near silent. One sample apart is 8.16 deg at 1 kHz: residual 2 sin(4.08 deg) = 0.142 of P, 16.9 dB under P.
 * Gentle by rule (owner): peak 1000 of 32767 = -30.3 dBFS, never louder; voices key on SILENT (TL 255), fade in over 300 ms, hold 2 s, fade out over 300 ms;
 * nothing starts without the A button; B mutes every voice at once.
 * The owner judges by EAR, so the order is faintest first: the volume is set from CAL, then the nulls, and REF (17 dB louder than CAL, the loudest part) comes last with a 1 s fade-in.
 * Phases, one A press each, the list repeats until START:
 *   CAL    P + N1, N1 = N shifted 1 sample   the known 1-sample error: what an unlocked pair leaves. Faint tone: set the volume here, clear but comfortable
 *   NULL1  P + N, ONE KYONEX write           Q64 method (aica_keyon_single)
 *   NULL2  P + N, a KYONEX write per voice   how KOS aica_sync_play keys (aica_keyon_each)
 *   REF    P alone                           level reference, the loudest
 * Numbers: P alone -30.3 dBFS. CAL residual -47.2 dBFS (-30.3 - 16.9). Pass on a line-out recording: NULL1 and NULL2 at least 20 dB under CAL, so -67 dBFS or lower.
 * Pass by ear: a NULL no louder than the room / TV / DAC noise floor and clearly under CAL. TV or DAC hiss can mask a NULL: a NULL that is audible but clearly quieter than CAL is still a partial result, not a fail.
 * (At 500 Hz the same test reads 4.08 deg, 0.071, -23.0 dB under P, CAL -53.3 dBFS, pass -73 dBFS: harder to read, so 1 kHz.)
 * TL is attenuation, 0 = full, 255 = most (what 255 means in dB is D4, OPEN): if 255 is not silent the key-on is still at least that far under -30 dBFS.
 * During a fade P and N are written one after the other, so their levels differ by one TL step for a few us: measure in the hold, not the fades.
 * Cost: RAM ~1 KB staging (freed after load), AICA RAM 2688 B (3 x 896 B), AICA channels 2 of 64, no stream, no disc read, no PVR.
 * KOS path: snd_init, snd_mem_malloc + spu_memload (sample RAM), snd_sfx_chn_alloc, snd_sh4_to_aica with AICA_CMD_CHAN + AICA_CH_START_DELAY (voice set up, not keyed), snd_sfx_stop.
 * Direct path: aica_keyon_single / aica_keyon_each / aica_voice_tl (src/aica_reg.c). SH4ZAM shz_sinf builds the tone once at start. Controller via maple, text via bfont.
 * NOT RUN. Never boot an emulator for this: only a console says anything about key-on timing. */
#include <stdbool.h>
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/aica_comm.h>
#include <dc/spu.h>
#include <dc/biosfont.h>
#include <dc/maple/controller.h>
#include <sh4zam/shz_sh4zam.h>
#include "aica_reg.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#define TONE_LEN     441                    /* samples: 10 cycles of 1 kHz at 44.1 kHz, so the loop seam is exact */
#define TONE_CYCLES  10
#define TONE_PEAK    1000                   /* of 32767: -30.3 dBFS */
#define TONE_ALLOC   896                    /* 882 B of tone, rounded up to 32-byte units */
#define FADE_MS      300
#define REF_FADE_MS  1000                   /* REF is 17 dB over CAL: a slow fade-in leaves time to hit B */
#define HOLD_MS      2000
#define STEP_MS      5                      /* TL write interval in a fade, and the pad poll interval */
#define TL_SILENT    255
#define TL_FULL      0
#define VOL          255
#define PAN_CENTRE   128

static int16_t tone[TONE_LEN];
static uint32_t base_p, base_n, base_n1;    /* sound RAM offsets */
static int chn_p = -1, chn_n = -1;

typedef enum { PAD_NONE, PAD_A, PAD_B, PAD_START } pad_t;

/* One edge per press: a held button is not a new press. */
static pad_t pad_poll(void) {
    static uint32_t prev;
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    uint32_t now = st ? st->buttons : 0;
    uint32_t down = now & ~prev;
    prev = now;
    if (down & CONT_START) return PAD_START;
    if (down & CONT_B) return PAD_B;
    if (down & CONT_A) return PAD_A;
    return PAD_NONE;
}

static void tone_build(void) {
    for (int i = 0; i < TONE_LEN; ++i)
        tone[i] = (int16_t)(TONE_PEAK * shz_sinf(2.0f * SHZ_F_PI * (float)(TONE_CYCLES * i) / (float)TONE_LEN));
}

static uint32_t sample_load(int sign, int shift) {
    int16_t *buf = memalign(32, TONE_ALLOC);
    if (!buf) return 0;
    memset(buf, 0, TONE_ALLOC);
    for (int i = 0; i < TONE_LEN; ++i) buf[i] = (int16_t)(sign * tone[(i + shift) % TONE_LEN]);   /* sign -1 is an exact negation: the peak is 1000, not -32768 */
    uint32_t at = snd_mem_malloc(TONE_ALLOC);
    if (at) spu_memload(at, buf, TONE_ALLOC);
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

static void both_tl(unsigned n, int tl) {
    aica_voice_tl(chn_p, tl);
    if (n > 1) aica_voice_tl(chn_n, tl);
}

/* B: every voice silent at once (TL first, a register write; the stop queue entries follow), then off. */
static void mute_all(void) {
    both_tl(2, TL_SILENT);
    snd_sfx_stop(chn_p);
    snd_sfx_stop(chn_n);
    thd_sleep(60);                           /* the ARM driver writes the stops before the next phase sets voices up */
}

/* A fade in TL steps of STEP_MS. Returns false when B or START cut it short (the caller mutes). */
static bool fade(unsigned n, int from, int to, int ms, pad_t *cut) {
    int steps = ms / STEP_MS;
    for (int s = 1; s <= steps; ++s) {
        both_tl(n, from + (to - from) * s / steps);
        thd_sleep(STEP_MS);
        pad_t p = pad_poll();
        if (p == PAD_B || p == PAD_START) { *cut = p; return false; }
    }
    return true;
}

static bool hold(pad_t *cut) {
    for (int t = 0; t < HOLD_MS; t += STEP_MS) {
        thd_sleep(STEP_MS);
        pad_t p = pad_poll();
        if (p == PAD_B || p == PAD_START) { *cut = p; return false; }
    }
    return true;
}

static void text(int row, const char *s) {
    char line[52];                           /* 640 px, 24 px margin, 12 px a character: 51 characters */
    snprintf(line, sizeof(line), "%-50s", s);
    bfont_draw_str_ex(vram_s + (24 + row * 28) * 640 + 24, 640, 0xFFFF, 0x0000, 16, true, line);
}

typedef struct {
    const char *name, *what, *hint;
    uint32_t *base_n;                        /* which sample voice N plays; NULL = P alone */
    bool single;                             /* one KYONEX write (else one per voice) */
    int fade_ms;                             /* fade in and out */
} phase_t;

/* By-ear order (owner judges by ear): the faintest first, so the volume is set from CAL, then the nulls, then the loudest last. */
static const phase_t phases[] = {
    { "CAL: P+N1, 1 sample apart",   "A faint tone should be audible.",           "Start LOW. Raise until clear but comfortable.", &base_n1, true,  FADE_MS },
    { "NULL1: P+N, one KYONEX",      "Should be silent or far quieter than CAL.", "Same volume. Louder than CAL = not locked.",     &base_n,  true,  FADE_MS },
    { "NULL2: P+N, KYONEX each",     "Should be silent or far quieter than CAL.", "Same volume. Louder than CAL = not locked.",     &base_n,  false, FADE_MS },
    { "REF: P alone",                "The LOUDEST part, 17 dB over CAL.",         "Fades in over 1 s. B mutes all at once.",         NULL,     true,  REF_FADE_MS },
};

static void screen_wait(const phase_t *ph, int round) {
    char line[48];
    text(0, "T0 LOCK NULL TEST (quiet)");
    text(1, "1 kHz, peak -30 dBFS, soft fades");
    snprintf(line, sizeof(line), "round %d", round + 1);
    text(2, line);
    text(4, "NEXT:");
    text(5, ph->name);
    text(6, ph->what);
    text(7, ph->hint);
    text(9, "A = play    B = mute all voices    ");
    text(10, "START = quit");
}

static void screen_play(const phase_t *ph) {
    text(4, "PLAYING:");
    text(5, ph->name);
    text(6, ph->what);
    text(7, ph->hint);
    text(9, "B = mute all voices at once         ");
    text(10, "START = quit");
}

/* Waits for A. Returns false on START. */
static bool wait_for_a(void) {
    for (;;) {
        pad_t p = pad_poll();
        if (p == PAD_A) return true;
        if (p == PAD_START) return false;
        thd_sleep(20);
    }
}

/* One phase: set up, key on silent, fade in, hold, fade out, stop. Returns false when START was pressed. */
static bool run_phase(const phase_t *ph, int round) {
    screen_play(ph);
    printf("T0: round %d %s\n", round + 1, ph->name);

    voice_setup(chn_p, base_p);
    if (ph->base_n) voice_setup(chn_n, *ph->base_n);
    unsigned n = ph->base_n ? 2 : 1;
    bool ok = wait_ready(chn_p, base_p) && (n == 1 || wait_ready(chn_n, *ph->base_n));
    if (!ok) {
        printf("T0: voice setup did not land in 100 ms, phase skipped (reason: SA words never matched)\n");
        mute_all();
        return true;
    }
    thd_sleep(20);                           /* margin: the driver writes the rest of the voice after the SA words */

    both_tl(n, TL_SILENT);                   /* not keyed yet: nothing is heard until the fade */
    uint8_t chs[2] = { (uint8_t)chn_p, (uint8_t)chn_n };
    int rc = ph->single ? aica_keyon_single(chs, n) : aica_keyon_each(chs, n);
    if (rc) printf("T0: key-on refused (rc %d)\n", rc);

    pad_t cut = PAD_NONE;
    bool through = fade(n, TL_SILENT, TL_FULL, ph->fade_ms, &cut) && hold(&cut) && fade(n, TL_FULL, TL_SILENT, ph->fade_ms, &cut);
    mute_all();
    if (!through) printf("T0: cut short by %s\n", cut == PAD_START ? "START" : "B");
    return cut != PAD_START;
}

int main(void) {
    vid_set_mode(DM_640x480, PM_RGB565);
    bfont_set_encoding(BFONT_CODE_ISO8859_1);

    if (snd_init() < 0) { printf("T0: snd_init failed\n"); return 1; }
    tone_build();
    base_p = sample_load(+1, 0);
    base_n = sample_load(-1, 0);
    base_n1 = sample_load(-1, 1);
    chn_p = snd_sfx_chn_alloc();
    chn_n = snd_sfx_chn_alloc();
    printf("T0: sound RAM free %lu KB, P at 0x%lX, N at 0x%lX, N1 at 0x%lX, channels %d and %d, peak %d of 32767\n",
           (unsigned long)(snd_mem_available() / 1024), (unsigned long)base_p, (unsigned long)base_n, (unsigned long)base_n1, chn_p, chn_n, TONE_PEAK);
    if (!base_p || !base_n || !base_n1 || chn_p < 0 || chn_n < 0) {
        printf("T0: sample or channel allocation failed, test not run\n");
        text(0, "T0: allocation failed");
        thd_sleep(3000);
        return 1;
    }
    mute_all();                              /* known silent start: both voices stopped, TL up */

    bool go = true;
    int round = 0;
    unsigned i = 0;
    while (go) {
        screen_wait(&phases[i], round);
        go = wait_for_a() && run_phase(&phases[i], round);
        if (++i == sizeof(phases) / sizeof(phases[0])) { i = 0; ++round; }
    }

    mute_all();
    text(0, "T0 STOPPED");
    printf("T0: stopped by START\n");
    snd_sfx_chn_free(chn_p);
    snd_sfx_chn_free(chn_n);
    snd_mem_free(base_p);
    snd_mem_free(base_n);
    snd_mem_free(base_n1);
    thd_sleep(1000);
    return 0;
}
