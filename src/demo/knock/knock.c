/* The Knock demo engine: 90 s scripted audio on the AICA, with the screen from knock_screen.c.
 * Audio thread (blocks in al_mbox_wait until the next action, voice stop or spike block is due, or the pad loop's per-frame al_mbox_wake;
 * main calls thd_set_hz(1000) so a timeout ends within about 1 ms, KOS default is 100 Hz = 10 ms; wake jitter UNVERIFIED): per knock, voices are set up 120 ms early (KOS AICA_CMD_CHAN + AICA_CH_START_DELAY, not keyed), the AICA words go to the shadow
 * registers and out in one write-only flush (al_shadow.c, no G2 read), then ONE KYONEX write keys the knock voice(s) and the reverb feed voice together. The knock's voices are keyed off together (sample length + 30 ms) after key-on: KYONB = 0 on each, one KYONEX (aica_keyoff_single; Q66: a finished
 * voice may keep KYONB = 1, and a KOS stop strobes KYONEX per voice). Draw thread (main): pad, screen frame, meters. No maths at run time: every register value is in ks_acts (tools/knockgen.py).
 * Pad: A = start the script, then A = encoder on / off for the next knocks (blind A/B), B = mute / unmute all audio (script clock and screen go on), X held = DIAG overlay (with X held: L trigger = chain off, R trigger = sample fades off), Y = blind on / off, both triggers + B while idle = spike mode (self-timed measurement run, A closes its results), START = quit (voices TL ramp 30 ms then stop, DSP outputs fade 75 ms, screen fades to black 1 s).
 * A to script t = 0: 500 ms (the screen fades its ticks in).
 * Samples: raw PCM16 mono 22050 Hz on the disc root, staged by the image build, never in git: KNOCK.PCM (the knock) and DOOR.PCM (door thunk).
 * Order in main: MPRO zero FIRST (before any snd_init), then the video, snd_init, the ring probe, samples.
 * Cost (ESTIMATE; KB = 1000 B, bytes in brackets): AICA RAM ring 65.5 KB (65,536 B) + samples 44.4 KB (44,416 B = 2 copies x (6,688 + 15,520 B); each allocation is file size + 64 B margin rounded up to 32 B: 6,616 B -> 6,688 B, 15,436 B -> 15,520 B; base and raw copy of the two library clips, sizes read from the files) + driver region 196.6 KB (196,608 B); free sound RAM after the samples 1790.6 KB (1,790,592 B, ledger AICA-094); AICA channels 3 of 64; SH-4 RAM: persistent about 8.3 KB (tables 6.1 KB in the ELF, 1.2 KB cue gains, shadow registers 1.0 KB (1,024 B, al_shadow.c)), transient peak at most 22.2 KB (22,208 B = both clips together, the real peak is the larger one, one file staged at a time, freed); DSP 44 of 128 steps. */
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
KOS_INIT_FLAGS(INIT_DEFAULT);         /* KS_LIB (walk demo build, knock_lib.o): the game app owns init and main; this file gives al_spike_run */
#endif

#define MAX_SAMPLES  65534
#define PREP_MS      120u           /* voices set up this long before the key-on */
#define STOP_GRACE_MS 30u           /* key-off at sample length + this. The same 3 channels serve every knock: the gap to the next knock must stay >= that length (prepare prints a warning if not), or a new setup would restart a voice still playing */
#define READY_MS     60             /* wait for the ARM driver to land a voice setup */
#define NVOICE       3
#define SMP_MARGIN   64u            /* zero bytes uploaded after each sample */

typedef struct { uint32_t base, raw, count; } smp_t;      /* base = faded edges, raw = the same samples with no edge fade (DIAG R trigger) */

static const char *const smp_path[2] = { "/cd/KNOCK.PCM", "/cd/DOOR.PCM" };
static smp_t smp[2];
static int chn[NVOICE] = { -1, -1, -1 };

#define START_MS     500u           /* A to script t = 0: the screen fades its ticks in over this time */
#define QUIT_MS      1000u          /* START to exit: the screen fades to black over this time */

