/* al_pl2.h: 5.0-to-2.0 Pro Logic II-compatible matrix surround encoder (host reference +
 * AICA DSP 13-bit coefficient helpers).
 *
 * Implements the standard phase-shifted matrix fold:
 *   Lt = FL + 0.7071 * C - j * (0.8660 * SL + 0.5000 * SR)
 *   Rt = FR + 0.7071 * C + j * (0.5000 * SL + 0.8660 * SR)
 * where `j` denotes a 90-degree Hilbert phase shift realised with a compact pair of cascaded
 * first-order all-pass filters (ideal for the remaining ~84 AICA DSP steps alongside reverb).
 *
 * RECOMMENDED
 *   Start with: 44.1 kHz sample rate, 3-stage Hilbert all-pass pair per surround bus,
 *               AL_PL2_CENTER_GAIN = 0.7071f, AL_PL2_SUR_MAJOR = 0.8660f,
 *               AL_PL2_SUR_MINOR = 0.5000f.
 *   Cost:       ~24-30 AICA DSP instructions per sample (0% SH-4 CPU cost).
 *   Do:         route FL/FR/C/SL/SR voices through separate MIXS buses before folding, and
 *               verify phase quadrature with host test before uploading COEF words.
 *   Do not:     boost surround gain above unity before the matrix sum (prevents DSP clipping).
 *   Wiki page:  wiki/pl2-matrix.md
 */
#ifndef AL_PL2_H
#define AL_PL2_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AL_PL2_CENTER_GAIN   0.70710678f  /* sqrt(1/2) = -3 dB */
#define AL_PL2_SUR_MAJOR     0.86602540f  /* sqrt(3/4) */
#define AL_PL2_SUR_MINOR     0.50000000f  /* sqrt(1/4) */
#define AL_PL2_AP_STAGES     3u

/** \brief First-order all-pass filter section state. */
typedef struct al_pl2_ap1 {
    float a;
    float x1;
    float y1;
} al_pl2_ap1_t;

/** \brief Stereo-difference 90-degree Hilbert all-pass pair state. */
typedef struct al_pl2_hilbert {
    al_pl2_ap1_t path_0[AL_PL2_AP_STAGES];
    al_pl2_ap1_t path_90[AL_PL2_AP_STAGES];
} al_pl2_hilbert_t;

/** \brief One 5.0-channel surround input sample (linear -1..1). */
typedef struct al_pl2_frame {
    float fl;
    float fr;
    float c;
    float sl;
    float sr;
} al_pl2_frame_t;

/** \brief Convert a linear gain in [-1, 1] into an AICA DSP 13-bit signed COEF word. */
static inline uint16_t al_pl2_coef_13bit(float g) {
    int32_t q;

    if (g > 0.99975f) {
        g = 0.99975f;
    } else if (g < -1.0f) {
        g = -1.0f;
    }
    q = (int32_t)(g * 4096.0f);
    return (uint16_t)(q & 0x1FFFu);
}

/** \brief Initialise cascaded 3-stage Hilbert pair coefficients tuned for 44.1 kHz. */
static inline void al_pl2_hilbert_init(al_pl2_hilbert_t *h) {
    /* Standard Olli Niemitalo-style 1st-order all-pass pole pairs for wide-band 90 deg diff. */
    static const float A0[AL_PL2_AP_STAGES] = { 0.40219212f, 0.85617109f, 0.97229095f };
    static const float A90[AL_PL2_AP_STAGES] = { 0.69238780f, 0.93606543f, 0.98822952f };
    uint32_t i;

    for (i = 0u; i < AL_PL2_AP_STAGES; i++) {
        h->path_0[i].a = A0[i];
        h->path_0[i].x1 = 0.0f;
        h->path_0[i].y1 = 0.0f;
        h->path_90[i].a = A90[i];
        h->path_90[i].x1 = 0.0f;
        h->path_90[i].y1 = 0.0f;
    }
}

/** \brief Tick one first-order all-pass section: y[n] = a * (x[n] - y[n-1]) + x[n-1]. */
static inline float al_pl2_ap1_tick_(al_pl2_ap1_t *s, float x) {
    const float y = s->a * (x - s->y1) + s->x1;

    s->x1 = x;
    s->y1 = y;
    return y;
}

/** \brief Encode one 5.0 sample into Pro Logic II-compatible stereo (Lt, Rt). */
static inline void al_pl2_encode_sample(al_pl2_hilbert_t *h, const al_pl2_frame_t *in,
                                        float *out_lt, float *out_rt) {
    const float s_left = AL_PL2_SUR_MAJOR * in->sl + AL_PL2_SUR_MINOR * in->sr;
    const float s_right = AL_PL2_SUR_MINOR * in->sl + AL_PL2_SUR_MAJOR * in->sr;
    float j_left = s_left;
    float j_right = s_right;
    uint32_t i;

    for (i = 0u; i < AL_PL2_AP_STAGES; i++) {
        j_left = al_pl2_ap1_tick_(&h->path_90[i], j_left);
        j_right = al_pl2_ap1_tick_(&h->path_0[i], j_right);
    }
    *out_lt = in->fl + AL_PL2_CENTER_GAIN * in->c - j_left;
    *out_rt = in->fr + AL_PL2_CENTER_GAIN * in->c + j_right;
}

#ifdef __cplusplus
}
#endif

#endif /* AL_PL2_H */
