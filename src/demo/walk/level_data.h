/* level_data.h: the baked level tables of the walk demo.
 *
 * Declares the rooms, walls, openings, vertices, faces, lighting, puddles, flicker lamp and
 * occlusion tables that tools/level_bake.py writes into level_data.c from the Blender export.
 * Metres, z up; all const but lv_col and lv_flick_d. The bake reads the LV_TEX_* and LV_TAG_*
 * names in order and checks them against its lists.
 *
 * Use: read the tables; game_ao.c fills lv_col once at load.
 */
#ifndef LEVEL_DATA_H
#define LEVEL_DATA_H
#include <stdint.h>

typedef struct {
    const char *id;
    float bmin[3];
    float bmax[3];
    float plan[4];           /* x0,y0,x1,y1 */
    int v0;                  /* vertex range */
    int vn;
    int f0;                  /* face range */
    int fn;
    int s0;                  /* segment range */
    int sn;
} lv_room_t;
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
/* Collision wall (starts below head height). */
typedef struct {
    float x0;
    float y0;
    float x1;
    float y1;
    int tag;
} lv_seg_t;
/* Floor face centre. */
typedef struct {
    float x;
    float y;
    int room;
    int tag;
} lv_floor_t;
/* Opening between rooms a and b: floor span (x0,y0)-(x1,y1), height h. */
typedef struct {
    int a;
    int b;
    float x0;
    float y0;
    float x1;
    float y1;
    float h;
    int portal;
    int open;
} lv_edge_t;
/* Vertex; u, v: texture coordinates 8.8 fixed (256 = one repeat of the face's tile). */
typedef struct {
    float x;
    float y;
    float z;
    int16_t u;
    int16_t v;
} lv_vert_t;
/* A vertex's light parts 0..255. */
typedef struct {
    uint8_t a[3];            /* ambient, darkened by the occlusion */
    uint8_t l[3];            /* half the lamp light */
} lv_vlit_t;
/* An occluder box for the start-up occlusion bake, metres. */
typedef struct {
    float lo[3];
    float hi[3];
} lv_box_t;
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
 * puddle, the ripple strips' width along the flow (metres) and their step aside (texels), the
 * share of the alpha kept at the outline, the flow's unit heading on the plan (x, y) and its
 * speed (metres a second). */
typedef struct {
    float lift;
    float gain;
    int tint;
    float alpha_max;
    float smear;
    float ripple_m;
    int ripple_texels;
    float rim;
    float flow[2];
    float flow_mps;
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
/* Occlusion settings. */
typedef struct {
    int on;                  /* 0 = flat tones */
    int rays;                /* rays a point */
    float reach;             /* metres */
    int look;                /* SH4DER_AOLOOK_* */
} lv_ao_t;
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
/* Face: 3 or 4 vertices from v, plane (nx, ny, nz, d). */
typedef struct {
    int16_t v;               /* relative to the room's first vertex */
    uint8_t n;               /* 3 or 4 */
    uint8_t tex;             /* LV_TEX_* */
    float nx;
    float ny;
    float nz;
    float d;                 /* plane constant */
} lv_face_t;

extern const int lv_floor_count;
extern const int lv_room_count;
extern const int lv_seg_count;
extern const int lv_edge_count;
extern const int lv_vert_count;
extern const int lv_face_count;
extern const lv_room_t lv_room[];
extern const uint8_t lv_room_order[];
extern const lv_seg_t lv_seg[];
extern const lv_floor_t lv_floor[];
extern const lv_edge_t lv_edge[];
extern const lv_vert_t lv_vert[];
extern const lv_face_t lv_face[];
extern const lv_vlit_t lv_vlit[];
extern uint32_t lv_col[];                     /* RAM: vertex colours 0xAARRGGBB, set by gao_bake */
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
extern const int lv_height_count;                              /* heights in HEIGHT.BIN */
extern const int8_t lv_tex_height[LV_TEX_COUNT];               /* height in HEIGHT.BIN, -1 none */
#endif
