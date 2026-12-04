/* game_torch.h: the player's torch, a press switches it on and off.
 *
 * Three parts, as SH4DER-PVR's sh4der_torch.h lays them out: a near add on the level's vertex
 * colours by distance from the eye (game_view, gv_light_t torch), a screen-space carve that
 * darkens outside the beam's circle, scaled by how dark the place is, and a boost that lights
 * the beam's core. The beam starts at the eye, so its cone is a circle about the screen centre.
 * The power ramps up over 0.2 s and down over 0.8 s. Pure maths: the caller draws the meshes.
 *
 * Use: gt_init once; gt_toggle on a press; each frame gt_step with the frame's luminance
 * sample (gv_frame_t lum_sum, lum_n), gt_near into the light for gv_build, gt_build, then draw
 * mesh carve and boost in the translucent list.
 */
#ifndef GAME_TORCH_H
#define GAME_TORCH_H
#include <stdint.h>
#include "sh4der_torch.h"

#define GT_CORE_COS2  0.941474f     /* cos^2 14 degrees: full strength inside */
#define GT_EDGE_COS2  0.859670f     /* cos^2 22 degrees: the beam's edge */
#define GT_REACH_M    18.29f        /* the near add's reach, m */
#define GT_STRENGTH   0.85f         /* near add at the eye, share of full colour */
#define GT_TINT_G     0.94f         /* green and blue share of the beam: amber */
#define GT_TINT_B     0.82f
#define GT_SAMPLE_M   9.14f         /* level vertices this near the eye, in front, give the
                                       luminance the carve reads */
#define GT_SMOOTH     3.0f          /* low-pass rate of that luminance, per second */

typedef struct {
    int on;                         /* the switch */
    float power;                    /* 0..1, ramps after the switch */
    float lum;                      /* low-passed baked luminance near the eye, 0..1 */
    int seeded;                     /* 0 until the first sample */
    float hot_u;                    /* hot core radius, share of the edge */
} gt_state_t;

/* The two screen meshes of a frame: carve vertices v[0..nc), boost v[nc..nc + nb). */
typedef struct {
    sh4der_torch_vert_t v[SH4DER_TORCH_VERTS];
    unsigned nc;
    unsigned nb;
} gt_mesh_t;

/* Resets t: off, no power, no sample. No return. */
void gt_init(gt_state_t *t);

/* Flips the switch. No return. */
void gt_toggle(gt_state_t *t);

/* Ages t by dt s: power toward the switch; the luminance toward the frame's mean (lum_sum over
 * lum_n vertices, 0..1 each; n 0 keeps it). No return. */
void gt_step(gt_state_t *t, float dt, float lum_sum, int lum_n);

/* The near add for gv_light_t torch: power x GT_STRENGTH, 0 when off. */
float gt_near(const gt_state_t *t);

/* Builds the carve and boost meshes for a w x h px screen with centre (cx, cy) px and focal
 * length focal px into m (nc = nb = 0 when the power is 0). Returns the vertices written. */
unsigned gt_build(const gt_state_t *t, float cx, float cy, float focal, float w, float h,
                  gt_mesh_t *m);
#endif
