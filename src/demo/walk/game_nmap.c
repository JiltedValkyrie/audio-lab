#include "game_nmap.h"
#include <stdlib.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_normalmap.h"

static int g_ready;
static gn_scale_t g_scale = { 0.02f, 0.02f };

int gn_ready(void) { return g_ready; }
void gn_set_ready(int ready, const gn_scale_t *sc) { g_ready = ready; if (sc) g_scale = *sc; }
const gn_scale_t *gn_scale(void) { return &g_scale; }

static uint8_t to_byte(float v) {
    v = shz_clampf(v * 255.0f, 0.0f, 255.0f);
    return (uint8_t)(v + 0.5f);
}

int gn_make_maps(const uint8_t *height, uint8_t grey[GN_MAPS][GN_SIDE * GN_SIDE], gn_scale_t *sc) {
    uint16_t *tw = (uint16_t *)malloc(GN_SIDE * GN_SIDE * sizeof(uint16_t));
    int8_t *nrm = (int8_t *)malloc(3 * GN_SIDE * GN_SIDE);
    if (!tw || !nrm) { free(tw); free(nrm); return 0; }
    sh4der_normalmap_from_height(tw, height, GN_SIDE, GN_RELIEF);
    sh4der_normalmap_normal_decode(nrm, tw, GN_SIDE);
    float mxz = 0.02f, myz = 0.02f;                                  /* a flat map: no division by nothing */
    for (unsigned i = 0; i < GN_SIDE * GN_SIDE; ++i) {
        const float nx = (float)nrm[3 * i] * (1.0f / 127.0f), ny = (float)nrm[3 * i + 1] * (1.0f / 127.0f), nz = (float)nrm[3 * i + 2] * (1.0f / 127.0f);
        mxz = shz_fmaxf(mxz, shz_fabsf(nx * nz));
        myz = shz_fmaxf(myz, shz_fabsf(ny * nz));
    }
    for (unsigned y = 0; y < GN_SIDE; ++y) {
        for (unsigned x = 0; x < GN_SIDE; ++x) {
            const int8_t *p = nrm + 3 * (y * GN_SIDE + x);
            const float nx = (float)p[0] * (1.0f / 127.0f), ny = (float)p[1] * (1.0f / 127.0f), nz = (float)p[2] * (1.0f / 127.0f);
            const float xz = nx * nz / mxz, yz = ny * nz / myz;
            const unsigned t = sh4der_normalmap_twiddle(x, y);
            grey[GN_XZP][t] = to_byte(shz_fmaf(0.5f, xz, 0.5f));
            grey[GN_XZN][t] = to_byte(shz_fmaf(-0.5f, xz, 0.5f));
            grey[GN_YZP][t] = to_byte(shz_fmaf(0.5f, yz, 0.5f));
            grey[GN_YZN][t] = to_byte(shz_fmaf(-0.5f, yz, 0.5f));
        }
    }
    sc->m_xz = mxz; sc->m_yz = myz;
    free(tw); free(nrm);
    return 1;
}

void gn_cell_passes(const gn_scale_t *sc, const float centre[3], const float eye[3], const float light[3], int ax, const float nrm[3], gn_pass_t *out) {
    float t[3] = { 0.0f, 0.0f, 0.0f }, b[3] = { 0.0f, 0.0f, 0.0f }, te[3], tl[3];
    t[ax == 0 ? 1 : 0] = 1.0f;                                       /* the texture frame of tools/level_bake.py face_tex: x faces u = y, y and z faces u = x */
    b[ax == 2 ? 1 : 2] = 1.0f;                                       /* v = z, but y on a face whose normal is mostly z */
    const int flip = sh4der_normalmap_frame_flip(t, b, nrm);
    sh4der_normalmap_toward(centre, eye, te);
    sh4der_normalmap_toward(centre, light, tl);
    const shz_vec3_t h = shz_vec3_normalize(shz_vec3_init(te[0] + tl[0], te[1] + tl[1], te[2] + tl[2]));
    const float d0 = shz_vec3_dot(h, shz_vec3_init(t[0], t[1], t[2]));
    const float d1 = (flip ? 1.0f : -1.0f) * shz_vec3_dot(h, shz_vec3_init(b[0], b[1], b[2]));
    const float d2 = shz_saturatef(shz_vec3_dot(h, shz_vec3_init(nrm[0], nrm[1], nrm[2])));
    const float S = SH4DER_NORMALMAP_STRENGTH * GN_GAIN;
    const float hh[GN_PASSES] = { 2.0f * d0 * d2, 2.0f * d1 * d2 }, m[GN_PASSES] = { sc->m_xz, sc->m_yz };
    out->np = 0; out->k = 0.0f;
    for (int i = 0; i < GN_PASSES; ++i) {
        const float w = S * shz_fabsf(hh[i]) * m[i];
        if (w < 0.004f) continue;                                   /* a pass that would not change a byte is left out, its bias with it */
        out->map[out->np] = (uint8_t)(i * 2 + (hh[i] < 0.0f ? 1 : 0));
        out->w[out->np++] = w;
        out->k += w;
    }
}
