/* Walk demo audio: the audio thread that turns the mailbox (al_mbox.h, posted by game_app.c) into sound. Sole AICA writer while it runs.
 * Events: STEP -> one of three step clips (soft floors reuse the hard set, quieter and darker: no soft clip in the library, DEPARTURE in the tracker), FIRE -> shot,
 * IMPACT -> hit (on metal: the hit or ping clip pitched down, a clang), ONESHOT WALK_SND_BLAST -> blast; a step on water adds a
 * splash layer to the hard step. Every sound goes through the voice pool (al_pool.c): direct pan by azimuth, distance in TL, and a feed to the room reverb.
 * Room reverb: the Knock's 44-step DSP program with the listener's room preset (al_rooms.h, baked from the level). Inside a room: its preset. Across an opening
 * (+-1.5 m band, walk_bed.h) the COEF words follow the listener's position t (same delay class, no ring clear); a class change (the hall door) swaps at t 0.5
 * (fade about 75 ms, sliced clear about 64 ms: a tail dip of about 140 ms, under the bed blend). A side with no preset (the junction) takes the other side's.
 * Ambient beds (al_bed.c): BED_HALL, BED_CORR, BED_SMALL.PCM, PCM16 mono 11025 Hz 5.0 s loops, one voice each, levels by position (walk_bed.c: equal-power
 * cos/sin across the opening band, the same t as the reverb); al_bed slews 0.375 dB/ms at most. A missing bed file = that bed silent.
 * Disc files: STEP_C1..3.PCM, STEP_S1..3.PCM (optional), SHOT.PCM, HIT.PCM, PING.PCM, BLAST.PCM, SPLASH.PCM, raw PCM16 mono 22050 Hz, staged by the image build, never in git. A missing file = that sound silent.
 * Cost (sh-elf-size): SH-4 RAM static 0.4 KB here (385 B: clip table, morph state), code 2.1 KB (2,071 B) + al_pool + al_shadow; AICA RAM ring 65.5 KB (65,536 B) + clips (sizes printed at load);
 * AICA voices 27 of 64 (24 pool + 3 beds); AICA RAM beds 330.8 KB (3 x 110,272 B = 330,816 B, 32 B rounding); DSP 44 of 128 steps; VRAM 0. Audio thread blocks in al_mbox_wait: woken by a post or the listener write, or at the next
 * bed slew step, start check or key off (game_app sets thd_set_hz(1000): 1 ms timeouts).
 */
#include <stdio.h>
#include <string.h>
#include <kos.h>
#include <arch/timer.h>
#include <dc/sound/sound.h>
#include "aica_reg.h"
#include "al_mbox.h"
#include "al_pool.h"
#include "al_rooms.h"
#include "al_bed.h"
#include "walk_bed.h"
#include "al_shadow.h"
#include "knock_data.h"
#include "al_dsp.h"
#include "level_data.h"
#include "walk_sounds.h"

#define FS_CLIP       22050u
#define FS_BED        11025u
#define FS_RAIN       22050u        /* rain is hiss: most of it lies above 5.5 kHz */
#define BED_WIND_IN   3u
#define BED_WIND_OUT  4u
#define BED_RAIN_IN   5u
#define BED_RAIN_OUT  6u
#define WIND_OUT_LAG_MS 2500u       /* the outside voice keys on half a loop late: out of step */
#define RAIN_OUT_LAG_MS 1250u
#define STEP_TL       40u           /* -15 dB at the working 0.375 dB a unit: steps under the shots (design, ESTIMATE) */
#define SOFT_TL       6u            /* soft floor with the hard clips: a further -2.25 dB */
#define SOFT_FLV      0x1DFCu       /* 2 kHz cutoff code (tools/knockgen.py flv(2000), the spike CUTOFF block measures it) */
#define HIT_TL        8u
#define PING_TL       13u           /* PING peak 1.8 dB over HIT in the file: +5 TL (1.9 dB) over HIT, same peak as the nail hit (ESTIMATE, the TL figure is DISPUTED) */
#define FS_THUNDER    11025u        /* thunder is a low roll: 5 s fits the 65,534-sample limit */
#define THUNDER_TL    33u           /* level under the shot */
#define THUNDER_Q     2u            /* thunders on their way at once */
#define SOUND_MPS     343.0f        /* speed of sound, m/s */
#define CLANG_FREQ    16538u        /* 3/4 of 22050 Hz: the nail clips a fourth lower, a heavier body */
#define BLAST_TL      40u           /* -15 dB: 6 dB under the shot, RMS over the first 0.3 s */
#define SPLASH_TL     48u           /* splash layer 3 dB under the step */
#define PRIO_STEP     1u
#define PRIO_HIT      2u
#define PRIO_SHOT     3u

