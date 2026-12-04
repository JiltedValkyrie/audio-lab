/* Normal map on the walls, flash only: SH4DER-PVR's highlight-power-2 method (sh4der_normalmap.h, pinned) with two grey passes, N.x N.z and N.y N.z.
 * The picture is the wall tile; the relief is the height tile (tools/level_tiles.py height_wall, 64 x 64, staged as HEIGHT.BIN). The light is the muzzle flash.
 * Pure math, no PVR (builds on a PC on SH4ZAM's portable C path): the maps and the passes' weights are made here, game_render.c uploads and draws them.
 *
 * What it takes: a wall face (tile_wall) of the muzzle's room within GV_LIGHT_R of the muzzle becomes a cell: game_view.c draws it as a flat level in the opaque list (grey, kept
 * at half), then game_render.c adds the grey maps (translucent list, ONE x ONE, vertex colour = pass weight x the cell's strength) and last the wall tile with
 * DESTCOLOR x source colour: twice picture x level, so a flat texel stays the picture and a slope facing the half vector goes up to twice it.
 * The highlight is  S x (2 Hx Hz Nx Nz + 2 Hy Hz Ny Nz)  with H the half vector of the light and the eye: the squares and Nx Ny are left out (a groove's slope is
 * mostly in the cross terms with Nz); flat texels have Nx = Ny = 0 so the level stays exactly half.
 * Cost: VRAM 4 maps x 4,096 B = 16,384 B (8-bit twiddled, one grey palette bank, palette RAM not VRAM); RAM at load 8,192 + 12,288 B temporary (freed), 0 resident;
 * a cell costs 4 draws over the base (flat, up to 2 grey, picture) and CPU about 150 flops. */
#ifndef GAME_NMAP_H
#define GAME_NMAP_H
#include <stdint.h>

#define GN_SIDE   64
#define GN_RELIEF 3.0f          /* depth of the full height range in texels (a look value) */
#define GN_GAIN   1.5f          /* highlight gain on SH4DER_NORMALMAP_STRENGTH (a look value) */
#define GN_CAP    0.85f         /* most a highlight adds over the lit picture, a share of it */
#define GN_PASSES 2             /* grey passes a cell takes: one for N.x N.z, one for N.y N.z (the sign picks the + or - copy) */
enum { GN_XZP, GN_XZN, GN_YZP, GN_YZN, GN_MAPS };

typedef struct { float m_xz, m_yz; } gn_scale_t;                       /* the largest |Nx Nz| and |Ny Nz| of the map: the products are stored divided by it */
typedef struct { uint8_t np, map[GN_PASSES]; float w[GN_PASSES]; float k; } gn_pass_t;   /* the passes of one cell: map, weight at full strength; k: bias to take off the level */

/* The four grey maps (twiddled, GN_SIDE x GN_SIDE bytes each) from an 8-bit height map (GN_SIDE x GN_SIDE, row 0 = v 0, the bottom of the panel: the same rows as the picture). 1 on success, 0 when it cannot allocate. */
int gn_make_maps(const uint8_t *height, uint8_t grey[GN_MAPS][GN_SIDE * GN_SIDE], gn_scale_t *sc);

/* The passes of a wall cell. centre, eye, light: world points; ax: the face's dominant normal axis (0 x, 1 y, 2 z: the argmax of tools/level_bake.py face_tex, x before y before z on a tie); the texture frame is face_tex's box projection (x: u = y, v = z; y: u = x, v = z; z: u = x, v = y);
 * nrm: the face normal, toward the viewer. */
void gn_cell_passes(const gn_scale_t *sc, const float centre[3], const float eye[3], const float light[3], int ax, const float nrm[3], gn_pass_t *out);

int  gn_ready(void);                  /* 1 once the maps are in video memory (game_render.c): only then game_view.c makes cells */
void gn_set_ready(int ready, const gn_scale_t *sc);
const gn_scale_t *gn_scale(void);
#endif
