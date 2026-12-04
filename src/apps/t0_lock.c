/* t0_lock.c: the lock null test, do two AICA voices key on in the same sample?
 *
 * Voice P plays the knock S, voice N its exact negation SN, same level, both centre: locked, they
 * cancel and the output is silent. Phases (CAL, NULL1 with one KYONEX write, NULL2 with one per
 * voice, REF alone) play one knock each, faintest first, and are judged by ear.
 *
 * Use: APP=t0_lock. A plays the next phase, B mutes every voice, START quits. Needs T0_S.PCM and
 * T0_SN.PCM on the disc root; without them the test refuses.
 */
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

#define PATH_S       "/cd/T0_S.PCM"
#define PATH_SN      "/cd/T0_SN.PCM"
#define KNOCK_RATE   22050
#define MAX_SAMPLES  65534                  /* AICA length counter is 16 bit */
#define GAP_MS       1000
#define KNOCK_MS     300                    /* 6615 samples at 22050 Hz */
#define STEP_MS      5                      /* pad poll interval */
#define VOL          255
#define PAN_CENTRE   128
#define TL_SILENT    255
#define READY_MS     100                    /* wait for the driver to land a voice setup */
#define SETTLE_MS    20                     /* the driver writes the rest after the SA words */
#define STOP_MS      60                     /* the driver writes the stops */
#define A_POLL_MS    20
#define SCREEN_W     640
#define TEXT_MARGIN  24                     /* px */
#define TEXT_ROW     28                     /* px a row */
#define TEXT_COLS    50                     /* 640 px less margins at 12 px a character */
#define STR_(x)      #x
#define STR(x)       STR_(x)
#define KIB          1024u

static uint32_t samples;                    /* knock length in samples */
static uint32_t base_p;                     /* sound RAM offsets: S */
static uint32_t base_n;                     /* SN */
static uint32_t base_n1;                    /* SN one source sample early */
static int chn_p = -1;
static int chn_n = -1;

typedef enum { PAD_NONE, PAD_A, PAD_B, PAD_START } pad_t;

/* One edge per press: a held button is not a new press. Returns START, B or A (in that
 * priority), or PAD_NONE. */
static pad_t pad_poll(void) {
    static uint32_t prev;
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    uint32_t now = st ? st->buttons : 0;
    uint32_t down = now & ~prev;
    prev = now;
    if (down & CONT_START) {
        return PAD_START;
    }
    if (down & CONT_B) {
        return PAD_B;
    }
    if (down & CONT_A) {
        return PAD_A;
    }
    return PAD_NONE;
}

/* Whole file at path into a 32-byte aligned buffer (caller frees); *len in bytes. NULL on any
 * failure or more than MAX_SAMPLES samples. */
static int16_t *file_load(const char *path, size_t *len) {
    file_t f = fs_open(path, O_RDONLY);
    if (f < 0) {
        return NULL;
    }
    size_t total = fs_total(f);
    int16_t *buf = (total >= 2 && total / 2 <= MAX_SAMPLES)
                 ? memalign(32, (total + 31) & ~(size_t)31)
                 : NULL;
    if (!buf || fs_read(f, buf, total) != (ssize_t)total) {
        free(buf);
        fs_close(f);
        return NULL;
    }
    fs_close(f);
    *len = total;
    return buf;
}

/* Uploads count samples of src, starting advance samples in (the rest of the block is zero).
 * Returns the sound RAM offset or 0. */
static uint32_t sample_upload(const int16_t *src, uint32_t count, uint32_t advance) {
    size_t alloc = ((size_t)count * 2 + 31) & ~(size_t)31;
    int16_t *buf = memalign(32, alloc);
    if (!buf) {
        return 0;
    }
    memset(buf, 0, alloc);
    for (uint32_t i = 0; i + advance < count; ++i) {
        buf[i] = src[i + advance];
    }
    uint32_t at = snd_mem_malloc(alloc);
    if (at) {
        spu_memload(at, buf, alloc);
    }
    free(buf);
    return at;
}

/* Loads S and SN, checks SN is the exact negation of S, uploads S, SN and SN advanced one
 * sample. Prints the result. Returns false when the test must refuse. */