static volatile int running;              /* script clock runs */
static volatile int busy;                 /* A pressed: from the start fade until the script has ended */
static volatile uint32_t t_start;         /* wall clock (ms, low word) at script t = 0 */
static volatile uint32_t start_wall;      /* wall clock at the A press */
static volatile int req_quit, req_mute;
static volatile int script_done;          /* audio thread: a run has ended; the MAIN thread then posts KS_WAITING (the screen mailbox has one writer) */
static volatile int muted;                /* B: knocks are not keyed and the DSP outputs are closed until B again; the script clock and the screen go on */
static volatile uint8_t enc_on = 1;       /* 1 = sign-only encode, 0 = encoder off */
static volatile uint8_t chain_off;        /* DIAG L trigger: no DSP send, no feed voice, DSP outputs closed (rear voices fold to direct) */
static volatile uint8_t fades_off;        /* DIAG R trigger: knocks play the raw sample copy (no edge fade) */
static volatile int16_t meter_lt, meter_rt;

/* Screen states (knock_screen.h): KS_WAITING = centre tick only; KS_RUNNING from the A press = the rest fades in over START_MS, the script clock runs after it;
 * KS_QUITTING from START = fade to black over QUIT_MS. The screen is told the wall clock at each change. */
static uint32_t wall_ms(void) { return (uint32_t)timer_ms_gettime64(); }
static void set_state(ks_state_t st) { ks_screen_state(st, wall_ms()); }

static volatile int spiking;              /* a spike run is on: the screen clock stays 0, the audio side keeps its own */
static uint32_t eng_ms(void) { return wall_ms() - t_start; }      /* script clock of the audio thread */

uint32_t ks_now_ms(void) {
    return (running && !spiking) ? wall_ms() - t_start : 0;       /* the screen's script clock */
}

