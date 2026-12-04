/* gun_data.h: the first-person pistol model.
 *
 * Declares the pistol's flat-coloured quads and its muzzle point, at rest and at full kick, that
 * tools/gun_model.py writes into gun_data.c. All const.
 *
 * Use: game_gun.c blends p0 to p1 by the kick and draws gun_quad_count quads; the reload moves
 * the gun_slide_q and gun_mag_q runs by gun_slide_back and gun_mag_drop.
 */
#ifndef GUN_DATA_H
#define GUN_DATA_H
#include <stdint.h>

/* One face: 4 corners in view space metres from the eye (x right, y forward, z up), one flat
 * colour. */
typedef struct {
    float p0[4][3];          /* at rest */
    float p1[4][3];          /* at full kick */
    uint32_t argb;
} gun_quad_t;

extern const gun_quad_t gun_quad[];
extern const int gun_quad_count;
extern const float gun_muzzle0[3];                     /* the slide's front, view space, at rest */
extern const float gun_muzzle1[3];                     /* the same at full kick */
extern const int gun_slide_q[2];                       /* the slide: first quad, count */
extern const int gun_mag_q[2];                         /* the magazine base: first quad, count */
extern const float gun_mag_drop[3];                    /* magazine out, view space m */
extern const float gun_slide_back[3];                  /* slide locked back, view space m */
#endif
