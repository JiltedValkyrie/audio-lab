/* walk_audio.c: the walk demo's audio thread, the only AICA writer while it runs.
 *
 * Turns the mailbox (al_mbox.h, posted by game_app.c) into sound: steps, shots, impacts, the
 * barrel blast and thunder through the voice pool (al_pool.c); the ambient and outdoor beds and
 * the room reverb follow the listener's position (walk_bed.c). Loads every clip from the disc at
 * start; a missing clip leaves that sound silent.
 *
 * Use: al_audio_start once after snd and PVR setup (inits snd, boots the DSP, loads the clips,
 * starts the thread); al_audio_stop to end it (all voices off, DSP faded and stopped).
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
#ifdef GAME_GUST
#include "walk_gust.h"
#endif

#define FS_CLIP       22050u
#define FS_BED        11025u
#define FS_RAIN       22050u        /* rain is hiss: most of it lies above 5.5 kHz */
#define BED_WIND_IN   3u
#define BED_WIND_OUT  4u
#define BED_RAIN_IN   5u
#define BED_RAIN_OUT  6u
#define WIND_OUT_LAG_MS 2500u       /* the outside voice keys on half a loop late: out of step */
#define RAIN_OUT_LAG_MS 1250u
#define STEP_TL       3u            /* steps under the shots */
#define STEP_GAIN     AL_GAIN_X2    /* the step clips are quiet files */
#define SOFT_TL       6u            /* soft floor with the hard clips: this much further down */
#define SOFT_FLV      0x1DFCu       /* 2 kHz cutoff code (tools/knockgen.py flv(2000)) */
#define HIT_TL        8u
#define PING_TL       13u           /* the ping at the nail hit's peak */
#define FS_THUNDER    11025u        /* thunder is a low roll: 5 s fits the one-shot sample limit */
#define THUNDER_TL    17u           /* loudest roll at the shot's level */
#define THUNDER_Q     2u            /* thunders on their way at once */
#define SOUND_MPS     343.0f        /* speed of sound, m/s */
#define CLANG_FREQ    16538u        /* 3/4 of 22050 Hz: the nail clips a fourth lower */
#define TICK_FREQ     33075u        /* 3/2 of 22050 Hz: the nail hit a fifth higher, a click */
#define TORCH_TL      32u           /* torch click under the steps */
#define DRY_FREQ      44100u        /* twice 22050 Hz: the nail hit an octave higher, a snap */
#define DRY_TL        24u           /* dry fire under the steps, over the torch */
#define RELOAD_N      3u            /* reload clips: mag out, mag in, slide */
#define RELOAD_TL     16u           /* one level: the pack's own balance between the three */
#define BLAST_TL      40u           /* under the shot */
#define SPLASH_TL     11u           /* splash layer under the step */
#define SPLASH_GAIN   AL_GAIN_X2
#define OUT_GAIN      AL_GAIN_X4    /* wind and rain are quiet files */
#define PRIO_STEP     1u
#define PRIO_HIT      2u
#define PRIO_SHOT     3u
#define STEP_N        3u            /* step clips a set, played in turn */
#define BED_ROOM_N    3u            /* room beds: hall, corridor, small room */
#define CLS_NONE      0xFFu         /* no reverb tables loaded yet */
#define PING_ID       1u            /* IMPACT id of the ricochet landing */
#define TL_MAX        255u
#define DIR_MIN_M     0.01f         /* under this the thunder comes from straight ahead */
#define MS_PER_S      1000.0f
#define KIB           1024u
#define GUST_AHEAD_MS 8u            /* half a listener update: the level lands on the gust's time */

static al_clip_t step_h[STEP_N];
static al_clip_t step_s[STEP_N];
static al_clip_t shot;
static al_clip_t hit;
static al_clip_t ping;
static al_clip_t blast;
static al_clip_t splash;
static al_clip_t thunder;
static al_clip_t hit_low;                /* hit and ping at CLANG_FREQ: same sound RAM */
static al_clip_t ping_low;
static al_clip_t hit_tick;                /* hit at TICK_FREQ: the torch click */
static al_clip_t hit_dry;                 /* hit at DRY_FREQ: the dry fire */
static al_clip_t reload[RELOAD_N];        /* index = id - WALK_SND_MAG_OUT */
static int soft_own;                     /* 1 = STEP_S clips on the disc */
static unsigned step_next;