/* ---- samples */
static int16_t *file_load(const char *path, size_t *len) {
    file_t f = fs_open(path, O_RDONLY);
    if (f < 0) return NULL;
    size_t total = fs_total(f);
    size_t cap = (total + SMP_MARGIN + 31) & ~(size_t)31;                   /* zero margin after the last sample: nothing uninitialised is ever uploaded or read ahead */
    int16_t *buf = (total >= 2 && total / 2 <= MAX_SAMPLES) ? memalign(32, cap) : NULL;
    if (buf) memset(buf, 0, cap);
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
        size_t alloc = (len + SMP_MARGIN + 31) & ~(size_t)31;
        uint32_t raw = snd_mem_malloc(alloc);                    /* second copy before the fade: the DIAG R trigger plays it */
        if (raw) spu_memload(raw, s, alloc);
        int16_t *p = s;                                          /* raised-cosine edges, integer Q15 table from the host (tools/knockgen.py) */
        unsigned cnt = (unsigned)(len / 2);
        for (unsigned k = 0; k < AL_FADE_N && k < cnt; ++k) {
            p[k] = (int16_t)(((int32_t)p[k] * al_fade[k]) >> 15);
            p[cnt - 1 - k] = (int16_t)(((int32_t)p[cnt - 1 - k] * al_fade[k]) >> 15);
        }
        uint32_t at = snd_mem_malloc(alloc);
        if (at) spu_memload(at, s, alloc);
        free(s);
        if (!at || !raw) {
            if (at) snd_mem_free(at);
            if (raw) snd_mem_free(raw);
            printf("KS: no sound RAM for %s\n", smp_path[i]);
            return false;
        }
        smp[i].base = at;
        smp[i].raw = raw;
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
    al_sh_kos_start(c);                                         /* KOS rewrites 0x24 / 0x28 / pitch at START: the shadow forgets them */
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

/* filter cutoff envelope words 0x2C..0x3C (FLV0..FLV4) all the same, rates 0x40 / 0x44 zero: a static cutoff. UNVERIFIED on the chip (Corlett).
 * Shadow only (al_shadow.c): written by the next al_sh_flush. */
static void voice_filter(int c, uint16_t flv) {
    if (!flv) { al_sh_lpf(c, 0, 0); return; }
    al_sh_lpf(c, 1, AL_LPF_Q);
    al_sh_flv(c, flv);
    al_sh_rates(c, 0, 0);
}

static uint32_t stop_at[NVOICE];
static uint8_t keyed[NVOICE];
static uint8_t chs[NVOICE];
static unsigned nkey;
static int16_t pend_lt, pend_rt;
static uint32_t pend_stop_ms;            /* key-off delay of the prepared knock: its own length at its own rate, integer */

/* Set the knock's voices up (not keyed) and write their AICA words. Returns false when a voice did not land. */
static bool prepare(const ka_t *a) {
    if (muted) return false;
    bool dsp = al_dsp_ok() != 0 && !chain_off;                  /* chain off: same path as no DSP */
    bool enc = enc_on != 0;
    smp_t sc = smp[a->sample];
    if (fades_off) sc.base = sc.raw;
    const smp_t *s = &sc;
    unsigned n = 0;
    for (int v = 0; v < NVOICE; ++v) {
        const ks_voice_t *vv = &a->v[v];
        if (!vv->on) continue;
        bool feed = vv->isel == AL_BUS_FEED && vv->imxl;
        if (feed && !dsp) continue;                             /* no reverb without the probe */
        if (stop_at[v]) { static unsigned warned; if (warned < 4) { ++warned; printf("KS: knock at %lu ms starts before voice %d ended\n", (unsigned long)a->t_ms, v); } }
        voice_setup(chn[v], s, a->freq ? a->freq : 22050u);
    }
    for (int v = 0; v < NVOICE; ++v) {
        const ks_voice_t *vv = &a->v[v];
        if (!vv->on) continue;
        bool feed = vv->isel == AL_BUS_FEED && vv->imxl;
        if (feed && !dsp) continue;
        if (!wait_ready(chn[v], s)) { printf("KS: voice %d setup did not land at %lu ms\n", v, (unsigned long)a->t_ms); continue; }
        bool rear = vv->isel >= AL_BUS_CS && vv->isel <= AL_BUS_RS;
        bool fold = rear && (!enc || !dsp);                     /* encoder off, or no DSP: the voice plays direct on its own side */
        al_sh_direct(chn[v], fold ? vv->adl : vv->disdl, fold ? vv->adp : vv->dipan);
        al_sh_send(chn[v], fold ? 0u : (uint16_t)(((uint32_t)vv->imxl << 4) | vv->isel));
        al_sh_tl(chn[v], vv->tl);
        voice_filter(chn[v], vv->flv);
        chs[n++] = (uint8_t)chn[v];
        keyed[v] = 1;
    }
    al_sh_flush();                                              /* all words of the prepared voices, writes only, 8 per g2_lock */
    nkey = n;
    pend_stop_ms = s->count * 1000u / (a->freq ? a->freq : 22050u) + STOP_GRACE_MS;
    pend_lt = enc && dsp ? a->m[0] : a->m[2];
    pend_rt = enc && dsp ? a->m[1] : a->m[3];
    return n != 0;
}

static void fire(void) {
    if (nkey) aica_keyon_single(chs, nkey);
    uint32_t now = eng_ms();
    for (int v = 0; v < NVOICE; ++v)
        if (keyed[v]) { stop_at[v] = now + pend_stop_ms; keyed[v] = 0; }
    meter_lt = pend_lt;
    meter_rt = pend_rt;
    nkey = 0;
}

/* All due voices of a knock key off together: KYONB = 0 on each, ONE KYONEX (aica_keyoff_single), not one strobe per voice (KOS snd_sfx_stop). */
static void stop_due(uint32_t now) {
    uint8_t off[NVOICE];
    unsigned n = 0;
    for (int v = 0; v < NVOICE; ++v)
        if (stop_at[v] && now >= stop_at[v]) { off[n++] = (uint8_t)chn[v]; stop_at[v] = 0; }
    if (n) aica_keyoff_single(off, n);
}

/* Every voice off without a click: TL ramp up to 255 in 6 steps of 5 ms (30 ms), then ONE direct key-off write (aica_keyoff_single, no ARM driver in the path),
 * a 5 ms wait for the release at TL 255, then TL back to 0 for the next setup. */
static void voices_off(void) {
    static const uint8_t ramp[6] = { 0x18, 0x30, 0x50, 0x80, 0xC0, 0xFF };
    uint8_t all[NVOICE];
    for (int r = 0; r < 6; ++r) {
        for (int v = 0; v < NVOICE; ++v) al_sh_tl(chn[v], ramp[r]);
        al_sh_flush();
        thd_sleep(5);
    }
    for (int v = 0; v < NVOICE; ++v) { all[v] = (uint8_t)chn[v]; stop_at[v] = 0; keyed[v] = 0; }
    nkey = 0;
    aica_keyoff_single(all, NVOICE);
    thd_sleep(5);
    for (int v = 0; v < NVOICE; ++v) al_sh_tl(chn[v], 0);
    al_sh_flush();
}

/* DSP outputs open only while not muted (B) and the chain is on (DIAG L trigger). Audio thread only; al_dsp_start leaves them open, so a run starts from 1.
 * Closing goes through al_dsp_fade, which sleeps about 75 ms: the script loop stalls that long on a mute or an L press (the 120 ms PREP_MS lead absorbs it). */
static int gate_state = 1;
static void gate_apply(void) {
    int open = !muted && !chain_off;
    if (open != gate_state) { gate_state = open; al_dsp_gate(open); }
}

/* B: mute on or off. Only the audio thread touches the AICA registers. */
static void mute_toggle(void) {
    muted = !muted;
    printf("KS: audio %s\n", muted ? "MUTED" : "on");
    if (muted) voices_off();
    gate_apply();
}

/* ---- script runner */

/* Milliseconds from the engine clock now until the script loop has work: the next action (a knock
 * PREP_MS early while not prepared; a NULL when the table is done), a voice stop, or spike
 * block bi.
 * 0 = due now. The pad loop also wakes the loop every frame (mute, gate, quit). */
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
static volatile uint8_t spike_block;      /* 0 none, 1 timing, 2 TL steps, 3 cutoffs, 4 rooms, 5 end (stays until A): the screen announces it */

/* One run of an action table: the script (ks_acts) or the spike mode (ks_spike). The spike has no start fade, a silent timing block first, and the screen clock stays 0. */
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
    printf("KS: %s start, encoder %s, DSP %s\n", spike ? "spike" : "script", enc_on ? "ON" : "OFF", al_dsp_ok() ? "ON" : "OFF");
    unsigned i = 0, bi = 0;
    bool prepared = false, landed = false;
    while (running && !req_quit && i < count) {
        uint32_t now = eng_ms();
        if (spike)
            while (bi < ks_spike_block_count && now >= ks_spike_block[bi][0]) spike_block = (uint8_t)ks_spike_block[bi++][1];
        if (req_mute) { req_mute = 0; mute_toggle(); }
        gate_apply();
        stop_due(now);
        const ka_t *a = &acts[i];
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
            if (now >= a->t_ms) { al_dsp_fade(); ++i; }
            break;
        case KA_PRESET:
            if (now >= a->t_ms) { al_dsp_tables(ks_coef[a->preset], ks_madrs[a->preset]); ++i; }
            break;
        default:
            if (now >= a->t_ms) i = count;
            break;
        }
        unsigned sb = spike ? bi : ks_spike_block_count;
        al_mbox_wait(due_ms(i < count ? &acts[i] : NULL, prepared, sb));
    }
    voices_off();
    al_dsp_fade();                           /* both outputs 15 -> 0 over about 75 ms, then the program stops */
    al_dsp_stop();
    running = 0;
    script_done = 1;                         /* before busy = 0, so the pad thread sees the end before it can see an idle engine */
    busy = 0;
    spiking = 0;
    printf("KS: %s %s\n", spike ? "spike" : "script", (i >= count) ? "end" : "stopped");
}

