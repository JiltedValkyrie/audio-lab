/* The Knock demo engine: 90 s scripted audio on the AICA, with the screen from knock_screen.c.
 * Audio thread (thd_sleep(1); main calls thd_set_hz(1000) so a 1 ms sleep wakes within about 1 ms, KOS default is 100 Hz = 10 ms; wake jitter UNVERIFIED): per knock, voices are set up 120 ms early (KOS AICA_CMD_CHAN + AICA_CH_START_DELAY, not keyed), the AICA words are written
 * (aica_reg.c), then ONE KYONEX write keys the knock voice(s) and the reverb feed voice together. Each knock voice is stopped 330 ms after key-on (Q66: a finished
 * voice may keep KYONB = 1). Draw thread (main): pad, screen frame, meters. No maths at run time: every register value is in ks_acts (tools/knockgen.py).
 * Pad: A = start the script, then A = encoder on / off for the next knocks (blind A/B), B = mute / unmute all audio (script clock and screen go on), X held = DIAG overlay, Y = blind on / off, START = quit (voices TL ramp 30 ms then stop, DSP outputs fade 75 ms, screen fades to black 1 s).
 * A to script t = 0: 500 ms (the screen fades its ticks in).
 * Samples: raw PCM16 mono 22050 Hz on the disc root, staged by the image build, never in git: KNOCK.PCM (the knock) and DOOR.PCM (door thunk).
 * Order in main: MPRO zero FIRST (before any snd_init), then the video, snd_init, the ring probe, samples.
 * Cost (ESTIMATE): AICA RAM 64 KB ring + 2 x 13.3 KB samples + driver 192 KB; AICA channels 3 of 64; SH-4 RAM: persistent about 7.3 KB (tables 6.1 KB in the ELF, 1.2 KB cue gains), transient peak about 13.3 KB (one sample file staged at a time, freed) (ESTIMATE); DSP 44 of 128 steps. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <kos.h>
#include <arch/timer.h>
#include <dc/pvr.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/aica_comm.h>
#include <dc/spu.h>
#include <dc/maple/controller.h>
#include "aica_reg.h"
#include "knock_data.h"
#include "knock_dsp.h"
#include "knock_screen.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#define MAX_SAMPLES  65534
#define PREP_MS      120u           /* voices set up this long before the key-on */
#define STOP_MS      330u           /* a knock is 300 ms long (22050 Hz, 6615 samples) */
#define READY_MS     60             /* wait for the ARM driver to land a voice setup */
#define NVOICE       3

typedef struct { uint32_t base, count; } smp_t;

static const char *const smp_path[2] = { "/cd/KNOCK.PCM", "/cd/DOOR.PCM" };
static smp_t smp[2];
static int chn[NVOICE] = { -1, -1, -1 };

#define START_MS     500u           /* A to script t = 0: the screen fades its ticks in over this time (Gouache) */
#define QUIT_MS      1000u          /* START to exit: the screen fades to black over this time */

static volatile int running;              /* script clock runs */
static volatile int busy;                 /* A pressed: from the start fade until the script has ended */
static volatile uint32_t t_start;         /* wall clock (ms, low word) at script t = 0 */
static volatile uint32_t start_wall;      /* wall clock at the A press */
static volatile int req_quit, req_mute;
static volatile int script_done;          /* audio thread: a run has ended; the MAIN thread then posts KS_WAITING (the screen mailbox has one writer) */
static volatile int muted;                /* B: knocks are not keyed and the DSP outputs are closed until B again; the script clock and the screen go on */
static volatile uint8_t enc_on = 1;       /* 1 = sign-only encode, 0 = encoder off */
static volatile int16_t meter_lt, meter_rt;

/* Screen states (knock_screen.h): KS_WAITING = centre tick only; KS_RUNNING from the A press = the rest fades in over START_MS, the script clock runs after it;
 * KS_QUITTING from START = fade to black over QUIT_MS. The screen is told the wall clock at each change. */
static uint32_t wall_ms(void) { return (uint32_t)timer_ms_gettime64(); }
static void set_state(ks_state_t st) { ks_screen_state(st, wall_ms()); }

