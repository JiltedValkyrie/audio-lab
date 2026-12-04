/* First-person view of the baked level: room cull, back-face cull, near-plane clip, projection
 * to 640x480. Pure maths, no PVR (builds on a PC on SH4ZAM's portable C path).
 * Output: convex strips (zig-zag order, vertex colour, texture coordinates, one LV_TEX_* id a
 * strip) and the muzzle-lit normal map cells (game_nmap.h).
 * Use: gv_build once a frame with the player state and the muzzle light (or NULL), then
 * game_render.c copies the strips into the PVR opaque list, one header a texture, and draws
 * the cells. Sizes and timing: wiki/modules/game-nmap.md. */
#ifndef GAME_VIEW_H
#define GAME_VIEW_H
#include <stdint.h>
#include "game_move.h"
#include "game_nmap.h"

#define GV_MAX_VERTS  2048     /* cap for strip vertices a frame */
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

/* Normal map cells (game_nmap.h): the faces of the muzzle's room whose tile has a height (lv_tex_height), within GV_LIGHT_R of the muzzle, while the light is on and the
 * maps are in video memory. A cell is NOT also in the strips: game_render.c draws it as a flat level (opaque), the grey passes, then its tile. Vertices are the face's, in order round the edge
 * (24 B each, the layout of sh4der_normalmap_vert_t: x, y, z = 1/depth, u, v, argb = the lit picture colour). */
#define GV_NM_CELLS  55                   /* cap for lit cells a frame */
#define GV_NM_VERTS  6
typedef struct { float x, y, z, u, v; uint32_t argb; } gv_cvert_t;
/* n corners; tex its LV_TEX_* tile, hgt that tile's height in HEIGHT.BIN; np grey passes:
 * map[p] the GN_* map, g[p][k] its vertex grey at corner k; flat[k] the flat level's grey */
typedef struct {
    gv_cvert_t v[GV_NM_VERTS];
    uint8_t n;
    uint8_t tex;
    uint8_t hgt;
    uint8_t np;
    uint8_t map[GN_MAPS];
    uint8_t flat[GV_NM_VERTS];
    uint8_t g[GN_MAPS][GV_NM_VERTS];
} gv_cell_t;

/* The night sky round the open-top room (tools/sky_pack.py, SKY.BIN): world-fixed quads in strip
 * order (bottom left, bottom right, top left, top right, seen from the yard) and star triangles,
 * metres in level axes. Flat quads and stars carry a colour, textured quads u v in tile repeats. */
typedef struct { float x, y, z; uint32_t argb; } gv_sky_cv_t;
typedef struct { float x, y, z, u, v; } gv_sky_tv_t;
typedef struct {
    int nflat;
    int ntex;
    int ntri;
    const gv_sky_cv_t *flat;       /* nflat x 4 */
    const gv_sky_tv_t *tex;        /* ntex x 4 */
    const gv_sky_cv_t *tri;        /* ntri x 3 */
} gv_sky_mesh_t;
#define GV_SKY_VERTS  256           /* cap for sky strip vertices a frame */
#define GV_SKY_STRIPS 64
#define GV_SKY_FLAT   0             /* sky strip kinds: vertex colour, or the window tile x white */
#define GV_SKY_TEX    1

typedef struct {
    gv_vert_t v[GV_MAX_VERTS]; uint16_t strip_len[GV_MAX_STRIPS]; uint8_t strip_tex[GV_MAX_STRIPS];
    gv_vert_t sv[GV_SKY_VERTS];
    uint16_t sky_len[GV_SKY_STRIPS];
    uint8_t sky_kind[GV_SKY_STRIPS];
    int snv;
    int sns;
    int sky_dropped;
    gv_cell_t cell[GV_NM_CELLS]; int ncell, cells_dropped;
    int nv, ns;
    int faces_in, faces_back, faces_clip, faces_side, rooms_drawn, dropped;     /* stats of the last build */
} gv_frame_t;

/* The sky flash of a lightning strike (game_storm.h): the open-top room whole, rooms through
 * its open edges x GV_SKY_NEAR; a cool white scale of the vertex colour, full on a floor,
 * GV_SKY_WALL of it on an upright face. */
typedef struct {
    int room;                      /* the open-top room, -1 = none */
    float k;                       /* level 0..1, 0 = off */
} gv_sky_t;
#define GV_SKY_R_C  0.94f           /* tint: a cool grey-white */
#define GV_SKY_G_C  0.96f
#define GV_SKY_B_C  1.00f
#ifndef GV_SKY_GAIN
#define GV_SKY_GAIN 0.6f            /* vertex colour x (1 + gain) on a floor at the peak */
#endif
#define GV_SKY_WALL 0.5f            /* share of the floor's lift on an upright face */
#define GV_SKY_NEAR 0.2f            /* share in a room through an open edge */
#define GV_SKY_CAP  217.0f          /* the flash lifts a channel to 0.85 x 255 at most */

/* Builds the view of player state s: strips and normal map cells into f. light: the muzzle
 * light, sky: the sky flash; either may be NULL. When the mesh is set and sky->room is in view,
 * also the sky strips (sv, sky_len, sky_kind) of that room's backdrop. */
void gv_build(gv_frame_t *f, const gm_state_t *s, const gv_light_t *light, const gv_sky_t *sky);

/* Sets the sky backdrop gv_build draws round the open-top room; m is kept, not copied (NULL = no
 * sky). No return. */
void gv_sky_mesh(const gv_sky_mesh_t *m);
#endif