static void run_script(void) { run_acts(ks_acts, ks_act_count, 0); }

/* Spike mode: self-timed, on a pad combo (both triggers + B while idle), never part of the default path. Blocks: timing (silent), TL steps, cutoffs, rooms (tools/knockgen.py build_spike,
 * tools/spike_analyze.py reads the capture). The toggles are cleared for the run and restored. The END screen stays until A. */
static volatile int req_spike;
static volatile int32_t spike_res[KS_SPIKE_RES];
static const uint8_t spike_unit[KS_SPIKE_RES] = { 0, 0, 1, 1, 2, 1, 1, 1 };   /* NS NS US US MS US US US */

static void spike_run(void) {
    uint8_t sc = chain_off, sf = fades_off;
    chain_off = 0;
    fades_off = 0;
    run_acts(ks_spike, ks_spike_count, 1);
    chain_off = sc;
    fades_off = sf;
    spike_block = 5;
    printf("KS: spike results: G2 write %ld ns, G2 read %ld ns, SQ 1 KB slice max %ld us, sleep(1) max %ld us, preset swap %ld ms, key-off call %ld us\n",
           (long)spike_res[0], (long)spike_res[1], (long)spike_res[2], (long)spike_res[3], (long)spike_res[4], (long)spike_res[5]);
    printf("KS: spike results: wake avg %ld us, wake max %ld us\n", (long)spike_res[6], (long)spike_res[7]);
}

