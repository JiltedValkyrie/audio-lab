/* game_ao: the level's ambient occlusion, baked once at start, and the vertex colours from it.
 * Each level vertex casts rays (sh4der_aobake.h, pinned SH4DER-PVR) at the occluder boxes of
 * level_data.c from a point 5 cm in from the vertex toward its face middle; only the boxes within
 * reach of that point are tested. The open share a (0 closed .. 1 open) mixes the two light parts:
 *     colour = A x look(a) + Lh x (1 + a)
 * with look the curve of sh4der_aolook.h picked by lv_ao.look. The colours go to lv_col (RAM).
 * Builds on the console and on a PC (SH4ZAM's portable C path) from the same code.
 *
 * Use: call gao_bake once after the level tables are in place and before the first gv_build;
 *      the stats say how many box tests it made.
 */
#ifndef GAME_AO_H
#define GAME_AO_H
#include <stdint.h>
#include "level_data.h"

#define GAO_INSET    0.05f      /* metres from the vertex toward its face middle: sample point */
#define GAO_DEEP     0.3f       /* share of the way to the face middle of the second try, for a
                                   point that comes out closed (it started inside a box) */
#define GAO_NEAR_MAX 256        /* boxes a sample point may test; more are left out and counted */

typedef struct {
    unsigned verts;             /* vertices baked */
    unsigned boxes;             /* occluder boxes in the level */
    unsigned long tests;        /* ray x box tests made */
    unsigned overflow;          /* sample points with more than GAO_NEAR_MAX boxes in reach */
    unsigned near_max;          /* most boxes one sample point had in reach */
    unsigned deep;              /* vertices baked a second time from deeper in their face */
} gao_stats_t;

/* Bake the occlusion of every level vertex and write lv_col. st (may be NULL) gets the counts;
 * bytes (may be NULL, lv_vert_count entries) gets each vertex's byte, 255 open .. 0 closed.
 * With lv_ao.on 0 the colours are the plain tones (A), no ray is cast and every byte is 255. */
void gao_bake(gao_stats_t *st, uint8_t *bytes);

/* Writes every colour of lv_col again from the bytes gao_bake gave (NULL: all open), no ray
 * cast: the Lh of each vertex of less (n entries, sorted by vertex) less its share d, then the
 * cut points and the wet floor as gao_bake does. less NULL gives gao_bake's colours again. */
void gao_recolour(const uint8_t *bytes, const lv_flick_t *less, int n);

#endif
