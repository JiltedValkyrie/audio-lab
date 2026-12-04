/* Host tool: the two light parts of every level vertex, called by tools/level_bake.py. The occlusion is not here: the game bakes it at start
 * (src/demo/walk/game_ao.c, sh4der_aobake.h) and mixes  colour = A x look(ao) + Lh x (1 + ao)  per vertex.
 *   A  = base x gain x ambient                                      (the part the occlusion darkens)
 *   Lh = base x gain x 0.5 x (lamps ndl (1 - d / range)^2 + sky x open sky share)
 * Shadow ray: include/sh4der_raytri.h of the pinned sh4der-pvr tree, against every level triangle. The sample point sits 5 cm from the vertex toward
 * its face middle (a vertex in a corner lies in the plane of the neighbouring wall), the same point the game bakes the occlusion at.
 *
 * Build: gcc -O2 -Ithird_party/sh4zam/include -I<pinned>/include tools/level_ao.c -o level_ao -lm   (tools/level_bake.py builds and runs it;
 *        all maths through SH4ZAM, whose software back end serves it on the host; a MinGW gcc needs its own folder first on PATH)
 * Run:   level_ao in.bin cfg out.bin
 *   in.bin   u32 V, u32 T, V x 12 floats (pos, normal, face middle, base colour 0..255), T x 9 floats (triangle)
 *   out.bin  V x 6 bytes: A r g b, Lh r g b; stats line on stdout.
 * Config (same file as the python bake): ambient R G B, gain G, sky R G B (0 = none),
 * lamp X Y Z R G B RANGE [name], ceil_share PREFIX K (a ceiling vertex, normal z < -0.7, takes
 * K of the light of each lamp whose name starts with PREFIX). The ao_*, roof_open and flicker
 * keys are read by tools/level_bake.py: skipped here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_raytri.h"

#define MAX_LAMPS 64
#define PUSH      0.02f                     /* metres off the surface a shadow ray starts (the occlusion rays start the same distance off) */
#define INSET     0.05f                     /* metres from the vertex toward the face middle: the sample point */
#define SKY_RAYS  64                        /* sky rays a vertex, cosine weighted, stratified */
#define SKY_REACH 1000.0f                   /* metres: a ray clear this far has left the level */
#define CEIL_NZ   -0.7f                     /* a vertex normal z below this is a ceiling */
#define CFG_BOM   "\xEF\xBB\xBF"            /* UTF-8 byte order mark an editor may put before the first key */

typedef struct { float p[3], c[3], range, ceil; char name[32]; } lamp_t;

static float dot3(const float *a, const float *b) { return shz_dot6f(a[0], a[1], a[2], b[0], b[1], b[2]); }

/* Whether the ray from o along unit dl hits one of the T triangles tri within reach (metres).
 * Returns 1 on a hit, 0 when the way is clear. */
static int blocked_by(const float *o, const float *dl, float reach, float (*tri)[3][3],
                      uint32_t T) {
    uint32_t recips = 0;

    for (uint32_t t = 0; t < T; t++) {
        const float *a = tri[t][0];
        const float e1[3] = { tri[t][1][0] - a[0], tri[t][1][1] - a[1], tri[t][1][2] - a[2] };
        const float e2[3] = { tri[t][2][0] - a[0], tri[t][2][1] - a[1], tri[t][2][2] - a[2] };
        sh4der_raytri_num_t rn;

        if (!sh4der_raytri_num(o, dl, a, e1, e2, &rn)) {
            continue;
        }
        if (sh4der_raytri_t(&rn, reach, &recips) >= 0.0f) {
            return 1;
        }
    }
    return 0;
}

/* c = a x b. */
static void cross3(const float *a, const float *b, float *c) {
    const shz_vec3_t r = shz_vec3_cross(shz_vec3_init(a[0], a[1], a[2]),
                                        shz_vec3_init(b[0], b[1], b[2]));

    c[0] = r.x;
    c[1] = r.y;
    c[2] = r.z;
}

/* The share 0..1 of SKY_RAYS cosine-weighted rays about unit normal n from o that hit none of
 * the T triangles tri within SKY_REACH. Ray r: height share (r + 0.5) / SKY_RAYS, turn by the
 * bit-reversed r, so the set is fixed and the same every run. */
