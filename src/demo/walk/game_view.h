/* First-person view of the baked level: room cull, back-face cull, near-plane clip, projection to 640x480. Pure math, no PVR (-DGM_HOST builds on a PC).
 * Output is a list of convex strips (vertex order already zig-zag, vertex colour, texture coordinates, one texture id a strip: LV_TEX_*) that game_render.c copies into the PVR opaque list, one header a texture.
 * Cost: RAM 50.7 KB (vertex buffer 2048 x 24 B = 49,152 B + strip lengths 1,024 B + strip textures 512 B); ELF code about 1.5 KB; per frame about 0.4 ms for the hall in view (ESTIMATE, FTRV per vertex). */
#ifndef GAME_VIEW_H
#define GAME_VIEW_H
#include <stdint.h>
#include "game_move.h"

#define GV_MAX_VERTS  2048
#define GV_MAX_STRIPS 512
#define GV_NEAR       0.15f
#define GV_TANX       0.80f       /* side planes, slightly wider than the 75 degree view (tan 37.5 = 0.77, 320/417) */
#define GV_TANY       0.60f       /* 240/417 = 0.575 */
#define GV_FOCAL      417.0f      /* pixels: 75 degrees horizontal on 640 px */

typedef struct { float x, y, z; uint32_t argb; float u, v; } gv_vert_t;    /* x,y screen pixels, z = 1/depth (PVR depth), u,v in repeats (0 when untextured), 24 B */
typedef struct {
    gv_vert_t v[GV_MAX_VERTS]; uint16_t strip_len[GV_MAX_STRIPS]; uint8_t strip_tex[GV_MAX_STRIPS];
    int nv, ns;
    int faces_in, faces_back, faces_clip, faces_side, rooms_drawn, dropped;     /* stats of the last build */
} gv_frame_t;

void gv_build(gv_frame_t *f, const gm_state_t *s);
#endif