static bool samples_load(void) {
    size_t len_s = 0;
    size_t len_sn = 0;
    int16_t *s = file_load(PATH_S, &len_s);
    int16_t *sn = file_load(PATH_SN, &len_sn);
    bool ok = s && sn && len_s == len_sn;
    if (ok) {
        samples = (uint32_t)(len_s / 2);
        int peak = 0;
        for (uint32_t i = 0; i < samples; ++i) {
            if (s[i] != -sn[i]) {
                ok = false;
                printf("T0: SN is not the exact negation of S at sample %lu, test refused\n",
                       (unsigned long)i);
                break;
            }
            int a = s[i] < 0 ? -s[i] : s[i];
            if (a > peak) {
                peak = a;
            }
        }
        printf("T0: knock %lu samples at %d Hz, peak %d of 32767\n", (unsigned long)samples,
               KNOCK_RATE, peak);
    } else {
        printf("T0: knock files missing or unequal (%s %s), test refused\n", PATH_S, PATH_SN);
    }
    if (ok) {
        base_p = sample_upload(s, samples, 0);
        base_n = sample_upload(sn, samples, 0);
        base_n1 = sample_upload(sn, samples, 1);
        ok = base_p && base_n && base_n1;
    }
    free(s);
    free(sn);
    return ok;
}

/* Sets voice chn up for the sample at base without keying it. The ARM driver writes the
 * registers when it reaches the queue entry; the caller waits for that. The SA word is poisoned
 * first (bases are 32-byte aligned) so a stale match cannot pass voice_ready. */
static void voice_setup(int chn, uint32_t base) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    aica_wr(AICA_VOICE_OFF(chn, AICA_V_SA_LO), 0xFFFF);
    memset(tmp, 0, sizeof(tmp));
    cmd->cmd = AICA_CMD_CHAN;
    cmd->timestamp = 0;
    cmd->size = AICA_CMDSTR_CHANNEL_SIZE;
    cmd->cmd_id = chn;
    ch->cmd = AICA_CH_CMD_START | AICA_CH_START_DELAY;
    ch->base = base;
    ch->type = AICA_SM_16BIT;
    ch->length = samples;
    ch->loop = 0;
    ch->loopstart = 0;
    ch->loopend = samples;
    ch->freq = KNOCK_RATE;
    ch->vol = VOL;
    ch->pan = PAN_CENTRE;
    snd_sh4_to_aica(tmp, cmd->size);
}

/* True once the driver has set voice chn up for base: SA words match and KYONB still 0 (two
 * G2 reads). */
static bool voice_ready(int chn, uint32_t base) {
    uint32_t play = aica_rd(AICA_VOICE_OFF(chn, AICA_V_PLAY));
    return (play & AICA_PLAY_KYONB) == 0 &&
           (play & 0x7F) == ((base >> 16) & 0x7F) &&
           aica_rd(AICA_VOICE_OFF(chn, AICA_V_SA_LO)) == (base & 0xFFFF);
}

/* Waits up to READY_MS (1 ms steps) for voice_ready. Returns its last answer. */
static bool wait_ready(int chn, uint32_t base) {
    for (int i = 0; i < READY_MS; ++i) {
        if (voice_ready(chn, base)) {
            return true;
        }
        thd_sleep(1);
    }
    return false;
}

/* B: both voices silent at once (TL first, a register write; the stop queue entries follow),
 * then stopped, then TL back to full for the next setup. Every phase ends here. */
static void mute_all(void) {
    aica_voice_tl(chn_p, TL_SILENT);
    aica_voice_tl(chn_n, TL_SILENT);
    snd_sfx_stop(chn_p);
    snd_sfx_stop(chn_n);
    thd_sleep(STOP_MS);
    aica_voice_tl(chn_p, 0);                 /* KOS aica_play rewrites it; this keeps it honest */
    aica_voice_tl(chn_n, 0);
}

/* Waits ms, polling the pad. Returns the cutting press (B or START) or PAD_NONE. */
static pad_t wait_pad(int ms) {
    for (int t = 0; t < ms; t += STEP_MS) {
        thd_sleep(STEP_MS);
        pad_t p = pad_poll();
        if (p == PAD_B || p == PAD_START) {
            return p;
        }
    }
    return PAD_NONE;
}

/* Draws s on text row row, padded to the full width. */
static void text(int row, const char *s) {
    char line[TEXT_COLS + 2];
    snprintf(line, sizeof(line), "%-" STR(TEXT_COLS) "s", s);
    bfont_draw_str_ex(vram_s + (TEXT_MARGIN + row * TEXT_ROW) * SCREEN_W + TEXT_MARGIN, SCREEN_W,
                      0xFFFF, 0x0000, 16, true, line);
}

typedef struct {
    const char *name;
    const char *what;
    const char *hint;
    uint32_t *base_n;                        /* which sample voice N plays; NULL = P alone */
    bool single;                             /* one KYONEX write (else one per voice) */
} phase_t;