uint32_t ks_now_ms(void) {
    return running ? wall_ms() - t_start : 0;
}

/* ---- samples */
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

static bool samples_load(void) {
    for (int i = 0; i < 2; ++i) {
        size_t len = 0;
        int16_t *s = file_load(smp_path[i], &len);
        if (!s) { printf("KS: sample %s missing or too long\n", smp_path[i]); return false; }
        size_t alloc = (len + 31) & ~(size_t)31;
        uint32_t at = snd_mem_malloc(alloc);
        if (at) spu_memload(at, s, alloc);
        free(s);
        if (!at) { printf("KS: no sound RAM for %s\n", smp_path[i]); return false; }
        smp[i].base = at;
        smp[i].count = (uint32_t)(len / 2);
        printf("KS: %s %lu samples at 0x%lX\n", smp_path[i], (unsigned long)smp[i].count, (unsigned long)at);
    }
    return true;
}

/* ---- voices */
static void voice_setup(int c, const smp_t *s, uint32_t freq) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    aica_wr(AICA_VOICE_OFF(c, AICA_V_SA_LO), 0xFFFF);          /* poison: a stale SA match cannot pass voice_ready */
    memset(tmp, 0, sizeof(tmp));
    cmd->cmd = AICA_CMD_CHAN;
    cmd->timestamp = 0;
    cmd->size = AICA_CMDSTR_CHANNEL_SIZE;
    cmd->cmd_id = c;
    ch->cmd = AICA_CH_CMD_START | AICA_CH_START_DELAY;
    ch->base = s->base;
    ch->type = AICA_SM_16BIT;
    ch->length = s->count;
    ch->loop = 0;
    ch->loopstart = 0;
    ch->loopend = s->count;
    ch->freq = freq;
    ch->vol = 255;
    ch->pan = 128;
    snd_sh4_to_aica(tmp, cmd->size);
}

static bool voice_ready(int c, const smp_t *s) {
    uint32_t play = aica_rd(AICA_VOICE_OFF(c, AICA_V_PLAY));
    return (play & AICA_PLAY_KYONB) == 0 && (play & 0x7F) == ((s->base >> 16) & 0x7F) &&
           aica_rd(AICA_VOICE_OFF(c, AICA_V_SA_LO)) == (s->base & 0xFFFF);
}

static bool wait_ready(int c, const smp_t *s) {
    for (int i = 0; i < READY_MS; ++i) {
        if (voice_ready(c, s)) return true;
        thd_sleep(1);
    }
    return false;
}

/* filter cutoff envelope words 0x2C..0x3C (FLV0..FLV4) all the same, rates 0x40 / 0x44 zero: a static cutoff. UNVERIFIED on the chip (Corlett). */
static void voice_filter(int c, uint16_t flv) {
    if (!flv) { aica_voice_lpf(c, 0, 0); return; }
    aica_voice_lpf(c, 1, KS_LPF_Q);
    for (uint32_t w = 0x2C; w <= 0x3C; w += 4) aica_wr(AICA_VOICE_OFF(c, w), flv);
    aica_wr(AICA_VOICE_OFF(c, 0x40), 0);
    aica_wr(AICA_VOICE_OFF(c, 0x44), 0);
}

static uint32_t stop_at[NVOICE];
static uint8_t keyed[NVOICE];
static uint8_t chs[NVOICE];
static unsigned nkey;
static int16_t pend_lt, pend_rt;

