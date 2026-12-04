/* game_echo.h: the echo rings, a diagnostic overlay drawn only while the L trigger is held.
 *
 * For the last sound the game posted (step, shot, impact) it works out the path lengths of the
 * first echoes: the source mirrored in each wall of its room's plan box, to the listener. The
 * three shortest distinct ones become rings round the source on the floor, at 100, 65 and 35 %,
 * fading out over GE_FADE_MS. A ring is GE_SEGS segments cut to the room box, a 1 px line; where
 * it meets the box a short tick stands up the wall foot. A ring marks how far the sound has gone
 * when that echo reaches the listener: a travel-time diagram, not the live wave front.
 * Pure maths, no PVR: the caller sends the vertices (put). Builds on a PC.
 *
 * Use: ge_source at each sound post, then ge_draw inside the translucent list (additive header
 * sent) on frames the trigger is held.
 */
#ifndef GAME_ECHO_H
#define GAME_ECHO_H
#include <stdint.h>
#include "game_view.h"

#define GE_RINGS      3             /* rings drawn, the shortest echo paths */
#define GE_SEGS       16            /* segments of a whole ring */
#define GE_TICKS      6             /* most wall-foot ticks of one ring */
#define GE_FADE_MS    4000u         /* a source's rings fade to nothing over this */
#define GE_LIFT_M     0.01f         /* the rings lie this far over the floor */
#define GE_TICK_M     0.6f          /* height of a wall-foot tick */
#define GE_WALLS      4             /* walls of a plan box, so first echoes */
#define GE_SAME_M     0.05f         /* echo paths closer than this make one ring */

typedef struct {
    float x;                        /* the source, metres */
    float y;
    float z;                        /* its room's floor */
    float r[GE_RINGS];              /* ring radii: distinct echo path lengths, metres, shortest
                                     * first; 0: no ring */
    float box[4];                   /* the room's plan box x0, y0, x1, y1 */
    uint32_t t_ms;                  /* when it was posted */
    int live;                       /* 0: no source yet */
} ge_state_t;

/* Sends vertex v of a strip; eol 1 ends the strip. */
typedef void (*ge_put_fn)(const gv_vert_t *v, int eol);

/* Takes a new source at plan point (x, y) metres in room (lv_room index; < 0 keeps the old
 * source), heard by a listener at (lx, ly), posted at now_ms: radii from the four first
 * echoes, rings on the room's floor. No return. */
void ge_source(ge_state_t *e, float x, float y, int room, float lx, float ly, uint32_t now_ms);

/* Sends the rings and ticks of e as seen from player state s at now_ms through put (strips of
 * screen vertices, additive colours with alpha). Returns the vertices sent (0: none, faded or
 * no source). */
int ge_draw(const ge_state_t *e, const gm_state_t *s, uint32_t now_ms, ge_put_fn put);
#endif
