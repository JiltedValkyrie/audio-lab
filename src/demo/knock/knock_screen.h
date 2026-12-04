/* The Knock screen: PURE (ticks, S bar, door sliver) from the script cue table, DIAG overlay on demand. RGB565, clear colour 8,8,8.
 * Layout, colours and formulas: the screen mock (wiki/modules/tuning-decisions.md).
 * One translucent list, one frame per call. Maths: SH4ZAM, plus KOSMOS Maths ksma_expf for the knock decays. Cost (ESTIMATE, counted from the submit
 * code; decimal KB, 1 KB = 1000 B, each header and each vertex is 32 B): TA commands per frame PURE alone 5.7 KB (5664 B: 6 soft shapes + 3 solid quads =
 * 156 vertices + 21 headers); PURE + door 7.4 KB (7392 B: 8 soft shapes = 204 vertices + 27 headers); DIAG up to 3.7 KB more (3680 B: meters and ENCODER
 * label, 115 commands), +1.3 KB (1280 B) per toggle label (CHAIN OFF, FADES OFF: 8 headers + 32 vertices), 6.2 KB (6240 B) with both; worst frame 13.6 KB
 * (13632 B); spike mode (replaces all screens): a word 0.96 KB (960 B), END with six numbers 11.5 KB (11520 B). Soft shape = 24 vertices. VRAM: font atlas 2 KB (2048 B). RAM: gains 16 B per cue (allocated for the real cue count), atlas staging 2 KB (2048 B)
 * on the stack during init only, cue table 12 B per cue is owned by the caller. */
#ifndef KNOCK_SCREEN_H
#define KNOCK_SCREEN_H

#include <stdint.h>
#include "knock_script.h"

#define KS_MAX_CUES 128u

/* DIAG overlay. When blind is set, or diag is clear, the encoder fields are never read: the frame is the same for any encoder state. */
#define KS_SPIKE_RES  8u   /* spike END screen: result rows */
#define KS_SPIKE_GATE 6u   /* ks_diag_t.spike value of the gate screen before the calibration blocks */

typedef struct {
    uint8_t diag;          /* overlay shown (pad X held) */
    uint8_t blind;         /* blind A/B: no meters, label "ENCODER ?" */
    uint8_t encoder_id;    /* 0 = label "ENCODER ON" (sign-only), 1 = "ENCODER OFF"; read only when diag && !blind */
    int16_t lt_w, rt_w;    /* cue weights x1000, signed, of the last fired knock (from the audio engine); read only when diag && !blind.
                            * The screen draws |w|/1000 * exp(-(now - last KS_KNOCK cue t_ms) / 300 ms) on Lt and Rt, and |Lt - Rt| / 2 on L-R. */
    uint8_t chain_off;     /* label "CHAIN OFF" when set; read only when diag && !blind */
    uint8_t fades_off;     /* label "FADES OFF" when set; read only when diag && !blind */
    uint8_t spike;         /* spike mode block: 0 none, 1 TIMING, 2 LEVEL, 3 CUTOFF, 4 ROOMS, 5 END, 6 = KS_SPIKE_GATE (CALIBRATION BLOCKS, A = RUN B = SKIP, SOFT 47 S). Not 0: every other screen is hidden, the word is shown (fade in 0.3 s), also when blind */
    int32_t spike_num[KS_SPIKE_RES];  /* spike 5 only: the results, plain digits (a minus sign if negative) */
    uint8_t spike_unit[KS_SPIKE_RES]; /* spike 5 only: unit label of each number, 0 NS, 1 US, 2 MS */
} ks_diag_t;

/* cues: the script table (sorted by t_ms), copied by pointer, must outlive the screen; n <= KS_MAX_CUES.
 * Call after pvr_init and vid_set_mode(DM_640x480, PM_RGB565). Loads the font atlas, prints VRAM free once. Returns 0, or -1 on bad arguments or no VRAM. */
int ks_screen_init(const ks_cue_t *cues, unsigned n);

/* Screen state, set by the engine (names proposed to the engine). The screen starts in KS_WAITING: the centre tick alone at idle, nothing else, no text.
 * KS_RUNNING (A pressed): the side ticks and the S bar fade in over 0.5 s on the fade rules of the 0:25 fade, then the script plays.
 * KS_QUITTING (START): everything on screen fades to black over 1 s, L = 1 - t / 1.0. wall_ms = a monotonic clock that also runs while waiting. */
typedef enum { KS_WAITING, KS_RUNNING, KS_QUITTING } ks_state_t;
/* Threads: every ks_screen_* call, this one and ks_screen_frame included, comes from the main thread only (one writer). The audio thread must not call it:
 * it sets a flag and the main loop posts KS_WAITING at the end of the script. KS_QUITTING is final: later calls are ignored until the next ks_screen_init. */
void ks_screen_state(ks_state_t st, uint32_t wall_ms);

/* One frame: scene begin, translucent list, scene finish. now_ms = script time (0 while waiting), wall_ms = the wall clock of ks_screen_state.
 * The first call prints VRAM free again (it must equal the boot line). */
void ks_screen_frame(uint32_t now_ms, uint32_t wall_ms, const ks_diag_t *diag);

void ks_screen_shutdown(void);

#ifdef KS_HASH
/* FNV-1a over every command word submitted in the last frame, to compare frames (blind A/B check). */
uint32_t ks_screen_last_hash(void);
#endif

#endif