static volatile int quit;
static kthread_t *th;

static uint8_t cur_cls = CLS_NONE;       /* the first room loads its tables in full */
static uint8_t feed;
static uint8_t feed_tl;
static uint16_t coef_now[AL_DSP_STEPS];

/* Audio thread time, ms since boot (wraps after 49 days). */
static uint32_t ms(void) {
    return (uint32_t)timer_ms_gettime64();
}

/* Reverb for the listener's beds o (walk_rev_mix): writes only the COEF words that changed; a
 * delay-class change fades, clears the ring in slices and loads the class's tables. No preset in
 * reach or no DSP: the reverb stays as it is. Sets feed and feed_tl. */
static void reverb_pos(const walk_bed_t *o) {
    uint16_t c[AL_DSP_STEPS];
    uint8_t send = feed;
    uint8_t ftl = feed_tl;
    int cls = walk_rev_mix(o, cur_cls == CLS_NONE ? -1 : cur_cls, c, &send, &ftl);
    if (cls < 0) {
        return;                                                        /* keep the reverb */
    }
    feed = send;
    feed_tl = ftl;
    if (!al_dsp_ok()) {
        return;
    }
    if ((uint8_t)cls != cur_cls) {                     /* class change: fade, clear, new tables */
        const al_room_t *R = NULL;
        for (unsigned r = 0; r < AL_ROOMS && !R; ++r) {
            if (al_rooms[r].has && al_rooms[r].cls == cls) {
                R = &al_rooms[r];
            }
        }
        if (cur_cls != CLS_NONE) {
            al_dsp_fade();
        }
        al_dsp_tables(c, R->madrs);
        memcpy(coef_now, c, sizeof(coef_now));
        cur_cls = (uint8_t)cls;
        printf("AL: reverb class %d, full swap\n", cls);
        return;
    }
    for (unsigned i = 0; i < AL_DSP_STEPS; ++i) {
        if (c[i] != coef_now[i]) {
            coef_now[i] = c[i];
            al_dsp_coef_live(i, &coef_now[i], 1);
        }
    }
}

#ifdef GAME_GUST
static const unsigned gust_span[AL_OUT_SRC] = { 16u, 8u };    /* TL units, wind then rain */
static uint32_t gust_t0;                 /* audio-thread ms at the gust clock's zero */

/* Moves the outdoor beds' levels in tl with the gust due GUST_AHEAD_MS after now (ms). */
static void gust_apply(uint8_t tl[AL_BEDS], uint32_t now) {
    if (al_out_room < 0) {
        return;
    }
    float g = al_sched_at(&walk_gust, now - gust_t0, GUST_AHEAD_MS, NULL);
    for (unsigned q = 0; q < AL_OUT_SRC; ++q) {
        const al_out_src_t *S = &al_out_src[q];
        tl[S->in_bed] = walk_gust_tl(tl[S->in_bed], g, gust_span[q]);
        tl[S->out_bed] = walk_gust_tl(tl[S->out_bed], g, gust_span[q]);
    }
}
#endif

static al_listener_t lis_now;             /* the last listener, and its outdoor exposure */
static walk_bed_t out_now;
static int have_lis;

typedef struct {
    uint32_t at;                         /* audio-thread ms when it arrives, 0 = slot free */
    float x;                             /* strike point, m */
    float y;
} thunder_t;
static thunder_t thunder_q[THUNDER_Q];

/* Takes listener l: room and outdoor bed levels, bed directions, reverb; keeps l and its outdoor
 * exposure for the thunder. */
