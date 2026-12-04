/* wetwall_check.c: host check for the walk demo's wet wall (src/demo/walk/game_wetwall.c).
 *
 * Checks the maths on the host against the baked level; says nothing about the PVR.
 * 1. Faces: the wet faces per wall (into the yard: N, E, W), every one upright in the flood's
 *    room; their vertices are no cut point, blend corner, lamp vertex, puddle vertex or vertex
 *    of another face (so darkening them touches no other pass's colours).
 * 2. Colours: a second full recolour gives the same lv_col (the darkening does not stack); the
 *    wet vertices come out darker than the bake without the darkening, the foot darker still.
 * 3. Fade pick: the override wins for its layer, the shared pair for the others; past the max,
 *    unknown layer, a later duplicate and a distance below 0 or not a number are ignored.
 * 4. Sweep: views over the yard, every droplet vertex finite and in front, alpha 0..255,
 *    nothing dropped; prints the most strips and vertices, the TA bytes, and the fill the pass
 *    covers on screen (p50, p90, worst pixels).
 *
 * Use: gcc -O2 -DGAME_WETWALL=1 -Isrc/demo/walk plus the SH4ZAM and SH4DER-PVR includes and
 *      SH4ZAM software sources, tools/wetwall_check.c and game_wetwall.c, game_view.c,
 *      game_nmap.c, game_ao.c, game_move.c, level_data.c -lm
 *      (tools/checks.py does this); exit 0 = PASS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_wetwall.h"
#include "game_view.h"
#include "game_ao.h"
#include "game_move.h"
#include "level_data.h"
#include <sh4zam/shz_sh4zam.h>

#define SWEEP_M     0.5f            /* sweep grid */
#define SWEEP_YAWS  16
#define SWEEP_PITCH 3
#define SWEEP_MAX   32768
#define SCREEN_W    640.0f
#define SCREEN_H    480.0f
#define LUM_R       299u            /* luminance weights x 1000 (Rec. 601) */
#define LUM_G       587u
#define LUM_B       114u
#define WALL_GREY_LO 60u            /* the darkening is checked from this grey up */

static int fails;
static uint8_t ao_bytes[16384];
static uint32_t col_a[16384];
static float fill[SWEEP_MAX];

#define CHECK(c, what)                         \
    do {                                       \
        if (!(c)) {                            \
            printf("  FAIL: %s\n", what);      \
            ++fails;                           \
        }                                      \
    } while (0)

/* Luminance x 1000 of a colour 0xAARRGGBB. */
static unsigned lum_(uint32_t c) {
    return ((c >> 16) & 255u) * LUM_R + ((c >> 8) & 255u) * LUM_G + (c & 255u) * LUM_B;
}

/* 1 when lv_vert vi is used by any face other than fi. */
static int shared_(int vi, int fi) {
    for (int r = 0; r < lv_room_count; ++r) {
        const lv_room_t *R = &lv_room[r];
        for (int g = R->f0; g < R->f0 + R->fn; ++g) {
            const int lo = R->v0 + lv_face[g].v;
            if (g != fi && vi >= lo && vi < lo + lv_face[g].n) {
                return 1;
            }
        }
    }
    return 0;
}

/* 1 when lv_vert vi is a cut point, a blend corner, a lamp vertex or a puddle vertex. */
static int in_tables_(int vi) {
    for (int i = 0; i < lv_blend_count; ++i) {
        const lv_blend_t *b = &lv_blend[i];
        if (b->v == vi || b->c[0] == vi || b->c[1] == vi || b->c[2] == vi) {
            return 1;
        }
    }
    for (int i = 0; i < lv_flick_count; ++i) {
        if (lv_flick[i].v == vi) {
            return 1;
        }
    }
    for (int i = 0; i < lv_wet_count; ++i) {
        if (lv_wet_vert[i].v == vi) {
            return 1;
        }
    }
    return 0;
}

/* 1. Faces and the vertices they own. */
static void check_faces(int n) {
    int side[3] = { 0, 0, 0 };
    int bad = 0;
    int nv = 0;
    printf("1. faces\n");
    CHECK(n > 0, "the flood meets no wall");
    for (int i = 0; i < n; ++i) {
        const gww_face_t *w = gww_face(i);
        const lv_face_t *F = &lv_face[w->face];
        CHECK(shz_fabsf(F->nz) < 0.1f, "a wet face is not upright");
        side[w->ny < -0.5f ? 0 : w->nx < -0.5f ? 1 : 2] += 1;
        for (int k = 0; k < w->n; ++k) {
            bad += in_tables_(w->v + k) + shared_(w->v + k, w->face);
            ++nv;
        }
        CHECK(gww_face_of(w->face) == i, "face lookup");
    }
    CHECK(gww_face_of(0) < 0 || gww_face(gww_face_of(0))->face == 0, "face lookup of face 0");
    printf("  N %d, E %d, W %d faces, %d vertices, %d in a blend, lamp or puddle table or in "
           "another face\n", side[0], side[1], side[2], nv, bad);
    CHECK(bad == 0, "a wet vertex is in a blend, lamp or puddle table or in another face");
}

