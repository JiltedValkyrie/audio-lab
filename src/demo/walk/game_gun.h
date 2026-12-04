/* game_gun.h: the walk demo's first-person pistol, its shot and the shot's effects.
 *
 * Traces a shot from the eye to the first wall, floor or ceiling and one ricochet, ages the kick,
 * effects and muzzle light, and builds two batches of strips in game_view's vertex format (screen
 * x, y, z = depth key, flat colour): op, the pistol (opaque, drawn after the level with a depth
 * key above anything the level reaches), and tr, tracer, ricochet, sparks and flash (additive
 * translucent list). Pure maths, no PVR: it builds on a PC through SH4ZAM's portable path.
 * The pistol model is gun_data.c (tools/gun_model.py); sizes and costs: wiki/modules/game-gun.md.
 *
 * Use: gg_init once. Each frame: gg_step; gg_fire on the trigger; gg_ping_due; gg_light into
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
} gg_state_t;

/* Resets g: no shot, effects and light off. */
void gg_init(gg_state_t *g);

/* Ages g by dt (s); once a frame, before gg_fire. Clears the flash frame. */
void gg_step(gg_state_t *g, float dt);

/* The muzzle light of g into *out for gv_build (k 0 when off). */
void gg_light(const gg_state_t *g, gv_light_t *out);

/* Once a frame after gg_step: 1, once, when the owed ping is due, with the ricochet's landing in
 * *out (out may be NULL); else 0. Clears the debt. */
int gg_ping_due(gg_state_t *g, gg_hit_t *out);

/* The shot from the eye of s along the view: traces it, starts kick, effects and light. Copies
 * the shot to *out when out is not NULL. */
void gg_fire(gg_state_t *g, const gm_state_t *s, gg_shot_t *out);

/* This frame's pistol into op and effects into tr (both emptied first); s gives the eye. */
void gg_build(const gg_state_t *g, const gm_state_t *s, gg_batch_op_t *op, gg_batch_tr_t *tr);
#endif
