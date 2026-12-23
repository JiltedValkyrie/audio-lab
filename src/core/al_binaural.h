/* al_binaural.h: 3-mode spatial output cues for Stereo, PLII Receiver, and Headphones Binaural.
 *
 * Addresses the documented receiver-vs-headphone limitation: a Pro Logic II Lt/Rt matrix encode
 * only steers rear sounds on an actual PLII AV receiver; on headphones, anti-phase rear audio
 * collapses into a wide/hollow stereo image. Selecting AL_OUTPUT_HEADPHONES_BINAURAL switches
 * to AICA-native binaural cues computed once per sound move on the SH-4 (0% per-sample SH-4 CPU):
 *   - ITD (Woodworth spherical head, a = 0.0875 m, c = 343 m/s, 44.1 kHz): up to ~28.9 samples
 *     (0.655 ms) interaural micro-delay via short AICA DSP delay taps.
 *   - ILD & Head Shadow: far-ear attenuation + AICA per-voice resonant LPF rolloff (18 kHz open
 *     down to 2.2 kHz on the shadowed ear at +/- 90 deg).
 *   - Rear Pinna & Externalization Cue: rear hemisphere (cos(az) < 0) softens high-frequency
 *     presence toward 4.8 kHz and boosts DSP room-ring wet ratio (1.0 -> 1.45) to reduce
 *     front-back confusion and move sounds outside the listener's head.
 *
 * Azimuth convention: `az_rad = 0` is straight ahead, `+PI/2` is right, `-PI/2` is left,
 * `+/- PI` is directly behind.
 *
 * RECOMMENDED
 *   Start with: AL_OUTPUT_STEREO for TV/2.0 speakers, AL_OUTPUT_PLII_RECEIVER for AV receivers,
 *               AL_OUTPUT_HEADPHONES_BINAURAL for headphones.
 *               Defaults: head radius 0.0875 m, open LPF 18 kHz, shadow LPF 2.2 kHz,
 *               rear pinna LPF 4.8 kHz, rear wet boost 1.45x.
 *   Cost:       0 KB VRAM, ~40 SH-4 cycles per voice move (0% per-sample SH-4 CPU).
 *   Do:         expose all three modes explicitly in your audio options menu and drive the AICA
 *               voice FLV/TL registers plus short DSP delay taps from al_binaural_cue_t.
 *   Do not:     feed anti-phase PLII rear buses directly to headphones without switching mode.
 *   Wiki page:  wiki/binaural-headphones.md
 */
#ifndef AL_BINAURAL_H
#define AL_BINAURAL_H

#include <stdint.h>
#include <sh4zam/shz_scalar.h>
#include <sh4zam/shz_trig.h>

#include "al_pl2.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AL_BIN_SAMPLE_RATE_HZ  44100.0f
#define AL_BIN_HEAD_RADIUS_M   0.0875f   /* standard Woodworth adult head radius */
#define AL_BIN_SOUND_SPEED_MS  343.0f
#define AL_BIN_MAX_ITD_SMP     28.9f     /* ~0.655 ms at 44.1 kHz */
#define AL_BIN_LPF_OPEN_HZ     18000.0f
#define AL_BIN_LPF_SHADOW_HZ   2200.0f
#define AL_BIN_LPF_REAR_HZ     4800.0f
#define AL_BIN_ILD_FAR_GAIN    0.35f
#define AL_BIN_REAR_WET_MAX    1.45f

/** \brief Listening output mode selectable by the user. */
typedef enum al_output_mode {
    AL_OUTPUT_STEREO = 0,
    AL_OUTPUT_PLII_RECEIVER = 1,
    AL_OUTPUT_HEADPHONES_BINAURAL = 2
} al_output_mode_t;

/** \brief Per-voice spatial placement cues for a given output mode and azimuth. */
typedef struct al_binaural_cue {
    float itd_left_smp;         /* micro-delay on left ear in samples (44.1 kHz) */
    float itd_right_smp;        /* micro-delay on right ear in samples (44.1 kHz) */
    float gain_left;            /* linear left gain (0..1) */
    float gain_right;           /* linear right gain (0..1) */
    float lpf_hz_left;          /* left-ear AICA FLV low-pass cutoff (Hz) */
    float lpf_hz_right;         /* right-ear AICA FLV low-pass cutoff (Hz) */
    float wet_boost;            /* room-reverb send multiplier (1.0 front -> 1.45 rear) */
    float rear_mix;             /* 0 = full front, 1 = full rear hemisphere */
    al_pl2_frame_t pl2_weights; /* 5.0 weights for al_pl2.h (PLII receiver mode) */
} al_binaural_cue_t;