static al_clip_t step_h[3], step_s[3], shot, hit, ping, blast, splash;
static al_clip_t thunder;
static al_clip_t hit_low, ping_low;      /* hit and ping at CLANG_FREQ: same sound RAM */
static int soft_own;                     /* 1 = STEP_S clips on the disc */
static unsigned step_next;

static volatile int quit;
static kthread_t *th;

static uint8_t cur_cls = 0xFF;           /* 0xFF = no table loaded yet: the first room loads its tables in full */
static uint8_t feed, feed_tl;
static uint16_t coef_now[AL_DSP_STEPS];

static uint32_t ms(void) { return (uint32_t)timer_ms_gettime64(); }


/* Reverb by position (walk_bed.c walk_rev_mix): COEF = the weighted mean of the presets in reach, only changed words written; a delay-class change (the hall door)
 * swaps the tables when the other class's share passes 0.55 (back below 0.45): the ~140 ms tail dip sits in the middle of the bed blend, not on a timer.
 * The junction (no preset) blends its corridors. Away from every opening the room's own preset: as before. */
static void reverb_pos(const walk_bed_t *o) {
    uint16_t c[AL_DSP_STEPS];
    uint8_t send = feed;
    uint8_t ftl = feed_tl;
    int cls = walk_rev_mix(o, cur_cls == 0xFF ? -1 : cur_cls, c, &send, &ftl);
    if (cls < 0) return;                                               /* no preset in reach: keep the reverb */
    feed = send;
    feed_tl = ftl;
    if (!al_dsp_ok()) return;
    if ((uint8_t)cls != cur_cls) {                                     /* class change: fade, sliced clear, new tables (MADRS of the class) */
        const al_room_t *R = NULL;
        for (unsigned r = 0; r < AL_ROOMS && !R; ++r) if (al_rooms[r].has && al_rooms[r].cls == cls) R = &al_rooms[r];
        if (cur_cls != 0xFF) al_dsp_fade();
        al_dsp_tables(c, R->madrs);
        memcpy(coef_now, c, sizeof(coef_now));
        cur_cls = (uint8_t)cls;
        printf("AL: reverb class %d, full swap\n", cls);
        return;
    }
    for (unsigned i = 0; i < AL_DSP_STEPS; ++i)
        if (c[i] != coef_now[i]) { coef_now[i] = c[i]; al_dsp_coef_live(i, &coef_now[i], 1); }
}

static al_listener_t lis_now;             /* the last listener, and its outdoor exposure */
static walk_bed_t out_now;
static int have_lis;

typedef struct {
    uint32_t at;                         /* audio-thread ms when it arrives, 0 = slot free */
    float x, y;                          /* strike point, m */
} thunder_t;
static thunder_t thunder_q[THUNDER_Q];

static void listener_pos(const al_listener_t *l) {
    walk_bed_t o;
    int room = l->room == AL_ROOM_NONE ? -1 : (int)l->room;
    walk_bed_eval(l->x, l->y, room, &o);
    walk_out_eval(l->x, l->y, l->yaw, room, &o);
    al_bed_target(o.tl, o.flv);
    for (unsigned i = 0; i < AL_BEDS; ++i) {
        al_bed_place(i, o.pan[i], al_dsp_ok());
    }
    reverb_pos(&o);
    lis_now = *l;
    out_now = o;
    have_lis = 1;
}

/* Queues the thunder of a strike at (x, y) m: it arrives distance / SOUND_MPS after now (ms).
 * A full queue drops it. */
static void thunder_post(float x, float y, uint32_t now) {
    if (!have_lis || !thunder.base) {
        return;
    }
    float d = shz_vec2_magnitude(shz_vec2_init(x - lis_now.x, y - lis_now.y));
    for (unsigned i = 0; i < THUNDER_Q; ++i) {
        if (thunder_q[i].at == 0u) {
            uint32_t at = now + (uint32_t)(d * (1000.0f / SOUND_MPS)) + 1u;
            thunder_q[i] = (thunder_t){ at ? at : 1u, x, y };
            return;
        }
    }
}

/* Plays thunder from strike (x, y) as heard where the listener stands: in the open its full
 * level from the strike's direction; elsewhere through the opening the yard's sounds come
 * through, with the outside wind bed's extra TL and cutoff (the area law of walk_out_eval).
 * Played 1 m from the listener: the pool adds no distance loss. Silent with no way out. */
