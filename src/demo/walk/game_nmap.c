/* Muzzle-flash relief maps and weights (game_nmap.h): builds the two stored grey maps of a height
 * tile, the grey palettes they are read through, and the map weights at one point of a lit face.
 * Pure maths on SH4ZAM and sh4der_normalmap.h; no PVR, so it also builds on a PC.
 * Use: gn_make_maps per height and gn_palette_grey per bank at load, gn_set_ready after the
 * upload (game_render.c), gn_point_weights per cell corner (game_view.c). */
#include "game_nmap.h"
#include <stdlib.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_normalmap.h"

#define GN_UNIT (1.0f / 127.0f)
#define GN_FLAT 0.02f   /* scale floor: a flat map divides by this, not by 0 */
#define GN_MID  127.5f  /* the grey of a flat texel, palette index scale */

/* Look dials a height, in tools/level_tex.py HEIGHTS order: wall, wall_base, wall_repair,
 * wall_repair_b, floor_lane, tile. relief: depth of the full height range in texels; gain: on
 * GN_GAIN; soft: 1 reads the maps through the soft-dark banks (GN_SOFT_DARK); white: the hold
 * under white (gn_dial_t). */
#if GN_FLOOR_FULL
const gn_dial_t gn_dial[GN_HEIGHTS] = {
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.85f },
};
#else
const gn_dial_t gn_dial[GN_HEIGHTS] = {
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 1.0f, 0, 0.0f },
    { 3.0f, 0.6f, 1, 0.0f },
    { 3.0f, 1.0f, 0, 0.85f },
};
#endif

static int g_ready;
static gn_scale_t g_scale[GN_HEIGHTS];

/* 1 once the maps are in video memory. */
int gn_ready(void) {
    return g_ready;
}

/* Marks the maps uploaded (1) or gone (0); keeps the GN_HEIGHTS scales of sc when not NULL. */
void gn_set_ready(int ready, const gn_scale_t sc[GN_HEIGHTS]) {
    g_ready = ready;
    if (sc) {
        for (int h = 0; h < GN_HEIGHTS; ++h) {
            g_scale[h] = sc[h];
        }
    }
}

/* The scale of height h's uploaded maps. */
const gn_scale_t *gn_scale(int h) {
    return &g_scale[h];
}

/* v in 0..1 to a byte 0..255, rounded, clamped. */
static uint8_t to_byte(float v) {
    v = shz_clampf(v * 255.0f, 0.0f, 255.0f);
    return (uint8_t)(v + 0.5f);
}

/* The two stored grey maps of a height tile (game_nmap.h). height: GN_SIDE x GN_SIDE bytes;
 * relief: depth in texels; grey: two twiddled maps out (GN_XZ, GN_YZ); sc: their scale out.
 * Allocates two temporary buffers and frees them. Returns 1, or 0 when it cannot allocate. */
int gn_make_maps(const uint8_t *height, float relief, uint8_t grey[GN_TEXS][GN_SIDE * GN_SIDE],
                 gn_scale_t *sc) {
    uint16_t *tw = (uint16_t *)malloc(GN_SIDE * GN_SIDE * sizeof(uint16_t));
    int8_t *nrm = (int8_t *)malloc(3 * GN_SIDE * GN_SIDE);
    if (!tw || !nrm) {
        free(tw);
        free(nrm);
        return 0;
    }
    sh4der_normalmap_from_height(tw, height, GN_SIDE, relief);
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
            grey[GN_XZ][t] = to_byte(shz_fmaf(0.5f, xz, 0.5f));
            grey[GN_YZ][t] = to_byte(shz_fmaf(0.5f, yz, 0.5f));
        }
    }
    sc->m_xz = mxz;
    sc->m_yz = myz;
    free(tw);
    free(nrm);
    return 1;
}

/* The 256 greys of a palette bank (game_nmap.h). bank: GN_BANK_*; out: grey 0..255 per index.
 * The minus banks read a map inverted (index i as 255 - i); the soft banks pull the dark half
 * toward the flat grey by GN_SOFT_DARK and leave the bright half as it is. */
void gn_palette_grey(int bank, uint8_t out[256]) {
    const int minus = bank == GN_BANK_MINUS || bank == GN_BANK_SOFT_MINUS;
    const int soft = bank == GN_BANK_SOFT_PLUS || bank == GN_BANK_SOFT_MINUS;
    for (int i = 0; i < 256; ++i) {
        const int g = minus ? 255 - i : i;
        float v = (float)g;
        if (soft && v < GN_MID) {
            v = GN_MID - (GN_MID - v) * GN_SOFT_DARK;
        }
        out[i] = (uint8_t)(v + 0.5f);
    }
}

/* The four map weights at a face point (game_nmap.h): the half vector of the eye and the light at
 * pt, in the face's texture frame. sc: the maps' scale; gain: the height's dial on GN_GAIN; pt,
 * eye, light: world metres; t, b: world directions of +u and +v; nrm: the face normal.
 * Writes w[GN_MAPS], each 0 or more. */
void gn_point_weights(const gn_scale_t *sc, float gain, const float pt[3], const float eye[3],
                      const float light[3], const float t[3], const float b[3],
                      const float nrm[3], float w[GN_MAPS]) {
    float te[3];
    float tl[3];
    sh4der_normalmap_toward(pt, eye, te);
    sh4der_normalmap_toward(pt, light, tl);
    const shz_vec3_t h = shz_vec3_normalize(shz_vec3_init(te[0] + tl[0], te[1] + tl[1],
                                                          te[2] + tl[2]));
    const float d0 = shz_vec3_dot(h, shz_vec3_init(t[0], t[1], t[2]));
    /* the maps' Ny is the height's rise with v (row 0 = v 0): the surface normal's v part is -Ny */
    const float d1 = -shz_vec3_dot(h, shz_vec3_init(b[0], b[1], b[2]));
    const float d2 = shz_saturatef(shz_vec3_dot(h, shz_vec3_init(nrm[0], nrm[1], nrm[2])));
    const float S = SH4DER_NORMALMAP_STRENGTH * GN_GAIN * gain;
    const float xz = 2.0f * d0 * d2 * S * sc->m_xz;
    const float yz = 2.0f * d1 * d2 * S * sc->m_yz;
    w[GN_XZP] = shz_fmaxf(xz, 0.0f);
    w[GN_XZN] = shz_fmaxf(-xz, 0.0f);
    w[GN_YZP] = shz_fmaxf(yz, 0.0f);
    w[GN_YZN] = shz_fmaxf(-yz, 0.0f);
}