/* By-ear order: the faintest first, so the volume is set from CAL; the loudest last. */
static const phase_t phases[] = {
    { "CAL: P+N1, 1 sample apart", "A faint click or puff, far under a knock.",
      "Start LOW. Raise until clear but comfortable.", &base_n1, true },
    { "NULL1: P+N, one KYONEX", "Silence, or far quieter than CAL.",
      "Same volume. Anything like CAL = not locked.", &base_n, true },
    { "NULL2: P+N, KYONEX each", "Silence, or far quieter than CAL.",
      "Same volume. Anything like CAL = not locked.", &base_n, false },
    { "REF: P alone", "One full knock, 18 dB over CAL. The LOUDEST.",
      "B mutes all at once.", NULL, true },
};

/* The waiting screen before phase ph of round round (0-based). */
static void screen_wait(const phase_t *ph, int round) {
    char line[TEXT_COLS + 2];
    text(0, "T0 LOCK NULL TEST (knock, quiet)");
    snprintf(line, sizeof(line), "round %d", round + 1);
    text(1, line);
    text(3, "NEXT:");
    text(4, ph->name);
    text(5, "You should hear:");
    text(6, ph->what);
    text(7, ph->hint);
    text(9, "A = play (1 s quiet, one knock, 1 s quiet)");
    text(10, "B = mute all voices    START = quit");
}

/* The playing screen of phase ph: coming, or knocking now. */
static void screen_play(const phase_t *ph, bool knocking) {
    text(3, knocking ? "KNOCK NOW:" : "COMING IN 1 s:");
    text(4, ph->name);
    text(9, "B = mute all voices at once");
    text(10, "START = quit");
}

/* Waits for A. Returns false on START. */
static bool wait_for_a(void) {
    for (;;) {
        pad_t p = pad_poll();
        if (p == PAD_A) {
            return true;
        }
        if (p == PAD_START) {
            return false;
        }
        thd_sleep(A_POLL_MS);
    }
}

/* One phase ph of round round: set up, 1 s quiet, key on, knock, 1 s quiet, stop. Returns false
 * when START was pressed. */
static bool run_phase(const phase_t *ph, int round) {
    screen_play(ph, false);
    printf("T0: round %d %s\n", round + 1, ph->name);

    voice_setup(chn_p, base_p);
    if (ph->base_n) {
        voice_setup(chn_n, *ph->base_n);
    }
    unsigned n = ph->base_n ? 2 : 1;
    bool ok = wait_ready(chn_p, base_p) && (n == 1 || wait_ready(chn_n, *ph->base_n));
    if (!ok) {
        printf("T0: voice setup did not land in 100 ms, phase skipped "
               "(reason: SA words never matched)\n");
        mute_all();
        return true;
    }
    thd_sleep(SETTLE_MS);

    pad_t cut = wait_pad(GAP_MS);
    if (cut == PAD_NONE) {
        screen_play(ph, true);
        uint8_t chs[2] = { (uint8_t)chn_p, (uint8_t)chn_n };
        int rc = ph->single ? aica_keyon_single(chs, n) : aica_keyon_each(chs, n);
        if (rc) {
            printf("T0: key-on refused (rc %d)\n", rc);
        }
        cut = wait_pad(KNOCK_MS + GAP_MS);
    }
    mute_all();
    if (cut != PAD_NONE) {
        printf("T0: cut short by %s\n", cut == PAD_START ? "START" : "B");
    }
    return cut != PAD_START;
}

/* Sets up sound, channels and samples, then runs the phases in turn until START. Returns 0, 1
 * when setup fails. */
int main(void) {
    vid_set_mode(DM_640x480, PM_RGB565);
    bfont_set_encoding(BFONT_CODE_ISO8859_1);

    if (snd_init() < 0) {
        printf("T0: snd_init failed\n");
        return 1;
    }
    chn_p = snd_sfx_chn_alloc();
    chn_n = snd_sfx_chn_alloc();
    if (chn_p < 0 || chn_n < 0 || !samples_load()) {
        printf("T0: sample or channel setup failed, test refused\n");
        text(0, "T0: knock files missing, test refused");
        thd_sleep(4000);
        return 1;
    }
    printf("T0: sound RAM free %lu KiB, P at 0x%lX, N at 0x%lX, N1 at 0x%lX, "
           "channels %d and %d\n",
           (unsigned long)(snd_mem_available() / KIB), (unsigned long)base_p,
           (unsigned long)base_n, (unsigned long)base_n1, chn_p, chn_n);
    mute_all();                              /* known silent start: both voices stopped */

    bool go = true;
    int round = 0;
    unsigned i = 0;
    while (go) {
        screen_wait(&phases[i], round);
        go = wait_for_a() && run_phase(&phases[i], round);
        if (++i == sizeof(phases) / sizeof(phases[0])) {
            i = 0;
            ++round;
        }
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
