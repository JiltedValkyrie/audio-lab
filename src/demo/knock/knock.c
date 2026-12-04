/* knock.c: the Knock demo engine, a 90 s scripted run on the AICA with the knock_screen.c screen.
 *
 * The audio thread walks the action table (ks_acts, every register value precomputed by
 * tools/knockgen.py): it sets a knock's voices up early, writes their words through the shadow
 * registers in one flush, keys them on with one KYONEX write and keys them off together. The
 * draw thread reads the pad and draws the screen. Spike mode runs the self-timed measurement
 * blocks (ks_spike) and shows their results.
 *
 * Use: standalone, boot it (main). Built with KS_LIB (walk demo), call al_spike_run after the
 * walk's audio has stopped: it offers the spike blocks on a gate screen.
 */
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
#include "al_shadow.h"
#include "al_mbox.h"
#include "knock_data.h"
#include "al_dsp.h"
#include "knock_screen.h"

#ifndef KS_LIB
KOS_INIT_FLAGS(INIT_DEFAULT);         /* KS_LIB: the game app owns init and main */
#endif

#define MAX_SAMPLES  65534
#define PREP_MS      120u           /* voices set up this long before the key-on */
#define STOP_GRACE_MS 30u           /* key-off at sample length + this; knock gaps must be longer */
#define READY_MS     60             /* wait for the ARM driver to land a voice setup */
#define NVOICE       3
#define SMP_MARGIN   64u            /* zero bytes uploaded after each sample */
#define SMP_ALIGN    31u            /* allocations round up to 32 B */
#define FS_DEFAULT   22050u         /* sample rate of an action with freq 0 */
#define MS_PER_S     1000u
#define RAMP_N       6              /* voices-off TL ramp steps */
#define RAMP_STEP_MS 5              /* and their spacing; also the release wait */
#define TRIG_ON      128            /* trigger edge */
#define KIB          1024u

/* One sample in sound RAM. */
typedef struct {
    uint32_t base;                  /* copy with faded edges */
    uint32_t raw;                   /* the same samples, no edge fade (DIAG R trigger) */
    uint32_t count;                 /* samples */
} smp_t;

static const char *const smp_path[2] = { "/cd/KNOCK.PCM", "/cd/DOOR.PCM" };
static smp_t smp[2];
static int chn[NVOICE] = { -1, -1, -1 };

#define START_MS     500u           /* A to script t = 0: the screen fades its ticks in */
#define QUIT_MS      1000u          /* START to exit: the screen fades to black */

static volatile int running;              /* script clock runs */
static volatile int busy;                 /* A pressed: from the start fade until the script ends */
static volatile uint32_t t_start;         /* wall clock (ms, low word) at script t = 0 */
static volatile uint32_t start_wall;      /* wall clock at the A press */
static volatile int req_quit;
static volatile int req_mute;
static volatile int script_done;          /* a run has ended; the main thread posts KS_WAITING */
static volatile int muted;                /* B: no knocks keyed, DSP outputs closed */
static volatile uint8_t enc_on = 1;       /* 1 = sign-only encode, 0 = encoder off */
static volatile uint8_t chain_off;        /* DIAG L trigger: no DSP send, no feed voice, outputs
                                             closed (rear voices fold to direct) */
static volatile uint8_t fades_off;        /* DIAG R trigger: knocks play the raw sample copy */
static volatile int16_t meter_lt;
static volatile int16_t meter_rt;

/* Wall clock, ms since boot (low word). */
static uint32_t wall_ms(void) {
    return (uint32_t)timer_ms_gettime64();
}

/* Tells the screen state st at the wall clock now. */
static void set_state(ks_state_t st) {
    ks_screen_state(st, wall_ms());
}

static volatile int spiking;              /* spike run on: screen clock 0, audio keeps its own */

/* Script clock of the audio thread, ms. */
static uint32_t eng_ms(void) {
    return wall_ms() - t_start;
}

/* Script clock of the screen, ms: 0 unless a script (not a spike run) is running. */
uint32_t ks_now_ms(void) {
    return (running && !spiking) ? wall_ms() - t_start : 0;
}

