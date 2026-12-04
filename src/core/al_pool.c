/* Audio Lab voice pool, see al_pool.h. KOS path: snd_sfx_chn_alloc, snd_mem_malloc, spu_memload, snd_sh4_to_aica (AICA_CMD_CHAN + AICA_CH_START_DELAY),
 * fs_open / fs_read; register words through al_shadow.c (g2_lock / g2_write_32_raw / g2_fifo_wait); key on and off through aica_reg.c. Maths: SH4ZAM. */
#include <stdio.h>
#include <string.h>
#ifdef AL_HOST
#include "al_host_kos.h"                 /* host check (tools/al_pool_check.c): KOS and SH4ZAM stand-ins, says nothing about the chip */
#else
#include <malloc.h>
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/aica_comm.h>
#include <dc/spu.h>
#endif
#include <sh4zam/shz_sh4zam.h>
#include "aica_reg.h"
#include "al_shadow.h"
#include "al_pool.h"
#include "al_rooms.h"
#include "al_dsp_data.h"

#define NV            (2 * AL_POOL_SOUNDS)
#define READY_MS      60u           /* the ARM driver lands a setup within a few ms; past this the start is dropped */
#define STOP_GRACE_MS 30u
#define MAX_SAMPLES   65534u
#define SMP_MARGIN    64u
#define TL_PER_DOUBLING 16.0f       /* 6 dB a doubling of distance at the working 0.375 dB a TL unit (AICA-052 DISPUTED: the spike LEVEL block measures it) */
#define TL_DIST_MAX   160u
#define NEAR_M        1.0f          /* no distance loss inside 1 m */

enum { S_FREE, S_SETUP, S_KEY, S_PLAY };

typedef struct {
    const al_clip_t *clip;
    float x, y, z;
    uint32_t t0, stop_ms;
    uint16_t flv;
    uint8_t state, prio, tl, pad;
} slot_t;                                /* 32 B */

static slot_t slot[AL_POOL_SOUNDS];
static int chn[NV];
static al_listener_t lis;
static int have_lis;
static unsigned dropped_starts;

int al_pool_init(void) {
    for (int i = 0; i < NV; ++i) {
        chn[i] = snd_sfx_chn_alloc();
        if (chn[i] < 0) { printf("AL: pool got %d of %d channels\n", i, NV); return -1; }
        al_sh_kos_start(chn[i]);
    }
    memset(slot, 0, sizeof(slot));
    return 0;
}

int al_clip_load(al_clip_t *c, const char *path, uint16_t freq) {
    memset(c, 0, sizeof(*c));
    file_t f = fs_open(path, O_RDONLY);
    if (f < 0) return -1;
    size_t total = fs_total(f);
    size_t alloc = (total + SMP_MARGIN + 31) & ~(size_t)31;           /* zero margin after the last sample, as the Knock */
    int16_t *buf = (total >= 2 && total / 2 <= MAX_SAMPLES) ? memalign(32, alloc) : NULL;
    if (buf) memset(buf, 0, alloc);
    if (!buf || fs_read(f, buf, total) != (ssize_t)total) { free(buf); fs_close(f); printf("AL: %s unreadable or too long\n", path); return -1; }
    fs_close(f);
    unsigned cnt = (unsigned)(total / 2);
    for (unsigned k = 0; k < AL_FADE_N && k < cnt; ++k) {             /* 2 ms raised-cosine edges, the Knock's Q15 table: base wave otherwise as is */
        buf[k] = (int16_t)(((int32_t)buf[k] * al_fade[k]) >> 15);
        buf[cnt - 1 - k] = (int16_t)(((int32_t)buf[cnt - 1 - k] * al_fade[k]) >> 15);
    }
    uint32_t at = snd_mem_malloc(alloc);
    if (at) spu_memload(at, buf, alloc);
    free(buf);
    if (!at) { printf("AL: no sound RAM for %s\n", path); return -1; }
    c->base = at;
    c->count = cnt;
    c->freq = freq;
    printf("AL: %s %u samples, %u B at 0x%lX\n", path, cnt, (unsigned)alloc, (unsigned long)at);
    return 0;
}

