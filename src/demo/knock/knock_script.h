/* knock_script.h: the Knock's screen cue type.
 *
 * One cue a row of the table the engine owns and the screen (knock_screen.c) reads; the screen
 * sees only these cues and the script clock (ms from 0:00, the clock that fires the knocks),
 * never encoder state. The table is sorted by t_ms.
 *
 * Use: the engine hands ks_cues (knock_data.h) and the clock to the screen each frame.
 */
#ifndef KNOCK_SCRIPT_H
#define KNOCK_SCRIPT_H

#include <stdint.h>

/* KS_KNOCK one knock; KS_DOOR a door cutoff ramp (the first one shows the sliver); KS_DARK not
 * drawn, kept for the engine's preset swaps; KS_FADE ticks and S bar brightness to a / 255;
 * KS_END the final sliver fade-out from the door position at t_ms. */
typedef enum { KS_KNOCK, KS_DOOR, KS_DARK, KS_FADE, KS_END } ks_kind_t;

typedef struct {
    uint32_t t_ms;      /* script ms */
    uint16_t dur_ms;    /* ramp or fade length; unused by KS_KNOCK */
    uint8_t kind;       /* ks_kind_t */
    uint8_t level;      /* KS_KNOCK gain 0..255 (255 = full) */
    int16_t a;          /* KS_KNOCK azimuth, tenths of a degree (0 centre, - left, +-1800 behind);
                           KS_DOOR cutoff Hz at t_ms (250 = closed); KS_FADE target x 255 */
    int16_t b;          /* KS_DOOR cutoff Hz at t_ms + dur_ms (250 .. 16000) */
} ks_cue_t;

#endif
