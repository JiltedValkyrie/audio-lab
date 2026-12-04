/* al_bed.c: Audio Lab ambient beds, see al_bed.h.
 *
 * Holds each bed's voice, clip, level and cutoff (now and target), placement and key-on time.
 * Loads a clip into sound RAM and sets up its looping voice, slews levels a 1 ms tick, places a
 * bed's direction and keys every bed off at the end. Integer maths only.
 * KOS path: snd_sfx_chn_alloc, snd_mem_malloc, spu_memload, snd_sh4_to_aica (AICA_CMD_CHAN,
 * loop 1, AICA_CH_START_DELAY), fs_open / fs_read; register words through al_shadow.c; key on and
 * off through aica_reg.c.
 *
 * Use: the functions of al_bed.h.
 */
#include <stdio.h>
#include <string.h>
#ifdef AL_HOST
#include "al_host_kos.h"
#else
#include <malloc.h>
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/aica_comm.h>
#include <dc/spu.h>
#endif
#include "aica_reg.h"
#include "al_shadow.h"
#include "al_bed.h"
#include "al_gain.h"
#include "al_rooms.h"

#define READY_MS    60u
#define MAX_SAMPLES 65535u          /* KOS writes the loop end as 16 bits (arm/aica.c) */

typedef struct {
    int ch;                              /* -1 = not loaded */
    uint8_t tl;
    uint8_t tl_to;
    uint16_t flv;
    uint16_t flv_to;
    uint32_t base;                       /* sound RAM address of the clip, 0 = none */
    unsigned cnt;                        /* samples */
    uint8_t keyed;                       /* 0 = set up, key on waits for key_delay_ms */
    uint8_t pan;                         /* al_pan index, AL_BED_CENTRE = centre direct */
    uint32_t key_delay_ms;
    uint32_t key_at;                     /* audio-thread time of the key on, 0 = not set yet */
} bed_t;

static bed_t bed[AL_BEDS];
static int bed_init_done;
static uint32_t tick_next;

/* Marks every bed unloaded and silent. Runs once, before the first use. */
static void bed_init(void) {
    if (bed_init_done) {
        return;
    }
    for (unsigned i = 0; i < AL_BEDS; ++i) {
        bed[i] = (bed_t){ -1, AL_BED_SILENT, AL_BED_SILENT, AL_BED_OPEN, AL_BED_OPEN, 0, 0, 0,
                          AL_BED_CENTRE, 0, 0 };
    }
    bed_init_done = 1;
}

/* 1 when channel c holds the setup for the clip at sound RAM address base: not keyed, and both
 * halves of its start address match. */
static int ready(int c, uint32_t base) {
    uint32_t play = aica_rd(AICA_VOICE_OFF(c, AICA_V_PLAY));
    return (play & AICA_PLAY_KYONB) == 0
           && (play & 0x7F) == ((base >> 16) & 0x7F)
           && aica_rd(AICA_VOICE_OFF(c, AICA_V_SA_LO)) == (base & 0xFFFF);
}

static int voice_setup(unsigned i, uint32_t at, unsigned cnt, uint16_t freq);

/* Loads the raw PCM16 mono file path into sound RAM as bed i's loop at freq Hz, scaled by gain
 * (al_pcm_gain), and keys it on, silent. Returns 0, or -1 when i is taken or out of range, or the
 * file is missing, unreadable, too long or finds no sound RAM or voice (that bed stays silent).
 * Before the audio thread. */
int al_bed_load(unsigned i, const char *path, uint16_t freq, unsigned gain) {
    bed_init();
    if (i >= AL_BEDS || bed[i].ch >= 0) {
        return -1;
    }
    file_t f = fs_open(path, O_RDONLY);
    if (f < 0) {
        printf("AL: %s missing, bed %u silent\n", path, i);
        return -1;
    }
    size_t total = fs_total(f);
    size_t alloc = (total + 31) & ~(size_t)31;
    int16_t *buf = (total >= 2 && total / 2 <= MAX_SAMPLES) ? memalign(32, alloc) : NULL;
    if (buf) {
        memset(buf, 0, alloc);
    }
    if (!buf || fs_read(f, buf, total) != (ssize_t)total) {
        free(buf);
        fs_close(f);
        printf("AL: %s unreadable or too long\n", path);
        return -1;
    }
    fs_close(f);
    unsigned cnt = (unsigned)(total / 2);
    al_pcm_gain(buf, cnt, gain);
    uint32_t at = snd_mem_malloc(alloc);
    if (at) {
        spu_memload(at, buf, alloc);
    }
    free(buf);
    if (!at) {
        printf("AL: no sound RAM for %s\n", path);
        return -1;
    }
    if (voice_setup(i, at, cnt, freq) < 0) {
        snd_mem_free(at);
        return -1;
    }
    uint8_t k = (uint8_t)bed[i].ch;
    aica_keyon_single(&k, 1);
    bed[i].keyed = 1;
    printf("AL: bed %u %s %u samples, %u B at 0x%lX, looping silent\n", i, path, cnt,
           (unsigned)alloc, (unsigned long)at);
    return 0;
}

