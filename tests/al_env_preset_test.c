/* al_env_preset_test.c: host unit test for src/effects/al_env_preset.h. */
#include <stdio.h>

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

int main(void)
{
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

    printf("al_env_preset_test: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