/* ---- samples */

/* Reads the file at path into a 32-byte aligned buffer with a zero margin after it, *len its
 * size in bytes. Returns the buffer (caller frees), or NULL when missing, empty or longer than
 * MAX_SAMPLES samples. */
static int16_t *file_load(const char *path, size_t *len) {
    file_t f = fs_open(path, O_RDONLY);
    if (f < 0) {
        return NULL;
    }
    size_t total = fs_total(f);
    size_t cap = (total + SMP_MARGIN + SMP_ALIGN) & ~(size_t)SMP_ALIGN;
    int16_t *buf = (total >= 2 && total / 2 <= MAX_SAMPLES) ? memalign(32, cap) : NULL;
    if (buf) {
        memset(buf, 0, cap);
    }
    if (!buf || fs_read(f, buf, total) != (ssize_t)total) {
        free(buf);
        fs_close(f);
        return NULL;
    }
    fs_close(f);
    *len = total;
    return buf;
}

/* Loads both samples into sound RAM: the raw copy, then the copy with raised-cosine edges
 * (al_fade, 15-bit fraction). Prints each. Returns false on a missing file or no sound RAM
 * (that sample's blocks freed). */
static bool samples_load(void) {
    for (int i = 0; i < 2; ++i) {
        size_t len = 0;
        int16_t *s = file_load(smp_path[i], &len);
        if (!s) {
            printf("KS: sample %s missing or too long\n", smp_path[i]);
            return false;
        }
        size_t alloc = (len + SMP_MARGIN + SMP_ALIGN) & ~(size_t)SMP_ALIGN;
        uint32_t raw = snd_mem_malloc(alloc);                    /* copy before the fade */
        if (raw) {
            spu_memload(raw, s, alloc);
        }
        int16_t *p = s;
        unsigned cnt = (unsigned)(len / 2);
        for (unsigned k = 0; k < AL_FADE_N && k < cnt; ++k) {
            p[k] = (int16_t)(((int32_t)p[k] * al_fade[k]) >> 15);
            p[cnt - 1 - k] = (int16_t)(((int32_t)p[cnt - 1 - k] * al_fade[k]) >> 15);
        }
        uint32_t at = snd_mem_malloc(alloc);
        if (at) {
            spu_memload(at, s, alloc);
        }
        free(s);
        if (!at || !raw) {
            if (at) {
                snd_mem_free(at);
            }
            if (raw) {
                snd_mem_free(raw);
            }
            printf("KS: no sound RAM for %s\n", smp_path[i]);
            return false;
        }
        smp[i].base = at;
        smp[i].raw = raw;
        smp[i].count = (uint32_t)(len / 2);
        printf("KS: %s %lu samples at 0x%lX\n", smp_path[i], (unsigned long)smp[i].count,
               (unsigned long)at);
    }
    return true;
}

/* ---- voices */

/* Sets voice c up for sample s at freq Hz through the KOS driver, not keyed (start delay). The
 * SA low word is poisoned first so a stale match cannot pass voice_ready; the shadow forgets the
 * words KOS rewrites at START. */
static void voice_setup(int c, const smp_t *s, uint32_t freq) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    aica_wr(AICA_VOICE_OFF(c, AICA_V_SA_LO), 0xFFFF);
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
    al_sh_kos_start(c);
}

/* True when voice c is set up for sample s and not keyed (two G2 reads). */
static bool voice_ready(int c, const smp_t *s) {
    uint32_t play = aica_rd(AICA_VOICE_OFF(c, AICA_V_PLAY));
    return (play & AICA_PLAY_KYONB) == 0 && (play & 0x7F) == ((s->base >> 16) & 0x7F) &&
           aica_rd(AICA_VOICE_OFF(c, AICA_V_SA_LO)) == (s->base & 0xFFFF);
}

/* Waits up to READY_MS (1 ms steps) for voice_ready. Returns its last answer. */
static bool wait_ready(int c, const smp_t *s) {
    for (int i = 0; i < READY_MS; ++i) {
        if (voice_ready(c, s)) {
            return true;
        }
        thd_sleep(1);
    }
    return false;
}

