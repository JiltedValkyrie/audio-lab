/* Level tables baked by tools/level_bake.py from the Blender export (src/level_data.c, generated). All const, read-only, metres, z up. */
#ifndef LEVEL_DATA_H
#define LEVEL_DATA_H
#include <stdint.h>

typedef struct { const char *id; float bmin[3], bmax[3]; float plan[4]; /* x0,y0,x1,y1 */
                 int v0, vn, f0, fn, s0, sn; } lv_room_t;      /* vertex/face/segment ranges */
/* surface tag for the mailbox: tools/level_bake.py TAGS order (level_bake.py checks it) */
enum {
    LV_TAG_CONCRETE,
    LV_TAG_PLASTER,
    LV_TAG_WOOD,
    LV_TAG_CARPET,
    LV_TAG_TILE,
    LV_TAG_METAL,
    LV_TAG_WATER
};
typedef struct { float x0, y0, x1, y1; int tag; } lv_seg_t;     /* collision wall (starts below head height) */
typedef struct { float x, y; int room, tag; } lv_floor_t;       /* floor face centre */
typedef struct { int a, b; float x0, y0, x1, y1, h; int portal; int open; } lv_edge_t;   /* opening: floor span (x0,y0)-(x1,y1), height h */
typedef struct { float x, y, z; int16_t u, v; } lv_vert_t;    /* 16 B; u, v: texture coordinates 8.8 fixed (256 = one repeat of the face's tile) */
typedef struct { uint8_t a[3], l[3]; } lv_vlit_t;              /* a vertex's light parts 0..255: a = ambient (darkened by the occlusion), l = half the lamp light */
typedef struct { float lo[3], hi[3]; } lv_box_t;               /* an occluder box for the start-up occlusion bake, metres */
/* A cut point of a panel wall, or a puddle patch vertex: vertex v takes the colour the face under
 * it drew there, the blend of corner vertices c[0..2] with weights w[0..2] (sum 255). */
typedef struct {
    uint16_t v;
    uint16_t c[3];
    uint8_t w[3];
} lv_blend_t;
/* The wet floor of a puddle at depth 1: its colour x scale, then share of the way to tint
 * (0..255). A puddle of depth d darkens by d times as much. */
typedef struct {
    float scale;
    float share;
    uint8_t tint[3];
} lv_wet_t;
/* The puddles' reflection layer (game_mirror.c): the patch's lift over the floor (metres), the
 * gain on the Fresnel share, the grey tint 0..255, the largest alpha 0..1, the smear down the
 * puddle, the ripple strips' depth (metres) and their step aside (texels), and the share of the
 * alpha kept at the outline. */
typedef struct {
    float lift;
    float gain;
    int tint;
    float alpha_max;
    float smear;
    float ripple_m;
    int ripple_texels;
    float rim;
} lv_layer_t;
/* A puddle patch vertex: vertex v of puddle p, wet by strength 0..255 (255 full, less toward the
 * rim). */
typedef struct {
    uint16_t v;
    uint8_t p;
    uint8_t strength;
} lv_wet_vert_t;
/* A vertex that follows the flicker lamp: vertex v and the lamp's share of its Lh (0 for a blend
 * point, which follows its corners). */
typedef struct {
    uint16_t v;
    uint8_t d[3];
} lv_flick_t;
/* A vertex of the flicker lamp's fixture: vertex v, colour rgb; lamp 1: the diffuser, drawn
 * rgb x the lamp level; lamp 0: the housing, rgb added to the ceiling colour there. */
typedef struct {
    uint16_t v;
    uint8_t rgb[3];
    uint8_t lamp;
} lv_fixture_t;
#define LV_PUDDLE_MAX 16
/* A puddle on the floor of room room: n outline corners (x, y metres), anticlockwise from above,
 * star-shaped about centre c (a fan from c fills it), depth scales its wet tone. */
typedef struct {
    int room;
    int n;
    float c[2];
    float depth;
    float xy[LV_PUDDLE_MAX][2];
} lv_puddle_t;
typedef struct { int on, rays; float reach; int look; } lv_ao_t;   /* occlusion: on (0 = flat tones), rays a point, reach metres, look (SH4DER_AOLOOK_*) */
/* texture id: tools/level_tex.py TILES order + 1 (level_bake.py checks it); 0 untextured */
enum {
    LV_TEX_NONE,
    LV_TEX_WALL,
    LV_TEX_FLOOR,
    LV_TEX_TILE,
    LV_TEX_WALL_BASE,
    LV_TEX_WALL_STREAK,
    LV_TEX_WALL_REPAIR,
    LV_TEX_WALL_REPAIR_B,
    LV_TEX_FLOOR_LANE,
    LV_TEX_COUNT
};
typedef struct { int16_t v; uint8_t n, tex; float nx, ny, nz, d; } lv_face_t; /* v is relative to the room's first vertex; 3 or 4 vertices (n), tex = LV_TEX_*, d = plane constant; 20 B */

extern const int lv_floor_count, lv_room_count, lv_seg_count, lv_edge_count, lv_vert_count, lv_face_count;
extern const lv_room_t lv_room[];
extern const uint8_t lv_room_order[];
extern const lv_seg_t lv_seg[];
extern const lv_floor_t lv_floor[];
extern const lv_edge_t lv_edge[];
extern const lv_vert_t lv_vert[];
extern const lv_face_t lv_face[];
extern const lv_vlit_t lv_vlit[];
extern uint32_t lv_col[];                                      /* RAM: vertex colours 0xAARRGGBB, written once by gao_bake (game_ao.c) */
extern const int lv_blend_count;
extern const lv_blend_t lv_blend[];                            /* sorted by v */
extern const lv_wet_t lv_wet;
extern const lv_layer_t lv_layer;
extern const int lv_wet_count;
extern const lv_wet_vert_t lv_wet_vert[];
extern const int lv_puddle_count;
extern const lv_puddle_t lv_puddle[];
extern const int lv_flick_count;
extern const lv_flick_t lv_flick[];                            /* sorted by v */
extern uint8_t lv_flick_d[][3];                                /* RAM: colour step on to off */
extern const int lv_fixture_count;
extern const lv_fixture_t lv_fixture[];
extern const int lv_box_count;
extern const lv_box_t lv_box[];
extern const lv_ao_t lv_ao;
extern const int lv_height_count;                              /* heights in HEIGHT.BIN (tools/level_tex.py HEIGHTS) */
extern const int8_t lv_tex_height[LV_TEX_COUNT];               /* a texture id's height in HEIGHT.BIN, -1 = no relief */
#endif
