/* audio-lab host test: verify al_binaural.h 3-mode cues, Woodworth ITD, shadow LPF, and rear cues. */
#include <stdio.h>
#include <sh4zam/shz_scalar.h>

#include "al_binaural.h"

#define PI_F 3.14159265f

int main(void) {
    al_binaural_cue_t c;
    int failed = 0;

    /* 1. Stereo mode: clean constant power, zero ITD, zero rear boost. */
    al_binaural_place(AL_OUTPUT_STEREO, 0.0f, &c);
    if (shz_fabsf(c.gain_left - 0.7071f) > 0.01f || shz_fabsf(c.gain_right - 0.7071f) > 0.01f
        || c.itd_left_smp != 0.0f || c.itd_right_smp != 0.0f) {
        printf("FAIL stereo center gl=%g gr=%g\n", c.gain_left, c.gain_right);
        failed++;
    }

    /* 2. PLII Receiver mode: straight behind puts energy on both SL and SR. */
    al_binaural_place(AL_OUTPUT_PLII_RECEIVER, PI_F, &c);
    if (c.pl2_weights.sl < 0.45f || c.pl2_weights.sr < 0.45f || c.pl2_weights.c > 0.01f) {
        printf("FAIL pl2 rear sl=%g sr=%g c=%g\n",
               c.pl2_weights.sl, c.pl2_weights.sr, c.pl2_weights.c);
        failed++;
    }

    /* 3. Headphones binaural: +90 deg (right) delays and shadows the left ear. */
    al_binaural_place(AL_OUTPUT_HEADPHONES_BINAURAL, PI_F * 0.5f, &c);
    if (c.itd_right_smp != 0.0f || c.itd_left_smp < 25.0f || c.itd_left_smp > 29.5f) {
        printf("FAIL bin +90 ITD l=%g r=%g\n", c.itd_left_smp, c.itd_right_smp);
        failed++;
    }
    if (!(c.gain_left < c.gain_right && c.lpf_hz_left < c.lpf_hz_right)) {
        printf("FAIL bin +90 shadow gl=%g gr=%g ll=%g lr=%g\n",
               c.gain_left, c.gain_right, c.lpf_hz_left, c.lpf_hz_right);
        failed++;
    }

    /* 4. Headphones binaural: -90 deg (left) mirrors +90 deg. */
    al_binaural_place(AL_OUTPUT_HEADPHONES_BINAURAL, -PI_F * 0.5f, &c);
    if (c.itd_left_smp != 0.0f || c.itd_right_smp < 25.0f || c.itd_right_smp > 29.5f) {
        printf("FAIL bin -90 ITD l=%g r=%g\n", c.itd_left_smp, c.itd_right_smp);
        failed++;
    }

    /* 5. Headphones binaural: directly behind darkens pinna LPF and boosts wet send. */
    al_binaural_place(AL_OUTPUT_HEADPHONES_BINAURAL, PI_F, &c);
    if (!(c.lpf_hz_left < 5000.0f && c.lpf_hz_right < 5000.0f && c.wet_boost > 1.40f)) {
        printf("FAIL bin rear ll=%g lr=%g wet=%g\n",
               c.lpf_hz_left, c.lpf_hz_right, c.wet_boost);
        failed++;
    }

    if (failed != 0) {
        printf("al_binaural_test: %d FAILED\n", failed);
        return 1;
    }
    printf("al_binaural_test OK\n");
    return 0;
}