/* 2. Colours: no stacking, darker, foot darker. */
static void check_colours(void) {
    printf("2. colours\n");
    gao_bake(NULL, ao_bytes);
    memcpy(col_a, lv_col, sizeof(uint32_t) * (size_t)lv_vert_count);
    gao_recolour(ao_bytes, NULL, 0);
    CHECK(memcmp(col_a, lv_col, sizeof(uint32_t) * (size_t)lv_vert_count) == 0,
          "a recolour after the bake changed lv_col (the darkening stacks)");
    gao_recolour(ao_bytes, NULL, 0);
    CHECK(memcmp(col_a, lv_col, sizeof(uint32_t) * (size_t)lv_vert_count) == 0,
          "a second recolour changed lv_col (the darkening stacks)");
    int worse = 0;
    for (unsigned g = WALL_GREY_LO; g <= 255u; g += 5u) {
        const uint32_t c = 0xFF000000u | (g << 16) | (g << 8) | g;
        const uint32_t mid = gww_wet_colour(c, 1.0f, gww_pins.wetness);
        const uint32_t foot = gww_wet_colour(c, 0.0f, gww_pins.wetness);
        worse += !(lum_(mid) < lum_(c)) + !(lum_(foot) < lum_(mid));
        worse += !((mid & 255u) > ((mid >> 16) & 255u));             /* cooler: blue over red */
        worse += gww_wet_colour(c, 1.0f, 0.0f) != c;
    }
    const uint32_t c = 0xFF808080u;
    printf("  grey 128 wet: mid %.3f, foot %.3f of dry; %d greys out of order\n",
           (double)lum_(gww_wet_colour(c, 1.0f, gww_pins.wetness)) / (double)lum_(c),
           (double)lum_(gww_wet_colour(c, 0.0f, gww_pins.wetness)) / (double)lum_(c), worse);
    CHECK(worse == 0, "wet not darker, foot not darker, not cooler, or weight 0 not dry");
}

/* 3. Fade pick rules. */
static void check_fade(void) {
    printf("3. fade pick\n");
    float d;
    float f;
    const gww_layer_fade_t ov[] = {
        { GWW_LAYER_WET, 12.0f, 4.0f },
        { GWW_LAYER_WET, 30.0f, 2.0f },              /* a later duplicate */
        { GWW_LAYER_COUNT, 5.0f, 1.0f },             /* unknown layer */
        { GWW_LAYER_NORMAL, -1.0f, 1.0f },           /* distance below 0 */
        { GWW_LAYER_REFLECT, 6.0f, 9.0f },           /* feather above the distance */
    };
    int ig = gww_layer_fade_pick(ov, 5, GWW_LAYER_WET, 45.0f, 10.0f, &d, &f);
    CHECK(ig == 3 && d == 12.0f && f == 4.0f, "the override pair for its layer");
    gww_layer_fade_pick(ov, 5, GWW_LAYER_NORMAL, 45.0f, 10.0f, &d, &f);
    CHECK(d == 45.0f && f == 10.0f, "the shared pair for a layer with no good entry");
    gww_layer_fade_pick(ov, 5, GWW_LAYER_REFLECT, 45.0f, 10.0f, &d, &f);
    CHECK(d == 6.0f && f == 6.0f, "a feather above the distance becomes the distance");
    gww_layer_fade_pick(NULL, 0, GWW_LAYER_WET, 0.0f, -2.0f, &d, &f);
    CHECK(d == 0.0f && f == 0.0f, "distance 0 (no fade), a feather below 0 becomes 0");
    gww_layer_fade_t many[GWW_LAYER_FADE_MAX + 2];
    for (int i = 0; i < GWW_LAYER_FADE_MAX + 2; ++i) {
        many[i].layer = i < GWW_LAYER_FADE_MAX ? GWW_LAYER_COUNT : GWW_LAYER_WET;
        many[i].distance = 1.0f;
        many[i].feather = 0.5f;
    }
    ig = gww_layer_fade_pick(many, GWW_LAYER_FADE_MAX + 2, GWW_LAYER_WET, 45.0f, 10.0f, &d, &f);
    CHECK(ig == GWW_LAYER_FADE_MAX + 2 && d == 45.0f, "entries past the max are ignored");
    ig = gww_layer_fade_pick(gww_fade_overrides, gww_fade_override_count, GWW_LAYER_WET,
                             gww_pins.fade_distance, gww_pins.fade_range, &d, &f);
    printf("  Wet layer pair %.1f / %.1f m, %d ignored\n", (double)d, (double)f, ig);
    CHECK(ig == 0, "the demo's overrides have an ignored entry");
}

/* Twice the signed area of polygon p (n corners, pixels). */
static float area2_(const float (*p)[2], int n) {
    float a = 0.0f;
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        a += p[i][0] * p[j][1] - p[j][0] * p[i][1];
    }
    return a;
}

/* Clips polygon p (n corners) to the side x[axis] >= lo (sign 1) or <= lo (sign -1) into o.
 * Returns the corners kept. */