static void listener_pos(const al_listener_t *l) {
    walk_bed_t o;
    int room = l->room == AL_ROOM_NONE ? -1 : (int)l->room;
    walk_bed_eval(l->x, l->y, room, &o);
    walk_out_eval(l->x, l->y, l->yaw, room, &o);
#ifdef GAME_GUST
    uint8_t tl[AL_BEDS];
    memcpy(tl, o.tl, sizeof(tl));
    gust_apply(tl, ms());
    al_bed_target(tl, o.flv);
#else
    al_bed_target(o.tl, o.flv);
#endif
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
            uint32_t at = now + (uint32_t)(d * (MS_PER_S / SOUND_MPS)) + 1u;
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
    if (m > DIR_MIN_M) {
        dx /= m;
        dy /= m;
    } else {
        dx = 0.0f;
        dy = 1.0f;
    }
    unsigned tl = THUNDER_TL + add;
    al_pool_play(&thunder, PRIO_SHOT, lis_now.x + dx, lis_now.y + dy, lis_now.z,
                 (uint8_t)(tl > TL_MAX ? TL_MAX : tl), flv == AL_BED_OPEN ? 0u : flv, now);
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
        unsigned v = step_next++ % STEP_N;
        uint8_t tl = (uint8_t)(STEP_TL + (soft && !soft_own ? SOFT_TL : 0u));
        al_pool_play(&set[v], PRIO_STEP, e->x, e->y, e->z, tl, soft && !soft_own ? SOFT_FLV : 0u,
                     now);
        if (e->arg == LV_TAG_WATER) {                 /* no splash clip: the step alone */
            al_pool_play(&splash, PRIO_STEP, e->x, e->y, e->z, SPLASH_TL, 0u, now);
        }
        break;
    }
    case AL_EV_FIRE:
        al_pool_play(&shot, PRIO_SHOT, e->x, e->y, e->z, 0, 0, now);
        break;
    case AL_EV_IMPACT: {
        int pg = e->id == PING_ID && ping.base;         /* no PING.PCM: the nail hit */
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
        } else if (e->id == WALK_SND_TORCH) {           /* no HIT.PCM: silent */
            al_pool_play(&hit_tick, PRIO_STEP, e->x, e->y, e->z, TORCH_TL, 0, now);
        } else if (e->id == WALK_SND_DRY) {             /* no HIT.PCM: silent */
            al_pool_play(&hit_dry, PRIO_HIT, e->x, e->y, e->z, DRY_TL, 0, now);
        } else if (e->id >= WALK_SND_MAG_OUT && e->id < WALK_SND_MAG_OUT + RELOAD_N) {
            al_pool_play(&reload[e->id - WALK_SND_MAG_OUT], PRIO_HIT, e->x, e->y, e->z,
                         RELOAD_TL, 0, now);                /* a missing clip: silent */
        }
        break;
    default:                                            /* DOOR: no clip on this disc */
        break;
    }
}

/* The audio thread: runs the reverb with the Knock closet tables until the first room replaces
 * them, then each pass drains the mailbox, takes a fresh listener, ticks beds, pool and thunder
 * queue and sleeps until the earliest due time or a post. On quit: voices off, DSP faded and
 * stopped. Returns NULL. */