#define WAKE_N 200u                       /* wake-latency probe: posts */
static volatile uint64_t wake_t0;         /* probe: ns time of the last post. 64-bit: the store is
                                             two words, not atomic; a wake between them reads a torn
                                             stamp, at most one biased sample a post */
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

/* Spike block 1, silent: what each hardware call costs. Voice 63 is unused by this app (KOS gives out low channels), only its direct word is written, back to the value it had.
 * Results go to spike_res (the END screen) and one serial line at the end; ESTIMATEs become MEASURED when the screen shows them. */
static void spike_timing(void) {
    const uint32_t ch = 63, off = AICA_VOICE_OFF(ch, AICA_V_DIRECT);
    uint32_t keep = aica_rd(off);
    uint64_t t0 = timer_ns_gettime64();
    for (int i = 0; i < 2000; ++i) aica_wr(off, keep);
    spike_res[0] = (int32_t)((timer_ns_gettime64() - t0) / 2000u);
    t0 = timer_ns_gettime64();
    uint32_t sink = 0;
    for (int i = 0; i < 500; ++i) sink += aica_rd(off);
    spike_res[1] = (int32_t)((timer_ns_gettime64() - t0) / 500u + (sink == 0xFFFFFFFFu));
    uint32_t blk = snd_mem_malloc(1024);
    uint64_t worst = 0;
    if (blk) {
        for (int i = 0; i < 64; ++i) {
            t0 = timer_ns_gettime64();
            spu_memset_sq(blk, 0, 1024);
            uint64_t d = timer_ns_gettime64() - t0;
            if (d > worst) worst = d;
        }
        snd_mem_free(blk);
    }
    spike_res[2] = (int32_t)(worst / 1000u);
    uint64_t sw = 0, tot = 0;
    for (int i = 0; i < 200; ++i) {
        t0 = timer_ns_gettime64();
        thd_sleep(1);
        uint64_t d = timer_ns_gettime64() - t0;
        tot += d;
        if (d > sw) sw = d;
    }
    spike_res[3] = (int32_t)(sw / 1000u);
    t0 = timer_ns_gettime64();
    al_dsp_tables(ks_coef[KS_P_CLOSET], ks_madrs[KS_P_CLOSET]);
    spike_res[4] = (int32_t)((timer_ns_gettime64() - t0) / 1000000u);
    uint8_t c63 = (uint8_t)ch;
    t0 = timer_ns_gettime64();
    for (int i = 0; i < 20; ++i) aica_keyoff_single(&c63, 1);
    spike_res[5] = (int32_t)((timer_ns_gettime64() - t0) / 20000u);
    aica_wr(off, keep);
    wake_probe();
    printf("KS: spike timing: sleep(1) avg %lu us max %lu us over 200\n", (unsigned long)(tot / 200000u), (unsigned long)(sw / 1000u));
}

static volatile int req_start;

static void *audio_main(void *unused) {
    (void)unused;
    while (!req_quit) {
        if (req_start) { req_start = 0; run_script(); }
        else if (req_spike) { req_spike = 0; spike_run(); }
        else al_mbox_wait(AL_WAIT_FOREVER);             /* the pad loop wakes it each frame */
    }
    return NULL;
}

#ifdef KS_LIB
/* Walk demo: after START, a gate screen offers the spike blocks (A = run, B / START / 10 s without a press = skip, silent). The caller has stopped its own audio
 * (al_audio_stop) and drawn its last frame; PVR, video, snd_init and the DSP boot are done (al_audio_start). Only on A: voices 3 more of 64 and the two Knock clips
 * (44.4 KB (44,416 B) sound RAM) are taken, kept until power off; every knock of the run is SPIKE_SOFT_TL (12 dB) under the demo level (tools/knockgen.py).
 * Returns 0 when skipped, when A closes the results or on START, -1 if the setup failed. */
#ifndef KS_SPIKE_GATE
#define KS_SPIKE_GATE 6u                 /* ks_diag_t.spike value of the gate screen (knock_screen.c draws its text) */
#endif
#define GATE_MS 10000u                   /* gate screen without a press: skip */

