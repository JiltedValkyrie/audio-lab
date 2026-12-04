/* Muzzle-flash relief maps and weights (game_nmap.h): builds the four grey maps from a height
 * tile and gives the map weights at one point of a lit wall face.
 * Pure maths on SH4ZAM and sh4der_normalmap.h; no PVR, so it also builds on a PC.
 * Use: gn_make_maps at load, gn_set_ready after the upload (game_render.c), gn_point_weights
 * per cell corner (game_view.c). */
#include "game_nmap.h"
#include <stdlib.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_normalmap.h"

#define GN_UNIT (1.0f / 127.0f)
#define GN_FLAT 0.02f   /* scale floor: a flat map divides by this, not by 0 */

static int g_ready;
static gn_scale_t g_scale = { GN_FLAT, GN_FLAT };

/* 1 once the maps are in video memory. */
int gn_ready(void) {
    return g_ready;
}

/* Marks the maps uploaded (1) or gone (0); keeps sc when not NULL. */
void gn_set_ready(int ready, const gn_scale_t *sc) {
    g_ready = ready;
    if (sc) {
        g_scale = *sc;
    }
}

/* The scale of the uploaded maps. */
const gn_scale_t *gn_scale(void) {
    return &g_scale;
}

/* v in 0..1 to a byte 0..255, rounded, clamped. */
static uint8_t to_byte(float v) {
    v = shz_clampf(v * 255.0f, 0.0f, 255.0f);
    return (uint8_t)(v + 0.5f);
}

/* The four grey maps from an 8-bit height tile (game_nmap.h). height: GN_SIDE x GN_SIDE bytes;
 * grey: four twiddled maps out; sc: their scale out. Allocates two temporary buffers and frees
 * them. Returns 1, or 0 when it cannot allocate. */
int gn_make_maps(const uint8_t *height, uint8_t grey[GN_MAPS][GN_SIDE * GN_SIDE], gn_scale_t *sc) {
    uint16_t *tw = (uint16_t *)malloc(GN_SIDE * GN_SIDE * sizeof(uint16_t));
    int8_t *nrm = (int8_t *)malloc(3 * GN_SIDE * GN_SIDE);
    if (!tw || !nrm) {
        free(tw);
        free(nrm);
        return 0;
    }
    sh4der_normalmap_from_height(tw, height, GN_SIDE, GN_RELIEF);
    sh4der_normalmap_normal_decode(nrm, tw, GN_SIDE);
    float mxz = GN_FLAT;
    float myz = GN_FLAT;
    for (unsigned i = 0; i < GN_SIDE * GN_SIDE; ++i) {
        const float nx = (float)nrm[3 * i] * GN_UNIT;
        const float ny = (float)nrm[3 * i + 1] * GN_UNIT;
        const float nz = (float)nrm[3 * i + 2] * GN_UNIT;
        mxz = shz_fmaxf(mxz, shz_fabsf(nx * nz));
        myz = shz_fmaxf(myz, shz_fabsf(ny * nz));
    }
    for (unsigned y = 0; y < GN_SIDE; ++y) {
        for (unsigned x = 0; x < GN_SIDE; ++x) {
            const int8_t *p = nrm + 3 * (y * GN_SIDE + x);
            const float nx = (float)p[0] * GN_UNIT;
            const float ny = (float)p[1] * GN_UNIT;
            const float nz = (float)p[2] * GN_UNIT;
            const float xz = nx * nz / mxz;
            const float yz = ny * nz / myz;
            const unsigned t = sh4der_normalmap_twiddle(x, y);
            grey[GN_XZP][t] = to_byte(shz_fmaf(0.5f, xz, 0.5f));
            grey[GN_XZN][t] = to_byte(shz_fmaf(-0.5f, xz, 0.5f));
            grey[GN_YZP][t] = to_byte(shz_fmaf(0.5f, yz, 0.5f));
            grey[GN_YZN][t] = to_byte(shz_fmaf(-0.5f, yz, 0.5f));
        }
    }
    sc->m_xz = mxz;
    sc->m_yz = myz;
    free(tw);
    free(nrm);
    return 1;
}

/* The four map weights at a wall point (game_nmap.h): the half vector of the eye and the light at
 * pt, in the face's texture frame. sc: the maps' scale; pt, eye, light: world metres; ax: the
 * face's dominant normal axis; nrm: the face normal. Writes w[GN_MAPS], each 0 or more. */
void gn_point_weights(const gn_scale_t *sc, const float pt[3], const float eye[3],
                      const float light[3], int ax, const float nrm[3], float w[GN_MAPS]) {
    float t[3] = { 0.0f, 0.0f, 0.0f };
    float b[3] = { 0.0f, 0.0f, 0.0f };
    float te[3];
    float tl[3];
    /* the texture frame of tools/level_bake.py face_tex: x faces u = y, y and z faces u = x */
    t[ax == 0 ? 1 : 0] = 1.0f;
    /* v = z, but y on a face whose normal is mostly z */
    b[ax == 2 ? 1 : 2] = 1.0f;
    sh4der_normalmap_toward(pt, eye, te);
    sh4der_normalmap_toward(pt, light, tl);
    const shz_vec3_t h = shz_vec3_normalize(shz_vec3_init(te[0] + tl[0], te[1] + tl[1],
                                                          te[2] + tl[2]));
    const float d0 = shz_vec3_dot(h, shz_vec3_init(t[0], t[1], t[2]));
    /* the maps' Ny is the height's rise with v (row 0 = v 0): the surface normal's v part is -Ny */
    const float d1 = -shz_vec3_dot(h, shz_vec3_init(b[0], b[1], b[2]));
    const float d2 = shz_saturatef(shz_vec3_dot(h, shz_vec3_init(nrm[0], nrm[1], nrm[2])));
    const float S = SH4DER_NORMALMAP_STRENGTH * GN_GAIN;
    const float xz = 2.0f * d0 * d2 * S * sc->m_xz;
    const float yz = 2.0f * d1 * d2 * S * sc->m_yz;
    w[GN_XZP] = shz_fmaxf(xz, 0.0f);
    w[GN_XZN] = shz_fmaxf(-xz, 0.0f);
    w[GN_YZP] = shz_fmaxf(yz, 0.0f);
    w[GN_YZN] = shz_fmaxf(-yz, 0.0f);
}
