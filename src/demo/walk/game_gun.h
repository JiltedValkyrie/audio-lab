/* game_gun.h: the walk demo's first-person pistol, its shot and the shot's effects.
 *
 * Traces a shot from the eye to the first wall, floor or ceiling and one ricochet, ages the kick,
 * effects and muzzle light, and builds two batches of strips in game_view's vertex format (screen
 * x, y, z = depth key, flat colour): op, the pistol (opaque, drawn after the level with a depth
 * key above anything the level reaches), and tr, tracer, ricochet, sparks and flash (additive
 * translucent list). Pure maths, no PVR: it builds on a PC through SH4ZAM's portable path.
 * The pistol model is gun_data.c (tools/gun_model.py); sizes and costs: wiki/modules/game-gun.md.
 *
 * Ten rounds a magazine: the slide locks back on the last; gg_reload lifts the pistol into
 * view, swaps the magazine and, from empty, runs the slide forward, cueing the reload sounds on
 * the way (gg_state_t cues).
 *
 * Use: gg_init once. Each frame: gg_step (then read cues); gg_fire on the trigger, which shoots
 * only with a round and no reload running; gg_reload on its button; gg_ping_due; gg_light into
 * gv_build; gg_build, then draw op opaque and tr additive.
 */
#ifndef GAME_GUN_H
#define GAME_GUN_H
#include <stdint.h>
#include "game_move.h"
#include "game_view.h"

#define GG_OP_VERTS   96
#define GG_OP_STRIPS  24
#define GG_TR_VERTS   40
#define GG_TR_STRIPS  16
#define GG_KICK_S     0.07f         /* s: the kick settles in 4 frames at 60 Hz */
#define GG_FX_S       0.10f         /* s: tracer, ricochet and sparks fade out in this time */
#define GG_RANGE_M    60.0f         /* m: the shot's reach */
#define GG_BOUNCE_M   12.0f         /* m: the ricochet's reach */
#define GG_LAMP_PEAK  GV_LIGHT_PEAK /* muzzle light at the shot; x GG_LAMP_DECAY each frame */
#define GG_LAMP_DECAY 0.55f
#define GG_LAMP_S     0.12f         /* s: the muzzle light is off after this */
#define GG_LAMP_VIEW  0.5f          /* the pistol is brighter by this x lamp (a look value) */
#define GG_PING_S     0.060f        /* s: the ping (second IMPACT, id 1) follows the first impact
                                       by this long, so the two read as two sounds */
#define GG_ROUNDS       10          /* rounds a magazine */
#define GG_MAG_OUT_S    0.10f       /* reload, s from the press: the magazine leaves */
#define GG_MAG_GONE_S   0.35f       /* it has fallen out of frame */
#define GG_MAG_UP_S     0.60f       /* the new one starts up */
#define GG_MAG_IN_S     0.85f       /* it seats */
#define GG_RELOAD_S     1.00f       /* done, with rounds left */
#define GG_SLIDE_S      1.25f       /* from empty: the slide is let go */
#define GG_SLIDE_RUN_S  0.10f       /* and snaps forward in this long */
#define GG_RELOAD_DRY_S 1.40f       /* done, from empty */
#define GG_LIFT_S       0.15f       /* the pistol rises into view over this at a reload's start,
                                       and settles over this, ending at GG_LIFT_END_* */
#define GG_LIFT_END_S   0.90f       /* the pistol is back at rest: with rounds left ... */
#define GG_LIFT_END_DRY_S 1.30f     /* ... from empty, before the slide is let go */
#define GG_LIFT_X       -0.04f      /* the lift, view space m: in toward the middle, up */
#define GG_LIFT_Z       0.10f
#define GG_BUMP_S       0.10f       /* the seated magazine bumps the pistol up over this ... */
#define GG_BUMP_M       0.0025f     /* ... by at most this, m */
#define GG_CUE_MAG_OUT  1u          /* gg_state_t cues: crossed this frame */
#define GG_CUE_MAG_IN   2u
#define GG_CUE_SLIDE    4u

/* A batch: vertices, strip lengths, and how many of each are used. */
typedef struct {
    gv_vert_t v[GG_OP_VERTS];
    uint16_t strip_len[GG_OP_STRIPS];
    int nv;
    int ns;
} gg_batch_op_t;
typedef struct {
    gv_vert_t v[GG_TR_VERTS];
    uint16_t strip_len[GG_TR_STRIPS];
    int nv;
    int ns;
} gg_batch_tr_t;

enum { GG_NONE, GG_WALL, GG_FLOOR, GG_CEIL };

/* A hit: kind GG_*, surface tag, point and unit normal (world m). */
typedef struct {
    int kind;
    int tag;
    float x;
    float y;
    float z;
    float nx;
    float ny;
    float nz;
} gg_hit_t;

/* A shot: h1 the hit (a miss: kind GG_NONE, point GG_RANGE_M along the shot), h2 the
 * ricochet's landing, m the muzzle (world m). */
typedef struct {
    gg_hit_t h1;
    gg_hit_t h2;
    float mx;
    float my;
    float mz;
} gg_shot_t;

typedef struct {
    float kick_age;             /* s since the last shot; large: none */
    float fx_age;               /* s since the effects started */
    int flash;                  /* 1 for the frame of the shot */
    gg_shot_t shot;
    int live;                   /* 1 once a shot was fired */
    float lamp;                 /* the muzzle light: strength now */
    float lx;                   /* its position: the muzzle in the world, m */
    float ly;
    float lz;
    int lroom;                  /* its room, -1 none */
    int ping_wait;              /* a ping owed: set by gg_fire after a wall hit with a ricochet */
    float ping_age;             /* s since; the ping is due at GG_PING_S */
    int rounds;                 /* in the magazine, 0..GG_ROUNDS */
    int reload;                 /* 0 none, 1 with rounds left, 2 from empty */
    float reload_age;           /* s since the reload started */
    unsigned cues;              /* GG_CUE_* crossed by the last gg_step */
} gg_state_t;

/* Resets g: no shot, effects and light off, a full magazine. */
void gg_init(gg_state_t *g);

/* Ages g by dt (s); once a frame, before gg_fire. Clears the flash frame; runs the reload and
 * sets cues to the GG_CUE_* it crossed. */
void gg_step(gg_state_t *g, float dt);

/* The muzzle light of g into *out for gv_build (k 0 when off). */
void gg_light(const gg_state_t *g, gv_light_t *out);

/* Once a frame after gg_step: 1, once, when the owed ping is due, with the ricochet's landing in
 * *out (out may be NULL); else 0. Clears the debt. */
int gg_ping_due(gg_state_t *g, gg_hit_t *out);

/* The shot from the eye of s along the view: traces it, starts kick, effects and light, takes a
 * round. Copies the shot to *out when out is not NULL. Returns 1 when it fired; 0, and nothing
 * changes, when the magazine is empty or a reload runs. */
int gg_fire(gg_state_t *g, const gm_state_t *s, gg_shot_t *out);

/* The muzzle at rest of a player in state s, world m, into out (where the reload sounds go). */
void gg_muzzle(const gm_state_t *s, float out[3]);

/* Starts a reload unless the magazine is full or one runs. Returns 1 when it started. */
int gg_reload(gg_state_t *g);

/* This frame's pistol into op and effects into tr (both emptied first); s gives the eye. */
void gg_build(const gg_state_t *g, const gm_state_t *s, gg_batch_op_t *op, gg_batch_tr_t *tr);
#endif