int al_spike_run(void) {
    if (ks_screen_init(ks_cues, ks_cue_count) < 0) { printf("KS: screen init failed\n"); return -1; }
    ks_diag_t diag;
    memset(&diag, 0, sizeof(diag));
    uint32_t prev = 0;
    set_state(KS_WAITING);
    {   /* gate: nothing sounds unless A. The screen says what comes (KS_SPIKE_GATE); B, START or GATE_MS without a press = skip, silent */
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        prev = st ? st->buttons : 0;                              /* a START still held from the walk is not a press here */
        uint32_t t0 = wall_ms();
        int go = 0;
        diag.spike = KS_SPIKE_GATE;
        while ((int32_t)(wall_ms() - (t0 + GATE_MS)) < 0) {
            dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
            st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
            uint32_t now = st ? st->buttons : 0, down = now & ~prev;
            prev = now;
            if (down & CONT_A) { go = 1; break; }
            if (down & (CONT_B | CONT_START)) break;
            ks_screen_frame(0, wall_ms(), &diag);
        }
        if (!go) { printf("KS: spike skipped\n"); ks_screen_shutdown(); return 0; }
    }
    if (chn[0] < 0) {
        for (int v = 0; v < NVOICE; ++v) { chn[v] = snd_sfx_chn_alloc(); al_sh_kos_start(chn[v]); }
        if (chn[0] < 0 || chn[1] < 0 || chn[2] < 0 || !samples_load()) { printf("KS: spike setup failed\n"); ks_screen_shutdown(); return -1; }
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
        if (busy) seen = 1;
        if (down & CONT_START) break;
        if ((down & CONT_A) && seen && spike_block && !busy && !req_spike) break;      /* A closes the results */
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
int main(void) {
    thd_set_hz(1000);                        /* KOS scheduler tick 1 ms (default 100 Hz): thd_sleep() wakes at tick boundaries */
    aica_dsp_mpro_zero();                    /* FIRST: a stale DSP program must not write sound RAM while the driver loads */
    pvr_init_defaults();
    vid_set_mode(DM_640x480, PM_RGB565);
    if (snd_init() < 0) { printf("KS: snd_init failed\n"); return 1; }
    al_dsp_boot();                           /* prints its own diagnostic lines; on failure reverb and encode stay off */
    for (int v = 0; v < NVOICE; ++v) { chn[v] = snd_sfx_chn_alloc(); al_sh_kos_start(chn[v]); }
    if (chn[0] < 0 || chn[1] < 0 || chn[2] < 0 || !samples_load()) { printf("KS: channel or sample setup failed, demo refused\n"); return 1; }
    printf("KS: sound RAM free %lu KB, voices %d %d %d\n", (unsigned long)(snd_mem_available() / 1024), chn[0], chn[1], chn[2]);
    if (ks_screen_init(ks_cues, ks_cue_count) < 0) { printf("KS: screen init failed\n"); return 1; }
    kthread_t *th = thd_create(0, audio_main, NULL);

    ks_diag_t diag;
    memset(&diag, 0, sizeof(diag));
    uint32_t prev = 0, quit_wall = 0;
    uint8_t prev_lt = 0, prev_rt = 0;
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
                if (spike_block && !busy && !req_spike) spike_block = 0;           /* A closes the spike results screen */
                else if (busy || req_start || req_spike) { enc_on = enc_on ? 0 : 1; printf("KS: encoder %s\n", enc_on ? "ON" : "OFF"); }
                else { script_done = 0; start_wall = wall_ms(); set_state(KS_RUNNING); req_start = 1; }   /* a run that ended this very iteration: drop its WAITING, RUNNING wins (script_done is set before busy clears, so it is already set here) */
            }
        }
        if (down & CONT_Y) diag.blind = diag.blind ? 0 : 1;
        diag.diag = (now & CONT_X) ? 1 : 0;
        /* DIAG only (X held): L trigger = chain off, R trigger = fades off, one toggle and one serial line per press (edge on 128). */
        uint8_t lt = (st && st->ltrig > 128) ? 1 : 0, rt = (st && st->rtrig > 128) ? 1 : 0;
        if (diag.diag && !req_quit) {
            if (lt && !prev_lt) { chain_off = chain_off ? 0 : 1; printf("KS: chain %s\n", chain_off ? "OFF" : "on"); }
            if (rt && !prev_rt) { fades_off = fades_off ? 0 : 1; printf("KS: sample fades %s\n", fades_off ? "OFF" : "on"); }
        }
        prev_lt = lt;
        prev_rt = rt;
        if (lt && rt && (down & CONT_B) && !diag.diag && !busy && !req_start && !req_spike && !spike_block && !req_quit) { req_spike = 1; printf("KS: spike requested\n"); }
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