/** \brief Compute Woodworth spherical-head ITD delay in samples for |az| in [0, PI]. */
static inline float al_binaural_itd_samples_(float abs_az_rad) {
    const float theta = abs_az_rad <= 1.5707963f ? abs_az_rad : (3.1415927f - abs_az_rad);
    const float sec = (AL_BIN_HEAD_RADIUS_M * shz_invf(AL_BIN_SOUND_SPEED_MS))
                    * (theta + shz_sinf(theta));
    const float smp = sec * AL_BIN_SAMPLE_RATE_HZ;

    return shz_clampf(smp, 0.0f, AL_BIN_MAX_ITD_SMP);
}

/** \brief Zero a cue struct cleanly. */
static inline void al_binaural_cue_zero_(al_binaural_cue_t *out) {
    out->itd_left_smp = 0.0f;
    out->itd_right_smp = 0.0f;
    out->gain_left = 1.0f;
    out->gain_right = 1.0f;
    out->lpf_hz_left = AL_BIN_LPF_OPEN_HZ;
    out->lpf_hz_right = AL_BIN_LPF_OPEN_HZ;
    out->wet_boost = 1.0f;
    out->rear_mix = 0.0f;
    out->pl2_weights.fl = 0.0f;
    out->pl2_weights.fr = 0.0f;
    out->pl2_weights.c = 0.0f;
    out->pl2_weights.sl = 0.0f;
    out->pl2_weights.sr = 0.0f;
}

/** \brief Compute spatial cues for one source at azimuth `az_rad` (0 front, +PI/2 right). */
static inline void al_binaural_place(al_output_mode_t mode, float az_rad,
                                     al_binaural_cue_t *out) {
    const shz_sincos_t sc = shz_sincosf(az_rad);
    const float pan = sc.sin; /* -1 left .. +1 right */
    const float front = sc.cos; /* +1 front .. -1 rear */
    const float rear = shz_saturatef(-front);
    const float abs_pan = shz_fabsf(pan);

    al_binaural_cue_zero_(out);
    out->rear_mix = rear;

    if (mode == AL_OUTPUT_STEREO) {
        /* Constant-power stereo fold with zero anti-phase rear buses. */
        const float angle = shz_fmaf(pan, 0.78539816f, 0.78539816f); /* 0 .. PI/2 */
        const shz_sincos_t psc = shz_sincosf(angle);

        out->gain_left = psc.cos;
        out->gain_right = psc.sin;
        return;
    }

    if (mode == AL_OUTPUT_PLII_RECEIVER) {
        /* Populate 5.0 bus weights for al_pl2_encode_sample(). */
        const float f_amt = shz_saturatef(front);
        const float side_l = shz_saturatef(-pan);
        const float side_r = shz_saturatef(pan);
        const float center = shz_saturatef(front - abs_pan * 0.5f);

        out->pl2_weights.c = center;
        out->pl2_weights.fl = f_amt * side_l;
        out->pl2_weights.fr = f_amt * side_r;
        out->pl2_weights.sl = rear * (0.5f + 0.5f * side_l);
        out->pl2_weights.sr = rear * (0.5f + 0.5f * side_r);
        out->gain_left = 1.0f;
        out->gain_right = 1.0f;
        return;
    }

    /* AL_OUTPUT_HEADPHONES_BINAURAL: Woodworth ITD + ILD + head-shadow LPF + rear pinna cue. */
    {
        const float abs_az = shz_fabsf(shz_atan2f(pan, front));
        const float itd = al_binaural_itd_samples_(abs_az);
        const float far_gain = shz_lerpf(1.0f, AL_BIN_ILD_FAR_GAIN, abs_pan);
        const float far_lpf = shz_lerpf(AL_BIN_LPF_OPEN_HZ, AL_BIN_LPF_SHADOW_HZ, abs_pan);
        const float rear_cap = shz_lerpf(AL_BIN_LPF_OPEN_HZ, AL_BIN_LPF_REAR_HZ, rear);

        if (pan >= 0.0f) {
            /* Source to the right: left ear is delayed and shadowed. */
            out->itd_left_smp = itd;
            out->itd_right_smp = 0.0f;
            out->gain_right = 1.0f;
            out->gain_left = far_gain;
            out->lpf_hz_right = shz_fminf(AL_BIN_LPF_OPEN_HZ, rear_cap);
            out->lpf_hz_left = shz_fminf(far_lpf, rear_cap);
        } else {
            /* Source to the left: right ear is delayed and shadowed. */
            out->itd_left_smp = 0.0f;
            out->itd_right_smp = itd;
            out->gain_left = 1.0f;
            out->gain_right = far_gain;
            out->lpf_hz_left = shz_fminf(AL_BIN_LPF_OPEN_HZ, rear_cap);
            out->lpf_hz_right = shz_fminf(far_lpf, rear_cap);
        }
        out->wet_boost = shz_lerpf(1.0f, AL_BIN_REAR_WET_MAX, rear);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* AL_BINAURAL_H */
