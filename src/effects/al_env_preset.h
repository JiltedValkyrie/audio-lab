/* al_env_preset.h: acoustic environment reverb presets and selective outdoor send gating.
 *
 * Defines five reusable room classes covering open canopy, medium rooms, caverns/hangars,
 * deep silos/tunnels, and long ethereal spaces. Selective outdoor mode keeps quiet footsteps
 * and UI dry while sending loud impulses (gunshots, explosions) to the DSP reverb ring.
 *
 * Use: call al_env_preset_get(id), then al_env_reverb_send(preset, is_loud_impulse) per voice.
 */
#ifndef AL_ENV_PRESET_H
#define AL_ENV_PRESET_H

#include <stdbool.h>
#include <stdint.h>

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

/* kosmos:node
   id: al.env.reverb_send
   title: Env reverb send
   call: al_env_reverb_send
   stage: pure
   arg: preset runtime
   arg: is_loud_impulse bool "Loud impulse" default=0
   out: return int "Reverb send step"
*/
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

#ifdef __cplusplus
}
#endif

#endif /* AL_ENV_PRESET_H */