static void thunder_play(float x, float y, uint32_t now) {
    float dx = x - lis_now.x;
    float dy = y - lis_now.y;
    unsigned add = 0u;
    uint16_t flv = 0u;
    if (al_out_room >= 0) {
        const al_out_src_t *W = &al_out_src[0];
        uint8_t ti = out_now.tl[W->in_bed];
        uint8_t to = out_now.tl[W->out_bed];
        if (ti == AL_BED_SILENT && to == AL_BED_SILENT) {
            return;
        }
        if (to < ti) {                                  /* the opening is louder: through it */
            add = (unsigned)(to - W->tl);
            flv = out_now.flv[W->out_bed];
            dx = out_now.out_dx;
            dy = out_now.out_dy;
        } else {
            add = (unsigned)(ti - W->tl);
        }
    }
    float m = shz_vec2_magnitude(shz_vec2_init(dx, dy));
    if (m > 0.01f) {
        dx /= m;
        dy /= m;
    } else {
        dx = 0.0f;
        dy = 1.0f;
    }
    unsigned tl = THUNDER_TL + add;
    al_pool_play(&thunder, PRIO_SHOT, lis_now.x + dx, lis_now.y + dy, lis_now.z,
                 (uint8_t)(tl > 255u ? 255u : tl), flv == AL_BED_OPEN ? 0u : flv, now);
}

/* Plays every queued thunder that has arrived by now (ms); returns ms until the next, or
 * AL_WAIT_FOREVER. */
static uint32_t thunder_tick(uint32_t now) {
    uint32_t due = AL_WAIT_FOREVER;
    for (unsigned i = 0; i < THUNDER_Q; ++i) {
        thunder_t *q = &thunder_q[i];
        if (q->at == 0u) {
            continue;
        }
        if ((int32_t)(now - q->at) >= 0) {
            q->at = 0u;
            thunder_play(q->x, q->y, now);
        } else if (q->at - now < due) {
            due = q->at - now;
        }
    }
    return due;
}

/* Plays the sound of one mailbox event e (positions in metres) through the voice pool at audio
 * thread time now (ms). A clip that is not loaded plays nothing. */
static void event(const al_event_t *e, uint32_t now) {
    switch (e->type) {
    case AL_EV_STEP: {
        int soft = e->arg == LV_TAG_WOOD || e->arg == LV_TAG_CARPET;
        const al_clip_t *set = (soft && soft_own) ? step_s : step_h;
        unsigned v = step_next++ % 3u;
        uint8_t tl = (uint8_t)(STEP_TL + (soft && !soft_own ? SOFT_TL : 0u));
        al_pool_play(&set[v], PRIO_STEP, e->x, e->y, e->z, tl, soft && !soft_own ? SOFT_FLV : 0u, now);
        if (e->arg == WALK_TAG_WATER) {                 /* no splash clip: the step alone */
            al_pool_play(&splash, PRIO_STEP, e->x, e->y, e->z, SPLASH_TL, 0u, now);
        }
        break;
    }
    case AL_EV_FIRE:
        al_pool_play(&shot, PRIO_SHOT, e->x, e->y, e->z, 0, 0, now);
        break;
    case AL_EV_IMPACT: {                                /* id 1 = the ricochet landing */
        int pg = e->id == 1 && ping.base;               /* no PING.PCM: the nail hit */
        int metal = e->arg == LV_TAG_METAL;
        const al_clip_t *c = pg ? (metal ? &ping_low : &ping) : (metal ? &hit_low : &hit);
        al_pool_play(c, PRIO_HIT, e->x, e->y, e->z, pg ? PING_TL : HIT_TL, 0, now);
        break;
    }
    case AL_EV_ONESHOT:
        if (e->id == WALK_SND_BLAST) {                  /* no BLAST.PCM: silent */
            al_pool_play(&blast, PRIO_SHOT, e->x, e->y, e->z, BLAST_TL, 0, now);
        } else if (e->id == WALK_SND_THUNDER) {         /* no THUNDER.PCM: silent */
            thunder_post(e->x, e->y, now);
        }
        break;
    default:                                            /* DOOR: no clip on this disc */
        break;
    }
}