/* Set the knock's voices up (not keyed) and write their AICA words. Returns false when a voice did not land. */
static bool prepare(const ka_t *a) {
    if (muted) return false;
    bool dsp = ks_dsp_ok() != 0;
    bool enc = enc_on != 0;
    const smp_t *s = &smp[a->sample];
    unsigned n = 0;
    for (int v = 0; v < NVOICE; ++v) {
        const ks_voice_t *vv = &a->v[v];
        if (!vv->on) continue;
        bool feed = vv->isel == KS_BUS_FEED && vv->imxl;
        if (feed && !dsp) continue;                             /* no reverb without the probe */
        voice_setup(chn[v], s, a->freq ? a->freq : 22050u);
    }
    for (int v = 0; v < NVOICE; ++v) {
        const ks_voice_t *vv = &a->v[v];
        if (!vv->on) continue;
        bool feed = vv->isel == KS_BUS_FEED && vv->imxl;
        if (feed && !dsp) continue;
        if (!wait_ready(chn[v], s)) { printf("KS: voice %d setup did not land at %lu ms\n", v, (unsigned long)a->t_ms); continue; }
        bool rear = vv->isel >= KS_BUS_CS && vv->isel <= KS_BUS_RS;
        bool fold = rear && (!enc || !dsp);                     /* encoder off, or no DSP: the voice plays direct on its own side */
        aica_voice_direct(chn[v], fold ? vv->adl : vv->disdl, fold ? vv->adp : vv->dipan);
        aica_voice_send_raw(chn[v], fold ? 0u : (((uint32_t)vv->imxl << 4) | vv->isel));
        aica_voice_tl(chn[v], vv->tl);
        voice_filter(chn[v], vv->flv);
        chs[n++] = (uint8_t)chn[v];
        keyed[v] = 1;
    }
    nkey = n;
    pend_lt = enc && dsp ? a->m[0] : a->m[2];
    pend_rt = enc && dsp ? a->m[1] : a->m[3];
    return n != 0;
}

static void fire(void) {
    if (nkey) aica_keyon_single(chs, nkey);
    uint32_t now = ks_now_ms();
    for (int v = 0; v < NVOICE; ++v)
        if (keyed[v]) { stop_at[v] = now + STOP_MS; keyed[v] = 0; }
    meter_lt = pend_lt;
    meter_rt = pend_rt;
    nkey = 0;
}

static void stop_due(uint32_t now) {
    for (int v = 0; v < NVOICE; ++v)
        if (stop_at[v] && now >= stop_at[v]) { snd_sfx_stop(chn[v]); stop_at[v] = 0; }
}

/* Every voice off without a click: TL ramp up to 255 in 6 steps of 5 ms (30 ms), then snd_sfx_stop, then TL back to 0 for the next setup. */
static void voices_off(void) {
    static const uint8_t ramp[6] = { 0x18, 0x30, 0x50, 0x80, 0xC0, 0xFF };
    for (int r = 0; r < 6; ++r) {
        for (int v = 0; v < NVOICE; ++v) aica_voice_tl(chn[v], ramp[r]);
        thd_sleep(5);
    }
    for (int v = 0; v < NVOICE; ++v) { snd_sfx_stop(chn[v]); stop_at[v] = 0; keyed[v] = 0; }
    nkey = 0;
    thd_sleep(40);                           /* the ARM driver writes the stops before the next setup */
    for (int v = 0; v < NVOICE; ++v) aica_voice_tl(chn[v], 0);
}

/* B: mute on or off. Only the audio thread touches the AICA registers. */
static void mute_toggle(void) {
    muted = !muted;
    printf("KS: audio %s\n", muted ? "MUTED" : "on");
    if (muted) { voices_off(); ks_dsp_gate(0); }
    else ks_dsp_gate(1);
}