/* Static cutoff flv on voice c (0 = filter off): every FLV envelope word the same, rates zero.
 * Shadow only: written by the next al_sh_flush. */
static void voice_filter(int c, uint16_t flv) {
    if (!flv) {
        al_sh_lpf(c, 0, 0);
        return;
    }
    al_sh_lpf(c, 1, AL_LPF_Q);
    al_sh_flv(c, flv);
    al_sh_rates(c, 0, 0);
}

static uint32_t stop_at[NVOICE];
static uint8_t keyed[NVOICE];
static uint8_t chs[NVOICE];
static unsigned nkey;
static int16_t pend_lt;
static int16_t pend_rt;
static uint32_t pend_stop_ms;            /* key-off delay of the prepared knock, ms */

/* Sets the voices of knock action a up (not keyed) and flushes their AICA words; sets the
 * key-off delay and meter weights for fire. Returns false when muted or no voice landed. */
static bool prepare(const ka_t *a) {
    if (muted) {
        return false;
    }
    bool dsp = al_dsp_ok() != 0 && !chain_off;                  /* chain off: same as no DSP */
    bool enc = enc_on != 0;
    smp_t sc = smp[a->sample];
    if (fades_off) {
        sc.base = sc.raw;
    }
    const smp_t *s = &sc;
    unsigned n = 0;
    for (int v = 0; v < NVOICE; ++v) {
        const ks_voice_t *vv = &a->v[v];
        if (!vv->on) {
            continue;
        }
        bool feed = vv->isel == AL_BUS_FEED && vv->imxl;
        if (feed && !dsp) {
            continue;                                           /* no reverb without the probe */
        }
        if (stop_at[v]) {
            static unsigned warned;
            if (warned < 4) {
                ++warned;
                printf("KS: knock at %lu ms starts before voice %d ended\n",
                       (unsigned long)a->t_ms, v);
            }
        }
        voice_setup(chn[v], s, a->freq ? a->freq : FS_DEFAULT);
    }
    for (int v = 0; v < NVOICE; ++v) {
        const ks_voice_t *vv = &a->v[v];
        if (!vv->on) {
            continue;
        }
        bool feed = vv->isel == AL_BUS_FEED && vv->imxl;
        if (feed && !dsp) {
            continue;
        }
        if (!wait_ready(chn[v], s)) {
            printf("KS: voice %d setup did not land at %lu ms\n", v, (unsigned long)a->t_ms);
            continue;
        }
        bool rear = vv->isel >= AL_BUS_CS && vv->isel <= AL_BUS_RS;
        bool fold = rear && (!enc || !dsp);                     /* direct on its own side */
        al_sh_direct(chn[v], fold ? vv->adl : vv->disdl, fold ? vv->adp : vv->dipan);
        al_sh_send(chn[v], fold ? 0u : (uint16_t)(((uint32_t)vv->imxl << 4) | vv->isel));
        al_sh_tl(chn[v], vv->tl);
        voice_filter(chn[v], vv->flv);
        chs[n++] = (uint8_t)chn[v];
        keyed[v] = 1;
    }
    al_sh_flush();                                              /* writes only */
    nkey = n;
    pend_stop_ms = s->count * MS_PER_S / (a->freq ? a->freq : FS_DEFAULT) + STOP_GRACE_MS;
    pend_lt = enc && dsp ? a->m[0] : a->m[2];
    pend_rt = enc && dsp ? a->m[1] : a->m[3];
    return n != 0;
}

/* Keys the prepared voices on with one KYONEX write, schedules their key-off, sets the meters. */
static void fire(void) {
    if (nkey) {
        aica_keyon_single(chs, nkey);
    }
    uint32_t now = eng_ms();
    for (int v = 0; v < NVOICE; ++v) {
        if (keyed[v]) {
            stop_at[v] = now + pend_stop_ms;
            keyed[v] = 0;
        }
    }
    meter_lt = pend_lt;
    meter_rt = pend_rt;
    nkey = 0;
}

