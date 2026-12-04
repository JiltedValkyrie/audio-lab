/* T0 lock null test (F-AUD-T0): do two voices key on in the same sample?
 * The test sound is the knock (owner: no tones, sweeps or noise). Voice P plays the knock S, voice N plays the exact negation SN, same level, both centre.
 * Locked: P + N cancel and the output is silent. One output sample apart (22.7 us) leaves the knock's difference signal, 24.7 dB under the knock RMS.
 * Phases, one A press each, the list repeats until START. Each: 1 s quiet, one knock (0.3 s), 1 s quiet. B mutes every voice at once; nothing starts without A.
 * The owner judges by EAR, so the faintest comes first and the volume is set from it:
 *   CAL    P + N1, N1 = SN advanced 1 SOURCE sample (2 output samples, 45.4 us)   the known error: a faint click, 18.7 dB under the knock RMS
 *   NULL1  P + N, ONE KYONEX write           Q64 method (aica_keyon_single)
 *   NULL2  P + N, a KYONEX write per voice   how KOS aica_sync_play keys (aica_keyon_each)
 *   REF    P alone                           one full knock, the loudest part
 * Numbers (host calculation on the sample set, fractional delay by FFT phase, E at -18 dBFS peak, 22050 Hz, 6615 samples; knock energy 98 % under 1 kHz, 82 % at 200-500 Hz):
 *   knock peak -18.0 dBFS, RMS -40.7 dBFS
 *   CAL (2 output samples)         residual RMS -18.7 dB, peak -17.7 dB under the knock: -35.7 dBFS peak
 *   1 output sample (a real lock miss) residual RMS -24.7 dB, peak -23.7 dB under the knock: -41.7 dBFS peak, 6 dB under CAL
 *   2 source samples (4 output)    residual RMS -12.7 dB
 * By ear: if CAL is clearly audible, a 1-output-sample miss is only 6 dB under CAL and is audible too, while a locked pair is silent: the difference is readable. If CAL itself is not audible, the test says nothing (TV or DAC hiss, room noise).
 * A line-out recording would add numbers (NULL peak -65 dBFS or lower = 20 dB under a 1-sample miss) but is not needed for a yes/no.
 * Samples: raw PCM16 little-endian mono 22050 Hz, staged on the disc root by the image build (never in git): T0_S.PCM (S, the knock) and T0_SN.PCM (SN, its negation). Missing file = the test refuses and says so.
 * Cost: RAM ~13 KB staging (freed after each load), AICA RAM 39,744 B (3 x 13,248 B), AICA channels 2 of 64, no stream, no PVR. Disc read once at start, never in a phase.
 * KOS path: snd_init, snd_mem_malloc + spu_memload (sample RAM), snd_sfx_chn_alloc, snd_sh4_to_aica with AICA_CMD_CHAN + AICA_CH_START_DELAY (voice set up, not keyed), snd_sfx_stop, fs_open / fs_read.
 * Direct path: aica_keyon_single / aica_keyon_each / aica_voice_tl (src/aica_reg.c). Controller via maple, text via bfont.
 * Status: retired as an owner listening test, code kept (tracker F-AUD-T0, evidence in wiki/). Key-on timing between voices is Q64, OPEN: an emulator's model of it is REPORTED, not evidence about the chip.
 * The numbers above are ESTIMATE (host calculation). */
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

static uint32_t samples;                    /* knock length in samples */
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

/* Whole file into a 32-byte aligned buffer; *len in bytes. NULL on any failure. */
static int16_t *file_load(const char *path, size_t *len) {
    file_t f = fs_open(path, O_RDONLY);
    if (f < 0) return NULL;
    size_t total = fs_total(f);
    int16_t *buf = (total >= 2 && total / 2 <= MAX_SAMPLES) ? memalign(32, (total + 31) & ~(size_t)31) : NULL;
    if (!buf || fs_read(f, buf, total) != (ssize_t)total) { free(buf); fs_close(f); return NULL; }
    fs_close(f);
    *len = total;
    return buf;
}

/* Upload `count` samples of src, starting `advance` samples in (the rest of the block is zero). Returns the sound RAM offset or 0. */
static uint32_t sample_upload(const int16_t *src, uint32_t count, uint32_t advance) {
    size_t alloc = ((size_t)count * 2 + 31) & ~(size_t)31;
    int16_t *buf = memalign(32, alloc);
    if (!buf) return 0;
    memset(buf, 0, alloc);
    for (uint32_t i = 0; i + advance < count; ++i) buf[i] = src[i + advance];
    uint32_t at = snd_mem_malloc(alloc);
    if (at) spu_memload(at, buf, alloc);
    free(buf);
    return at;
}