/* ---- script runner */
static void run_script(void) {
    busy = 1;
    muted = 0;
    ks_dsp_start(KS_P_CLOSET);
    while (!req_quit && (int32_t)(wall_ms() - (start_wall + START_MS)) < 0) thd_sleep(1);   /* script t = 0 is A + START_MS */
    t_start = wall_ms();
    running = 1;
    printf("KS: script start, encoder %s, DSP %s\n", enc_on ? "ON" : "OFF", ks_dsp_ok() ? "ON" : "OFF");
    unsigned i = 0;
    bool prepared = false, landed = false;
    while (running && !req_quit && i < ks_act_count) {
        uint32_t now = ks_now_ms();
        if (req_mute) { req_mute = 0; mute_toggle(); }
        stop_due(now);
        const ka_t *a = &ks_acts[i];
        switch (a->op) {
        case KA_KNOCK:
            if (!prepared && now + PREP_MS >= a->t_ms) { landed = prepare(a); prepared = true; }
            if (prepared && now >= a->t_ms) {
                if (landed) fire();
                prepared = false;
                ++i;
            }
            break;
        case KA_FXFADE:
            if (now >= a->t_ms) { ks_dsp_fade(); ++i; }
            break;
        case KA_PRESET:
            if (now >= a->t_ms) { ks_dsp_preset(a->preset); ++i; }
            break;
        default:
            if (now >= a->t_ms) i = ks_act_count;
            break;
        }
        thd_sleep(1);
    }
    voices_off();
    ks_dsp_fade();                           /* both outputs 15 -> 0 over about 75 ms, then the program stops */
    ks_dsp_stop();
    running = 0;
    script_done = 1;                         /* before busy = 0, so the pad thread sees the end before it can see an idle engine */
    busy = 0;
    printf("KS: script %s\n", (i >= ks_act_count) ? "end" : "stopped");
}

static volatile int req_start;

static void *audio_main(void *unused) {
    (void)unused;
    while (!req_quit) {
        if (req_start) { req_start = 0; run_script(); }
        else thd_sleep(5);
    }
    return NULL;
}

int main(void) {
    thd_set_hz(1000);                        /* KOS scheduler tick 1 ms (default 100 Hz): thd_sleep() wakes at tick boundaries */
    aica_dsp_mpro_zero();                    /* FIRST: a stale DSP program must not write sound RAM while the driver loads */
    pvr_init_defaults();
    vid_set_mode(DM_640x480, PM_RGB565);
    if (snd_init() < 0) { printf("KS: snd_init failed\n"); return 1; }
    ks_dsp_boot();                           /* prints its own diagnostic lines; on failure reverb and encode stay off */
    for (int v = 0; v < NVOICE; ++v) chn[v] = snd_sfx_chn_alloc();
    if (chn[0] < 0 || chn[1] < 0 || chn[2] < 0 || !samples_load()) { printf("KS: channel or sample setup failed, demo refused\n"); return 1; }
    printf("KS: sound RAM free %lu KB, voices %d %d %d\n", (unsigned long)(snd_mem_available() / 1024), chn[0], chn[1], chn[2]);
    if (ks_screen_init(ks_cues, ks_cue_count) < 0) { printf("KS: screen init failed\n"); return 1; }
    kthread_t *th = thd_create(0, audio_main, NULL);

    ks_diag_t diag;
    memset(&diag, 0, sizeof(diag));
    uint32_t prev = 0, quit_wall = 0;
    set_state(KS_WAITING);
    for (;;) {
        if (script_done) { script_done = 0; if (!req_quit) set_state(KS_WAITING); }
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        uint32_t now = st ? st->buttons : 0;
        uint32_t down = now & ~prev;
        prev = now;
        if (req_quit) {
            if ((int32_t)(wall_ms() - (quit_wall + QUIT_MS)) >= 0) break;     /* screen has faded to black */
        } else {
            if (down & CONT_START) { quit_wall = wall_ms(); set_state(KS_QUITTING); req_quit = 1; }
            if ((down & CONT_B) && busy) req_mute = 1;
            if (down & CONT_A) {
                if (busy || req_start) { enc_on = enc_on ? 0 : 1; printf("KS: encoder %s\n", enc_on ? "ON" : "OFF"); }
                else { script_done = 0; start_wall = wall_ms(); set_state(KS_RUNNING); req_start = 1; }   /* a run that ended this very iteration: drop its WAITING, RUNNING wins (script_done is set before busy clears, so it is already set here) */
            }
        }
        if (down & CONT_Y) diag.blind = diag.blind ? 0 : 1;
        diag.diag = (now & CONT_X) ? 1 : 0;
        diag.encoder_id = enc_on ? 0 : 1;
        diag.lt_w = meter_lt;
        diag.rt_w = meter_rt;
        ks_screen_frame(ks_now_ms(), wall_ms(), &diag);
    }
    thd_join(th, NULL);
    ks_screen_shutdown();
    return 0;
}