/* Keys off every voice due by script ms now together: KYONB = 0 on each, one KYONEX. */
static void stop_due(uint32_t now) {
    uint8_t off[NVOICE];
    unsigned n = 0;
    for (int v = 0; v < NVOICE; ++v) {
        if (stop_at[v] && now >= stop_at[v]) {
            off[n++] = (uint8_t)chn[v];
            stop_at[v] = 0;
        }
    }
    if (n) {
        aica_keyoff_single(off, n);
    }
}

/* Every voice off without a click: TL ramp to 255 in RAMP_N steps RAMP_STEP_MS apart, one direct
 * key-off write, a wait for the release at TL 255, then TL back to 0 for the next setup. */
static void voices_off(void) {
    static const uint8_t ramp[RAMP_N] = { 0x18, 0x30, 0x50, 0x80, 0xC0, 0xFF };
    uint8_t all[NVOICE];
    for (int r = 0; r < RAMP_N; ++r) {
        for (int v = 0; v < NVOICE; ++v) {
            al_sh_tl(chn[v], ramp[r]);
        }
        al_sh_flush();
        thd_sleep(RAMP_STEP_MS);
    }
    for (int v = 0; v < NVOICE; ++v) {
        all[v] = (uint8_t)chn[v];
        stop_at[v] = 0;
        keyed[v] = 0;
    }
    nkey = 0;
    aica_keyoff_single(all, NVOICE);
    thd_sleep(RAMP_STEP_MS);
    for (int v = 0; v < NVOICE; ++v) {
        al_sh_tl(chn[v], 0);
    }
    al_sh_flush();
}

static int gate_state = 1;               /* al_dsp_start leaves the outputs open */

/* Opens the DSP outputs while not muted and the chain is on, else closes them (al_dsp_fade
 * sleeps on a close). Audio thread only. */
static void gate_apply(void) {
    int open = !muted && !chain_off;
    if (open != gate_state) {
        gate_state = open;
        al_dsp_gate(open);
    }
}

/* B: mute on or off (voices off on mute). Audio thread only. */
static void mute_toggle(void) {
    muted = !muted;
    printf("KS: audio %s\n", muted ? "MUTED" : "on");
    if (muted) {
        voices_off();
    }
    gate_apply();
}

/* ---- script runner */

/* Milliseconds from the engine clock until the script loop has work: action a (a knock PREP_MS
 * early while not prepared; NULL when the table is done), a voice stop, or spike block bi.
 * 0 = due now. The pad loop also wakes the loop every frame. */
static uint32_t due_ms(const ka_t *a, bool prepared, unsigned bi) {
    uint32_t now = eng_ms();
    uint32_t due = AL_WAIT_FOREVER;
    if (a) {
        uint32_t at = (a->op == KA_KNOCK && !prepared) ? a->t_ms - PREP_MS : a->t_ms;
        due = (int32_t)(at - now) > 0 ? at - now : 0u;
    }
    for (int v = 0; v < NVOICE; ++v) {
        if (stop_at[v]) {
            uint32_t d = (int32_t)(stop_at[v] - now) > 0 ? stop_at[v] - now : 0u;
            due = d < due ? d : due;
        }
    }
    if (bi < ks_spike_block_count) {
        uint32_t at = ks_spike_block[bi][0];
        uint32_t d = (int32_t)(at - now) > 0 ? at - now : 0u;
        due = d < due ? d : due;
    }
    return due;
}
static void spike_timing(void);
static volatile uint8_t spike_block;      /* 0 none, 1 timing, 2 TL, 3 cutoff, 4 rooms, 5 end */

/* One run of an action table acts (count rows): the script, or with spike the spike run (no
 * start fade, the silent timing block first, screen clock 0). Ends with voices off, DSP faded
 * and stopped, and script_done set before busy clears. */
