/* Host tool: per-vertex light of the baked level (replaced the numpy bake, level_light.py, in git history 78e3de4). Called by tools/level_bake.py.
 * AO: tools/ao_bake_core.h of the pinned sh4der-pvr tree (aob_init, aob_at). Shadow ray: include/sh4der_raytri.h of the same tree.
 * Ours: the file I/O, the sample point 5 cm from the vertex toward its face middle (a vertex sits in a corner, a neighbouring wall lies in
 * the plane the rays start from), the lamp Lambert and falloff, the config.
 *
 * Build: gcc -O2 -Ithird_party/sh4zam/include -I<pinned>/include -I<pinned>/tools tools/level_ao.c -o level_ao -lm   (tools/level_bake.py builds and runs it;
 *        SH4ZAM's software back end serves the pinned header's FSRRA call on the host; a MinGW gcc needs its own folder first on PATH)
 * Run:   level_ao in.bin cfg out.bin
 *   in.bin   u32 V, u32 T, V x 12 floats (pos, normal, face middle, base colour 0..255), T x 9 floats (triangle)
 *   out.bin  V x 3 bytes; stats line on stdout.
 * Config (same file as the python bake): ambient R G B, gain G, ao_rays N, ao_reach M, ao_strength S, lamp X Y Z R G B RANGE [name].
 * The pinned core fixes rays (64) and reach (2.5 m): another value in the config is refused, not ignored. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "sh4der_raytri.h"
#include "ao_bake_core.h"

#define MAX_LAMPS 64

typedef struct { float p[3], c[3], range; } lamp_t;

static int read_cfg(const char *path, float amb[3], float *gain, float *strength, lamp_t *lamps, int *nl) {
    FILE *f = fopen(path, "r");
    char line[512];

    if (!f) return 0;
    amb[0] = 0.25f; amb[1] = 0.25f; amb[2] = 0.27f; *gain = 1.0f; *strength = 1.0f; *nl = 0;
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#'), key[64];
        int off = 0;

        if (h) *h = 0;
        if (sscanf(line, "%63s%n", key, &off) < 1) continue;
        if (!strcmp(key, "ambient")) sscanf(line + off, "%f %f %f", &amb[0], &amb[1], &amb[2]);
        else if (!strcmp(key, "gain")) sscanf(line + off, "%f", gain);
        else if (!strcmp(key, "ao_strength")) sscanf(line + off, "%f", strength);
        else if (!strcmp(key, "ao_rays")) { int n = 0; sscanf(line + off, "%d", &n); if (n != AOB_RAYS) { fprintf(stderr, "level_ao: ao_rays %d, the pinned core is %d\n", n, AOB_RAYS); return 0; } }
        else if (!strcmp(key, "ao_reach")) { float r = 0; sscanf(line + off, "%f", &r); if (fabsf(r - AOB_R) > 1e-6f) { fprintf(stderr, "level_ao: ao_reach %g, the pinned core is %g\n", (double)r, (double)AOB_R); return 0; } }
        else if (!strcmp(key, "lamp")) {
            lamp_t *l = &lamps[*nl];

            if (*nl >= MAX_LAMPS || sscanf(line + off, "%f %f %f %f %f %f %f", &l->p[0], &l->p[1], &l->p[2], &l->c[0], &l->c[1], &l->c[2], &l->range) != 7) { fprintf(stderr, "level_ao: bad lamp line\n"); return 0; }
            ++*nl;
        } else { fprintf(stderr, "level_ao: unknown key %s\n", key); return 0; }
    }
    fclose(f);
    return 1;
}

int main(int argc, char **argv) {
    FILE *fi, *fo;
    uint32_t V, T, i, k, j;
    float *vd, (*tri)[3][3], amb[3], gain, strength, ao_min = 1e30f; unsigned clipped = 0;
    double ao_sum = 0.0;
    lamp_t lamps[MAX_LAMPS];
    int nl;
    uint8_t *out;
    aob_t b;

    if (argc != 4) { fprintf(stderr, "usage: level_ao in.bin cfg out.bin\n"); return 2; }
    if (!read_cfg(argv[2], amb, &gain, &strength, lamps, &nl)) return 2;
    fi = fopen(argv[1], "rb");
    if (!fi || fread(&V, 4, 1, fi) != 1 || fread(&T, 4, 1, fi) != 1) { fprintf(stderr, "level_ao: cannot read %s\n", argv[1]); return 2; }
    vd = (float *)malloc((size_t)V * 12 * sizeof(float));
    tri = (float (*)[3][3])malloc((size_t)(T ? T : 1) * sizeof tri[0]);
    out = (uint8_t *)malloc((size_t)V * 3);
    if (!vd || !tri || !out || fread(vd, 48, V, fi) != V || fread(tri, 36, T, fi) != T) { fprintf(stderr, "level_ao: short input\n"); return 2; }
    fclose(fi);
    if (!aob_init(&b, (const float (*)[3][3])tri, NULL, T)) { fprintf(stderr, "level_ao: no memory\n"); return 2; }

    for (i = 0; i < V; i++) {
        const float *pos = vd + i * 12, *n = pos + 3, *mid = pos + 6, *base = pos + 9;
        float s[3], d_in[3], ln, ao, light[3], o[3];
        int inside;

        for (k = 0; k < 3; k++) d_in[k] = mid[k] - pos[k];
        ln = sqrtf(aob_dot_(d_in, d_in));
        s[0] = pos[0]; s[1] = pos[1]; s[2] = pos[2];
        if (ln > 1e-6f) { const float step = ln * 0.5f < 0.05f ? ln * 0.5f : 0.05f; for (k = 0; k < 3; k++) s[k] += d_in[k] / ln * step; }
        ao = aob_at(&b, s, n, &inside);                       /* the core starts the rays AOB_PUSH off s along n */
        if (ao < 0.0f) ao = 0.0f;
        ao_sum += ao; if (ao < ao_min) ao_min = ao;
        for (k = 0; k < 3; k++) { light[k] = amb[k] * powf(ao, strength); o[k] = s[k] + n[k] * AOB_PUSH; }
        for (j = 0; j < (uint32_t)nl; j++) {
            const lamp_t *l = &lamps[j];
            float d[3], dist, dl[3], ndl, fall, reach;
            uint32_t t, blocked = 0, recips = 0;

            for (k = 0; k < 3; k++) d[k] = l->p[k] - o[k];
            dist = sqrtf(aob_dot_(d, d));
            if (dist >= l->range || dist < 1e-6f) continue;
            for (k = 0; k < 3; k++) dl[k] = d[k] / dist;
            ndl = aob_dot_(n, dl);
            if (ndl <= 0.0f) continue;
            reach = dist - 0.02f;
            for (t = 0; t < T && !blocked; t++) {
                const float e1[3] = { tri[t][1][0] - tri[t][0][0], tri[t][1][1] - tri[t][0][1], tri[t][1][2] - tri[t][0][2] };
                const float e2[3] = { tri[t][2][0] - tri[t][0][0], tri[t][2][1] - tri[t][0][1], tri[t][2][2] - tri[t][0][2] };
                sh4der_raytri_num_t rn;

                if (!sh4der_raytri_num(o, dl, tri[t][0], e1, e2, &rn)) continue;
                blocked = sh4der_raytri_t(&rn, reach, &recips) >= 0.0f;
            }
            if (blocked) continue;
            fall = 1.0f - dist / l->range;
            for (k = 0; k < 3; k++) light[k] += l->c[k] * ndl * fall * fall * (0.5f + 0.5f * ao);
        }
        for (k = 0; k < 3; k++) {
            float c = base[k] * gain * light[k];
            if (c > 255.0f) clipped++;
            out[i * 3 + k] = (uint8_t)(c < 0.0f ? 0.0f : c > 255.0f ? 255.0f : floorf(c + 0.5f));
        }
    }
    fo = fopen(argv[3], "wb");
    if (!fo || fwrite(out, 3, V, fo) != V) { fprintf(stderr, "level_ao: cannot write %s\n", argv[3]); return 2; }
    fclose(fo);
    printf("ao_min %.4f ao_mean %.4f vertices %u triangles %u lamps %d clipped_channels %u\n", (double)ao_min, ao_sum / V, V, T, nl, clipped);
    aob_free(&b);
    return 0;
}
