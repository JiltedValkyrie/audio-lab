/* audio-lab host test: verify al_pl2.h matrix separation and 13-bit AICA COEF conversion. */
#include <stdio.h>
#include <sh4zam/shz_scalar.h>
#include <sh4zam/shz_trig.h>

#include "al_pl2.h"

int main(void) {
    al_pl2_hilbert_t h;
    int failed = 0;

    /* 1. Verify AICA 13-bit COEF conversion. */
    if (al_pl2_coef_13bit(0.5f) != 0x0800u) {
        printf("FAIL coef(0.5)=0x%04x\n", al_pl2_coef_13bit(0.5f));
        failed++;
    }
    /* 2. Center channel folds equally into Lt and Rt at sqrt(0.5). */
    al_pl2_hilbert_init(&h);
    {
        const al_pl2_frame_t in = { .fl = 0.0f, .fr = 0.0f, .c = 1.0f, .sl = 0.0f, .sr = 0.0f };
        float lt = 0.0f;
        float rt = 0.0f;

        al_pl2_encode_sample(&h, &in, &lt, &rt);
        if (shz_fabsf(lt - AL_PL2_CENTER_GAIN) > 1e-5f
            || shz_fabsf(rt - AL_PL2_CENTER_GAIN) > 1e-5f) {
            printf("FAIL center fold lt=%g rt=%g\n", lt, rt);
            failed++;
        }
    }
    /* 3. Pure FL stays solely on Lt; pure FR stays solely on Rt. */
    al_pl2_hilbert_init(&h);
    {
        const al_pl2_frame_t in_l = { .fl = 0.75f, .fr = 0.0f, .c = 0.0f, .sl = 0.0f, .sr = 0.0f };
        const al_pl2_frame_t in_r = { .fl = 0.0f, .fr = 0.60f, .c = 0.0f, .sl = 0.0f, .sr = 0.0f };
        float lt, rt;

        al_pl2_encode_sample(&h, &in_l, &lt, &rt);
        if (shz_fabsf(lt - 0.75f) > 1e-5f || shz_fabsf(rt) > 1e-5f) {
            printf("FAIL FL isolation lt=%g rt=%g\n", lt, rt);
            failed++;
        }
        al_pl2_encode_sample(&h, &in_r, &lt, &rt);
        if (shz_fabsf(lt) > 1e-5f || shz_fabsf(rt - 0.60f) > 1e-5f) {
            printf("FAIL FR isolation lt=%g rt=%g\n", lt, rt);
            failed++;
        }
    }
    /* 4. Surround SL sine wave puts more RMS energy in Lt than Rt (0.866 vs 0.5). */
    al_pl2_hilbert_init(&h);
    {
        double e_lt = 0.0;
        double e_rt = 0.0;
        int n;

        for (n = 0; n < 2048; n++) {
            const float s = shz_sinf(2.0f * 3.14159265f * 1000.0f * (float)n / 44100.0f);
            const al_pl2_frame_t in = { .fl = 0.0f, .fr = 0.0f, .c = 0.0f, .sl = s, .sr = 0.0f };
            float lt, rt;

            al_pl2_encode_sample(&h, &in, &lt, &rt);
            if (n >= 256) {
                e_lt += (double)lt * lt;
                e_rt += (double)rt * rt;
            }
        }
        if (!(e_lt > e_rt * 2.5)) {
            printf("FAIL SL dominance e_lt=%g e_rt=%g\n", e_lt, e_rt);
            failed++;
        }
    }
    if (failed != 0) {
        printf("al_pl2_test: %d FAILED\n", failed);
        return 1;
    }
    printf("al_pl2_test OK\n");
    return 0;
}
