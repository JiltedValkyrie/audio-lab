/* knock_screen.h: the Knock demo's screen.
 *
 * Draws the PURE view (ticks, S bar, door sliver) from the script cue table and, on demand, the
 * DIAG overlay (meters, encoder and toggle labels) or a spike mode word or result screen. RGB565,
 * one translucent list, one frame a call. Every call from the main thread only.
 *
 * Use: ks_screen_init after pvr_init and vid_set_mode(DM_640x480, PM_RGB565); ks_screen_state on
 * each state change; ks_screen_frame each frame; ks_screen_shutdown at the end.
 */
#ifndef KNOCK_SCREEN_H
#define KNOCK_SCREEN_H

#include <stdint.h>
#include "knock_script.h"

#define KS_MAX_CUES 128u

#define KS_SPIKE_RES  8u   /* spike END screen: result rows */
#define KS_SPIKE_GATE 6u   /* ks_diag_t.spike of the gate screen before the calibration blocks */

/* DIAG overlay. With blind set, or diag clear, the encoder fields are never read: the frame is
 * the same for any encoder state. */
typedef struct {
    uint8_t diag;          /* overlay shown (pad X held) */
    uint8_t blind;         /* blind A/B: no meters, label "ENCODER ?" */
    uint8_t encoder_id;    /* encoder field: 0 = "ENCODER ON" (sign-only), 1 = "ENCODER OFF" */
    int16_t lt_w;          /* encoder fields: weights x 1000, signed, of the last knock; meter */
    int16_t rt_w;          /* = abs(w) / 1000 x exp(-(now - knock t_ms) / 300 ms) */
    uint8_t chain_off;     /* label "CHAIN OFF" when set; encoder field */
    uint8_t fades_off;     /* label "FADES OFF" when set; encoder field */
    uint8_t spike;         /* spike block: 0 none, 1 TIMING, 2 LEVEL, 3 CUTOFF, 4 ROOMS, 5 END,
                              KS_SPIKE_GATE the gate. Not 0: only the word, also when blind */
    int32_t spike_num[KS_SPIKE_RES];  /* spike 5 only: the results, plain digits */
    uint8_t spike_unit[KS_SPIKE_RES]; /* spike 5 only: unit of each number, 0 NS, 1 US, 2 MS */
} ks_diag_t;

/* Takes cues (the script table sorted by t_ms, n <= KS_MAX_CUES; kept by pointer, must outlive
 * the screen), loads the font atlas, prints VRAM free once. Returns 0, or -1 on bad arguments or
 * no VRAM. */
int ks_screen_init(const ks_cue_t *cues, unsigned n);

/* KS_WAITING: the centre tick alone. KS_RUNNING: side ticks and S bar fade in, then the script.
 * KS_QUITTING: all fades to black; final until the next ks_screen_init. */
typedef enum { KS_WAITING, KS_RUNNING, KS_QUITTING } ks_state_t;

/* Sets the screen state st at wall_ms (a monotonic clock that also runs while waiting). Main
 * thread only: the audio thread sets a flag and the main loop posts KS_WAITING. No return. */
void ks_screen_state(ks_state_t st, uint32_t wall_ms);

/* One frame: scene begin, translucent list, scene finish. now_ms = script time (0 while waiting),
 * wall_ms = the clock of ks_screen_state, diag the overlay. The first call prints VRAM free
 * again (it must equal the boot line). No return. */
void ks_screen_frame(uint32_t now_ms, uint32_t wall_ms, const ks_diag_t *diag);

/* Frees the screen's VRAM and gains. No input, no return. */
void ks_screen_shutdown(void);

#ifdef KS_HASH
/* FNV-1a over every command word of the last frame, to compare frames (blind A/B). */
uint32_t ks_screen_last_hash(void);
#endif

#endif