static float open_sky(const float *o, const float *n, float (*tri)[3][3], uint32_t T) {
    float up[3] = { 0.0f, 0.0f, 1.0f };
    float tx[3];
    float bx[3];
    int esc = 0;

    if (shz_fabsf(n[2]) > 0.9f) {
        up[0] = 1.0f;
        up[2] = 0.0f;
    }
    cross3(up, n, tx);
    const float l = shz_sqrtf(dot3(tx, tx));
    for (int k = 0; k < 3; k++) {
        tx[k] /= l;
    }
    cross3(n, tx, bx);
    for (int r = 0; r < SKY_RAYS; r++) {
        const float u1 = (r + 0.5f) / SKY_RAYS;
        float u2 = 0.0f;
        float f = 0.5f;
        float dl[3];

        for (unsigned b = (unsigned)r; b; b >>= 1) {
            u2 += f * (float)(b & 1u);
            f *= 0.5f;
        }
        const float rr = shz_sqrtf(u1);
        const shz_sincos_t ph = shz_sincosf(6.2831853f * u2);
        const float cz = shz_sqrtf(1.0f - u1);
        for (int k = 0; k < 3; k++) {
            dl[k] = tx[k] * rr * ph.cos + bx[k] * rr * ph.sin + n[k] * cz;
        }
        esc += !blocked_by(o, dl, SKY_REACH, tri, T);
    }
    return (float)esc / SKY_RAYS;
}

/* Reads the light cfg at path into amb, gain, sky and lamps (nl of them), then gives each lamp
 * its ceiling share from the ceil_share lines (1 when none matches). Returns 1, or 0 on a bad
 * file (message on stderr). */
static int read_cfg(const char *path, float amb[3], float *gain, float sky[3], lamp_t *lamps,
                    int *nl) {
    FILE *f = fopen(path, "r");
    char line[512];
    char pre[8][32];
    float pk[8];
    int np = 0;
    int first = 1;

    if (!f) return 0;
    amb[0] = 0.25f; amb[1] = 0.25f; amb[2] = 0.27f; *gain = 1.0f; *nl = 0;
    sky[0] = sky[1] = sky[2] = 0.0f;
    while (fgets(line, sizeof line, f)) {
        char *h;
        char key[64];
        int off = 0;

        if (first && !strncmp(line, CFG_BOM, 3)) {
            memmove(line, line + 3, strlen(line + 3) + 1);
        }
        first = 0;
        h = strchr(line, '#');
        if (h) *h = 0;
        if (sscanf(line, "%63s%n", key, &off) < 1) continue;
        if (!strcmp(key, "ambient")) sscanf(line + off, "%f %f %f", &amb[0], &amb[1], &amb[2]);
        else if (!strcmp(key, "gain")) sscanf(line + off, "%f", gain);
        else if (!strcmp(key, "sky")) {
            sscanf(line + off, "%f %f %f", &sky[0], &sky[1], &sky[2]);
        }
        else if (!strncmp(key, "ao_", 3) || !strcmp(key, "roof_open") || !strcmp(key, "flicker")) continue;
        else if (!strcmp(key, "ceil_share")) {
            if (np >= 8 || sscanf(line + off, "%31s %f", pre[np], &pk[np]) != 2) {
                fprintf(stderr, "level_ao: bad ceil_share line\n");
                return 0;
            }
            ++np;
        }
        else if (!strcmp(key, "lamp")) {
            lamp_t *l = &lamps[*nl];

            l->name[0] = 0;
            if (*nl >= MAX_LAMPS || sscanf(line + off, "%f %f %f %f %f %f %f %31s", &l->p[0], &l->p[1], &l->p[2], &l->c[0], &l->c[1], &l->c[2], &l->range, l->name) < 7) { fprintf(stderr, "level_ao: bad lamp line\n"); return 0; }
            ++*nl;
        } else { fprintf(stderr, "level_ao: unknown key %s\n", key); return 0; }
    }
    fclose(f);
    for (int j = 0; j < *nl; j++) {
        lamps[j].ceil = 1.0f;
        for (int q = 0; q < np; q++) {
            if (!strncmp(lamps[j].name, pre[q], strlen(pre[q]))) {
                lamps[j].ceil = pk[q];
            }
        }
    }
    return 1;
}

static uint8_t to_byte(float c, unsigned *clipped) {
    if (c > 255.0f) ++*clipped;
    return (uint8_t)(c < 0.0f ? 0.0f : c > 255.0f ? 255.0f : shz_floorf(c + 0.5f));
}

