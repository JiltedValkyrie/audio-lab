/* Preview of the Knock screen on its own clock: no audio. The cue table below is a STAND-IN built from the script beats (docs/prologic2-eax-plan.md
 * section 6); the real table and clock belong to the audio engine (knock_script.h). Pad: X held = DIAG overlay, Y = blind A/B on or off,
 * A = start (first press), then encoder_id 0 or 1 (only the unblinded overlay shows it), B = fake mute (the screen must not change),
 * START = fade to black over 1 s, then quit. The script loops every 92 s. */
#include <kos.h>
#include <dc/pvr.h>
#include <dc/maple/controller.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include "knock_screen.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

static ks_cue_t cue[KS_MAX_CUES];
static unsigned nc;

static void add(uint32_t t_ms, uint16_t dur_ms, ks_kind_t kind, uint8_t level, int a, int b) {
    if (nc >= KS_MAX_CUES) return;
    cue[nc].t_ms = t_ms; cue[nc].dur_ms = dur_ms; cue[nc].kind = (uint8_t)kind; cue[nc].level = level; cue[nc].a = (int16_t)a; cue[nc].b = (int16_t)b;
    ++nc;
}

static void build_preview(void) {
    static const int slot_az[4] = { 0, -300, 300, 1800 };                      /* 1a: C, L, R, S, two knocks per slot */
    for (int s = 0; s < 4; ++s) { add(1000u + 3000u * (unsigned)s, 0, KS_KNOCK, 255, slot_az[s], 0); add(2500u + 3000u * (unsigned)s, 0, KS_KNOCK, 255, slot_az[s], 0); }
    for (int i = 0; i < 12; ++i) add(14000u + 500u * (unsigned)i, 0, KS_KNOCK, 255, -300 + (600 * i + 5) / 11, 0);      /* 1b: L to R in 11 steps */
    for (int k = 0; k < 8; ++k) add(21000u + 500u * (unsigned)k, 0, KS_KNOCK, 255, -(1800 * k + 3) / 7, 0);            /* 1c: C round the left to S */
    add(25000u, 1000, KS_FADE, 0, 0, 0);                                    /* ticks and S bar fade out over 1 s */
    add(68000u, 6000, KS_DOOR, 0, 250, 250);                                /* door closed */
    add(74000u, 4000, KS_DOOR, 0, 250, 16000);                              /* door opens, log ramp */
    add(88000u, 2000, KS_END, 0, 0, 0);                                     /* sliver fade-out */
}

int main(void) {
    pvr_init_defaults();
    vid_set_mode(DM_640x480, PM_RGB565);
    build_preview();
    if (ks_screen_init(cue, nc) < 0) { printf("KS: init failed\n"); return 1; }

#ifdef KS_HASH
    {   /* blind A/B: two different encoder states must give the same command stream */
        ks_diag_t a = { 1, 1, 0, 100, 200, 0, 0 }, b = { 1, 1, 1, -900, 800, 1, 1 };
        ks_screen_frame(11000u, 11000u, &a); uint32_t ha = ks_screen_last_hash();
        ks_screen_frame(11000u, 11000u, &b); uint32_t hb = ks_screen_last_hash();
        printf("KS: blind frames %s (%08lx %08lx)\n", ha == hb ? "equal" : "DIFFERENT", (unsigned long)ha, (unsigned long)hb);
    }
#endif

    uint64_t t0 = timer_ms_gettime64();
    ks_diag_t d = { 0, 0, 0, 0, 0 };
    uint32_t held = 0, t_start = 0, t_quit = 0;
    int started = 0, quitting = 0;
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        uint32_t b = st ? st->buttons : 0;
        uint32_t wall = (uint32_t)(timer_ms_gettime64() - t0);
        uint32_t edge = b & ~held;
        held = b;
        if ((edge & CONT_START) && !quitting) { quitting = 1; t_quit = wall; ks_screen_state(KS_QUITTING, wall); }
        if (quitting && wall - t_quit > 1100u) break;
        if (edge & CONT_Y) d.blind = !d.blind;
        if (edge & CONT_A) {
            if (!started) { started = 1; t_start = wall; ks_screen_state(KS_RUNNING, wall); }
            else d.encoder_id ^= 1u;
        }
        d.diag = (b & CONT_X) != 0;
        /* script clock: 0 until the 0.5 s fade-in is done, then runs; loops every 92 s */
        uint32_t now = (started && wall - t_start > 500u) ? (wall - t_start - 500u) % 92000u : 0u;
        /* stand-in weights from the last knock's azimuth: the engine supplies the real ones */
        int az = 0;
        for (unsigned i = 0; i < nc && cue[i].t_ms <= now; ++i) if (cue[i].kind == KS_KNOCK) az = cue[i].a;
        float pan = shz_clampf((float)az, -900.0f, 900.0f) / 900.0f;
        d.lt_w = (int16_t)(1000.0f * shz_lerpf(1.2071f, 0.2071f, (pan + 1.0f) * 0.5f)); d.rt_w = (int16_t)(1000.0f * shz_lerpf(0.2071f, 1.2071f, (pan + 1.0f) * 0.5f));
        if (d.encoder_id) d.rt_w = (int16_t)-d.rt_w;                        /* stand-in: the other encoder flips Rt sign */
        ks_screen_frame(now, wall, &d);
    }
    ks_screen_shutdown();
    return 0;
}
