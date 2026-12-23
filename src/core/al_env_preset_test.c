/* al_env_preset_test.c: host unit test for al_env_preset.h. */
#include <stdio.h>
#include <sh4zam/shz_scalar.h>

#include "al_env_preset.h"

static int checks;
static int failures;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

#define CHECK_NEAR(a, b, tol) CHECK(shz_fabsf((a) - (b)) <= (tol))

int main(void)
{
    /* Five presets and selective outdoor reverb gating. */
    const al_env_preset_t *out = al_env_preset_get(AL_ENV_OUTDOOR_SELECTIVE);
    const al_env_preset_t *ind = al_env_preset_get(AL_ENV_INDOOR_MEDIUM);
    const al_env_preset_t *cav = al_env_preset_get(AL_ENV_CAVERN_HANGAR);
    const al_env_preset_t *sil = al_env_preset_get(AL_ENV_SILO_TUNNEL);
    const al_env_preset_t *eth = al_env_preset_get(AL_ENV_ETHEREAL_SPACE);

    CHECK(out->selective_dry == 1u);
    CHECK(al_env_reverb_send(out, false) == 0u);
    CHECK(al_env_reverb_send(out, true) == out->send);
    CHECK(al_env_reverb_send(ind, false) == ind->send);
    CHECK(cav->rt_ms > ind->rt_ms);
    CHECK(sil->rt_ms > cav->rt_ms);
    CHECK(eth->rt_ms > sil->rt_ms);

    /* Ducking priority stack and 800 ms down / 1000 ms up slew. */
    al_duck_state_t st;

    al_duck_init(&st);
    st.flags = AL_DUCK_FLAG_RADIO;
    al_duck_step(&st, 0.4f);
    CHECK(st.bgm_gain < 1.0f && st.bgm_gain > 0.4f);
    al_duck_step(&st, 1.0f);
    CHECK_NEAR(st.bgm_gain, AL_DUCK_GAIN_RADIO_AMB, 0.01f);

    st.flags |= AL_DUCK_FLAG_UNDERWATER;
    al_duck_step(&st, 1.0f);
    CHECK_NEAR(st.bgm_gain, AL_DUCK_GAIN_UNDERWATER, 0.01f);
    CHECK_NEAR(st.se_gain, 0.5f, 0.001f);
    CHECK_NEAR(st.lpf_hz, 600.0f, 1.0f);

    st.flags = 0u;
    al_duck_step(&st, 1.0f);
    CHECK_NEAR(st.bgm_gain, 1.0f, 0.01f);
    CHECK_NEAR(st.se_gain, 1.0f, 0.001f);
    CHECK_NEAR(st.lpf_hz, 18000.0f, 1.0f);

    /* Blast deafness: 12 m ignored, 8 m triggers 7.5 s mute + 0.5 s linear ramp. */
    CHECK(!al_duck_trigger_tinnitus(&st, 12.0f));
    CHECK(al_duck_trigger_tinnitus(&st, 8.0f));
    al_duck_step(&st, 7.0f);
    CHECK_NEAR(st.se_gain, 0.0f, 0.001f);
    CHECK((st.flags & AL_DUCK_FLAG_DEAFNESS) != 0u);
    al_duck_step(&st, 0.75f);
    CHECK_NEAR(st.se_gain, 0.5f, 0.02f);
    al_duck_step(&st, 0.5f);
    CHECK_NEAR(st.se_gain, 1.0f, 0.001f);
    CHECK((st.flags & AL_DUCK_FLAG_DEAFNESS) == 0u);

    /* Directional mic cone boost and pan deadzone. */
    CHECK_NEAR(al_dirmic_cone_gain(0.0f, 0.0f, true), 1.5f, 0.001f);
    CHECK_NEAR(al_dirmic_cone_gain(0.0f, 0.0f, false), 0.0f, 0.001f);
    CHECK_NEAR(al_dirmic_cone_gain(5.0f, 0.0f, true), 0.0f, 0.001f);
    CHECK_NEAR(al_dirmic_pan_norm(0.2f), 0.0f, 0.001f);
    CHECK_NEAR(al_dirmic_pan_norm(2.0f), 1.0f, 0.001f);
    CHECK_NEAR(al_dirmic_pan_norm(-2.0f), -1.0f, 0.001f);

    printf("al_env_preset_test: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