/* Bed i as a second voice on bed src's clip at freq Hz, keyed delay_ms after the first tick.
 * Returns 0, or -1 when src has no clip or no voice is free. */
int al_bed_share(unsigned i, unsigned src, uint16_t freq, uint32_t delay_ms) {
    bed_init();
    if (i >= AL_BEDS || src >= AL_BEDS || bed[i].ch >= 0 || bed[src].base == 0) {
        return -1;
    }
    if (voice_setup(i, bed[src].base, bed[src].cnt, freq) < 0) {
        return -1;
    }
    bed[i].key_delay_ms = delay_ms;
    printf("AL: bed %u shares the clip of bed %u, key on %lu ms after start\n", i, src,
           (unsigned long)delay_ms);
    return 0;
}

/* Sets up the voice of bed i on the clip at sound RAM address at (cnt samples, freq Hz): looping,
 * silent, centre, not keyed. Returns 0, or -1 when no channel is free or the setup did not land
 * (the bed stays silent). */
static int voice_setup(unsigned i, uint32_t at, unsigned cnt, uint16_t freq) {
    int c = snd_sfx_chn_alloc();
    if (c < 0) {
        printf("AL: no channel for bed %u\n", i);
        return -1;
    }

    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    aica_wr(AICA_VOICE_OFF(c, AICA_V_SA_LO), 0xFFFF);                  /* poison, as al_pool.c */
    memset(tmp, 0, sizeof(tmp));
    cmd->cmd = AICA_CMD_CHAN;
    cmd->size = AICA_CMDSTR_CHANNEL_SIZE;
    cmd->cmd_id = c;
    ch->cmd = AICA_CH_CMD_START | AICA_CH_START_DELAY;
    ch->base = at;
    ch->type = AICA_SM_16BIT;
    ch->length = cnt;
    ch->loop = 1;
    ch->loopstart = 0;
    ch->loopend = cnt;
    ch->freq = freq;
    ch->vol = 0;
    ch->pan = 128;
    snd_sh4_to_aica(tmp, cmd->size);
    unsigned w = 0;
    while (!ready(c, at) && w < READY_MS) {
        thd_sleep(1);
        ++w;
    }
    if (w >= READY_MS) {                       /* channel kept: KOS has no channel free here */
        printf("AL: bed %u setup did not land, silent\n", i);
        return -1;
    }

    al_sh_kos_start(c);
    al_sh_tl(c, AL_BED_SILENT);
    al_sh_direct(c, 15, 0);                    /* full direct, centre: level is TL alone */
    al_sh_send(c, 0);
    al_sh_lpf(c, 1, 4);
    al_sh_flv(c, AL_BED_OPEN);
    al_sh_rates(c, 0, 0);
    al_sh_flush_voice(c);
    bed[i] = (bed_t){ c, AL_BED_SILENT, AL_BED_SILENT, AL_BED_OPEN, AL_BED_OPEN, at, cnt, 0,
                      AL_BED_CENTRE, 0, 0 };
    return 0;
}

/* Sets each bed's target: TL (AL_BED_SILENT off) and cutoff code; al_bed_tick slews to them. */
void al_bed_target(const uint8_t tl[AL_BEDS], const uint16_t flv[AL_BEDS]) {
    for (unsigned i = 0; i < AL_BEDS; ++i) {
        bed[i].tl_to = tl[i];
        bed[i].flv_to = flv[i];
    }
}

/* v moved toward to by at most step. */
static int toward(int v, int to, int step) {
    return v < to ? (to - v > step ? v + step : to) : (v - to > step ? v - step : to);
}