static void run_acts(const ka_t *acts, unsigned count, int spike) {
    busy = 1;
    muted = 0;
    al_dsp_start(ks_coef[KS_P_CLOSET], ks_madrs[KS_P_CLOSET]);
    gate_state = 1;
    if (spike) {
        spiking = 1;
        spike_block = 1;
        spike_timing();
        start_wall = wall_ms();
    }
    for (;;) {                                          /* script t = 0 is A + START_MS */
        int32_t left = (int32_t)(start_wall + START_MS - wall_ms());
        if (req_quit || left <= 0) {
            break;
        }
        al_mbox_wait((uint32_t)left);
    }
    t_start = wall_ms();
    running = 1;
    printf("KS: %s start, encoder %s, DSP %s\n", spike ? "spike" : "script",
           enc_on ? "ON" : "OFF", al_dsp_ok() ? "ON" : "OFF");
    unsigned i = 0;
    unsigned bi = 0;
    bool prepared = false;
    bool landed = false;
    while (running && !req_quit && i < count) {
        uint32_t now = eng_ms();
        if (spike) {
            while (bi < ks_spike_block_count && now >= ks_spike_block[bi][0]) {
                spike_block = (uint8_t)ks_spike_block[bi++][1];
            }
        }
        if (req_mute) {
            req_mute = 0;
            mute_toggle();
        }
        gate_apply();
        stop_due(now);
        const ka_t *a = &acts[i];
        switch (a->op) {
        case KA_KNOCK:
            if (!prepared && now + PREP_MS >= a->t_ms) {
                landed = prepare(a);
                prepared = true;
            }
            if (prepared && now >= a->t_ms) {
                if (landed) {
                    fire();
                }
                prepared = false;
                ++i;
            }
            break;
        case KA_FXFADE:
            if (now >= a->t_ms) {
                al_dsp_fade();
                ++i;
            }
            break;
        case KA_PRESET:
            if (now >= a->t_ms) {
                al_dsp_tables(ks_coef[a->preset], ks_madrs[a->preset]);
                ++i;
            }
            break;
        default:
            if (now >= a->t_ms) {
                i = count;
            }
            break;
        }
        unsigned sb = spike ? bi : ks_spike_block_count;
        al_mbox_wait(due_ms(i < count ? &acts[i] : NULL, prepared, sb));
    }
    voices_off();
    al_dsp_fade();
    al_dsp_stop();
    running = 0;
    script_done = 1;                         /* before busy = 0: the end is seen first */
    busy = 0;
    spiking = 0;
    printf("KS: %s %s\n", spike ? "spike" : "script", (i >= count) ? "end" : "stopped");
}

/* One run of the script. */
static void run_script(void) {
    run_acts(ks_acts, ks_act_count, 0);
}

static volatile int req_spike;
static volatile int32_t spike_res[KS_SPIKE_RES];
static const uint8_t spike_unit[KS_SPIKE_RES] = { 0, 0, 1, 1, 2, 1, 1, 1 };   /* NS, US, MS */

/* One spike run with the DIAG toggles cleared and restored after; leaves the END screen up
 * (spike_block 5) and prints the results. */
static void spike_run(void) {
    uint8_t sc = chain_off;
    uint8_t sf = fades_off;
    chain_off = 0;
    fades_off = 0;
    run_acts(ks_spike, ks_spike_count, 1);
    chain_off = sc;
    fades_off = sf;
    spike_block = 5;
    printf("KS: spike results: G2 write %ld ns, G2 read %ld ns, SQ 1 KiB slice max %ld us, "
           "sleep(1) max %ld us, preset swap %ld ms, key-off call %ld us\n",
           (long)spike_res[0], (long)spike_res[1], (long)spike_res[2], (long)spike_res[3],
           (long)spike_res[4], (long)spike_res[5]);
    printf("KS: spike results: wake avg %ld us, wake max %ld us\n", (long)spike_res[6],
           (long)spike_res[7]);
}

#define WAKE_N 200u                       /* wake-latency probe: posts */
static volatile uint64_t wake_t0;         /* probe: ns time of the last post (two stores) */
static volatile uint32_t wake_seq;        /* probe: posts so far */

/* Probe helper thread: WAKE_N times, 3 ms apart, stamps the time and wakes the audio thread
 * through the mailbox's own path (al_mbox_wake: signal, then thd_pass). */
