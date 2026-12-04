/* Audio Lab ambient beds, see al_bed.h. KOS path: snd_sfx_chn_alloc, snd_mem_malloc, spu_memload, snd_sh4_to_aica (AICA_CMD_CHAN, loop = 1, AICA_CH_START_DELAY),
 * fs_open / fs_read; register words through al_shadow.c; key on and off through aica_reg.c. Maths: integer steps only (no float). */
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

#define READY_MS    60u
#define MAX_SAMPLES 65535u          /* KOS writes loop end as 16 bits (arm/aica.c CHNREG32(ch, 12)) */

typedef struct {
    int ch;                              /* -1 = not loaded */
    uint8_t tl, tl_to;
    uint16_t flv, flv_to;
} bed_t;

static bed_t bed[AL_BEDS] = { { -1, AL_BED_SILENT, AL_BED_SILENT, AL_BED_OPEN, AL_BED_OPEN }, { -1, AL_BED_SILENT, AL_BED_SILENT, AL_BED_OPEN, AL_BED_OPEN }, { -1, AL_BED_SILENT, AL_BED_SILENT, AL_BED_OPEN, AL_BED_OPEN } };
static uint32_t tick_next;

static int ready(int c, uint32_t base) {
    uint32_t play = aica_rd(AICA_VOICE_OFF(c, AICA_V_PLAY));
    return (play & AICA_PLAY_KYONB) == 0 && (play & 0x7F) == ((base >> 16) & 0x7F) && aica_rd(AICA_VOICE_OFF(c, AICA_V_SA_LO)) == (base & 0xFFFF);
}

int al_bed_load(unsigned i, const char *path, uint16_t freq) {
    if (i >= AL_BEDS || bed[i].ch >= 0) return -1;
    file_t f = fs_open(path, O_RDONLY);
    if (f < 0) { printf("AL: %s missing, bed %u silent\n", path, i); return -1; }
    size_t total = fs_total(f);
    size_t alloc = (total + 31) & ~(size_t)31;
    int16_t *buf = (total >= 2 && total / 2 <= MAX_SAMPLES) ? memalign(32, alloc) : NULL;
    if (buf) memset(buf, 0, alloc);
    if (!buf || fs_read(f, buf, total) != (ssize_t)total) { free(buf); fs_close(f); printf("AL: %s unreadable or too long\n", path); return -1; }
    fs_close(f);
    uint32_t at = snd_mem_malloc(alloc);
    if (at) spu_memload(at, buf, alloc);
    free(buf);
    if (!at) { printf("AL: no sound RAM for %s\n", path); return -1; }
    int c = snd_sfx_chn_alloc();
    if (c < 0) { snd_mem_free(at); printf("AL: no channel for %s\n", path); return -1; }
    unsigned cnt = (unsigned)(total / 2);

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
    while (!ready(c, at) && w < READY_MS) { thd_sleep(1); ++w; }
    if (w >= READY_MS) { printf("AL: bed %u setup did not land, silent\n", i); snd_mem_free(at); return -1; }   /* channel kept: KOS has no channel free here */

    al_sh_kos_start(c);
    al_sh_tl(c, AL_BED_SILENT);
    al_sh_direct(c, 15, 0);                                            /* full direct level, centre: the level is TL alone */
    al_sh_send(c, 0);
    al_sh_lpf(c, 1, 4);
    al_sh_flv(c, AL_BED_OPEN);
    al_sh_rates(c, 0, 0);
    al_sh_flush_voice(c);
    uint8_t k = (uint8_t)c;
    aica_keyon_single(&k, 1);
    bed[i] = (bed_t){ c, AL_BED_SILENT, AL_BED_SILENT, AL_BED_OPEN, AL_BED_OPEN };
    printf("AL: bed %u %s %u samples, %u B at 0x%lX, looping silent\n", i, path, cnt, (unsigned)alloc, (unsigned long)at);
    return 0;
}

void al_bed_target(const uint8_t tl[AL_BEDS], const uint16_t flv[AL_BEDS]) {
    for (unsigned i = 0; i < AL_BEDS; ++i) { bed[i].tl_to = tl[i]; bed[i].flv_to = flv[i]; }
}

static int toward(int v, int to, int step) { return v < to ? (to - v > step ? v + step : to) : (v - to > step ? v - step : to); }

void al_bed_tick(uint32_t now) {
    if ((int32_t)(now - tick_next) < 0) return;
    tick_next = now + 1;
    int any = 0;
    for (unsigned i = 0; i < AL_BEDS; ++i) {                          /* slew only: the position sets the target, this just stops a step in TL */
        bed_t *b = &bed[i];
        uint8_t tl = (uint8_t)toward(b->tl, b->tl_to, AL_BED_SLEW_TL);
        uint16_t fl = (uint16_t)toward(b->flv, b->flv_to, AL_BED_SLEW_FLV);
        if (tl == b->tl && fl == b->flv) continue;
        b->tl = tl; b->flv = fl; any = 1;
        if (b->ch < 0) continue;
        al_sh_tl(b->ch, tl);
        al_sh_flv(b->ch, fl);
    }
    if (any) al_sh_flush();
}

uint8_t al_bed_tl(unsigned i) { return i < AL_BEDS ? bed[i].tl : AL_BED_SILENT; }

void al_bed_off(void) {
    uint8_t c[AL_BEDS];
    unsigned n = 0;
    for (unsigned i = 0; i < AL_BEDS; ++i) if (bed[i].ch >= 0) { al_sh_tl(bed[i].ch, AL_BED_SILENT); c[n++] = (uint8_t)bed[i].ch; }
    al_sh_flush();
    if (n) aica_keyoff_single(c, n);
}
