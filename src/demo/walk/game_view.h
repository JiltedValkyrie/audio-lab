/* game_view.h: first-person view of the baked level.
 *
 * Room cull, back-face cull, near-plane clip, projection to 640x480; pure maths, no PVR (builds
 * on a PC on SH4ZAM's portable C path). Output: convex strips (zig-zag order, vertex colour,
 * texture coordinates, one LV_TEX_* id a strip), the muzzle-lit normal map cells (game_nmap.h)
 * and the sky strips.
 *
 * Use: gv_sky_mesh once; gv_build once a frame with the player state, the muzzle light and the
 * sky flash (either NULL); game_render.c draws the frame.
 */
#ifndef GAME_VIEW_H
#define GAME_VIEW_H
#include <stdint.h>
#include "game_move.h"
#include "game_nmap.h"
#if GAME_WETWALL
#include "game_wetwall.h"
#endif

#define GV_MAX_VERTS  2048     /* cap for strip vertices a frame */
#define GV_MAX_STRIPS 512
#define GV_NEAR       0.15f       /* near plane, m */
#define GV_TANX       0.80f       /* side planes, a little wider than the view */
#define GV_TANY       0.60f
#define GV_FOCAL      417.0f      /* pixels: 75 degrees horizontal on 640 px */

/* A strip vertex. */
typedef struct {
    float x;                 /* screen pixels */
    float y;
    float z;                 /* 1 / depth (PVR depth) */
    uint32_t argb;
    float u;                 /* tile repeats, 0 when untextured */
    float v;
} gv_vert_t;
/* The muzzle light of a shot: a point light, reach per room (no ray): the muzzle's room whole,
 * rooms through an open edge x GV_LIGHT_NEAR. k = peak x decay (0 = off). */
#define GV_LIGHT_NEAR 0.4f
#define GV_LIGHT_R    8.0f                 /* metres */
#define GV_LIGHT_R_C  1.00f                /* colour: warm, a powder flash */
#define GV_LIGHT_G_C  0.72f
#define GV_LIGHT_B_C  0.38f
typedef struct {
    float x;                 /* muzzle, world m */
    float y;
    float z;
    float k;
    int room;
#if GAME_TORCH
    float torch;             /* the torch's near add at the eye (game_torch.h gt_near), 0 = off:
                                every vertex within GT_REACH_M of the eye gains
                                torch x (1 - d^2 / reach^2) of full colour, amber */
#endif
} gv_light_t;
#define GV_LIGHT_PEAK 1.6f                 /* k at the shot (game_gun.h GG_LAMP_PEAK is this) */

/* Normal map cells (game_nmap.h): the faces of the muzzle's room whose tile has a height, within
 * GV_LIGHT_R of the muzzle, while the light is on and the maps are in video memory. A cell is
 * NOT also in the strips. Vertices are the face's, in order round the edge, in the layout of
 * sh4der_normalmap_vert_t. */
#define GV_NM_CELLS  80                   /* cap for lit cells a frame */
#define GV_NM_VERTS  6
typedef struct {
    float x;                 /* screen pixels */
    float y;
    float z;                 /* 1 / depth */
    float u;
    float v;
    uint32_t argb;           /* the lit picture colour */
} gv_cvert_t;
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
typedef struct {
    float x;
    float y;
    float z;
    uint32_t argb;
} gv_sky_cv_t;
typedef struct {
    float x;
    float y;
    float z;
    float u;
    float v;
} gv_sky_tv_t;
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
    gv_vert_t v[GV_MAX_VERTS];
    uint16_t strip_len[GV_MAX_STRIPS];
    uint8_t strip_tex[GV_MAX_STRIPS];
    gv_vert_t sv[GV_SKY_VERTS];
    uint16_t sky_len[GV_SKY_STRIPS];
    uint8_t sky_kind[GV_SKY_STRIPS];
    int snv;
    int sns;
    int sky_dropped;
    gv_cell_t cell[GV_NM_CELLS];
    int ncell;
    int cells_dropped;
    int nv;
    int ns;
    int faces_in;            /* stats of the last build */
    int faces_back;
    int faces_clip;
    int faces_side;
    int rooms_drawn;
    int dropped;
#if GAME_WETWALL
    gv_vert_t wv[GWW_MAX_VERTS];      /* the wet walls' droplet strips, alpha in argb */
    uint16_t wet_len[GWW_MAX_STRIPS];
    int wnv;
    int wns;
    int wet_dropped;
#endif
#if GAME_TORCH
    float lum_sum;           /* torch on: baked luminance (0..1) summed over the level vertices */
    int lum_n;               /* within GT_SAMPLE_M of the eye and in front, and their count */
#endif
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
