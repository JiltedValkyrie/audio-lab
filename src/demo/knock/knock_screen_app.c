/* knock_screen_app.c: a preview of the Knock screen on its own clock, no audio.
 *
 * Builds a stand-in cue table from the script beats and runs the screen with it; the real table
 * and clock belong to the engine. Meter weights are a stand-in from the last knock's azimuth.
 * Built with KS_HASH it first checks that two encoder states give the same blind frame.
 *
 * Use: boot it. Pad: X held = DIAG, Y = blind on or off, A = start, then encoder 0 or 1,
 * B = fake mute (the screen must not change), START = fade to black, then quit.
 */
#include <kos.h>
#include <dc/pvr.h>
#include <dc/maple/controller.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include "knock_screen.h"

#define LOOP_MS     92000u          /* the script loops */
#define FADE_IN_MS  500u            /* script clock holds 0 while the side ticks fade in */
#define QUIT_MS     1100u           /* quit after the fade to black */
#define PAN_SPAN    900.0f          /* azimuth, tenths of a degree, of a full side */
#define W_NEAR      1.2071f         /* stand-in weight on the near side */
#define W_FAR       0.2071f         /* stand-in weight on the far side */
#define W_SCALE     1000.0f         /* weights are sent x 1000 */

KOS_INIT_FLAGS(INIT_DEFAULT);

static ks_cue_t cue[KS_MAX_CUES];
static unsigned nc;

/* Appends one cue (fields as in ks_cue_t); a full table drops it. */
static void add(uint32_t t_ms, uint16_t dur_ms, ks_kind_t kind, uint8_t level, int a, int b) {
    if (nc >= KS_MAX_CUES) {
        return;
    }
    cue[nc].t_ms = t_ms;
    cue[nc].dur_ms = dur_ms;
    cue[nc].kind = (uint8_t)kind;
    cue[nc].level = level;
    cue[nc].a = (int16_t)a;
    cue[nc].b = (int16_t)b;
    ++nc;
}

/* Fills cue with the stand-in script: 1a slots, 1b sweep, 1c arc, the fade, the door, the end. */
static void build_preview(void) {
    static const int slot_az[4] = { 0, -300, 300, 1800 };       /* 1a: C, L, R, S, two a slot */
    for (int s = 0; s < 4; ++s) {
        add(1000u + 3000u * (unsigned)s, 0, KS_KNOCK, 255, slot_az[s], 0);
        add(2500u + 3000u * (unsigned)s, 0, KS_KNOCK, 255, slot_az[s], 0);
    }
    for (int i = 0; i < 12; ++i) {                              /* 1b: L to R in 11 steps */
        add(14000u + 500u * (unsigned)i, 0, KS_KNOCK, 255, -300 + (600 * i + 5) / 11, 0);
    }
    for (int k = 0; k < 8; ++k) {                               /* 1c: C round the left to S */
        add(21000u + 500u * (unsigned)k, 0, KS_KNOCK, 255, -(1800 * k + 3) / 7, 0);
    }
    add(25000u, 1000, KS_FADE, 0, 0, 0);                        /* ticks and S bar fade out */
    add(68000u, 6000, KS_DOOR, 0, 250, 250);                    /* door closed */
    add(74000u, 4000, KS_DOOR, 0, 250, 16000);                  /* door opens, log ramp */
    add(88000u, 2000, KS_END, 0, 0, 0);                         /* sliver fade-out */
}

/* Runs the preview until START has faded the screen out. Returns 0, 1 when the screen fails. */
int main(void) {
    pvr_init_defaults();
    vid_set_mode(DM_640x480, PM_RGB565);
    build_preview();
    if (ks_screen_init(cue, nc) < 0) {
        printf("KS: init failed\n");
        return 1;
    }

#ifdef KS_HASH
    {   /* blind A/B: two different encoder states must give the same command stream */
        ks_diag_t a = { 1, 1, 0, 100, 200, 0, 0 };
        ks_diag_t b = { 1, 1, 1, -900, 800, 1, 1 };
        ks_screen_frame(11000u, 11000u, &a);
        uint32_t ha = ks_screen_last_hash();
        ks_screen_frame(11000u, 11000u, &b);
        uint32_t hb = ks_screen_last_hash();
        printf("KS: blind frames %s (%08lx %08lx)\n", ha == hb ? "equal" : "DIFFERENT",
               (unsigned long)ha, (unsigned long)hb);
    }
#endif

    uint64_t t0 = timer_ms_gettime64();
    ks_diag_t d = { 0, 0, 0, 0, 0 };
    uint32_t held = 0;
    uint32_t t_start = 0;
    uint32_t t_quit = 0;
    int started = 0;
    int quitting = 0;
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        uint32_t b = st ? st->buttons : 0;
        uint32_t wall = (uint32_t)(timer_ms_gettime64() - t0);
        uint32_t edge = b & ~held;
        held = b;
        if ((edge & CONT_START) && !quitting) {
            quitting = 1;
            t_quit = wall;
            ks_screen_state(KS_QUITTING, wall);
        }
        if (quitting && wall - t_quit > QUIT_MS) {
            break;
        }
        if (edge & CONT_Y) {
            d.blind = !d.blind;
        }
        if (edge & CONT_A) {
            if (!started) {
                started = 1;
                t_start = wall;
                ks_screen_state(KS_RUNNING, wall);
            } else {
                d.encoder_id ^= 1u;
            }
        }
        d.diag = (b & CONT_X) != 0;
        uint32_t now = (started && wall - t_start > FADE_IN_MS)
                     ? (wall - t_start - FADE_IN_MS) % LOOP_MS
                     : 0u;
        int az = 0;                                     /* stand-in weights: last knock's side */
        for (unsigned i = 0; i < nc && cue[i].t_ms <= now; ++i) {
            if (cue[i].kind == KS_KNOCK) {
                az = cue[i].a;
            }
        }
        float pan = shz_clampf((float)az, -PAN_SPAN, PAN_SPAN) / PAN_SPAN;
        d.lt_w = (int16_t)(W_SCALE * shz_lerpf(W_NEAR, W_FAR, (pan + 1.0f) * 0.5f));
        d.rt_w = (int16_t)(W_SCALE * shz_lerpf(W_FAR, W_NEAR, (pan + 1.0f) * 0.5f));
        if (d.encoder_id) {
            d.rt_w = (int16_t)-d.rt_w;                  /* stand-in: the other encoder flips Rt */
        }
        ks_screen_frame(now, wall, &d);
    }
    ks_screen_shutdown();
    return 0;
}
