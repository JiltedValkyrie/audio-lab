/* mirror_check.c: host check for the puddles' reflection layer (src/demo/walk/game_mirror.c).
 *
 * Builds the layer over a grid of standing views in the yard (R03) at every flow phase step
 * and checks: no strip dropped at the layer's caps, every vertex finite and in front of the
 * near plane, alpha within the cap. Prints the most vertices and strips of one frame, the
 * flow phase it came at, and the TA bytes of that frame (one header, 32 B a vertex).
 *
 * Use: gcc -O2 -DAL_HOST -Isrc/demo/walk -Isrc/core plus the SH4ZAM and SH4DER-PVR includes
 *      and SH4ZAM software sources, tools/mirror_check.c and game_mirror.c, game_move.c,
 *      level_data.c -lm (tools/checks.py does this); exit 0 = PASS.
 */
#include <stdio.h>
#include <string.h>
#include "game_mirror.h"
#include "game_move.h"
#include "level_data.h"
#include <sh4zam/shz_sh4zam.h>

#define SWEEP_M     0.5f            /* view grid */
#define SWEEP_YAWS  16
#define PHASE_MS    25u             /* flow phase step */
#define PHASES      64u             /* steps: one flow period of two strips at 0.40 m, 0.25 m/s */
#define EYE_M       1.7f

static const float pitches[] = { -0.5f, -0.2f, 0.0f, 0.2f };
static gmi_layer_t layer;

/* 1 when every vertex of the layer is finite, in front of the near plane and within the alpha
 * cap. */
static int layer_ok(const gmi_layer_t *L) {
    const unsigned cap = (unsigned)(lv_layer.alpha_max * 255.0f + 0.5f);
    for (int i = 0; i < L->nv; ++i) {
        const gv_vert_t *v = &L->v[i];
        if (v->x != v->x || v->y != v->y || !(v->z > 0.0f && v->z <= 1.0f / GV_NEAR + 0.01f)) {
            return 0;
        }
        if ((v->argb >> 24) > cap) {
            return 0;
        }
    }
    return 1;
}

/* Runs the sweep over the yard and every flow phase, prints the worst frame. Returns 0 when no
 * strip was dropped and every vertex passed, else 1. */
int main(void) {
    int yard = -1;
    for (int r = 0; r < lv_room_count; ++r) {
        if (strcmp(lv_room[r].id, "R03") == 0) {
            yard = r;
        }
    }
    if (yard < 0) {
        printf("mirror_check: FAIL (no room R03)\n");
        return 1;
    }
    const float *pl = lv_room[yard].plan;
    long views = 0;
    long active = 0;
    long dropped = 0;
    long bad = 0;
    double sum_v = 0.0;
    int most_v = 0;
    int most_s = 0;
    unsigned most_at = 0;
    for (unsigned ph = 0; ph < PHASES; ++ph) {
        const uint32_t now_ms = ph * PHASE_MS;
        for (float x = pl[0] + SWEEP_M; x < pl[2] - GM_RADIUS; x += SWEEP_M) {
            for (float y = pl[1] + SWEEP_M; y < pl[3] - GM_RADIUS; y += SWEEP_M) {
                for (int a = 0; a < SWEEP_YAWS; ++a) {
                    for (unsigned p = 0; p < sizeof(pitches) / sizeof(pitches[0]); ++p) {
                        gm_state_t s;
                        gm_init(&s, x, y, SHZ_F_PI * 2.0f * (float)a / (float)SWEEP_YAWS);
                        s.eye = EYE_M;
                        s.pitch = pitches[p];
                        ++views;
                        const int ns = gmi_layer_build(&layer, &s, now_ms);
                        dropped += layer.dropped;
                        bad += !layer_ok(&layer);
                        if (!ns) {
                            continue;
                        }
                        ++active;
                        sum_v += layer.nv;
                        if (layer.nv > most_v) {
                            most_v = layer.nv;
                            most_at = now_ms;
                        }
                        most_s = ns > most_s ? ns : most_s;
                    }
                }
            }
        }
    }
    printf("  layer: %ld views (%u flow phases), active %ld, verts mean %.0f\n", views, PHASES,
           active, active ? sum_v / (double)active : 0.0);
    printf("  layer: most verts %d (cap %d, at %u ms), most strips %d (cap %d), TA %d B\n",
           most_v, GMI_MAX_VERTS, most_at, most_s, GMI_MAX_STRIPS, 32 + 32 * most_v);
    const int fails = (dropped != 0) + (bad != 0);
    if (dropped) {
        printf("  FAIL: %ld strips dropped at the caps\n", dropped);
    }
    if (bad) {
        printf("  FAIL: %ld frames with a bad vertex\n", bad);
    }
    printf("mirror_check: %s (%d fails)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
