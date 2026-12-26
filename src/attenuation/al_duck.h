/* al_duck.h: priority bus ducking, underwater muffle, blast deafness, and directional mic shaping.
 *
 * Evaluates a 6-level priority ducking stack at control rate, slewing BGM gain down over 800 ms
 * and back up over 1000 ms. Also handles underwater low-pass/gain muffle, 10 m blast deafness
 * recovery (7.5 s mute + 0.5 s linear ramp), and directional microphone beam boost/pan shaping.
 *
 * Use: call al_duck_init() once, set AL_DUCK_FLAG_* bits each frame, call al_duck_step(st, dt).
 */
#ifndef AL_DUCK_H
#define AL_DUCK_H

#include <stdbool.h>
#include <stdint.h>
#include <sh4zam/shz_scalar.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Priority bus ducking flags (highest priority bit wins for BGM gain). */
#define AL_DUCK_FLAG_RADIO      (1u << 0)
#define AL_DUCK_FLAG_SCOPE      (1u << 1)
#define AL_DUCK_FLAG_DIR_MIC    (1u << 2)
#define AL_DUCK_FLAG_UNDERWATER (1u << 3)
#define AL_DUCK_FLAG_DEAFNESS   (1u << 4)

/* Bus ducking gains (matching 7-bit 0..127 mixer steps). */
#define AL_DUCK_GAIN_FULL        1.0f
#define AL_DUCK_GAIN_RADIO_AMB   (96.0f / 127.0f)
#define AL_DUCK_GAIN_RADIO_ACT   (64.0f / 127.0f)
#define AL_DUCK_GAIN_SCOPE_AMB   (80.0f / 127.0f)
#define AL_DUCK_GAIN_SCOPE_ACT   (72.0f / 127.0f)
#define AL_DUCK_GAIN_MIC         (32.0f / 127.0f)
#define AL_DUCK_GAIN_UNDERWATER  (32.0f / 127.0f)
#define AL_DUCK_GAIN_DEAF_ACT    (28.0f / 127.0f)
#define AL_DUCK_GAIN_DEAF_AMB    0.0f

/* Slew and acoustic FX timing constants. */
#define AL_DUCK_DOWN_S           0.8f
#define AL_DUCK_UP_S             1.0f
#define AL_TINNITUS_RADIUS_M     10.0f
#define AL_TINNITUS_TOTAL_S      8.0f
#define AL_TINNITUS_MUTE_S       7.5f
#define AL_TINNITUS_RAMP_S       0.5f
#define AL_UNDERWATER_SE_GAIN    0.5f
#define AL_UNDERWATER_LPF_HZ     600.0f
#define AL_DEFAULT_LPF_HZ        18000.0f

/* Directional microphone beam parameters. */
#define AL_DIRMIC_DIST_SCALE     0.4f
#define AL_DIRMIC_CONE_RADIUS    5.0f
#define AL_DIRMIC_ONAXIS_BOOST   1.5f
#define AL_DIRMIC_PAN_DEADZONE   0.35f
#define AL_DIRMIC_PAN_MAX        2.0f

/** \brief Control-rate state for priority bus ducking, underwater muffle, and deafness. */
typedef struct al_duck_state {
    uint32_t flags;
    bool action_bus;
    uint8_t pad[3];
    float bgm_gain;
    float se_gain;
    float lpf_hz;
    float tinnitus_timer;
} al_duck_state_t;

/* kosmos:node
   id: al.duck.init
   title: Duck init
   call: al_duck_init
   stage: setup
   arg: st runtime
*/
/** \brief Reset bus ducking and acoustic FX state to open stereo defaults. */
static inline void al_duck_init(al_duck_state_t *st)
{
    if (st == NULL) {
        return;
    }
    st->flags = 0u;
    st->action_bus = false;
    st->pad[0] = 0u;
    st->pad[1] = 0u;
    st->pad[2] = 0u;
    st->bgm_gain = AL_DUCK_GAIN_FULL;
    st->se_gain = AL_DUCK_GAIN_FULL;
    st->lpf_hz = AL_DEFAULT_LPF_HZ;
    st->tinnitus_timer = 0.0f;
}

/* kosmos:node
   id: al.duck.trigger_tinnitus
   title: Duck trigger tinnitus
   call: al_duck_trigger_tinnitus
   stage: step
   arg: st runtime
   arg: dist_m float "Blast distance" min=0 max=50 default=5 unit=m
   out: return bool "Triggered"
*/
/** \brief Trigger blast deafness/tinnitus if blast distance is within 10 m. */
static inline bool al_duck_trigger_tinnitus(al_duck_state_t *st, float dist_m)
{
    if (st == NULL || dist_m > AL_TINNITUS_RADIUS_M) {
        return false;
    }
    st->tinnitus_timer = AL_TINNITUS_TOTAL_S;
    st->flags |= AL_DUCK_FLAG_DEAFNESS;
    return true;
}