static void *audio_main(void *unused) {
    (void)unused;
    if (al_dsp_ok()) al_dsp_start(ks_coef[KS_P_CLOSET], ks_madrs[KS_P_CLOSET]);   /* program running (Knock closet tables); the first room replaces them */
    al_listener_t l;
    al_event_t e;
    while (!quit) {
        uint32_t now = ms();
        while (al_mbox_pop(&e)) event(&e, now);
        int fresh = al_mbox_get_listener(&l);
        if (fresh) listener_pos(&l);
        al_bed_tick(now);
        al_mix_t mix = { al_dsp_ok(), feed, feed_tl };
        al_pool_tick(fresh ? &l : NULL, &mix, now);
        uint32_t due = al_bed_due_ms(now);                             /* sleep until the mailbox */
        uint32_t pd = al_pool_due_ms(now);                             /* signals or work is due */
        uint32_t td = thunder_tick(now);
        due = pd < due ? pd : due;
        al_mbox_wait(td < due ? td : due);
    }
    al_pool_all_off();
    al_bed_off();
    al_dsp_fade();
    al_dsp_stop();
    return NULL;
}

void al_audio_start(void) {
    aica_dsp_mpro_zero();                                              /* FIRST: a stale DSP program must not write sound RAM while the driver loads */
    if (snd_init() < 0) { printf("AL: snd_init failed, no audio\n"); return; }
    al_dsp_boot();                                                     /* prints its own lines; on failure no reverb, direct sound only */
    if (al_pool_init() < 0) { printf("AL: no audio\n"); return; }
    static const char *const hp[3] = { "/cd/STEP_C1.PCM", "/cd/STEP_C2.PCM", "/cd/STEP_C3.PCM" };
    static const char *const sp[3] = { "/cd/STEP_S1.PCM", "/cd/STEP_S2.PCM", "/cd/STEP_S3.PCM" };
    for (int i = 0; i < 3; ++i) al_clip_load(&step_h[i], hp[i], FS_CLIP);
    soft_own = 1;
    for (int i = 0; i < 3; ++i) if (al_clip_load(&step_s[i], sp[i], FS_CLIP) < 0) soft_own = 0;
    if (!soft_own)                                                     /* all three or none: a partial set gives its sound RAM back */
        for (int i = 0; i < 3; ++i) if (step_s[i].base) { snd_mem_free(step_s[i].base); step_s[i].base = 0; }
    if (!soft_own) printf("AL: no soft step clips, soft floors reuse the hard set (TL +%u, 2 kHz cutoff)\n", SOFT_TL);
    if (al_clip_load(&shot, "/cd/SHOT.PCM", FS_CLIP) < 0) printf("AL: SHOT.PCM missing, shots silent\n");
    if (al_clip_load(&hit, "/cd/HIT.PCM", FS_CLIP) < 0) printf("AL: HIT.PCM missing, impacts silent\n");
    if (al_clip_load(&ping, "/cd/PING.PCM", FS_CLIP) < 0) printf("AL: PING.PCM missing, ricochet landing uses the nail hit\n");
    hit_low = hit;
    hit_low.freq = CLANG_FREQ;
    ping_low = ping;
    ping_low.freq = CLANG_FREQ;
    if (al_clip_load(&blast, "/cd/BLAST.PCM", FS_CLIP) < 0) {
        printf("AL: BLAST.PCM missing, blasts silent\n");
    }
    if (al_clip_load(&thunder, "/cd/THUNDER.PCM", FS_THUNDER) < 0) {
        printf("AL: THUNDER.PCM missing, no thunder\n");
    }
    if (al_clip_load(&splash, "/cd/SPLASH.PCM", FS_CLIP) < 0) {
        printf("AL: SPLASH.PCM missing, water steps are plain steps\n");
    }
    static const char *const bp[3] = {                       /* index = al_bed_rooms bed */
        "/cd/BED_HALL.PCM", "/cd/BED_CORR.PCM", "/cd/BED_SMALL.PCM"
    };
    for (unsigned i = 0; i < 3; ++i) {
        al_bed_load(i, bp[i], FS_BED);
    }
    if (al_bed_load(BED_WIND_IN, "/cd/BED_WIND.PCM", FS_BED) == 0) {  /* index = al_out_src */
        al_bed_share(BED_WIND_OUT, BED_WIND_IN, FS_BED, WIND_OUT_LAG_MS);
    }
    if (al_bed_load(BED_RAIN_IN, "/cd/BED_RAIN.PCM", FS_RAIN) == 0) {
        al_bed_share(BED_RAIN_OUT, BED_RAIN_IN, FS_RAIN, RAIN_OUT_LAG_MS);
    }
    printf("AL: sound RAM largest free block %lu KB after the clips\n",
           (unsigned long)(snd_mem_available() / 1024));
    quit = 0;
    th = thd_create(0, audio_main, NULL);
}

void al_audio_stop(void) {
    if (!th) return;
    quit = 1;
    al_mbox_wake();
    thd_join(th, NULL);
    th = NULL;
}
