/* Walk demo audio: the audio thread that turns the mailbox (al_mbox.h, posted by game_app.c) into sound. Sole AICA writer while it runs.
 * Events: STEP -> one of three step clips (soft floors reuse the hard set, quieter and darker: no soft clip in the library, DEPARTURE in the tracker), FIRE -> shot,
 * IMPACT -> hit. Every sound goes through the voice pool (al_pool.c): direct pan by azimuth, distance in TL, and a feed to the room reverb.
 * Room reverb: the Knock's 44-step DSP program with the listener's room preset (al_rooms.h, baked from the level). Walking into a room of the same delay class
 * morphs the COEF words over 300 ms (no ring clear, no dip); a class change (the hall door) fades the outputs (about 75 ms), clears the ring in slices (about 64 ms)
 * and loads the new tables: a dip of about 140 ms in the tail. A room with no preset (the junction) keeps the reverb it is entered with.
 * Ambient beds (al_bed.c): BED_HALL, BED_CORR, BED_SMALL.PCM, PCM16 mono 11025 Hz 5.0 s loops, one voice each, the room's bed up and the others silent, TL and cutoff
 * ramped 300 ms at a doorway beside the reverb morph (table al_bed_rooms, tools/game_rooms.py). A missing bed file = that bed silent.
 * Disc files: STEP_C1..3.PCM, STEP_S1..3.PCM (optional), SHOT.PCM, HIT.PCM, raw PCM16 mono 22050 Hz, staged by the image build, never in git. A missing file = that sound silent.
 * Cost (sh-elf-size): SH-4 RAM static 0.4 KB here (385 B: clip table, morph state), code 2.1 KB (2,071 B) + al_pool + al_shadow; AICA RAM ring 65.5 KB (65,536 B) + clips (sizes printed at load);
 * AICA voices 27 of 64 (24 pool + 3 beds); AICA RAM beds 330.8 KB (3 x 110,272 B = 330,816 B, 32 B rounding); DSP 44 of 128 steps; VRAM 0. Audio thread wakes every 1 ms (game_app sets thd_set_hz(1000)).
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
#include "al_shadow.h"
#include "knock_data.h"
#include "al_dsp.h"
#include "level_data.h"

#define FS_CLIP       22050u
#define FS_BED        11025u
#define MORPH_STEPS   10u
#define MORPH_STEP_MS 30u           /* 10 x 30 ms = 300 ms COEF morph between rooms of one class */
#define STEP_TL       40u           /* -15 dB at the working 0.375 dB a unit: steps under the shots (design, ESTIMATE) */
#define SOFT_TL       6u            /* soft floor with the hard clips: a further -2.25 dB */
#define SOFT_FLV      0x1DFCu       /* 2 kHz cutoff code (tools/knockgen.py flv(2000), the spike CUTOFF block measures it) */
#define HIT_TL        8u
#define PRIO_STEP     1u
#define PRIO_HIT      2u
#define PRIO_SHOT     3u

static al_clip_t step_h[3], step_s[3], shot, hit;
static int soft_own;                     /* 1 = STEP_S clips on the disc */
static unsigned step_next;

static volatile int quit;
static kthread_t *th;

static int cur_room = -1;
static uint8_t cur_cls = 0xFF;           /* 0xFF = no table loaded yet: the first room loads its tables in full */
static uint8_t feed;
static uint16_t coef_now[AL_DSP_STEPS], coef_from[AL_DSP_STEPS], coef_to[AL_DSP_STEPS];
static unsigned morph_k;                 /* 0 = no morph running, else the next step 1..MORPH_STEPS */
static uint32_t morph_next;

static uint32_t ms(void) { return (uint32_t)timer_ms_gettime64(); }

static int s13(uint16_t v) { return (v & 0x1000u) ? (int)v - 0x2000 : (int)v; }   /* COEF 13-bit two's complement */

static int bed_room = -1;