/** \brief Compute highest-priority BGM target gain from active duck flags. */
static inline float al_duck_target_bgm(const al_duck_state_t *st)
{
    if ((st->flags & AL_DUCK_FLAG_DEAFNESS) != 0u) {
        return st->action_bus ? AL_DUCK_GAIN_DEAF_ACT : AL_DUCK_GAIN_DEAF_AMB;
    }
    if ((st->flags & AL_DUCK_FLAG_UNDERWATER) != 0u) {
        return AL_DUCK_GAIN_UNDERWATER;
    }
    if ((st->flags & AL_DUCK_FLAG_DIR_MIC) != 0u) {
        return AL_DUCK_GAIN_MIC;
    }
    if ((st->flags & AL_DUCK_FLAG_SCOPE) != 0u) {
        return st->action_bus ? AL_DUCK_GAIN_SCOPE_ACT : AL_DUCK_GAIN_SCOPE_AMB;
    }
    if ((st->flags & AL_DUCK_FLAG_RADIO) != 0u) {
        return st->action_bus ? AL_DUCK_GAIN_RADIO_ACT : AL_DUCK_GAIN_RADIO_AMB;
    }
    return AL_DUCK_GAIN_FULL;
}

/* kosmos:node
   id: al.duck.step
   title: Duck step
   call: al_duck_step
   stage: step
   arg: st runtime
   arg: dt float "Delta time" min=0 max=1 default=0.033 unit=s
*/
/** \brief Advance tinnitus recovery and slew BGM gain, SE gain, and LPF cutoff. */
static inline void al_duck_step(al_duck_state_t *st, float dt)
{
    if (st == NULL || dt < 0.0f) {
        return;
    }
    float deaf_gain = AL_DUCK_GAIN_FULL;

    if (st->tinnitus_timer > 0.0f) {
        st->tinnitus_timer = shz_fmaxf(st->tinnitus_timer - dt, 0.0f);
    }
    if (st->tinnitus_timer > AL_TINNITUS_RAMP_S) {
        deaf_gain = 0.0f;
        st->flags |= AL_DUCK_FLAG_DEAFNESS;
    } else if (st->tinnitus_timer > 0.0f) {
        const float frac = shz_fmaf(st->tinnitus_timer, shz_invf(AL_TINNITUS_RAMP_S), 0.0f);

        deaf_gain = shz_clampf(1.0f - frac, 0.0f, 1.0f);
        st->flags |= AL_DUCK_FLAG_DEAFNESS;
    } else {
        st->flags &= ~AL_DUCK_FLAG_DEAFNESS;
    }

    const float target_bgm = al_duck_target_bgm(st);

    if (target_bgm < st->bgm_gain) {
        const float step = shz_fmaf(dt, shz_invf(AL_DUCK_DOWN_S), 0.0f);

        st->bgm_gain = shz_fmaxf(st->bgm_gain - step, target_bgm);
    } else if (target_bgm > st->bgm_gain) {
        const float step = shz_fmaf(dt, shz_invf(AL_DUCK_UP_S), 0.0f);

        st->bgm_gain = shz_fminf(st->bgm_gain + step, target_bgm);
    }

    if ((st->flags & AL_DUCK_FLAG_UNDERWATER) != 0u) {
        st->se_gain = shz_fmaf(deaf_gain, AL_UNDERWATER_SE_GAIN, 0.0f);
        st->lpf_hz = AL_UNDERWATER_LPF_HZ;
    } else {
        st->se_gain = deaf_gain;
        st->lpf_hz = AL_DEFAULT_LPF_HZ;
    }
}

/* kosmos:node
   id: al.duck.dirmic_cone_gain
   title: Dir-mic cone gain
   call: al_dirmic_cone_gain
   stage: pure
   arg: ndc_x float "NDC X" default=0
   arg: ndc_y float "NDC Y" default=0
   arg: in_front bool "In front" default=1
   out: return float "Gain"
*/
/** \brief Directional microphone cone gain boost (0 off-axis/behind, up to 1.5x on-axis). */
static inline float al_dirmic_cone_gain(float ndc_x, float ndc_y, bool in_front)
{
    if (!in_front) {
        return 0.0f;
    }
    const float r = shz_sqrtf(shz_fmaf(ndc_x, ndc_x, ndc_y * ndc_y));

    if (r >= AL_DIRMIC_CONE_RADIUS) {
        return 0.0f;
    }
    const float norm = shz_fmaf(AL_DIRMIC_CONE_RADIUS - r, shz_invf(AL_DIRMIC_CONE_RADIUS), 0.0f);

    return shz_fmaf(norm, AL_DIRMIC_ONAXIS_BOOST, 0.0f);
}

/** \brief Directional microphone normalized pan [-1..+1] with center deadzone. */
static inline float al_dirmic_pan_norm(float ndc_x)
{
    const float x = shz_clampf(ndc_x, -AL_DIRMIC_PAN_MAX, AL_DIRMIC_PAN_MAX);
    const float ax = shz_fabsf(x);

    if (ax < AL_DIRMIC_PAN_DEADZONE) {
        return 0.0f;
    }
    const float span = AL_DIRMIC_PAN_MAX - AL_DIRMIC_PAN_DEADZONE;
    const float mag = shz_fmaf(ax - AL_DIRMIC_PAN_DEADZONE, shz_invf(span), 0.0f);

    return (x < 0.0f) ? -mag : mag;
}

#ifdef __cplusplus
}
#endif

#endif /* AL_DUCK_H */