static void *wake_poster(void *unused) {
    (void)unused;
    for (unsigned i = 0; i < WAKE_N; ++i) {
        thd_sleep(3);
        wake_t0 = timer_ns_gettime64();
        wake_seq = wake_seq + 1u;
        al_mbox_wake();
    }
    return NULL;
}

/* Wake latency of the audio thread, from a post on another thread to the return of its
 * al_mbox_wait, over WAKE_N posts: average and worst in us into spike_res[6] and [7]. A wake
 * with no new post (the pad loop's) is not counted. */
static void wake_probe(void) {
    uint32_t seen = wake_seq;
    uint64_t tot = 0;
    uint64_t worst = 0;
    unsigned got = 0;
    kthread_t *h = thd_create(0, wake_poster, NULL);
    for (unsigned tries = 0; h && got < WAKE_N && tries < 4u * WAKE_N; ++tries) {
        al_mbox_wait(20u);
        uint64_t now = timer_ns_gettime64();
        uint32_t s = wake_seq;
        if (s != seen) {
            seen = s;
            uint64_t d = now - wake_t0;
            tot += d;
            worst = d > worst ? d : worst;
            ++got;
        }
    }
    if (h) {
        thd_join(h, NULL);
    }
    spike_res[6] = got ? (int32_t)(tot / got / 1000u) : -1;
    spike_res[7] = got ? (int32_t)(worst / 1000u) : -1;
}

/* Spike block 1, silent: the cost of each hardware call into spike_res[0..7]. Voice 63 is
 * unused by this app; only its direct word is written, back to the value it had. */
static void spike_timing(void) {
    const uint32_t ch = 63;
    const uint32_t off = AICA_VOICE_OFF(ch, AICA_V_DIRECT);
    uint32_t keep = aica_rd(off);
    uint64_t t0 = timer_ns_gettime64();
    for (int i = 0; i < 2000; ++i) {
        aica_wr(off, keep);
    }
    spike_res[0] = (int32_t)((timer_ns_gettime64() - t0) / 2000u);
    t0 = timer_ns_gettime64();
    uint32_t sink = 0;
    for (int i = 0; i < 500; ++i) {
        sink += aica_rd(off);
    }
    spike_res[1] = (int32_t)((timer_ns_gettime64() - t0) / 500u + (sink == 0xFFFFFFFFu));
    uint32_t blk = snd_mem_malloc(1024);
    uint64_t worst = 0;
    if (blk) {
        for (int i = 0; i < 64; ++i) {
            t0 = timer_ns_gettime64();
            spu_memset_sq(blk, 0, 1024);
            uint64_t d = timer_ns_gettime64() - t0;
            if (d > worst) {
                worst = d;
            }
        }
        snd_mem_free(blk);
    }
    spike_res[2] = (int32_t)(worst / 1000u);
    uint64_t sw = 0;
    uint64_t tot = 0;
    for (int i = 0; i < 200; ++i) {
        t0 = timer_ns_gettime64();
        thd_sleep(1);
        uint64_t d = timer_ns_gettime64() - t0;
        tot += d;
        if (d > sw) {
            sw = d;
        }
    }
    spike_res[3] = (int32_t)(sw / 1000u);
    t0 = timer_ns_gettime64();
    al_dsp_tables(ks_coef[KS_P_CLOSET], ks_madrs[KS_P_CLOSET]);
    spike_res[4] = (int32_t)((timer_ns_gettime64() - t0) / 1000000u);
    uint8_t c63 = (uint8_t)ch;
    t0 = timer_ns_gettime64();
    for (int i = 0; i < 20; ++i) {
        aica_keyoff_single(&c63, 1);
    }
    spike_res[5] = (int32_t)((timer_ns_gettime64() - t0) / 20000u);
    aica_wr(off, keep);
    wake_probe();
    printf("KS: spike timing: sleep(1) avg %lu us max %lu us over 200\n",
           (unsigned long)(tot / 200000u), (unsigned long)(sw / 1000u));
}