/* At most once a ms (now: audio-thread ms): keys on shared voices whose delay ran out, and moves
 * each bed's TL and cutoff one slew step toward the target, writing only what changed. */
void al_bed_tick(uint32_t now) {
    if ((int32_t)(now - tick_next) < 0) {
        return;
    }
    tick_next = now + 1;
    bed_init();
    int any = 0;
    for (unsigned i = 0; i < AL_BEDS; ++i) {           /* a shared voice keys on late: */
        bed_t *b = &bed[i];                             /* its loop runs out of step */
        if (b->ch < 0 || b->keyed) {
            continue;
        }
        if (b->key_at == 0) {
            b->key_at = now + b->key_delay_ms + 1u;
        }
        if ((int32_t)(now - b->key_at) >= 0) {
            uint8_t k = (uint8_t)b->ch;
            aica_keyon_single(&k, 1);
            b->keyed = 1;
        }
    }
    for (unsigned i = 0; i < AL_BEDS; ++i) {           /* slew only: no step in TL */
        bed_t *b = &bed[i];
        uint8_t tl = (uint8_t)toward(b->tl, b->tl_to, AL_BED_SLEW_TL);
        uint16_t fl = (uint16_t)toward(b->flv, b->flv_to, AL_BED_SLEW_FLV);
        if (tl == b->tl && fl == b->flv) {
            continue;
        }
        b->tl = tl;
        b->flv = fl;
        any = 1;
        if (b->ch < 0) {
            continue;
        }
        al_sh_tl(b->ch, tl);
        al_sh_flv(b->ch, fl);
    }
    if (any) {
        al_sh_flush();
    }
}

/* Milliseconds from now (audio-thread ms) until al_bed_tick has work: 1 while a bed slews or a
 * shared voice waits for its first tick, the time to a delayed key on, 0xFFFFFFFF when idle. */
uint32_t al_bed_due_ms(uint32_t now) {
    uint32_t due = 0xFFFFFFFFu;
    for (unsigned i = 0; i < AL_BEDS && bed_init_done; ++i) {
        const bed_t *b = &bed[i];
        uint32_t d = 0xFFFFFFFFu;
        if (b->tl != b->tl_to || b->flv != b->flv_to) {
            d = 1u;
        } else if (b->ch >= 0 && !b->keyed) {
            d = b->key_at == 0u ? 1u : ((int32_t)(b->key_at - now) > 0 ? b->key_at - now : 0u);
        }
        if (d < due) {
            due = d;
        }
    }
    return due;
}

/* Bed i's TL now; AL_BED_SILENT for an index out of range. */
uint8_t al_bed_tl(unsigned i) {
    return i < AL_BEDS ? bed[i].tl : AL_BED_SILENT;
}

/* Direction of bed i: al_pan index pan (AL_BED_CENTRE = centre), direct pan and rear bus when
 * dsp is 1, the folded direct values when 0. Writes the voice and flushes only on a change. */
void al_bed_place(unsigned i, uint8_t pan, int dsp) {
    if (i >= AL_BEDS || bed[i].ch < 0 || bed[i].pan == pan) {
        return;
    }
    int c = bed[i].ch;
    bed[i].pan = pan;
    if (pan >= AL_PAN_N) {
        al_sh_direct(c, 15, 0);
        al_sh_send(c, 0);
    } else if (dsp) {
        const al_pan_t *p = &al_pan[pan];
        al_sh_direct(c, p->disdl, p->dipan);
        al_sh_send(c, p->rim ? (uint16_t)((p->rim << 4) | p->rbus) : 0u);
    } else {
        const al_pan_t *p = &al_pan[pan];
        al_sh_direct(c, p->fdl, p->fdp);
        al_sh_send(c, 0);
    }
    al_sh_flush();
}

/* Silences every keyed bed (TL 255), then keys them off together. */
void al_bed_off(void) {
    uint8_t c[AL_BEDS];
    unsigned n = 0;
    for (unsigned i = 0; i < AL_BEDS; ++i) {
        if (bed[i].ch >= 0 && bed[i].keyed) {
            al_sh_tl(bed[i].ch, AL_BED_SILENT);
            c[n++] = (uint8_t)bed[i].ch;
        }
    }
    al_sh_flush();
    if (n) {
        aica_keyoff_single(c, n);
    }
}
