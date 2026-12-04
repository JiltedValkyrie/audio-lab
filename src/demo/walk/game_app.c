/* game_app.c: game loop of the walk demo.
 *
 * Walks the Blender level in first person: pad -> movement and collision (game_move) -> room
 * id and visibility -> al_mbox listener and events for the audio thread (single producer: this
 * thread) -> view build (game_view) -> PVR (game_render). Pad: Y forward, A back, X / B strafe,
 * stick turn and look, D-pad up torch (GAME_TORCH), D-pad left reload, D-pad down held crouch,
 * R fire, L held echo rings, START quit.
 *
 * Use: the walk demo's main; build with GAME_AUDIO for sound.
 */
#include <kos.h>
#include <dc/maple/controller.h>
#include <kos/mm.h>
#include <arch/stack.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "al_mbox.h"
#include "game_move.h"
#include "game_view.h"
#include "game_gun.h"
#include "game_render.h"
#include "game_mirror.h"
#include "game_ao.h"
#include "level_data.h"
#include "game_storm.h"
#include "game_flick.h"
#include "game_torch.h"
#include "walk_sounds.h"
#if GAME_BARREL
#include "game_barrel.h"
#endif
#if GAME_WETWALL
#include "game_wetwall.h"
#endif
#ifdef GAME_AUDIO
#include "al_rooms.h"
extern void al_audio_start(void);       /* audio thread that consumes al_mbox */
extern void al_audio_stop(void);
extern int al_spike_run(void);          /* after al_audio_stop: 0 when closed, -1 setup failed */
#endif

KOS_INIT_FLAGS(INIT_DEFAULT);


#define SPAWN_X 0.0f
#define SPAWN_Y -19.5f                  /* corridor S, far end, facing the hall */
#define SPAWN_YAW 0.0f
#define STORM_SEED 0x5747u              /* the same seed gives the same strikes */
#define FLICK_SEED 0x464Cu              /* the same seed gives the same lamp bursts */
#define DIAG_TRIG  128                  /* L trigger past this: the echo rings show */
#define APP_W      640.0f               /* screen px, and its centre: the torch's circle */
#define APP_H      480.0f
#define APP_CX     320.0f
#define APP_CY     240.0f
#define TORCH_CLICK_DROP 0.3f           /* the switch click, this far under the eye: the hand, m */

static gv_frame_t frame;
static gg_batch_op_t gun_op;            /* the pistol, drawn after the level */
static gg_batch_tr_t fx_tr;             /* tracer, ricochet, sparks, flash: additive */
static gmi_layer_t layer;               /* the puddles' reflection layer */
#if GAME_WETWALL
static int wet_ns;                      /* the last main build's droplet strips and vertices */
static int wet_nv;
static int wet_warned;
#endif
#if GAME_TORCH
static gt_mesh_t torch_mesh;            /* the torch's carve and boost */
#endif

/* Signed 8-bit stick value v as -1..1, 15 % dead zone. */
static float axis(int v) {
    float f = (float)v / 127.0f;
    if (f > -0.15f && f < 0.15f) {
        return 0.0f;
    }
    return shz_clampf(f, -1.0f, 1.0f);
}

/* Room index for the mailbox: AL_ROOM_NONE outside. */
static uint16_t room_u16(int room) {
    return (uint16_t)(room < 0 ? (int)AL_ROOM_NONE : room);
}

/* Main RAM still free for malloc, in bytes: never-claimed memory between the heap top
 * (mm_sbrk(0)) and the kernel stack below _arch_mem_top, plus free chunks inside the heap
 * (mallinfo). No side effect. */
static uint32_t ram_free(void) {
    const struct mallinfo mi = mallinfo();
    const uintptr_t top = (uintptr_t)_arch_mem_top - THD_KERNEL_STACK_SIZE;
    const uintptr_t brk = (uintptr_t)mm_sbrk(0);
    return (uint32_t)(top - brk) + (uint32_t)mi.fordblks;
}