static bool samples_load(void) {
    size_t len_s = 0, len_sn = 0;
    int16_t *s = file_load(PATH_S, &len_s);
    int16_t *sn = file_load(PATH_SN, &len_sn);
    bool ok = s && sn && len_s == len_sn;
    if (ok) {
        samples = (uint32_t)(len_s / 2);
        int peak = 0;
        for (uint32_t i = 0; i < samples; ++i) {
            if (s[i] != -sn[i]) { ok = false; printf("T0: SN is not the exact negation of S at sample %lu, test refused\n", (unsigned long)i); break; }
            int a = s[i] < 0 ? -s[i] : s[i];
            if (a > peak) peak = a;
        }
        printf("T0: knock %lu samples at %d Hz, peak %d of 32767\n", (unsigned long)samples, KNOCK_RATE, peak);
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
    ch->length = samples;
    ch->loop = 0;
    ch->loopstart = 0;
    ch->loopend = samples;
    ch->freq = KNOCK_RATE;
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

/* B: every voice silent at once (TL first, a register write; the stop queue entries follow), then off. A finished knock voice keeps KYONB = 1 (Q66), so every phase ends here. */
static void mute_all(void) {
    aica_voice_tl(chn_p, 255);
    aica_voice_tl(chn_n, 255);
    snd_sfx_stop(chn_p);
    snd_sfx_stop(chn_n);
    thd_sleep(60);                           /* the ARM driver writes the stops before the next phase sets voices up */
    aica_voice_tl(chn_p, 0);                 /* TL back to full for the next setup: KOS aica_play rewrites it anyway, this keeps the register honest */
    aica_voice_tl(chn_n, 0);
}

/* Wait ms, polling the pad. Returns the cutting press (B or START) or PAD_NONE. */
static pad_t wait_pad(int ms) {
    for (int t = 0; t < ms; t += STEP_MS) {
        thd_sleep(STEP_MS);
        pad_t p = pad_poll();
        if (p == PAD_B || p == PAD_START) return p;
    }
    return PAD_NONE;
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
} phase_t;

/* By-ear order: the faintest first, so the volume is set from CAL, then the nulls, then the loudest last. */
static const phase_t phases[] = {
    { "CAL: P+N1, 1 sample apart",   "A faint click or puff, far under a knock.",  "Start LOW. Raise until clear but comfortable.", &base_n1, true  },
    { "NULL1: P+N, one KYONEX",      "Silence, or far quieter than CAL.",          "Same volume. Anything like CAL = not locked.",   &base_n,  true  },
    { "NULL2: P+N, KYONEX each",     "Silence, or far quieter than CAL.",          "Same volume. Anything like CAL = not locked.",   &base_n,  false },
    { "REF: P alone",                "One full knock, 18 dB over CAL. The LOUDEST.", "B mutes all at once.",                         NULL,     true  },
};

static void screen_wait(const phase_t *ph, int round) {
    char line[52];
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
        if (p == PAD_A) return true;
        if (p == PAD_START) return false;
        thd_sleep(20);
    }
}

/* One phase: set up, 1 s quiet, key on, knock, 1 s quiet, stop. Returns false when START was pressed. */
static bool run_phase(const phase_t *ph, int round) {
    screen_play(ph, false);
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

    pad_t cut = wait_pad(GAP_MS);
    if (cut == PAD_NONE) {
        screen_play(ph, true);
        uint8_t chs[2] = { (uint8_t)chn_p, (uint8_t)chn_n };
        int rc = ph->single ? aica_keyon_single(chs, n) : aica_keyon_each(chs, n);
        if (rc) printf("T0: key-on refused (rc %d)\n", rc);
        cut = wait_pad(KNOCK_MS + GAP_MS);
    }
    mute_all();
    if (cut != PAD_NONE) printf("T0: cut short by %s\n", cut == PAD_START ? "START" : "B");
    return cut != PAD_START;
}

int main(void) {
    vid_set_mode(DM_640x480, PM_RGB565);
    bfont_set_encoding(BFONT_CODE_ISO8859_1);

    if (snd_init() < 0) { printf("T0: snd_init failed\n"); return 1; }
    chn_p = snd_sfx_chn_alloc();
    chn_n = snd_sfx_chn_alloc();
    if (chn_p < 0 || chn_n < 0 || !samples_load()) {
        printf("T0: sample or channel setup failed, test refused\n");
        text(0, "T0: knock files missing, test refused");
        thd_sleep(4000);
        return 1;
    }
    printf("T0: sound RAM free %lu KB, P at 0x%lX, N at 0x%lX, N1 at 0x%lX, channels %d and %d\n",
           (unsigned long)(snd_mem_available() / 1024), (unsigned long)base_p, (unsigned long)base_n, (unsigned long)base_n1, chn_p, chn_n);
    mute_all();                              /* known silent start: both voices stopped */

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
