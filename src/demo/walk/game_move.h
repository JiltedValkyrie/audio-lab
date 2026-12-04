/* game_move.h: first-person movement, collision and room id against the baked level.
 *
 * Pure maths on level_data.h, no KOS (host-testable). Axes as the mailbox: metres, x right,
 * y forward, z up; yaw radians about +z, 0 = facing +y, counter-clockwise positive. Also finds
 * the floor tag under a point and casts 2D rays against the walls.
 *
 * Use: gm_init once at the spawn point, gm_update once a frame; read gm_state_t; gm_ray /
 * gm_ray_n for shots, gm_floor_tag for footsteps and shot hits.
 */
#ifndef GAME_MOVE_H
#define GAME_MOVE_H
#include <stdint.h>

#define GM_EYE      1.7f     /* eye / ear height above the floor standing, m */
#define GM_EYE_LOW  1.0f     /* eye / ear height crouched, m */
#define GM_CROUCH_S 0.15f    /* s: the eye moves between the two heights in this time */
#define GM_CROUCH_V 0.5f     /* walk speed crouched, share of GM_SPEED */
#define GM_RADIUS   0.3f     /* body circle, m */
#define GM_SPEED    3.0f     /* walk, m/s */
#define GM_TURN     2.1f     /* turn rate, rad/s (120 deg/s) */
#define GM_STEP_M   0.75f    /* distance per footstep event */

/* Stick strafe / forward -1..1, turn and look -1..1, crouch 1 while held. */
typedef struct {
    float sx;
    float sy;
    float turn;
    float look;
    int crouch;
} gm_input_t;

typedef struct {
    float x;                 /* feet position; eye and ear = z + eye */
    float y;
    float z;
    float eye;               /* eye height above the feet, GM_EYE_LOW..GM_EYE, m */
    float yaw;
    float pitch;
    int room;                /* index in the baked room table, -1 outside */
    uint16_t visible;        /* rooms within 2 open hops, bit per room index */
    float step_acc;
    int stepped;             /* set by gm_update when a footstep is due, cleared by the caller */
} gm_state_t;

/* Puts s at plan point (x, y) m facing yaw rad, on the floor, and finds its room. No return. */
void gm_init(gm_state_t *s, float x, float y, float yaw);

/* Moves s by input in over dt seconds: turn, look, crouch (the eye eases to GM_EYE_LOW over
 * GM_CROUCH_S, walk at GM_CROUCH_V), walk with wall collision, footstep, room change. No
 * return. */
void gm_update(gm_state_t *s, const gm_input_t *in, float dt);

/* Room at plan point (x, y) m: first hit in lv_room_order, -1 outside. */
int  gm_room_at(float x, float y);

/* Bit mask of rooms reachable from room through open edges within hops; edge_open =
 * lv_edge_count flags or NULL (use baked state). */
uint16_t gm_visible(int room, int hops, const uint8_t *edge_open);

/* Tag (LV_TAG_*) under plan point (x, y) m in room: water in a puddle, else the tag of the
 * nearest floor face centre in the room. */
int  gm_floor_tag(float x, float y, int room);

/* 2D ray from (x,y) along unit (dx,dy) against the wall segments, up to maxd metres: 1 and
 * distance + wall tag on a hit, else 0. */
int  gm_ray(float x, float y, float dx, float dy, float maxd, float *dist, int *tag);

/* The same, and the wall normal (unit, 2D) on the side the ray came from: the mirror for a
 * ricochet. On a miss *dist, *tag, *nx and *ny are left as they were. */
int  gm_ray_n(float x, float y, float dx, float dy, float maxd, float *dist, int *tag,
              float *nx, float *ny);
#endif