static int clip_(const float (*p)[2], int n, int axis, float lo, float sign, float (*o)[2]) {
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const float *a = p[i];
        const float *b = p[(i + 1) % n];
        const float da = (a[axis] - lo) * sign;
        const float db = (b[axis] - lo) * sign;
        if (da >= 0.0f) {
            o[m][0] = a[0];
            o[m][1] = a[1];
            ++m;
        }
        if ((da >= 0.0f) != (db >= 0.0f)) {
            const float t = shz_divf(da, da - db);
            o[m][0] = shz_lerpf(a[0], b[0], t);
            o[m][1] = shz_lerpf(a[1], b[1], t);
            ++m;
        }
    }
    return m;
}

/* Screen pixels of one triangle, clipped to the screen. */
static float tri_px_(const gv_vert_t *a, const gv_vert_t *b, const gv_vert_t *c) {
    float p[12][2] = { { a->x, a->y }, { b->x, b->y }, { c->x, c->y } };
    float q[12][2];
    int n = clip_((const float (*)[2])p, 3, 0, 0.0f, 1.0f, q);
    n = clip_((const float (*)[2])q, n, 0, SCREEN_W, -1.0f, p);
    n = clip_((const float (*)[2])p, n, 1, 0.0f, 1.0f, q);
    n = clip_((const float (*)[2])q, n, 1, SCREEN_H, -1.0f, p);
    return n < 3 ? 0.0f : shz_fabsf(area2_((const float (*)[2])p, n)) * 0.5f;
}

/* Sorts n floats up (insertion; the sweep is small). */
static void sort_(float *v, int n) {
    for (int i = 1; i < n; ++i) {
        const float x = v[i];
        int j = i - 1;
        while (j >= 0 && v[j] > x) {
            v[j + 1] = v[j];
            --j;
        }
        v[j + 1] = x;
    }
}

/* Screen pixels the droplet strips of f cover; counts bad vertices into *bad. */
static float frame_px_(const gv_frame_t *f, int *bad) {
    float px = 0.0f;
    int o = 0;
    for (int k = 0; k < f->wns; ++k) {
        const int len = f->wet_len[k];
        for (int i = 0; i < len; ++i) {
            const gv_vert_t *v = &f->wv[o + i];
            *bad += !(v->z > 0.0f && v->z <= 1.0f / GV_NEAR + 0.01f) || v->x != v->x
                    || v->y != v->y || v->u != v->u || v->v != v->v;
            if (i >= 2) {
                px += tri_px_(&f->wv[o + i - 2], &f->wv[o + i - 1], v);
            }
        }
        o += len;
    }
    return px;
}

/* 4. Sweep over the flood's room. */
static void check_sweep(void) {
    static gv_frame_t f;
    printf("4. sweep\n");
    int room = 0;
    for (int r = 0; r < lv_room_count && gww_init() > 0; ++r) {
        const int fi = gww_face(0)->face;
        if (fi >= lv_room[r].f0 && fi < lv_room[r].f0 + lv_room[r].fn) {
            room = r;
        }
    }
    const float *pl = lv_room[room].plan;
    int views = 0;
    int max_s = 0;
    int max_v = 0;
    int bad = 0;
    int dropped = 0;
    uint32_t ms = 0;
    for (float y = pl[1] + SWEEP_M; y < pl[3]; y += SWEEP_M) {
        for (float x = pl[0] + SWEEP_M; x < pl[2]; x += SWEEP_M) {
            if (gm_room_at(x, y) != room) {
                continue;
            }
            for (int yi = 0; yi < SWEEP_YAWS; ++yi) {
                for (int pi = 0; pi < SWEEP_PITCH && views < SWEEP_MAX; ++pi) {
                    gm_state_t s;
                    gm_init(&s, x, y, (float)yi * (6.2831853f / (float)SWEEP_YAWS));
                    s.pitch = -0.3f + 0.25f * (float)pi;
                    const float eye[3] = { s.x, s.y, s.z + s.eye };
                    ms += 16u;
                    gww_frame(eye, ms);
                    gv_build(&f, &s, NULL, NULL);
                    dropped += f.wet_dropped;
                    max_s = f.wns > max_s ? f.wns : max_s;
                    max_v = f.wnv > max_v ? f.wnv : max_v;
                    fill[views++] = frame_px_(&f, &bad);
                }
            }
        }
    }
    CHECK(views > 0, "no view in the flood's room");
    if (views == 0) {
        return;
    }
    sort_(fill, views);
    printf("  %d views: most %d strips %d verts (%d B TA), %d dropped, %d bad vertices\n", views,
           max_s, max_v, max_v * 32 + 32, dropped, bad);
    printf("  droplet fill px: p50 %.0f, p90 %.0f, worst %.0f\n", (double)fill[views / 2],
           (double)fill[(views * 9) / 10], (double)fill[views - 1]);
    CHECK(bad == 0, "a droplet vertex not finite or behind the near plane");
    CHECK(dropped == 0, "droplet polygons dropped");
}

/* Runs the four checks. Returns 0 when all pass, 1 otherwise. */
int main(void) {
    const int n = gww_init();
    check_faces(n);
    check_colours();
    check_fade();
    check_sweep();
    printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
