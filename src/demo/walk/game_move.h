/* First-person movement, collision and room id against the baked level (level_data.h). Pure math, no KOS: host-testable (SH4ZAM's portable C path).
 * Axes as the mailbox: metres, x right, y forward, z up; yaw radians about +z, 0 = facing +y, counter-clockwise positive.
 * Cost: state 64 B, code about 2 KB, per frame about 0.05 ms (137 wall segments, circle test, 2 substeps). RAM/VRAM/AICA otherwise 0. */
#ifndef GAME_MOVE_H
#define GAME_MOVE_H
#include <stdint.h>

#define GM_EYE      1.7f     /* eye / ear height above the floor, ESTIMATE */
#define GM_RADIUS   0.3f     /* body circle, ESTIMATE */
#define GM_SPEED    3.0f     /* walk, m/s, ESTIMATE */
#define GM_TURN     2.1f     /* turn rate, rad/s (120 deg/s) */
#define GM_STEP_M   0.75f    /* distance per footstep event */

typedef struct { float sx, sy; float turn; float look; } gm_input_t;   /* stick strafe/forward -1..1, turn and look -1..1 */

typedef struct {
    float x, y, z;           /* feet position; ear = z + GM_EYE */
    float yaw, pitch;
    int room;                /* index in the baked room table, -1 outside */
    uint16_t visible;        /* rooms reachable through open edges within 2 hops (audio), bit per room index */
    float step_acc;
    int stepped;             /* set by gm_update when a footstep is due, cleared by the caller */
} gm_state_t;

void gm_init(gm_state_t *s, float x, float y, float yaw);
void gm_update(gm_state_t *s, const gm_input_t *in, float dt);
int  gm_room_at(float x, float y);                           /* plan test, first hit in lv_room_order, -1 outside */
uint16_t gm_visible(int room, int hops, const uint8_t *edge_open);   /* edge_open = lv_edge_count flags or NULL (use baked state) */
int  gm_floor_tag(float x, float y, int room);                 /* tag of the nearest floor face centre in the room (LV_TAG_*) */
/* 2D ray from (x,y) along unit (dx,dy) against the wall segments, up to maxd metres: 1 and distance + wall tag on a hit */
int  gm_ray(float x, float y, float dx, float dy, float maxd, float *dist, int *tag);
/* the same, and the wall normal (unit, 2D) on the side the ray came from: the mirror for a ricochet */
int  gm_ray_n(float x, float y, float dx, float dy, float maxd, float *dist, int *tag, float *nx, float *ny);
#endif
