/* Muzzle-flash relief on the walls: SH4DER-PVR's highlight-power-2 normal map (sh4der_normalmap.h)
 * with grey maps of N.x N.z and N.y N.z made from the wall's height tile (HEIGHT.BIN).
 * Pure maths, no PVR: the maps and each point's map weights are made here; game_view.c turns a lit
 * wall face into a cell (flat level, grey maps added, then the wall tile with DESTCOLOR), and
 * game_render.c uploads and draws them. A flat texel keeps the picture; a slope facing the half
 * vector of the eye and the muzzle goes up to twice it. Weights are taken per corner, so faces
 * that share an edge agree along it. Method, axes and numbers: wiki/modules/game-nmap.md.
 * Use: gn_make_maps once at load, gn_set_ready when the maps are in video memory, then
 * gn_point_weights for each cell corner (game_view.c). */
#ifndef GAME_NMAP_H
#define GAME_NMAP_H
#include <stdint.h>

#define GN_SIDE   64
#define GN_RELIEF 3.0f          /* depth of the full height range in texels (a look value) */
#define GN_GAIN   4.5f         /* highlight gain on SH4DER_NORMALMAP_STRENGTH (a look value) */
#define GN_CAP    0.85f         /* most a highlight adds over the lit picture, a share of it */
enum { GN_XZP, GN_XZN, GN_YZP, GN_YZN, GN_MAPS };

/* The largest |Nx Nz| and |Ny Nz| of the map: the products are stored divided by it. */
typedef struct {
    float m_xz;
    float m_yz;
} gn_scale_t;

/* The four grey maps (twiddled, GN_SIDE x GN_SIDE bytes each) from an 8-bit height map
 * (GN_SIDE x GN_SIDE, row 0 = v 0, the bottom of the panel: the same rows as the picture).
 * Returns 1 on success, 0 when it cannot allocate. */
int gn_make_maps(const uint8_t *height, uint8_t grey[GN_MAPS][GN_SIDE * GN_SIDE], gn_scale_t *sc);

/* The weights of the four grey maps at one point of a wall face, at full strength.
 * pt, eye, light: world points; ax: the face's dominant normal axis (0 x, 1 y, 2 z: the argmax
 * of tools/level_bake.py face_tex, x before y before z on a tie); the texture frame is face_tex's
 * box projection (x: u = y, v = z; y: u = x, v = z; z: u = x, v = y); nrm: the face normal,
 * toward the viewer. w[GN_*]: 0 or more; of an axis's + and - copy at most one is above 0. */
void gn_point_weights(const gn_scale_t *sc, const float pt[3], const float eye[3],
                      const float light[3], int ax, const float nrm[3], float w[GN_MAPS]);

/* 1 once the maps are in video memory (game_render.c): only then game_view.c makes cells. */
int gn_ready(void);

/* Marks the maps uploaded (ready 1) or gone (0) and keeps their scale sc. */
void gn_set_ready(int ready, const gn_scale_t *sc);

/* The scale of the uploaded maps. */
const gn_scale_t *gn_scale(void);
#endif