int main(int argc, char **argv) {
    FILE *fi, *fo;
    uint32_t V, T, i, k, j;
    float *vd, (*tri)[3][3], amb[3], gain, sky[3], a_max = 0.0f, l_max = 0.0f;
    unsigned clipped = 0, sky_lit = 0;
    lamp_t lamps[MAX_LAMPS];
    int nl;
    uint8_t *out;

    if (argc != 4) { fprintf(stderr, "usage: level_ao in.bin cfg out.bin\n"); return 2; }
    if (!read_cfg(argv[2], amb, &gain, sky, lamps, &nl)) {
        return 2;
    }
    fi = fopen(argv[1], "rb");
    if (!fi || fread(&V, 4, 1, fi) != 1 || fread(&T, 4, 1, fi) != 1) { fprintf(stderr, "level_ao: cannot read %s\n", argv[1]); return 2; }
    vd = (float *)malloc((size_t)V * 12 * sizeof(float));
    tri = (float (*)[3][3])malloc((size_t)(T ? T : 1) * sizeof tri[0]);
    out = (uint8_t *)malloc((size_t)V * 6);
    if (!vd || !tri || !out || fread(vd, 48, V, fi) != V || fread(tri, 36, T, fi) != T) { fprintf(stderr, "level_ao: short input\n"); return 2; }
    fclose(fi);

    for (i = 0; i < V; i++) {
        const float *pos = vd + i * 12, *n = pos + 3, *mid = pos + 6, *base = pos + 9;
        float s[3], d_in[3], ln, lamp[3] = { 0.0f, 0.0f, 0.0f }, o[3];

        for (k = 0; k < 3; k++) d_in[k] = mid[k] - pos[k];
        ln = shz_sqrtf(dot3(d_in, d_in));
        s[0] = pos[0]; s[1] = pos[1]; s[2] = pos[2];
        if (ln > 1e-6f) { const float step = ln * 0.5f < INSET ? ln * 0.5f : INSET; for (k = 0; k < 3; k++) s[k] += d_in[k] / ln * step; }
        for (k = 0; k < 3; k++) o[k] = s[k] + n[k] * PUSH;
        for (j = 0; j < (uint32_t)nl; j++) {
            const lamp_t *l = &lamps[j];
            float d[3], dist, dl[3], ndl, fall, reach;

            for (k = 0; k < 3; k++) d[k] = l->p[k] - o[k];
            dist = shz_sqrtf(dot3(d, d));
            if (dist >= l->range || dist < 1e-6f) continue;
            for (k = 0; k < 3; k++) dl[k] = d[k] / dist;
            ndl = dot3(n, dl);
            if (ndl <= 0.0f) continue;
            reach = dist - 0.02f;
            if (blocked_by(o, dl, reach, tri, T)) {
                continue;
            }
            fall = 1.0f - dist / l->range;
            const float share = n[2] < CEIL_NZ ? l->ceil : 1.0f;
            for (k = 0; k < 3; k++) lamp[k] += l->c[k] * ndl * fall * fall * share;
        }
        if (sky[0] > 0.0f || sky[1] > 0.0f || sky[2] > 0.0f) {
            const float share = open_sky(o, n, tri, T);

            for (k = 0; k < 3; k++) {
                lamp[k] += sky[k] * share;
            }
            sky_lit += share > 0.0f;
        }
        for (k = 0; k < 3; k++) {
            const float a = base[k] * gain * amb[k], lh = base[k] * gain * 0.5f * lamp[k];

            a_max = a > a_max ? a : a_max; l_max = lh > l_max ? lh : l_max;
            out[i * 6 + k] = to_byte(a, &clipped);
            out[i * 6 + 3 + k] = to_byte(lh, &clipped);
        }
    }
    fo = fopen(argv[3], "wb");
    if (!fo || fwrite(out, 6, V, fo) != V) { fprintf(stderr, "level_ao: cannot write %s\n", argv[3]); return 2; }
    fclose(fo);
    printf("vertices %u triangles %u lamps %d A_max %.1f Lh_max %.1f clipped_channels %u", V, T, nl,
           (double)a_max, (double)l_max, clipped);
    printf(" sky_lit %u\n", sky_lit);
    return 0;
}