static volatile int req_start;

/* The audio thread: runs the script or the spike run on request, else waits for the pad loop's
 * wake. Returns NULL on quit. */
static void *audio_main(void *unused) {
    (void)unused;
    while (!req_quit) {
        if (req_start) {
            req_start = 0;
            run_script();
        } else if (req_spike) {
            req_spike = 0;
            spike_run();
        } else {
            al_mbox_wait(AL_WAIT_FOREVER);
        }
    }
    return NULL;
}

#ifdef KS_LIB
#define GATE_MS 10000u                   /* gate screen without a press: skip */

/* Walk demo: offers the spike blocks on a gate screen (A = run; B, START or GATE_MS without a
 * press = skip, silent). Call after the walk's audio has stopped and its last frame is drawn;
 * PVR, video, snd_init and the DSP boot must be done. Only on A are 3 voices and the two clips
 * taken, kept until power off. Returns 0 when skipped, when A closes the results or on START,
 * -1 if the setup failed. */
int al_spike_run(void) {
    if (ks_screen_init(ks_cues, ks_cue_count) < 0) {
        printf("KS: screen init failed\n");
        return -1;
    }
    ks_diag_t diag;
    memset(&diag, 0, sizeof(diag));
    uint32_t prev = 0;
    set_state(KS_WAITING);
    {   /* gate: nothing sounds unless A */
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        prev = st ? st->buttons : 0;                              /* a START still held */
        uint32_t t0 = wall_ms();
        int go = 0;
        diag.spike = KS_SPIKE_GATE;
        while ((int32_t)(wall_ms() - (t0 + GATE_MS)) < 0) {
            dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
            st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
            uint32_t now = st ? st->buttons : 0;
            uint32_t down = now & ~prev;
            prev = now;
            if (down & CONT_A) {
                go = 1;
                break;
            }
            if (down & (CONT_B | CONT_START)) {
                break;
            }
            ks_screen_frame(0, wall_ms(), &diag);
        }
        if (!go) {
            printf("KS: spike skipped\n");
            ks_screen_shutdown();
            return 0;
        }
    }
    if (chn[0] < 0) {
        for (int v = 0; v < NVOICE; ++v) {
            chn[v] = snd_sfx_chn_alloc();
            al_sh_kos_start(chn[v]);
        }
        if (chn[0] < 0 || chn[1] < 0 || chn[2] < 0 || !samples_load()) {
            printf("KS: spike setup failed\n");
            ks_screen_shutdown();
            return -1;
        }
    }
    req_quit = 0;
    req_spike = 1;
    kthread_t *th = thd_create(0, audio_main, NULL);
    int seen = 0;
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        uint32_t now = st ? st->buttons : 0;
        uint32_t down = now & ~prev;
        prev = now;
        if (busy) {
            seen = 1;
        }
        if (down & CONT_START) {
            break;
        }
        if ((down & CONT_A) && seen && spike_block && !busy && !req_spike) {
            break;                                                /* A closes the results */
        }
        diag.spike = spike_block;
        for (unsigned k = 0; k < KS_SPIKE_RES; ++k) {
            diag.spike_num[k] = spike_res[k];
            diag.spike_unit[k] = spike_unit[k];
        }
        ks_screen_frame(ks_now_ms(), wall_ms(), &diag);
        al_mbox_wake();
    }
    req_quit = 1;
    al_mbox_wake();
    thd_join(th, NULL);
    spike_block = 0;
    ks_screen_shutdown();
    return 0;
}
#else
/* Standalone Knock: sets up the scheduler, DSP, video, sound and samples, then runs the pad and
 * draw loop until START has faded the screen out. Returns 0, 1 when setup fails. */