static void voice_setup(int c, const al_clip_t *s) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    aica_wr(AICA_VOICE_OFF(c, AICA_V_SA_LO), 0xFFFF);                  /* poison: a stale SA match cannot pass ready() */
    memset(tmp, 0, sizeof(tmp));
    cmd->cmd = AICA_CMD_CHAN;
    cmd->timestamp = 0;
    cmd->size = AICA_CMDSTR_CHANNEL_SIZE;
    cmd->cmd_id = c;
    ch->cmd = AICA_CH_CMD_START | AICA_CH_START_DELAY;
    ch->base = s->base;
    ch->type = AICA_SM_16BIT;
    ch->length = s->count;
    ch->loop = 0;
    ch->loopstart = 0;
    ch->loopend = s->count;
    ch->freq = s->freq;
    ch->vol = 255;
    ch->pan = 128;
    snd_sh4_to_aica(tmp, cmd->size);
    al_sh_kos_start(c);
}

static int ready(int c, const al_clip_t *s) {
    uint32_t play = aica_rd(AICA_VOICE_OFF(c, AICA_V_PLAY));
    return (play & AICA_PLAY_KYONB) == 0 && (play & 0x7F) == ((s->base >> 16) & 0x7F) &&
           aica_rd(AICA_VOICE_OFF(c, AICA_V_SA_LO)) == (s->base & 0xFFFF);
}

static void key_off(const int *idx, unsigned n) {   /* slot voice indices -> channels, one KYONEX per 6 */
    uint8_t c[AICA_KEY_MAX];
    unsigned k = 0;
    for (unsigned i = 0; i < n; ++i) {
        c[k++] = (uint8_t)chn[idx[i]];
        if (k == AICA_KEY_MAX) { aica_keyoff_single(c, k); k = 0; }
    }
    if (k) aica_keyoff_single(c, k);
}

int al_pool_play(const al_clip_t *c, uint8_t prio, float x, float y, float z, uint8_t tl, uint16_t flv, uint32_t now) {
    if (!c || !c->base) return -1;
    int best = -1;
    for (int i = 0; i < AL_POOL_SOUNDS; ++i)
        if (slot[i].state == S_FREE) { best = i; break; }
    if (best < 0) {                                                    /* steal: lowest priority, then oldest; never a louder class */
        for (int i = 0; i < AL_POOL_SOUNDS; ++i) {
            if (slot[i].prio > prio) continue;
            if (best < 0 || slot[i].prio < slot[best].prio || (slot[i].prio == slot[best].prio && (int32_t)(slot[i].t0 - slot[best].t0) < 0)) best = i;
        }
        if (best < 0) return -1;
        if (slot[best].state == S_PLAY) { int v[2] = { 2 * best, 2 * best + 1 }; key_off(v, 2); }
    }
    slot_t *s = &slot[best];
    s->clip = c;
    s->x = x; s->y = y; s->z = z;
    s->prio = prio;
    s->tl = tl;
    s->flv = flv;
    s->t0 = now;
    s->state = S_SETUP;
    voice_setup(chn[2 * best], c);
    voice_setup(chn[2 * best + 1], c);
    return best;
}

/* Shadow words of one sound for the current listener: azimuth -> al_pan entry, distance -> TL. Voice A direct (+ rear bus), voice B reverb feed. */
static void place(int i, const al_mix_t *mix) {
    slot_t *s = &slot[i];
    int a = chn[2 * i], b = chn[2 * i + 1];
    unsigned idx = AL_PAN_N / 2, tld = 0;
    if (have_lis) {
        float dx = s->x - lis.x, dy = s->y - lis.y, dz = s->z - lis.z;
        idx = al_pan_index(dx, dy, lis.yaw);     /* own feet: ahead */
        float d = shz_sqrtf(shz_mag_sqr3f(dx, dy, dz));
        if (d > NEAR_M) {
            float t = TL_PER_DOUBLING * shz_log2f(d / NEAR_M);
            tld = t >= (float)TL_DIST_MAX ? TL_DIST_MAX : (unsigned)t;
        }
    }
    const al_pan_t *p = &al_pan[idx];
    unsigned tl = s->tl + tld;
    if (tl > 255u) tl = 255u;
    if (mix->dsp) {
        al_sh_direct(a, p->disdl, p->dipan);
        al_sh_send(a, p->rim ? (uint16_t)((p->rim << 4) | p->rbus) : 0u);
    } else {
        al_sh_direct(a, p->fdl, p->fdp);
        al_sh_send(a, 0);
    }
    al_sh_tl(a, (int)tl);
    al_sh_direct(b, 0, 0);
    al_sh_send(b, mix->dsp && mix->feed ? (uint16_t)((mix->feed << 4) | AL_BUS_FEED) : 0u);
    unsigned tlb = s->tl + tld / 2u + mix->feed_tl;                                   /* the room keeps more of a far sound than the direct path (ESTIMATE, design) */
    al_sh_tl(b, (int)(tlb > 255u ? 255u : tlb));
    for (int v = 0; v < 2; ++v) {
        int c = v ? b : a;
        if (s->flv) { al_sh_lpf(c, 1, AL_LPF_Q); al_sh_flv(c, s->flv); al_sh_rates(c, 0, 0); }
        else al_sh_lpf(c, 0, 0);
    }
}

