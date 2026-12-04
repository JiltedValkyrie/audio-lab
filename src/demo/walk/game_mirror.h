/* game_mirror.h: the yard puddles' planar reflection, the maths half (no PVR).
 *
 * Builds the mirrored player state the reflection is drawn from (the world mirrored about the
 * puddles' water plane), and the translucent layer over each puddle in view: slab-cut strips
 * whose texture coordinates look the mirrored picture up at the vertex's own screen spot,
 * stretched down the puddle, every other ripple strip a step aside, Fresnel alpha.
 *
 * Use: once a frame, gmi_layer_build with the player state; when it returns strips,
 * gmi_mirror_state gives the state game_render.c draws into the reflection target before the
 * screen's scene, and the layer goes into the screen's translucent list. GMI_ON 0 turns both off.
 */
#ifndef GAME_MIRROR_H
#define GAME_MIRROR_H
#include <stdint.h>
#include "game_move.h"
#include "game_view.h"

#define GMI_ON          1           /* 0: no reflection pass, no layer */
#define GMI_LAG         0           /* 1: the layer reads the target drawn after last frame */
#define GMI_TEX_W       128         /* reflection target, pixels */
#define GMI_TEX_H       64
#define GMI_LAYER_RISE  0.002f      /* metres the layer lies over the patch: depth test passes */
#define GMI_SPLIT_DEPTH 2           /* most halvings of one slab triangle */
#define GMI_MAX_VERTS   1920
#define GMI_MAX_STRIPS  640

/* The layer of one frame: strips in zig-zag order (x, y screen pixels, z = 1/depth, u, v in the
 * target 0..1, argb = alpha and grey tint). */
typedef struct {
    gv_vert_t v[GMI_MAX_VERTS];
    uint16_t len[GMI_MAX_STRIPS];
    int nv;
    int ns;
    int dropped;
} gmi_layer_t;

/* Writes into m the state s seen in the water plane: eye mirrored about the plane, pitch
 * negated, same position on the plan, yaw and room. gv_build of m gives the mirrored picture
 * upside down, which is the target's row order. No return. */
void gmi_mirror_state(const gm_state_t *s, gm_state_t *m);

/* Builds the layer of every puddle in front of the eye of state s into L, the ripple strips
 * moved along the flow to time now_ms (ms, any origin). Returns the strips (0: no puddle in
 * view, no reflection pass needed this frame). */
int gmi_layer_build(gmi_layer_t *L, const gm_state_t *s, uint32_t now_ms);
#endif