int main(void) {
    thd_set_hz(1000);                        /* thd_sleep() wakes at 1 ms tick boundaries */
    aica_dsp_mpro_zero();                    /* first: no stale program while the driver loads */
    pvr_init_defaults();
    vid_set_mode(DM_640x480, PM_RGB565);
    if (snd_init() < 0) {
        printf("KS: snd_init failed\n");
        return 1;
    }
    al_dsp_boot();                           /* prints its own lines; on failure no reverb */
    for (int v = 0; v < NVOICE; ++v) {
        chn[v] = snd_sfx_chn_alloc();
        al_sh_kos_start(chn[v]);
    }
    if (chn[0] < 0 || chn[1] < 0 || chn[2] < 0 || !samples_load()) {
        printf("KS: channel or sample setup failed, demo refused\n");
        return 1;
    }
    printf("KS: sound RAM free %lu KiB, voices %d %d %d\n",
           (unsigned long)(snd_mem_available() / KIB), chn[0], chn[1], chn[2]);
    if (ks_screen_init(ks_cues, ks_cue_count) < 0) {
        printf("KS: screen init failed\n");
        return 1;
    }
    kthread_t *th = thd_create(0, audio_main, NULL);

    ks_diag_t diag;
    memset(&diag, 0, sizeof(diag));
    uint32_t prev = 0;
    uint32_t quit_wall = 0;
    uint8_t prev_lt = 0;
    uint8_t prev_rt = 0;
    set_state(KS_WAITING);
    for (;;) {
        if (script_done) {
            script_done = 0;
            if (!req_quit) {
                set_state(KS_WAITING);
            }
        }
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        uint32_t now = st ? st->buttons : 0;
        uint32_t down = now & ~prev;
        prev = now;
        if (req_quit) {
            if ((int32_t)(wall_ms() - (quit_wall + QUIT_MS)) >= 0) {
                break;                                            /* faded to black */
            }
        } else {
            if (down & CONT_START) {
                quit_wall = wall_ms();
                set_state(KS_QUITTING);
                req_quit = 1;
            }
            if ((down & CONT_B) && busy) {
                req_mute = 1;
            }
            if (down & CONT_A) {
                if (spike_block && !busy && !req_spike) {
                    spike_block = 0;                              /* A closes the results */
                } else if (busy || req_start || req_spike) {
                    enc_on = enc_on ? 0 : 1;
                    printf("KS: encoder %s\n", enc_on ? "ON" : "OFF");
                } else {
                    script_done = 0;                              /* RUNNING wins over an end */
                    start_wall = wall_ms();
                    set_state(KS_RUNNING);
                    req_start = 1;
                }
            }
        }
        if (down & CONT_Y) {
            diag.blind = diag.blind ? 0 : 1;
        }
        diag.diag = (now & CONT_X) ? 1 : 0;
        uint8_t lt = (st && st->ltrig > TRIG_ON) ? 1 : 0;          /* DIAG toggles, a press each */
        uint8_t rt = (st && st->rtrig > TRIG_ON) ? 1 : 0;
        if (diag.diag && !req_quit) {
            if (lt && !prev_lt) {
                chain_off = chain_off ? 0 : 1;
                printf("KS: chain %s\n", chain_off ? "OFF" : "on");
            }
            if (rt && !prev_rt) {
                fades_off = fades_off ? 0 : 1;
                printf("KS: sample fades %s\n", fades_off ? "OFF" : "on");
            }
        }
        prev_lt = lt;
        prev_rt = rt;
        if (lt && rt && (down & CONT_B) && !diag.diag && !busy && !req_start && !req_spike &&
            !spike_block && !req_quit) {
            req_spike = 1;
            printf("KS: spike requested\n");
        }
        diag.chain_off = chain_off;
        diag.fades_off = fades_off;
        diag.spike = spike_block;
        for (unsigned k = 0; k < KS_SPIKE_RES; ++k) {
            diag.spike_num[k] = spike_res[k];
            diag.spike_unit[k] = spike_unit[k];
        }
        diag.encoder_id = enc_on ? 0 : 1;
        diag.lt_w = meter_lt;
        diag.rt_w = meter_rt;
        ks_screen_frame(ks_now_ms(), wall_ms(), &diag);
        al_mbox_wake();                                                /* pad flags read at once */
    }
    al_mbox_wake();
    thd_join(th, NULL);
    ks_screen_shutdown();
    return 0;
}

#endif
