/* al_env_preset.h: acoustic environment presets, selective reverb gating, priority bus ducking,
 * directional microphone shaping, underwater muffle, and blast-deafness recovery.
 *
 * Game-agnostic, header-only C11 helpers driven on the SH-4 at control rate (0% per-sample
 * SH-4 CPU). All maths goes through SH4ZAM (zero <math.h>).
 *
 * RECOMMENDED
 *   Start with: AL_ENV_OUTDOOR_SELECTIVE for open canopy (footsteps/UI stay dry; loud impulses
 *               feed the reverb ring), AL_ENV_INDOOR_MEDIUM for rooms/caves,
 *               AL_ENV_CAVERN_HANGAR for large halls, AL_ENV_SILO_TUNNEL for deep shafts,
 *               and AL_ENV_ETHEREAL_SPACE for surreal long-tail spaces.
 *               Ducking: 800 ms down / 1000 ms recovery across 6 priority levels.
 *               Underwater: -6 dB world SE, -12 dB BGM, 600 Hz AICA LPF.
 *               Blast deafness: 10 m radius, 7.5 s mute + 0.5 s linear recovery ramp.
 *   Cost:       0 KB VRAM, ~30 SH-4 cycles per frame.
 *   Do:         pass is_loud_impulse = true for gunshots and explosions so outdoor areas keep
 *               footsteps dry while still producing natural distant tails.
 *   Do not:     leave selective_dry off in open outdoor spaces or footsteps will sound boxy.
 *   Wiki page:  wiki/env-presets.md
 */
#ifndef AL_ENV_PRESET_H
#define AL_ENV_PRESET_H

#include <stdbool.h>
#include <stdint.h>
#include <sh4zam/shz_scalar.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \brief Five canonical acoustic room classes for reverb send and damping. */
typedef enum al_env_preset_id {
    AL_ENV_OUTDOOR_SELECTIVE = 0,
    AL_ENV_INDOOR_MEDIUM = 1,
    AL_ENV_CAVERN_HANGAR = 2,
    AL_ENV_SILO_TUNNEL = 3,
    AL_ENV_ETHEREAL_SPACE = 4,
    AL_ENV_COUNT = 5
} al_env_preset_id_t;

/** \brief Acoustic environment preset parameters. */
typedef struct al_env_preset {
    uint8_t cls;            /* delay class: 0 small, 1 medium, 2 large */
    uint8_t send;           /* reverb feed IMXL step */
    uint8_t selective_dry;  /* 1 = only loud impulses feed reverb ring */
    uint8_t pad;
    uint16_t rt_ms;         /* design RT60 decay time in milliseconds */
    uint16_t pad2;
    float wet_gain;         /* target linear wet output gain */
    float lpf_hz;           /* default environment high-frequency damping cutoff */
} al_env_preset_t;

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

/** \brief Return the immutable preset table entry for id (invalid IDs clamp to outdoor). */
static inline const al_env_preset_t *al_env_preset_get(al_env_preset_id_t id)
{
    static const al_env_preset_t presets[AL_ENV_COUNT] = {
        [AL_ENV_OUTDOOR_SELECTIVE] = {
            .cls = 0u,
            .send = 2u,
            .selective_dry = 1u,
            .pad = 0u,
            .rt_ms = 420u,
            .pad2 = 0u,
            .wet_gain = 0.157f,
            .lpf_hz = 18000.0f,
        },
        [AL_ENV_INDOOR_MEDIUM] = {
            .cls = 1u,
            .send = 2u,
            .selective_dry = 0u,
            .pad = 0u,
            .rt_ms = 750u,
            .pad2 = 0u,
            .wet_gain = 0.157f,
            .lpf_hz = 16000.0f,
        },
        [AL_ENV_CAVERN_HANGAR] = {
            .cls = 1u,
            .send = 4u,
            .selective_dry = 0u,
            .pad = 0u,
            .rt_ms = 1400u,
            .pad2 = 0u,
            .wet_gain = 0.252f,
            .lpf_hz = 12000.0f,
        },
        [AL_ENV_SILO_TUNNEL] = {
            .cls = 2u,
            .send = 5u,
            .selective_dry = 0u,
            .pad = 0u,
            .rt_ms = 2100u,
            .pad2 = 0u,
            .wet_gain = 0.315f,
            .lpf_hz = 10000.0f,
        },
        [AL_ENV_ETHEREAL_SPACE] = {
            .cls = 2u,
            .send = 3u,
            .selective_dry = 0u,
            .pad = 0u,
            .rt_ms = 3200u,
            .pad2 = 0u,
            .wet_gain = 0.189f,
            .lpf_hz = 14000.0f,
        },
    };
    const uint32_t idx = (id >= 0 && id < AL_ENV_COUNT) ? (uint32_t)id : 0u;

    return &presets[idx];
}

/** \brief Compute effective reverb send step, gating quiet voices dry in selective mode. */
static inline uint8_t al_env_reverb_send(const al_env_preset_t *preset, bool is_loud_impulse)
{
    if (preset == NULL) {
        return 0u;
    }
    if (preset->selective_dry != 0u && !is_loud_impulse) {
        return 0u;
    }
    return preset->send;
}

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

#endif /* AL_ENV_PRESET_H */
