/* game_barrel.h: the walk demo's four steel barrels, which blow up when shot.
 *
 * Holds where the barrels stand (a const table), traces the pistol's shot against them, runs
 * each one live, on a chain fuse, then blown, and streams their strips: the bodies (opaque), the
 * scorch under a blown barrel (a multiply decal on the floor) and the fire (additive fans and
 * spark streaks). A blast lights the room through the muzzle light slot and sets off live
 * barrels within GB_CHAIN_M after GB_CHAIN_S. Pure maths, no PVR: the caller sends the vertices
 * (put), so it builds on a PC.
 *
 * Use: gb_init once. Each frame: gb_step after gg_step; gb_shot on a shot, then gb_blow on a hit;
 * post a blast sound for each bit of blew at gb_centre; gb_push after gm_update; gb_light after
 * gg_light; draw gb_draw_body in the opaque list, gb_draw_scorch under a multiply header and
 * gb_draw_fire under an additive header in the translucent list; in the puddles' reflection
 * scene, gb_draw_mirror under a blended translucent header.
 */
#ifndef GAME_BARREL_H
#define GAME_BARREL_H
#include <stdint.h>
#include "game_view.h"
#include "game_gun.h"

#define GB_COUNT         4          /* barrels in the level */
#define GB_R_M           0.30f      /* body radius */
#define GB_H_M           0.90f      /* body height */
#define GB_SIDES         8          /* body sides */
#define GB_MID_Z_M       0.45f      /* the blast's sound and light, over the floor */
#define GB_CHAIN_M       2.5f       /* a blast sets off live barrels within this (centres) */
#define GB_CHAIN_S       0.15f      /* ... after this */
#define GB_FIRE_S        0.40f      /* the fire fades out over this */
#define GB_FIRES         2          /* most fires drawn at once, the youngest */
#define GB_LAMP_PEAK     (GV_LIGHT_PEAK * 1.5f)  /* blast light at the blast */
#define GB_LAMP_DECAY    0.80f      /* x this a frame */
#define GB_LAMP_MIN      0.02f      /* off under this */
#define GB_SCORCH_KEEP   0.70f      /* share of the floor's colour kept at the scorch's middle */
#define GB_SCORCH_R_M    0.80f      /* scorch outer radius before its jitter */
#define GB_SCORCH_LIFT_M 0.005f     /* scorch over the floor */
#define GB_MIRROR_TONE   0.60f      /* a body seen in the water: colours x this ... */
#define GB_MIRROR_ALPHA  0.50f      /* ... over the mirrored scene at this alpha */

typedef struct {
    float x[GB_COUNT];              /* plan position, metres (the const table) */
    float y[GB_COUNT];
    float z[GB_COUNT];              /* its room's floor */
    int room[GB_COUNT];             /* lv_room index, -1 outside */
    uint8_t blown[GB_COUNT];        /* 1 once blown: body gone, no collision */
    uint8_t wet[GB_COUNT];          /* 1 standing in a puddle: mirrored, no scorch */
    float fuse[GB_COUNT];           /* s left on a chain fuse; < 0 none */
    float age[GB_COUNT];            /* s since its blast */
    float lamp;                     /* the blast light now, 0 off */
    int lamp_b;                     /* the barrel it shines from */
    unsigned blew;                  /* bit per barrel blown since the last gb_step */
} gb_state_t;

/* Sends vertex v of a strip; eol 1 ends the strip. */
typedef void (*gb_put_fn)(const gv_vert_t *v, int eol);

/* Puts every barrel live at its table place, finds its room and floor, light off. No return. */
void gb_init(gb_state_t *b);

/* Ages blasts and fuses by dt (s) and the light by one frame; blows each barrel whose fuse is
 * due, on the frame nearest its due time. Clears blew first, then
 * sets a bit per barrel it blew. Once a frame, before gb_shot. */
void gb_step(gb_state_t *b, float dt);

/* The shot sh (muzzle to h1) against the barrels not blown: side or lid. Returns the nearest
 * barrel hit before h1, with the hit (kind GG_WALL, tag LV_TAG_METAL, point, unit normal) in
 * *out; else -1 and *out as it was. */
int gb_shot(const gb_state_t *b, const gg_shot_t *sh, gg_hit_t *out);

/* Blows barrel i now: body and collision gone, fire and scorch start, the light at its peak,
 * live barrels within GB_CHAIN_M fused for GB_CHAIN_S; sets its bit in blew. No-op if blown. */
void gb_blow(gb_state_t *b, int i);

/* The middle of barrel i into out (world m): the blast's sound. */
void gb_centre(const gb_state_t *b, int i, float out[3]);

/* Takes the light slot l when the blast light is stronger than it: position, strength, room.
 * Leaves the torch field as it is. */
void gb_light(const gb_state_t *b, gv_light_t *l);

/* Pushes the player's body circle (GM_RADIUS) out of each barrel not blown, no further than a
 * wall leaves room for. */
void gb_push(const gb_state_t *b, gm_state_t *s);

/* 1 when a translucent strip is due: a scorch or a fire. */
int gb_tr_due(const gb_state_t *b);

/* Each sends its strips as seen from player state s through put and returns the vertices sent;
 * barrels in rooms the player cannot see (gm_state_t visible) or out of view send nothing.
 * body: the bodies not blown, flat grey sides and lid, opaque. scorch: under each blown barrel,
 * multiply colours (white keeps the floor). fire: the GB_FIRES youngest fires, additive colours
 * with alpha 255. Barrels standing in a puddle get no scorch. */
int gb_draw_body(const gb_state_t *b, const gm_state_t *s, gb_put_fn put);
int gb_draw_scorch(const gb_state_t *b, const gm_state_t *s, gb_put_fn put);
int gb_draw_fire(const gb_state_t *b, const gm_state_t *s, gb_put_fn put);

/* The bodies not blown that stand in a puddle, as seen from the mirrored state m
 * (gmi_mirror_state), colours x GB_MIRROR_TONE, alpha GB_MIRROR_ALPHA, through put; screen
 * pixels (640 x 480), the caller scales them to its target. Returns the vertices sent. */
int gb_draw_mirror(const gb_state_t *b, const gm_state_t *m, gb_put_fn put);
#endif
