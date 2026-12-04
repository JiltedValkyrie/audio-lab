/* Muzzle-flash relief on lit faces: SH4DER-PVR's highlight-power-2 normal map (sh4der_normalmap.h)
 * with grey maps of N.x N.z and N.y N.z made from each height tile of HEIGHT.BIN.
 * Pure maths, no PVR: the maps, their palettes and each point's map weights are made here;
 * game_view.c turns a lit face with a height into a cell (flat level, grey maps added, then its
 * tile with DESTCOLOR), and game_render.c uploads and draws them. A flat texel keeps the picture;
 * a slope facing the half vector of the eye and the muzzle goes up to twice it. Each height
 * stores the + copy of each map; the - copy is the same map through an inverted palette bank.
 * Weights are taken per corner, so faces that share an edge agree along it.
 * Method, axes and numbers: wiki/modules/game-nmap.md.
 * Use: gn_make_maps per height and gn_palette_grey per bank at load, gn_set_ready when the maps
 * are in video memory, then gn_point_weights for each cell corner (game_view.c). */
#ifndef GAME_NMAP_H
#define GAME_NMAP_H
#include <stdint.h>

#define GN_SIDE      64
#define GN_HEIGHTS   6         /* heights in HEIGHT.BIN, tools/level_tex.py HEIGHTS */
#define GN_GAIN      4.5f      /* highlight gain on SH4DER_NORMALMAP_STRENGTH (a look value) */
#define GN_CAP       0.85f     /* most a highlight adds over the lit picture, a share of it */
#define GN_SOFT_DARK 0.5f      /* the soft banks keep this share of a slope's darkening */
#ifndef GN_FLOOR_FULL
#define GN_FLOOR_FULL 0        /* 1: the floor lane at the wall's gain, its dark side to black */
#endif

/* the four weighted maps: an axis's + and - copy */
enum { GN_XZP, GN_XZN, GN_YZP, GN_YZN, GN_MAPS };
/* the two stored maps a height: GN_XZP and GN_YZP; map m reads stored map m / 2 */
enum { GN_XZ, GN_YZ, GN_TEXS };
/* palette banks of 256: + and - copy, plain and soft-dark; bank = soft x 2 + (m & 1) */
enum { GN_BANK_PLUS, GN_BANK_MINUS, GN_BANK_SOFT_PLUS, GN_BANK_SOFT_MINUS, GN_BANKS };

/* The largest |Nx Nz| and |Ny Nz| of the map: the products are stored divided by it. */
typedef struct {
    float m_xz;
    float m_yz;
} gn_scale_t;

/* A height's look dials: relief depth in texels, gain on GN_GAIN, soft 1 = soft-dark banks,
 * white: the brightest a corner's highlight may make the lit tile, a share of full white (0: no
 * hold but GN_CAP). */
typedef struct {
    float relief;
    float gain;
    int soft;
    float white;
} gn_dial_t;

extern const gn_dial_t gn_dial[GN_HEIGHTS];

/* The two stored grey maps (twiddled, GN_SIDE x GN_SIDE bytes each) from an 8-bit height map
 * (GN_SIDE x GN_SIDE, row 0 = v 0, the bottom of the panel: the same rows as the picture).
 * relief: the height's depth in texels. Returns 1 on success, 0 when it cannot allocate. */
int gn_make_maps(const uint8_t *height, float relief, uint8_t grey[GN_TEXS][GN_SIDE * GN_SIDE],
                 gn_scale_t *sc);

/* The 256 greys (0..255) of palette bank GN_BANK_* into out. */
void gn_palette_grey(int bank, uint8_t out[256]);

/* The weights of the four maps at one point of a lit face, at full strength.
 * sc: the height's scale; gain: its dial; pt, eye, light: world points; t, b: world directions
 * of the face's +u and +v (unit axes); nrm: the face normal, toward the viewer.
 * w[GN_*]: 0 or more; of an axis's + and - copy at most one is above 0. */
void gn_point_weights(const gn_scale_t *sc, float gain, const float pt[3], const float eye[3],
                      const float light[3], const float t[3], const float b[3],
                      const float nrm[3], float w[GN_MAPS]);

/* 1 once the maps are in video memory (game_render.c): only then game_view.c makes cells. */
int gn_ready(void);

/* Marks the maps uploaded (ready 1) or gone (0) and keeps the GN_HEIGHTS scales of sc. */
void gn_set_ready(int ready, const gn_scale_t sc[GN_HEIGHTS]);

/* The scale of height h's uploaded maps. */
const gn_scale_t *gn_scale(int h);
#endif
