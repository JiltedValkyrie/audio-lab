/* game_torch.c: the player's torch: switch, power ramp, darkness gate and screen meshes.
 *
 * Builds the carve (darkens outside the beam's circle) and the boost (lights its core) with
 * SH4DER-PVR's sh4der_torch.h mesh calls. The carve's strength follows how dark the place is:
 * the baked luminance of the level near the eye, low-passed, read through sh4der_torch_dark.
 * Pure maths, no KOS: game_render draws the meshes.
 *
 * Use: see game_torch.h.
 */
#include <sh4zam/shz_sh4zam.h>

#include "game_torch.h"

/* hot core radius of the boost at the library's 14 and 30 degree pair: tan 14 / tan 30 */
#define LIB_CORE_RATIO 0.43185f
#define BOOST_MAX      1.5f         /* the boost's top, x (1 + this) */

/* See game_torch.h. */
void gt_init(gt_state_t *t) {
    const float core = sh4der_torch_tan_of_cos2(GT_CORE_COS2);
    const float edge = sh4der_torch_tan_of_cos2(GT_EDGE_COS2);

    t->on = 0;
    t->power = 0.0f;
    t->lum = 0.0f;
    t->seeded = 0;
    t->hot_u = SH4DER_TORCH_HOT_U * core / edge * (1.0f / LIB_CORE_RATIO);
}

/* See game_torch.h. */
void gt_toggle(gt_state_t *t) {
    t->on = !t->on;
}

/* See game_torch.h. */
void gt_step(gt_state_t *t, float dt, float lum_sum, int lum_n) {
    t->power = sh4der_torch_power_step(t->power, t->on, dt);
    if (lum_n <= 0) {
        return;
    }
    const float mean = lum_sum / (float)lum_n;
    if (!t->seeded) {
        t->lum = mean;
        t->seeded = 1;
        return;
    }
    t->lum += (mean - t->lum) * shz_fminf(1.0f, GT_SMOOTH * dt);
}

/* See game_torch.h. */
float gt_near(const gt_state_t *t) {
    return t->power * GT_STRENGTH;
}

/* See game_torch.h. */
unsigned gt_build(const gt_state_t *t, float cx, float cy, float focal, float w, float h,
                  gt_mesh_t *m) {
    float rx;
    float ry;

    m->nc = 0;
    m->nb = 0;
    if (!(t->power > 0.0f)) {
        return 0;
    }
    sh4der_torch_radii(focal, focal, sh4der_torch_tan_of_cos2(GT_EDGE_COS2), &rx, &ry);
    const float carve = t->power * sh4der_torch_dark(t->lum);
    const float umax = sh4der_torch_umax(cx, cy, rx, ry, w, h);
    m->nc = sh4der_torch_carve_mesh_to(m->v, cx, cy, rx, ry, carve, umax);
    const float boost = shz_clampf(t->power, 0.0f, BOOST_MAX);
    m->nb = sh4der_torch_boost_mesh_core(&m->v[m->nc], cx, cy, rx, ry, boost, GT_TINT_G,
                                         GT_TINT_B, t->hot_u);
    return m->nc + m->nb;
}