/* Sets up video, bakes the lighting, starts the audio and runs the loop until START. Returns 0. */
int main(void) {
#ifdef GAME_AUDIO
    thd_set_hz(1000);                   /* first: the audio thread needs 1 ms sleeps */
#endif
    pvr_init_params_t pvr_params = pvr_default_params;
    pvr_params.autosort_disabled = 1;   /* translucent list in the order sent */
    pvr_init(&pvr_params);
    vid_set_mode(DM_640x480, PM_RGB565);
    vid_set_dithering(true);            /* 565: dim walls band without it */
    gr_init();
    {
        gao_stats_t ao;
        const uint64_t t_ao = timer_us_gettime64();
        uint8_t *ao_bytes = lv_flick_count ? (uint8_t *)malloc((size_t)lv_vert_count) : NULL;
        gao_bake(&ao, ao_bytes);            /* occlusion and vertex colours, once */
        printf("AO: %u verts %u boxes %lu box tests %u ms (near max %u, over cap %u, second %u)\n",
               ao.verts, ao.boxes, ao.tests, (unsigned)((timer_us_gettime64() - t_ao) / 1000u),
               ao.near_max, ao.overflow, ao.deep);
        const uint64_t t_fl = timer_us_gettime64();
        const int flick_n = gfl_init(ao_bytes);   /* flicker lamp steps and fixture */
        free(ao_bytes);
        if (flick_n) {
            printf("FLICK: %d verts follow the lamp, fixture %d verts, %u us\n",
                   flick_n, lv_fixture_count, (unsigned)(timer_us_gettime64() - t_fl));
        }
    }
    printf("GAME: VRAM free %lu KB (%lu B) at start\n",
           (unsigned long)(pvr_mem_available() / 1000u), (unsigned long)pvr_mem_available());
    al_mbox_reset();
    gm_state_t s;
    gm_init(&s, SPAWN_X, SPAWN_Y, SPAWN_YAW);
    gg_state_t gun;
    gg_init(&gun);
#if GAME_BARREL
    gb_state_t barrels;
    gb_init(&barrels);
    gr_barrels(&barrels, &s);
#endif
    int sky_room = -1;                  /* the open-top room, from the audio build's rooms */
#ifdef GAME_AUDIO
    sky_room = al_out_room;
#endif
    gs_state_t storm = { 0u, 0u, GS_FRAMES, 0.0f, 0.0f };
    if (sky_room >= 0) {
        const float *pl = lv_room[sky_room].plan;
        const uint32_t now = (uint32_t)(timer_us_gettime64() / 1000u);

        gs_init(&storm, 0.5f * (pl[0] + pl[2]), 0.5f * (pl[1] + pl[3]), now, STORM_SEED);
    }
    gfl_state_t flick;
    gfl_start(&flick, (uint32_t)(timer_us_gettime64() / 1000u), FLICK_SEED);
    ge_state_t echo = { 0 };
#if GAME_TORCH
    gt_state_t torch;
    gt_init(&torch);
    int torch_said = 0;
#endif
    uint16_t fires = 0;
    uint16_t prev_room = room_u16(s.room);
#ifdef GAME_AUDIO
    al_audio_start();
#endif
    {
        const uint32_t free_b = ram_free();
        printf("GAME: RAM free %lu KB (%lu B) at load end\n",
               (unsigned long)(free_b / 1000u), (unsigned long)free_b);
    }
    uint32_t prev_buttons = 0;
    int prev_fire = 0;
    int warned_drop = 0;
    uint64_t t_prev = timer_us_gettime64();
    uint64_t t_print = t_prev;
    float ms_avg = 16.7f;
    float ms_max = 0.0f;
    float ms_build = 0.0f;
    uint64_t t_nm = 0;                         /* the normal map label: once a second, 64 at most */
    int nm_prints = 0;
    for (;;) {
        uint64_t t0 = timer_us_gettime64();
        float dt = (float)(t0 - t_prev) * 1e-6f;
        t_prev = t0;
        dt = shz_fminf(dt, 0.05f);
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        uint32_t b = st ? st->buttons : 0;
        if ((b & CONT_START) && !(prev_buttons & CONT_START)) {
            break;
        }
#if GAME_TORCH
        if ((b & CONT_DPAD_UP) && !(prev_buttons & CONT_DPAD_UP)) {
            gt_toggle(&torch);
            al_event_t e = { AL_EV_ONESHOT, 0, WALK_SND_TORCH, s.x, s.y,
                             s.z + s.eye - TORCH_CLICK_DROP, (uint32_t)(t0 / 1000u) };
            al_mbox_post(&e);
        }
#endif
        if ((b & CONT_DPAD_LEFT) && !(prev_buttons & CONT_DPAD_LEFT)) {
            gg_reload(&gun);
        }
        prev_buttons = b;
        gm_input_t in = { 0, 0, 0, 0, 0 };
        if (st) {
            /* face diamond: Y top = forward, A bottom = back; X left, B right = strafe */
            in.sy = (b & CONT_Y ? 1.0f : 0.0f) - (b & CONT_A ? 1.0f : 0.0f);
            in.sx = (b & CONT_B ? 1.0f : 0.0f) - (b & CONT_X ? 1.0f : 0.0f);
            in.crouch = (b & CONT_DPAD_DOWN) != 0;
            in.turn += -axis(st->joyx);                        /* stick left = turn left */
            in.look += -axis(st->joyy);                        /* stick up = look up */
            in.sx = shz_clampf(in.sx, -1.0f, 1.0f);
            in.sy = shz_clampf(in.sy, -1.0f, 1.0f);
            in.turn = shz_clampf(in.turn, -1.0f, 1.0f);
            in.look = shz_clampf(in.look, -1.0f, 1.0f);
        }
        gm_update(&s, &in, dt);
        gg_step(&gun, dt);
#if GAME_BARREL
        gb_push(&barrels, &s);
        gb_step(&barrels, dt);
#endif
        uint32_t now_ms = (uint32_t)(t0 / 1000u);
        float ex = s.x;
        float ey = s.y;
        float ez = s.z + s.eye;
        if (s.stepped) {
            s.stepped = 0;
            al_event_t e = { AL_EV_STEP, (uint8_t)gm_floor_tag(s.x, s.y, s.room < 0 ? 0 : s.room),
                             0, s.x, s.y, s.z, now_ms };
            al_mbox_post(&e);
            ge_source(&echo, s.x, s.y, s.room, ex, ey, now_ms);
        }
        int fire = st && st->rtrig > 128;
        const int diag = st && st->ltrig > DIAG_TRIG;
        if (gun.cues) {                         /* the reload's sounds, at the muzzle */
            float m[3];
            gg_muzzle(&s, m);
            static const struct {
                unsigned cue;
                uint8_t id;
            } reload_snd[] = {
                { GG_CUE_MAG_OUT, WALK_SND_MAG_OUT },
                { GG_CUE_MAG_IN, WALK_SND_MAG_IN },
                { GG_CUE_SLIDE, WALK_SND_SLIDE },
            };
            for (unsigned i = 0; i < sizeof reload_snd / sizeof reload_snd[0]; ++i) {
                if (gun.cues & reload_snd[i].cue) {
                    al_event_t r = { AL_EV_ONESHOT, 0, reload_snd[i].id, m[0], m[1], m[2], now_ms };
                    al_mbox_post(&r);
                }
            }
        }
        gg_shot_t shot;
        const int pull = fire && !prev_fire;
        if (pull && gun.rounds == 0 && !gun.reload) {   /* empty: the dry click, no shot */
            float m[3];
            gg_muzzle(&s, m);
            al_event_t d = { AL_EV_ONESHOT, 0, WALK_SND_DRY, m[0], m[1], m[2], now_ms };
            al_mbox_post(&d);
        }
        if (pull && gg_fire(&gun, &s, &shot)) {          /* trace, ricochet, kick, fx */
            ++fires;
#if GAME_BARREL
            const int hit_b = gb_shot(&barrels, &shot, &shot.h1);
            if (hit_b >= 0) {                  /* a barrel before the wall: no ricochet */
                shot.h2.kind = GG_NONE;
                gun.shot = shot;
                gun.ping_wait = 0;
            }
#endif
            al_event_t e = { AL_EV_FIRE, 0, 0, shot.mx, shot.my, shot.mz, now_ms };
            al_mbox_post(&e);
            ge_source(&echo, shot.mx, shot.my, s.room, ex, ey, now_ms);
            if (shot.h1.kind != GG_NONE) {     /* wall, floor or ceiling; a miss is silent */
                al_event_t h = { AL_EV_IMPACT, (uint8_t)shot.h1.tag, 0, shot.h1.x, shot.h1.y,
                                 shot.h1.z, now_ms };
                al_mbox_post(&h);
            }
#if GAME_BARREL
            if (hit_b >= 0) {
                gb_blow(&barrels, hit_b);
            }
#endif
        }
#if GAME_BARREL
        for (int i = 0; i < GB_COUNT; ++i) {   /* each blast this frame, shot or chained */
            if (barrels.blew & (1u << i)) {
                float c[3];
                gb_centre(&barrels, i, c);
                al_event_t bl = { AL_EV_ONESHOT, 0, WALK_SND_BLAST, c[0], c[1], c[2], now_ms };
                al_mbox_post(&bl);
            }
        }
#endif
        gg_hit_t ph;
        if (gg_ping_due(&gun, &ph)) {   /* the ping: a second IMPACT, id 1 */
            al_event_t p = { AL_EV_IMPACT, (uint8_t)ph.tag, 1, ph.x, ph.y, ph.z, now_ms };
            al_mbox_post(&p);
        }
        prev_fire = fire;
        float sx;
        float sy;
        /* a strike: the audio side delays the thunder by its distance (walk_audio.c) */
        if (sky_room >= 0 && gs_tick(&storm, now_ms, &sx, &sy)) {
            al_event_t th = { AL_EV_ONESHOT, 0, WALK_SND_THUNDER, sx, sy, 0.0f, now_ms };
            al_mbox_post(&th);
        }
        if (room_u16(s.room) != prev_room) {
            prev_room = room_u16(s.room);
            printf("GAME: room %s\n", s.room < 0 ? "none" : lv_room[s.room].id);
        }
        al_listener_t l = { ex, ey, ez, s.yaw, room_u16(s.room), s.visible, fires, 0 };
        al_mbox_set_listener(&l);
        uint64_t tb = timer_us_gettime64();
        gv_light_t lamp;
        gg_light(&gun, &lamp);
#if GAME_BARREL
        gb_light(&barrels, &lamp);
#endif
#if GAME_TORCH
        lamp.torch = gt_near(&torch);
#endif
        const gv_sky_t sky = { sky_room, sky_room >= 0 ? gs_sky(&storm) : 0.0f };
        gfl_tick(&flick, now_ms);           /* flicker lamp: colours move when its level changes */
        const int mirror = gmi_layer_build(&layer, &s, now_ms) > 0;
        if (mirror && !GMI_LAG) {
            gr_mirror(&frame, &s, &sky);    /* own scene; this frame's build reuses the buffer */
        }
        tb = timer_us_gettime64();
#if GAME_WETWALL
        const float eye[3] = { s.x, s.y, s.z + s.eye };
        gww_frame(eye, now_ms);
#endif
        gv_build(&frame, &s, &lamp, &sky);
#if GAME_WETWALL
        wet_ns = frame.wns;
        wet_nv = frame.wnv;
        if (frame.wet_dropped && !wet_warned) {
            wet_warned = 1;
            printf("WET: droplet buffer full, %d polygons dropped (cap %d verts, %d strips)\n",
                   frame.wet_dropped, GWW_MAX_VERTS, GWW_MAX_STRIPS);
        }
#endif
        if (frame.dropped && !warned_drop) {
            warned_drop = 1;
            printf("GAME: view buffer full, %d polygons dropped (cap %d verts, %d strips)\n",
                   frame.dropped, GV_MAX_VERTS, GV_MAX_STRIPS);
        }
        ms_build = 0.9f * ms_build + 0.1f * (float)(timer_us_gettime64() - tb) * 1e-3f;
        gg_build(&gun, &s, &gun_op, &fx_tr);
        const gr_echo_t ring = { &echo, &s, now_ms };
#if GAME_TORCH
        gt_step(&torch, dt, frame.lum_sum, frame.lum_n);
        gt_build(&torch, APP_CX, APP_CY, GV_FOCAL, APP_W, APP_H, &torch_mesh);
        gr_draw(&frame, &gun_op, &fx_tr, &layer, &torch_mesh, diag ? &ring : NULL);
#else
        gr_draw(&frame, &gun_op, &fx_tr, &layer, NULL, diag ? &ring : NULL);
#endif
        if (mirror && GMI_LAG) {
            gr_mirror(&frame, &s, &sky);    /* read by the next frame's layer */
        }
        float ms = (float)(timer_us_gettime64() - t0) * 1e-3f;
        ms_avg = 0.95f * ms_avg + 0.05f * ms;
        ms_max = shz_fmaxf(ms, ms_max);
#if GAME_TORCH
        if (!torch_said && torch.power >= 1.0f) {
            const unsigned tv = torch_mesh.nc + torch_mesh.nb;
            torch_said = 1;
            printf("TORCH: %u verts (%u B TA), frame %.1f ms avg, lum %.2f\n", tv, tv * 32u + 64u,
                   (double)ms_avg, (double)torch.lum);
        }
#endif
        if (gun.lamp > 0.0f && frame.ncell && t0 - t_nm >= 1000000u && nm_prints < 64) {
            const gr_nm_stats_t *nm = gr_nm_stats();
            t_nm = t0;
            ++nm_prints;
            printf("NMAP: lamp %.2f, %d cells (dropped %d), %d draws, %u B TA, submit %.2f ms, "
                   "frame %.1f ms\n", (double)gun.lamp, nm->cells, frame.cells_dropped, nm->draws,
                   nm->ta_bytes, (double)nm->submit_ms, (double)ms);
        }
        if (t0 - t_print >= 2000000u) {
            t_print = t0;
            printf("GAME: frame %.1f ms avg, %.1f max, build %.2f ms, strips %d verts %d (%lu B TA "
                   "with the pistol and effects) drop %d, mailbox dropped %lu\n",
                   (double)ms_avg, (double)ms_max, (double)ms_build, frame.ns, frame.nv,
                   (unsigned long)((frame.nv + gun_op.nv + fx_tr.nv) * 32u + 32u
                                   + (fx_tr.ns ? 32u : 0u)),
                   frame.dropped, (unsigned long)al_mbox_dropped());
            ms_max = 0.0f;
#if GAME_WETWALL
            printf("WET: %d strips %d verts (%d B TA)\n", wet_ns, wet_nv,
                   wet_nv * 32 + (wet_ns ? 32 : 0));
#endif
            if (diag) {
                printf("ECHO: %d verts (%d B TA)\n", gr_echo_verts(), gr_echo_verts() * 32 + 32);
            }
            if (mirror) {
                const gr_mirror_stats_t *mr = gr_mirror_stats();
                printf("MIRROR: pass %.2f ms, %d verts (%d B TA), ", (double)mr->ms, mr->verts,
                       mr->verts * 32);
                printf("layer %d strips %d verts (%d B TA) drop %d\n", layer.ns, layer.nv,
                       layer.nv * 32 + 32, layer.dropped);
            }
        }
    }
#ifdef GAME_AUDIO
    al_audio_stop();                    /* TL ramp, DSP fade, thread joined */
    if (al_spike_run() < 0) {           /* blocks on its own screen until A or START */
        printf("GAME: spike setup failed\n");
    }
#endif
    return 0;
}