static void bed_enter(int r, uint32_t now) {      /* every room, the junction too: its bed, the others silent, 300 ms ramp */
    if (r < 0 || r >= (int)AL_ROOMS || r == bed_room) return;
    bed_room = r;
    const al_bed_room_t *B = &al_bed_rooms[r];
    al_bed_mix_t m;
    for (unsigned i = 0; i < AL_BEDS; ++i) { m.tl[i] = AL_BED_SILENT; m.flv[i] = B->flv; }
    if (B->bed < AL_BEDS) m.tl[B->bed] = B->tl;
    al_bed_go(&m, now);
}

static void room_enter(int r, uint32_t now) {
    bed_enter(r, now);
    if (r < 0 || r >= (int)AL_ROOMS || !al_rooms[r].has) return;     /* outside or no preset: keep the reverb */
    if (r == cur_room) return;
    const al_room_t *R = &al_rooms[r];
    cur_room = r;
    feed = R->send;
    if (!al_dsp_ok()) return;
    if (R->cls != cur_cls) {                                           /* class change: fade, sliced clear, new tables */
        if (cur_cls != 0xFF) al_dsp_fade();
        al_dsp_tables(R->coef, R->madrs);
        memcpy(coef_now, R->coef, sizeof(coef_now));
        cur_cls = R->cls;
        morph_k = 0;
        printf("AL: room %s, full swap\n", lv_room[r].id);
        return;
    }
    memcpy(coef_from, coef_now, sizeof(coef_from));                    /* same class: morph from wherever the last morph got to */
    memcpy(coef_to, R->coef, sizeof(coef_to));
    morph_k = 1;
    morph_next = now;
}

static void morph_tick(uint32_t now) {
    if (!morph_k || (int32_t)(now - morph_next) < 0) return;
    for (unsigned i = 0; i < AL_DSP_STEPS; ++i) {
        int a = s13(coef_from[i]), b = s13(coef_to[i]);
        uint16_t v = (uint16_t)((a + (b - a) * (int)morph_k / (int)MORPH_STEPS) & 0x1FFF);
        if (v != coef_now[i]) { coef_now[i] = v; al_dsp_coef_live(i, &coef_now[i], 1); }
    }
    morph_next = now + MORPH_STEP_MS;
    if (++morph_k > MORPH_STEPS) morph_k = 0;
}

static void event(const al_event_t *e, uint32_t now) {
    switch (e->type) {
    case AL_EV_STEP: {
        int soft = e->arg == LV_TAG_WOOD || e->arg == LV_TAG_CARPET;
        const al_clip_t *set = (soft && soft_own) ? step_s : step_h;
        unsigned v = step_next++ % 3u;
        uint8_t tl = (uint8_t)(STEP_TL + (soft && !soft_own ? SOFT_TL : 0u));
        al_pool_play(&set[v], PRIO_STEP, e->x, e->y, e->z, tl, soft && !soft_own ? SOFT_FLV : 0u, now);
        break;
    }
    case AL_EV_FIRE:   al_pool_play(&shot, PRIO_SHOT, e->x, e->y, e->z, 0, 0, now); break;
    case AL_EV_IMPACT: al_pool_play(&hit, PRIO_HIT, e->x, e->y, e->z, HIT_TL, 0, now); break;
    default: break;                                                    /* DOOR, ONESHOT: no clip on this disc */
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
        if (fresh && l.room != cur_room) room_enter(l.room == AL_ROOM_NONE ? -1 : (int)l.room, now);
        morph_tick(now);
        al_bed_tick(now);
        al_mix_t mix = { al_dsp_ok(), feed };
        al_pool_tick(fresh ? &l : NULL, &mix, now);
        thd_sleep(1);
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
    static const char *const bp[AL_BEDS] = { "/cd/BED_HALL.PCM", "/cd/BED_CORR.PCM", "/cd/BED_SMALL.PCM" };   /* index = al_bed_rooms bed */
    for (unsigned i = 0; i < AL_BEDS; ++i) al_bed_load(i, bp[i], FS_BED);
    printf("AL: sound RAM free %lu KB after the clips\n", (unsigned long)(snd_mem_available() / 1024));
    quit = 0;
    th = thd_create(0, audio_main, NULL);
}

void al_audio_stop(void) {
    if (!th) return;
    quit = 1;
    thd_join(th, NULL);
    th = NULL;
}
