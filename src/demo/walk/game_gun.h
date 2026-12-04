/* First-person pistol, shot trace (hit and ricochet) and the additive effects. Pure math, no PVR (builds on a PC on SH4ZAM's portable C path).
 * The pistol is gun_data.c (KATAM4RI rs_model_p365, tools/gun_model.py); the tracer follows rs_tracer / rs_draw_tracers (a camera-facing triangle, head 0.12 m).
 * Own: the 4-frame kick, the trace against lv_seg and the floor and ceiling planes, the mirror bounce, the sparks and the muzzle flash.
 * gg_build gives two batches of strips in the format of game_view (screen x y, z = depth key, flat colour):
 *   op  the pistol, 24 quads (96 vertices, 3,072 B TA), drawn after the level with a depth key above anything the level can reach (the near plane is 0.15 m, key 6.7)
 *   tr  tracer, bounce, sparks and flash for the additive translucent list (fire frame about 1.1 KB TA, 34 vertices), nothing on the other frames after 0.10 s
 * Cost: RAM 128 B state + 2 batches (op 96 x 16 + 24 x 2 = 1,584 B, tr 40 x 16 + 16 x 2 = 672 B); ELF code about 2 KB plus 2,400 B of const; VRAM 0 B. */
#ifndef GAME_GUN_H
#define GAME_GUN_H
#include <stdint.h>
#include "game_move.h"
#include "game_view.h"

#define GG_OP_VERTS  96
#define GG_OP_STRIPS 24
#define GG_TR_VERTS  40
#define GG_TR_STRIPS 16
#define GG_KICK_S    0.07f      /* the kick settles in 4 frames at 60 Hz */
#define GG_FX_S      0.10f      /* tracer, bounce and sparks fade out in this time */
#define GG_RANGE_M   60.0f
#define GG_BOUNCE_M  12.0f
#define GG_LAMP_PEAK  GV_LIGHT_PEAK      /* muzzle light: peak, x GG_LAMP_DECAY every frame, off after GG_LAMP_S */
#define GG_LAMP_DECAY 0.55f
#define GG_LAMP_S     0.12f
#define GG_LAMP_VIEW  0.5f      /* the pistol is brighter by this x lamp (ASSUMPTION: tuned by eye, not measured) */
#define GG_PING_S    0.060f     /* the ping (second IMPACT, id 1) follows the first impact by this long, so the two read as two sounds */

typedef struct { gv_vert_t v[GG_OP_VERTS]; uint16_t strip_len[GG_OP_STRIPS]; int nv, ns; } gg_batch_op_t;
typedef struct { gv_vert_t v[GG_TR_VERTS]; uint16_t strip_len[GG_TR_STRIPS]; int nv, ns; } gg_batch_tr_t;

enum { GG_NONE, GG_WALL, GG_FLOOR, GG_CEIL };
typedef struct { int kind; int tag; float x, y, z; float nx, ny, nz; } gg_hit_t;      /* kind: GG_* */
typedef struct { gg_hit_t h1, h2; float mx, my, mz; } gg_shot_t;                      /* h2: the ricochet's landing; m: the muzzle in the world */

typedef struct {
    float kick_age;             /* seconds since the last shot, large: none */
    float fx_age;
    int flash;                  /* 1 for the frame of the shot */
    gg_shot_t shot; int live;
    float lamp, lx, ly, lz; int lroom;   /* the muzzle light: strength now, the muzzle in the world, its room */
    int ping_wait; float ping_age;   /* a ping owed: set by gg_fire after a wall hit with a ricochet, due when ping_age reaches GG_PING_S */
} gg_state_t;

void gg_init(gg_state_t *g);
void gg_step(gg_state_t *g, float dt);                              /* once a frame, before gg_fire */
void gg_light(const gg_state_t *g, gv_light_t *out);                   /* the muzzle light for gv_build (k 0 when off) */
int gg_ping_due(gg_state_t *g, gg_hit_t *out);                      /* once a frame after gg_step: 1 (once) when the owed ping is due, with the ricochet's landing in out */
void gg_fire(gg_state_t *g, const gm_state_t *s, gg_shot_t *out);   /* the shot from the eye along the view; starts the effects */
void gg_build(const gg_state_t *g, const gm_state_t *s, gg_batch_op_t *op, gg_batch_tr_t *tr);
#endif
