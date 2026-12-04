/* Level tables baked by tools/level_bake.py from the Blender export (src/level_data.c, generated). All const, read-only, metres, z up. */
#ifndef LEVEL_DATA_H
#define LEVEL_DATA_H
#include <stdint.h>

typedef struct { const char *id; float bmin[3], bmax[3]; float plan[4]; /* x0,y0,x1,y1 */
                 int v0, vn, f0, fn, s0, sn; } lv_room_t;      /* vertex/face/segment ranges */
enum { LV_TAG_CONCRETE, LV_TAG_PLASTER, LV_TAG_WOOD, LV_TAG_CARPET, LV_TAG_TILE, LV_TAG_METAL };   /* surface tag for the mailbox */
typedef struct { float x0, y0, x1, y1; int tag; } lv_seg_t;     /* collision wall (starts below head height) */
typedef struct { float x, y; int room, tag; } lv_floor_t;       /* floor face centre */
typedef struct { int a, b; float x0, y0, x1, y1, h; int portal; int open; } lv_edge_t;   /* opening: floor span (x0,y0)-(x1,y1), height h */
typedef struct { float x, y, z; uint32_t argb; int16_t u, v; } lv_vert_t;    /* 20 B; u, v: texture coordinates 8.8 fixed (256 = one repeat of the face's tile) */
enum { LV_TEX_NONE, LV_TEX_WALL, LV_TEX_FLOOR, LV_TEX_TILE };
typedef struct { int16_t v; uint8_t n, tex; float nx, ny, nz, d; } lv_face_t; /* v is relative to the room's first vertex; 3 or 4 vertices (n), tex = LV_TEX_*, d = plane constant; 20 B */

extern const int lv_floor_count, lv_room_count, lv_seg_count, lv_edge_count, lv_vert_count, lv_face_count;
extern const lv_room_t lv_room[];
extern const uint8_t lv_room_order[];
extern const lv_seg_t lv_seg[];
extern const lv_floor_t lv_floor[];
extern const lv_edge_t lv_edge[];
extern const lv_vert_t lv_vert[];
extern const lv_face_t lv_face[];
#endif
