/* game_wetwall.h: the wet wall over the yard's flood (GAME_WETWALL).
 *
 * The walls a puddle's outline runs along turn wet: their vertex colours darken and cool at load
 * (more at the foot), then one translucent pass lays a small scrolling bead and run texture over
 * them, faded by its distance from the eye. Pins are the wet surface spec's Wet layer pins
 * (wetness, scroll, droplet scale, fade pair) in gww_pins.
 *
 * Use: game_ao.c calls gww_darken after every colour bake; gww_frame once a frame before
 * gv_build; game_view.c calls gww_face_of per face and gww_vert per droplet vertex;
 * game_render.c makes the texture with gww_make_texture and draws the pass.
 */
#ifndef GAME_WETWALL_H
#define GAME_WETWALL_H
#include <stdint.h>

#define GWW_TEX_SIDE   128                /* droplet texture: ARGB4444, square, twiddled */
#define GWW_TEX_BYTES  (GWW_TEX_SIDE * GWW_TEX_SIDE * 2)
#define GWW_MAX_FACES  32
#define GWW_MAX_VERTS  128                /* droplet vertices a frame */
#define GWW_MAX_STRIPS 32

/* The library's layer indices for the fade overrides. */
enum {
    GWW_LAYER_NORMAL,
    GWW_LAYER_REFLECT,
    GWW_LAYER_WET,
    GWW_LAYER_COUNT
};
#define GWW_LAYER_FADE_MAX 8

/* One fade override: the layer, its distance (m, 0: that layer never fades), its feather (m). */
typedef struct {
    int32_t layer;
    float distance;
    float feather;
} gww_layer_fade_t;

/* The Wet layer pins, by the spec's names. */
typedef struct {
    float wetness;                        /* Wetness 0..1: darkening and droplet weight */
    float scroll_x;                       /* Scroll X: the droplets' slide along the wall, m/s */
    float scroll_y;                       /* Scroll Y: their slide down the wall, m/s */
    float droplet_scale;                  /* Droplet Scale: one texture repeat, m */
    float fade_distance;                  /* Fade Distance, m (0: no fade) */
    float fade_range;                     /* Fade Range, m */
} gww_pins_t;

extern const gww_pins_t gww_pins;
extern const gww_layer_fade_t gww_fade_overrides[];
extern const int gww_fade_override_count;

/* A wet face: lv_face index, its first lv_vert index and corner count, its wall's unit normal
 * (into the room), the along-wall axis and the flood's span along it, m. */
typedef struct {
    int face;
    int v;
    int n;
    float nx;
    float ny;
    float ax;
    float ay;
    float lo;
    float hi;
} gww_face_t;

/* Finds the wet faces once (later calls return the same): the upright faces of a puddle's room
 * on a wall plane that holds an edge of the puddle's outline, whose run along that wall meets
 * the outline's span there widened by the taper. Returns the count; 0 when no puddle meets a
 * wall. */
int gww_init(void);

/* Face i of the wet faces (0 .. count - 1). */
const gww_face_t *gww_face(int i);

/* Index of lv_face fi among the wet faces, or -1. */
int gww_face_of(int fi);

/* How wet a point on wet face w is, 0..1: wetness x the span weight (1 inside the flood's span,
 * down to 0 over the taper past its ends). a: along the wall, m. */
float gww_weight(const gww_face_t *w, float a);

/* Colour c (0xAARRGGBB) of a vertex at height z (m) made wet by weight s (0..1, gww_weight):
 * darker and cooler, more toward the foot. Returns the new colour, alpha kept. */
uint32_t gww_wet_colour(uint32_t c, float z, float s);

/* Darkens and cools lv_col of every wet face's vertices by its weight, more toward the foot.
 * Call after each full colour bake (it does not stack on itself only because the bake rewrote
 * the colours first). No return. */
void gww_darken(void);

/* The frame's inputs: eye (world m, z up) and the time (ms). Makes the fade from the Wet layer's
 * pair and the scroll offsets. Returns the override entries ignored. */
int gww_frame(const float eye[3], uint32_t now_ms);

/* One droplet vertex of wet face w at world p (m) with lit colour rgb (0..255): writes its
 * texture place (u, v) and its colour (argb, alpha the weight x the fade). Uses the last
 * gww_frame. */
void gww_vert(const gww_face_t *w, const float p[3], const float rgb[3], float *u, float *v,
              uint32_t *argb);

/* The pair the layer uses: an override entry, else the shared pair. Returns the entries
 * ignored (past the max, unknown layer, a later duplicate, a distance below 0 or not a
 * number). A feather below 0 or not a number becomes 0, one above the distance the distance. */
int gww_layer_fade_pick(const gww_layer_fade_t *ov, int count, int layer, float shared_d,
                        float shared_f, float *d, float *f);

/* Writes the droplet texture: side x side ARGB4444 texels, twiddled (side a power of 2,
 * 8 .. GWW_TEX_SIDE), beads of three sizes and a few runs on a clear ground. No return. */
void gww_make_texture(uint16_t *out, int side);
#endif
