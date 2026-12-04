/* The Knock: the cue table type the screen (knock_screen.c) reads. DRAFT, proposed to audio-senior, who owns the table and the script clock.
 * The screen never reads encoder state: it only sees these cues and the clock value it is given each frame.
 *   KS_KNOCK  one knock. a = azimuth in TENTHS of a degree (0 centre, negative left, positive right, +-1800 behind; the 1c arc runs 0 to -1800;
 *             whole degrees give up to 0.038 gain error at a tick, tenths 0.0023),
 *             level = knock gain 0..255 (255 = full). dur_ms unused.
 *   KS_DOOR   door cutoff ramp, log in frequency: a = cutoff Hz at t_ms, b = cutoff Hz at t_ms + dur_ms (250 .. 16000). A closed door holds a = b = 250.
 *             The first KS_DOOR cue makes the sliver appear.
 *   KS_FADE   brightness of the ticks and the S bar goes from its current value to a / 255 over dur_ms (0:25: a = 0, dur_ms = 1000).
 *   KS_END    the final sliver fade-out: brightness 1 to 0 over dur_ms (1:28, 2000), from the door position at t_ms.
 *   KS_DARK   not drawn by the screen (a dark gap is just nothing drawn); kept for the audio engine's preset swaps.
 * The table is sorted by t_ms. Clock: script milliseconds from 0:00, monotonic, the same clock that fires the knocks. */
#ifndef KNOCK_SCRIPT_H
#define KNOCK_SCRIPT_H

#include <stdint.h>

typedef enum { KS_KNOCK, KS_DOOR, KS_DARK, KS_FADE, KS_END } ks_kind_t;

typedef struct {
    uint32_t t_ms;
    uint16_t dur_ms;
    uint8_t kind;       /* ks_kind_t */
    uint8_t level;
    int16_t a, b;
} ks_cue_t;

#endif