static void *audio_main(void *unused) {
    (void)unused;
    if (al_dsp_ok()) {
        al_dsp_start(ks_coef[KS_P_CLOSET], ks_madrs[KS_P_CLOSET]);
    }
    al_listener_t l;
    al_event_t e;
    while (!quit) {
        uint32_t now = ms();
        while (al_mbox_pop(&e)) {
            event(&e, now);
        }
        int fresh = al_mbox_get_listener(&l);
        if (fresh) {
            listener_pos(&l);
        }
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

/* Inits snd and the DSP, loads every clip and bed from /cd, prints the largest free sound RAM
 * block, starts the audio thread. On snd_init or pool failure: one print, no audio, no thread. */
void al_audio_start(void) {
    aica_dsp_mpro_zero();                  /* first: no stale program while the driver loads */
    if (snd_init() < 0) {
        printf("AL: snd_init failed, no audio\n");
        return;
    }
    al_dsp_boot();                         /* prints its own lines; on failure direct sound only */
    if (al_pool_init() < 0) {
        printf("AL: no audio\n");
        return;
    }
    static const char *const hp[STEP_N] = {
        "/cd/STEP_C1.PCM", "/cd/STEP_C2.PCM", "/cd/STEP_C3.PCM"
    };
    static const char *const sp[STEP_N] = {
        "/cd/STEP_S1.PCM", "/cd/STEP_S2.PCM", "/cd/STEP_S3.PCM"
    };
    for (int i = 0; i < (int)STEP_N; ++i) {
        al_clip_load(&step_h[i], hp[i], FS_CLIP, STEP_GAIN);
    }
    soft_own = 1;
    for (int i = 0; i < (int)STEP_N; ++i) {
        if (al_clip_load(&step_s[i], sp[i], FS_CLIP, STEP_GAIN) < 0) {
            soft_own = 0;
        }
    }
    if (!soft_own) {                       /* all three or none: a partial set gives it back */
        for (int i = 0; i < (int)STEP_N; ++i) {
            if (step_s[i].base) {
                snd_mem_free(step_s[i].base);
                step_s[i].base = 0;
            }
        }
    }
    if (!soft_own) {
        printf("AL: no soft step clips, soft floors reuse the hard set "
               "(TL +%u, 2 kHz cutoff)\n", SOFT_TL);
    }
    if (al_clip_load(&shot, "/cd/SHOT.PCM", FS_CLIP, AL_GAIN_ONE) < 0) {
        printf("AL: SHOT.PCM missing, shots silent\n");
    }
    if (al_clip_load(&hit, "/cd/HIT.PCM", FS_CLIP, AL_GAIN_ONE) < 0) {
        printf("AL: HIT.PCM missing, impacts silent\n");
    }
    if (al_clip_load(&ping, "/cd/PING.PCM", FS_CLIP, AL_GAIN_ONE) < 0) {
        printf("AL: PING.PCM missing, ricochet landing uses the nail hit\n");
    }
    hit_low = hit;
    hit_low.freq = CLANG_FREQ;
    ping_low = ping;
    ping_low.freq = CLANG_FREQ;
    hit_tick = hit;
    hit_tick.freq = TICK_FREQ;
    hit_dry = hit;
    hit_dry.freq = DRY_FREQ;
    if (al_clip_load(&blast, "/cd/BLAST.PCM", FS_CLIP, AL_GAIN_ONE) < 0) {
        printf("AL: BLAST.PCM missing, blasts silent\n");
    }
    if (al_clip_load(&thunder, "/cd/THUNDER.PCM", FS_THUNDER, AL_GAIN_ONE) < 0) {
        printf("AL: THUNDER.PCM missing, no thunder\n");
    }
    if (al_clip_load(&splash, "/cd/SPLASH.PCM", FS_CLIP, SPLASH_GAIN) < 0) {
        printf("AL: SPLASH.PCM missing, water steps are plain steps\n");
    }
    static const char *const rp[RELOAD_N] = {             /* index = id - WALK_SND_MAG_OUT */
        "/cd/MAG_OUT.PCM", "/cd/MAG_IN.PCM", "/cd/SLIDE.PCM"
    };
    for (unsigned i = 0; i < RELOAD_N; ++i) {
        if (al_clip_load(&reload[i], rp[i], FS_CLIP, AL_GAIN_ONE) < 0) {
            printf("AL: %s missing, that reload sound silent\n", rp[i]);
        }
    }
    static const char *const bp[BED_ROOM_N] = {             /* index = al_bed_rooms bed */
        "/cd/BED_HALL.PCM", "/cd/BED_CORR.PCM", "/cd/BED_SMALL.PCM"
    };
    for (unsigned i = 0; i < BED_ROOM_N; ++i) {
        al_bed_load(i, bp[i], FS_BED, AL_GAIN_ONE);
    }
    /* index = al_out_src */
    if (al_bed_load(BED_WIND_IN, "/cd/BED_WIND.PCM", FS_BED, OUT_GAIN) == 0) {
        al_bed_share(BED_WIND_OUT, BED_WIND_IN, FS_BED, WIND_OUT_LAG_MS);
    }
    if (al_bed_load(BED_RAIN_IN, "/cd/BED_RAIN.PCM", FS_RAIN, OUT_GAIN) == 0) {
        al_bed_share(BED_RAIN_OUT, BED_RAIN_IN, FS_RAIN, RAIN_OUT_LAG_MS);
    }
    printf("AL: sound RAM largest free block %lu KiB after the clips\n",
           (unsigned long)(snd_mem_available() / KIB));
    quit = 0;
#ifdef GAME_GUST
    gust_t0 = ms();
#endif
    th = thd_create(0, audio_main, NULL);
}

/* Stops the audio thread: wakes it, waits for it to turn every voice off and fade the DSP. No
 * thread: nothing. */
void al_audio_stop(void) {
    if (!th) {
        return;
    }
    quit = 1;
    al_mbox_wake();
    thd_join(th, NULL);
    th = NULL;
}