void al_pool_tick(const al_listener_t *l, const al_mix_t *mix, uint32_t now) {
    if (l) { lis = *l; have_lis = 1; }
    int dirty = 0;
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) {                         /* setups that landed: place, then key below */
        slot_t *s = &slot[i];
        if (s->state != S_SETUP) continue;
        if (ready(chn[2 * i], s->clip) && ready(chn[2 * i + 1], s->clip)) { place(i, mix); s->state = S_KEY; dirty = 1; }
        else if (now - s->t0 > READY_MS) { s->state = S_FREE; if (dropped_starts++ < 4) printf("AL: a start did not land in %u ms, dropped\n", READY_MS); }
    }
    if (l)
        for (int i = 0; i < AL_POOL_SOUNDS; ++i)
            if (slot[i].state == S_PLAY) { place(i, mix); dirty = 1; }
    if (dirty) al_sh_flush();
    uint8_t on[AICA_KEY_MAX];
    unsigned n = 0;
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) {                         /* key on: both voices of a sound in the same KYONEX write */
        slot_t *s = &slot[i];
        if (s->state != S_KEY) continue;
        on[n++] = (uint8_t)chn[2 * i];
        on[n++] = (uint8_t)chn[2 * i + 1];
        s->state = S_PLAY;
        s->stop_ms = now + s->clip->count * 1000u / s->clip->freq + STOP_GRACE_MS;
        if (n == AICA_KEY_MAX) { aica_keyon_single(on, n); n = 0; }
    }
    if (n) aica_keyon_single(on, n);
    int off[NV];
    unsigned m = 0;
    for (int i = 0; i < AL_POOL_SOUNDS; ++i)
        if (slot[i].state == S_PLAY && (int32_t)(now - slot[i].stop_ms) >= 0) { off[m++] = 2 * i; off[m++] = 2 * i + 1; slot[i].state = S_FREE; }
    if (m) key_off(off, m);
}

/* Milliseconds from now (audio-thread ms) until al_pool_tick has work: 1 while a start waits for
 * the AICA to take its setup (no event says when), the time to the next key off of a playing
 * sound, AL_WAIT_FOREVER when every slot is free. */
uint32_t al_pool_due_ms(uint32_t now) {
    uint32_t due = AL_WAIT_FOREVER;
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) {
        const slot_t *s = &slot[i];
        uint32_t d = AL_WAIT_FOREVER;
        if (s->state == S_SETUP || s->state == S_KEY) {
            d = 1u;
        } else if (s->state == S_PLAY) {
            d = (int32_t)(s->stop_ms - now) > 0 ? s->stop_ms - now : 0u;
        }
        if (d < due) {
            due = d;
        }
    }
    return due;
}

void al_pool_all_off(void) {
    static const uint8_t ramp[6] = { 0x18, 0x30, 0x50, 0x80, 0xC0, 0xFF };
    for (int r = 0; r < 6; ++r) {
        for (int i = 0; i < NV; ++i) al_sh_tl(chn[i], ramp[r]);
        al_sh_flush();
        thd_sleep(5);
    }
    int all[NV];
    for (int i = 0; i < NV; ++i) all[i] = i;
    key_off(all, NV);
    thd_sleep(5);
    for (int i = 0; i < NV; ++i) al_sh_tl(chn[i], 0);
    al_sh_flush();
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) slot[i].state = S_FREE;
}

unsigned al_pool_playing(void) {
    unsigned n = 0;
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) n += slot[i].state != S_FREE;
    return n;
}
