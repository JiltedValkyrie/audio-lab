/* First-person view of the baked level: room cull, back-face cull, near-plane clip, projection to 640x480. Pure math, no PVR (builds on a PC on SH4ZAM's portable C path).
 * Output is a list of convex strips (vertex order already zig-zag, vertex colour, texture coordinates, one texture id a strip: LV_TEX_*) that game_render.c copies into the PVR opaque list, one header a texture.
 * Cost: RAM 38.4 KB (vertex buffer 1536 x 24 B = 36,864 B + strip lengths 1,024 B + strip textures 512 B); ELF code about 1.5 KB; per frame about 0.4 ms for the hall in view (ESTIMATE, FTRV per vertex). */
#ifndef GAME_VIEW_H
#define GAME_VIEW_H
#include <stdint.h>
#include "game_move.h"

#define GV_MAX_VERTS  1536     /* worst view of the whole level 1,206 vertices (host sweep, 136,224 poses), x 1.25 rounded up to 256 */
#define GV_MAX_STRIPS 512
#define GV_NEAR       0.15f
#define GV_TANX       0.80f       /* side planes, slightly wider than the 75 degree view (tan 37.5 = 0.77, 320/417) */
#define GV_TANY       0.60f       /* 240/417 = 0.575 */
#define GV_FOCAL      417.0f      /* pixels: 75 degrees horizontal on 640 px */

typedef struct { float x, y, z; uint32_t argb; float u, v; } gv_vert_t;    /* x,y screen pixels, z = 1/depth (PVR depth), u,v in repeats (0 when untextured), 24 B */
/* The muzzle light of a shot: a point light, reach per room (no ray): the muzzle's room whole, rooms through an open edge x GV_LIGHT_NEAR. k = peak x decay (0 = off). */
#define GV_LIGHT_NEAR 0.4f
#define GV_LIGHT_R    8.0f                 /* metres */
#define GV_LIGHT_R_C  1.00f                /* colour: warm, a powder flash */
#define GV_LIGHT_G_C  0.72f
#define GV_LIGHT_B_C  0.38f
typedef struct { float x, y, z, k; int room; } gv_light_t;
#define GV_LIGHT_PEAK 1.6f                 /* k at the shot (game_gun.h GG_LAMP_PEAK is this) */

/* Normal map cells (game_nmap.h): the tile_wall faces of the muzzle's room within GV_LIGHT_R of the muzzle, while the light is on and the maps are in video memory.
 * A cell is NOT also in the strips: game_render.c draws it as a flat level (opaque), the grey passes, then the wall tile. Vertices are the face's, in order round the edge
 * (24 B each, the layout of sh4der_normalmap_vert_t: x, y, z = 1/depth, u, v, argb = the lit picture colour). */
#define GV_NM_CELLS  45                    /* worst 36 lit cells over the whole level at 8 m (host sweep, 4,416 muzzle poses), x 1.25 */
#define GV_NM_VERTS  6
#define GV_NM_PASSES 2
typedef struct { float x, y, z, u, v; uint32_t argb; } gv_cvert_t;
typedef struct { gv_cvert_t v[GV_NM_VERTS]; float sv[GV_NM_VERTS]; uint8_t n, np, map[GV_NM_PASSES]; float w[GV_NM_PASSES]; float k; } gv_cell_t;   /* sv: strength at each vertex; 184 B (6 x 24 + 6 x 4 + 4 + 2 x 4 + 4), 45 cells = 8,280 B */

typedef struct {
    gv_vert_t v[GV_MAX_VERTS]; uint16_t strip_len[GV_MAX_STRIPS]; uint8_t strip_tex[GV_MAX_STRIPS];
    gv_cell_t cell[GV_NM_CELLS]; int ncell, cells_dropped;
    int nv, ns;
    int faces_in, faces_back, faces_clip, faces_side, rooms_drawn, dropped;     /* stats of the last build */
} gv_frame_t;

void gv_build(gv_frame_t *f, const gm_state_t *s, const gv_light_t *light);   /* light may be NULL */
#endif
