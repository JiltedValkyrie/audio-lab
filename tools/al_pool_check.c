/* al_pool_check.c: host check for the voice pool (al_pool.c) with KOS stand-ins (al_host_kos.h).
 *
 * Says nothing about the chip: no timing, no sound. Checks: azimuth to DIPAN / rear bus for a
 * turned listener, distance TL, start only after the setup landed, both voices of a sound in one
 * KYONEX write, at most 6 voices per KYONEX, stop at length + 30 ms, steal order (lowest
 * priority, then oldest, never a louder class), full pool, start dropped after 60 ms, missing
 * clip file = silent.
 *
 * Use: gcc -O2 -DAL_HOST -Isrc/core -Itools tools/al_pool_check.c src/core/al_pool.c
 *      src/core/al_shadow.c src/demo/walk/al_rooms_data.c src/core/al_dsp_data.c
 *      -o <scratch>/al_pool_check -lm (tools/checks.py does this); exit 0 = PASS.
 */
#include <stdio.h>
#include <string.h>
#include "al_host_kos.h"
#include <sh4zam/shz_sh4zam.h>
#include "aica_reg.h"
#include "al_shadow.h"
#include "al_pool.h"
#include "al_rooms.h"
#include "al_dsp_data.h"

static int fails;
#define CHECK(c, ...) \
    do { \
        if (!(c)) { \
            ++fails; \
            printf("  FAIL: "); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

/* ---- clock, channels, driver landing */
static uint32_t clk;
static int next_chn;
static uint32_t land_base[64];
static uint32_t land_at[64];
static int land_never;                   /* 1 = the driver never lands a setup (drop test) */
static uint16_t sa_lo[64];

/* Host sleep: advances the clock by ms. */
void thd_sleep(int ms) {
    clk += (uint32_t)ms;
}

/* Next free channel, -1 past 64. */
int snd_sfx_chn_alloc(void) {
    return next_chn < 64 ? next_chn++ : -1;
}

/* Sound memory stand-in: every block at 0x20000. */
uint32_t snd_mem_malloc(size_t n) {
    (void)n;
    return 0x20000;
}

/* Sound memory stand-in: nothing to free. */
void snd_mem_free(uint32_t at) {
    (void)at;
}

/* Sound memory stand-in: no copy. */
void spu_memload(uint32_t at, void *src, size_t n) {
    (void)at;
    (void)src;
    (void)n;
}

/* File stand-in: every clip file missing. Returns -1. */
file_t fs_open(const char *path, int mode) {
    (void)path;
    (void)mode;
    return -1;
}

/* File stand-in: size 0. */
size_t fs_total(file_t f) {
    (void)f;
    return 0;
}

/* File stand-in: read fails. Returns -1. */
ssize_t fs_read(file_t f, void *buf, size_t n) {
    (void)f;
    (void)buf;
    (void)n;
    return -1;
}

/* File stand-in: close. Returns 0. */
int fs_close(file_t f) {
    (void)f;
    return 0;
}

/* Aligned allocation stand-in: plain malloc of n bytes. */
void *memalign(size_t a, size_t n) {
    (void)a;
    return malloc(n);
}

/* Channel command stand-in: notes the channel's base and when the ARM driver lands it (2 ms
 * later, or never in the drop test). Returns 0. */
int snd_sh4_to_aica(void *packet, uint32_t size) {
    (void)size;
    aica_cmd_t *cmd = (aica_cmd_t *)packet;
    aica_channel_t *ch = (aica_channel_t *)cmd->cmd_data;
    int c = (int)cmd->cmd_id;
    land_base[c] = ch->base;
    land_at[c] = land_never ? 0xFFFFFFFFu : clk + 2u;
    return 0;
}

/* ---- aica_reg.c stand-ins */

/* Register read at byte offset off: the play position and start address words show the setup
 * once it landed; every other word 0. */
uint32_t aica_rd(uint32_t off) {
    int c = (int)(off / AICA_VOICE_STRIDE);
    uint32_t w = off % AICA_VOICE_STRIDE;
    int landed = clk >= land_at[c];
    if (w == AICA_V_PLAY) {
        return landed ? (land_base[c] >> 16) & 0x7Fu : 0x7Fu;
    }
    if (w == AICA_V_SA_LO) {
        return landed ? (land_base[c] & 0xFFFFu) : sa_lo[c];
    }
    return 0;
}

/* Register write of v at byte offset off: only the start address low word is kept. */
void aica_wr(uint32_t off, uint32_t v) {
    if (off % AICA_VOICE_STRIDE == AICA_V_SA_LO) {
        sa_lo[off / AICA_VOICE_STRIDE] = (uint16_t)v;
    }
}

static int on_calls;
static int on_max;
static int on_pair_split;
static int off_calls;
static int off_voices;
static int keyed_before_land;
static uint32_t last_off_at[64];
static uint32_t last_on_at[64];

/* Key-on stand-in for n channels chs: counts writes, group size, split pairs and keys before
 * the setup landed. Returns 0. */
int aica_keyon_single(const uint8_t *chs, unsigned n) {
    ++on_calls;
    if ((int)n > on_max) {
        on_max = (int)n;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (clk < land_at[chs[i]]) {
            ++keyed_before_land;
        }
        last_on_at[chs[i]] = clk;
        if (!(chs[i] & 1) && (i + 1 >= n || chs[i + 1] != chs[i] + 1)) {
            ++on_pair_split;
        }
    }
    return 0;
}

/* Key-off stand-in for n channels chs: notes when. Returns 0, or -1 past AICA_KEY_MAX. */
int aica_keyoff_single(const uint8_t *chs, unsigned n) {
    ++off_calls;
    off_voices += (int)n;
    for (unsigned i = 0; i < n; ++i) {
        last_off_at[chs[i]] = clk;
    }
    return n <= AICA_KEY_MAX ? 0 : -1;
}

/* ---- al_shadow.c host hooks */
typedef int g2_ctx_t;

/* Host G2 lock. Returns the context 7. */
g2_ctx_t al_host_lock(void) {
    return 7;
}

/* Host G2 unlock: nothing. */
void al_host_unlock(g2_ctx_t c) {
    (void)c;
}

/* Host register write: dropped. */
void al_host_write(uint32_t off, uint32_t v) {
    (void)off;
    (void)v;
}

/* Host FIFO wait: nothing. */
void al_host_fifo_wait(void) {
}

/* Listener at plan point (x, y) m facing yaw rad, the rest 0. */
static al_listener_t L(float x, float y, float yaw) {
    al_listener_t l;
    memset(&l, 0, sizeof(l));
    l.x = x;
    l.y = y;
    l.yaw = yaw;
    return l;
}

/* Runs ms ticks of 1 ms with mix m; listener l passed on the first. */
static void run(const al_listener_t *l, const al_mix_t *m, uint32_t ms) {
    for (uint32_t i = 0; i < ms; ++i) {
        al_pool_tick(i == 0 ? l : NULL, m, clk);
        thd_sleep(1);
    }
}

/* Runs every check. Returns 0 on PASS, 1 on FAIL. */
int main(void) {
    printf("al_pool host check (stand-ins, no chip)\n");
    CHECK(al_pool_init() == 0, "pool init");
    al_clip_t clip = { 0x20000, 22050, 22050 };                       /* 1.000 s */
    al_mix_t mix = { 1, 13 };
    al_listener_t lis = L(0, 0, 0);

    /* azimuth: listener at the origin, facing +y (yaw 0), then turned to face -x (yaw +90 deg) */
    struct {
        float yaw;
        float x;
        float y;
        const char *what;
        int want_pan;
        int want_bus;
    } az[] = {
        { 0.0f, 0, 3, "ahead", -1, 0 },
        { 0.0f, 3, 0, "right", 0x0F, AL_BUS_RS },
        { 0.0f, -3, 0, "left", 0x1F, AL_BUS_LS },
        { 0.0f, 0, -3, "behind", -1, AL_BUS_CS },
        { SHZ_F_PI / 2, 0, 3, "yaw +90, source +y = right", 0x0F, AL_BUS_RS },
        { SHZ_F_PI / 2, -3, 0, "yaw +90, source -x = ahead", -1, 0 },
    };
    printf("azimuth (DIPAN 0x0F full right, 0x1F full left per KOS calc_aica_pan; "
           "rear bus 1 Cs, 2 Ls, 3 Rs):\n");
    for (unsigned i = 0; i < sizeof(az) / sizeof(az[0]); ++i) {
        lis = L(0, 0, az[i].yaw);
        int s = al_pool_play(&clip, 1, az[i].x, az[i].y, 0, 0, 0, clk);
        run(&lis, &mix, 5);
        uint16_t d = al_sh_get(2 * s, AL_SH_DIRECT);
        uint16_t snd = al_sh_get(2 * s, AL_SH_SEND);
        uint16_t feed = al_sh_get(2 * s + 1, AL_SH_SEND);
        printf("  %-28s slot %d: direct DISDL %2u DIPAN 0x%02X, rear send bus %u level %2u, "
               "feed voice bus %u level %2u\n",
               az[i].what, s, d >> 8, d & 0x1F, snd & 0xF, snd >> 4, feed & 0xF, feed >> 4);
        if (az[i].want_pan >= 0) {
            CHECK((d & 0x1F) == az[i].want_pan, "%s: DIPAN 0x%02X", az[i].what, d & 0x1F);
        } else {
            CHECK((d & 0x1F) == 0 || (d >> 8) == 0, "%s: not centred (DIPAN 0x%02X)",
                  az[i].what, d & 0x1F);
        }
        CHECK((snd & 0xF) == (unsigned)az[i].want_bus || (az[i].want_bus == 0 && (snd >> 4) == 0),
              "%s: rear bus %u", az[i].what, snd & 0xF);
        CHECK(feed == ((13u << 4) | AL_BUS_FEED), "%s: feed word 0x%04X", az[i].what, feed);
        run(&lis, &mix, 1100);                                         /* let it end */
    }

    /* distance: TL of the direct voice at 1, 2, 4, 8, 16 m ahead, trim 10 */
    printf("distance (16 TL units a doubling past 1 m, trim 10; feed voice half the distance "
           "part):\n");
    lis = L(0, 0, 0);
    const float dist[5] = { 1, 2, 4, 8, 16 };
    for (int i = 0; i < 5; ++i) {
        int s = al_pool_play(&clip, 1, 0, dist[i], 0, 10, 0, clk);
        run(&lis, &mix, 5);
        unsigned tla = al_sh_get(2 * s, AL_SH_LPF) >> 8;
        unsigned tlb = al_sh_get(2 * s + 1, AL_SH_LPF) >> 8;
        printf("  %5.1f m: direct TL %3u, feed TL %3u\n", dist[i], tla, tlb);
        CHECK(tla == 10u + 16u * (unsigned)i, "TL at %.0f m is %u, want %u",
              dist[i], tla, 10u + 16u * (unsigned)i);
        CHECK(tlb == 10u + 8u * (unsigned)i, "feed TL at %.0f m is %u, want %u",
              dist[i], tlb, 10u + 8u * (unsigned)i);
        run(&lis, &mix, 1100);
    }

    /* start and stop timing, key-on grouping */
    printf("start / stop:\n");
    on_calls = on_max = on_pair_split = off_calls = keyed_before_land = 0;
    uint32_t t0 = clk;
    int s = al_pool_play(&clip, 1, 0, 2, 0, 0, 0, clk);
    run(&lis, &mix, 1);
    CHECK(on_calls == 0, "keyed before the setup landed");
    run(&lis, &mix, 5);
    CHECK(on_calls == 1, "one KYONEX for the sound (got %d)", on_calls);
    run(&lis, &mix, 1100);
    uint32_t keyed = last_on_at[2 * s];                               /* from the key-on stand-in */
    uint32_t stop = last_off_at[2 * s];
    printf("  keyed at +%u ms (setup lands at +2), keyed off at +%u ms after key-on "
           "(length 1000 ms + 30)\n", keyed - t0, stop - keyed);
    CHECK(stop - keyed == 1030u, "stop at +%u ms after key-on, want 1030", stop - keyed);
    CHECK(last_off_at[2 * s + 1] == stop, "feed voice stopped in another write");
    CHECK(keyed_before_land == 0, "%d voices keyed before their setup landed", keyed_before_land);

    /* full pool: 12 sounds in one tick -> 24 voices, at most 6 per KYONEX, pairs never split */
    printf("full pool:\n");
    on_calls = on_max = on_pair_split = 0;
    int got = 0;
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) {
        got += al_pool_play(&clip, 1, 0, 2, 0, 0, 0, clk) >= 0;
    }
    run(&lis, &mix, 5);
    printf("  %d of %d started, playing %u, KYONEX writes %d, most voices in one %d, "
           "pairs split %d\n",
           got, AL_POOL_SOUNDS, al_pool_playing(), on_calls, on_max, on_pair_split);
    CHECK(got == AL_POOL_SOUNDS && al_pool_playing() == AL_POOL_SOUNDS, "full pool start");
    CHECK(on_max <= (int)AICA_KEY_MAX && on_pair_split == 0, "KYONEX grouping");

    /* steal order: pool full of steps started 1 ms apart (above: same ms, so restart staggered) */
    printf("steal:\n");
    al_pool_all_off();
    uint32_t start[AL_POOL_SOUNDS];
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) {
        start[i] = clk;
        al_pool_play(&clip, 1, 0, 2, 0, 0, 0, clk);
        run(&lis, &mix, 3);
    }
    (void)start;
    int a = al_pool_play(&clip, 1, 0, 2, 0, 0, 0, clk);        /* all steps: oldest (slot 0) */
    CHECK(a == 0, "step steals slot %d, want 0 (oldest)", a);
    run(&lis, &mix, 3);
    int b = al_pool_play(&clip, 3, 0, 2, 0, 0, 0, clk);        /* lowest priority, oldest: 1 */
    CHECK(b == 1, "shot steals slot %d, want 1", b);
    run(&lis, &mix, 3);
    for (int i = 0; i < AL_POOL_SOUNDS; ++i) {
        al_pool_play(&clip, 3, 0, 2, 0, 0, 0, clk);
        run(&lis, &mix, 3);
    }
    int c = al_pool_play(&clip, 1, 0, 2, 0, 0, 0, clk);        /* all shots: a step may not steal */
    int d = al_pool_play(&clip, 2, 0, 2, 0, 0, 0, clk);        /* nor a hit */
    printf("  step steals %d (want 0), shot steals %d (want 1), step into a pool of shots %d "
           "(want -1), hit %d (want -1)\n", a, b, c, d);
    CHECK(c == -1 && d == -1, "a quieter class stole a shot");

    /* a setup that never lands is dropped after 60 ms; a missing clip file is silent */
    printf("drop / missing:\n");
    al_pool_all_off();
    land_never = 1;
    int e = al_pool_play(&clip, 1, 0, 2, 0, 0, 0, clk);
    run(&lis, &mix, 59);
    unsigned p59 = al_pool_playing();
    run(&lis, &mix, 3);
    unsigned p62 = al_pool_playing();
    land_never = 0;
    printf("  slot %d: in the pool at 59 ms %u, at 62 ms %u (dropped after 60 ms)\n", e, p59, p62);
    CHECK(p59 == 1 && p62 == 0, "drop timing");
    al_clip_t miss;
    int r = al_clip_load(&miss, "/cd/NOFILE.PCM", 22050, AL_GAIN_ONE);
    int q = al_pool_play(&miss, 3, 0, 2, 0, 0, 0, clk);
    printf("  missing file: load %d, base 0x%lX, play %d (want -1, 0, -1)\n",
           r, (unsigned long)miss.base, q);
    CHECK(r == -1 && miss.base == 0 && q == -1, "missing clip");
    int16_t g1[2] = { 1234, -1234 };
    int16_t g2[2] = { 1234, -1234 };
    int16_t g4[4] = { 8000, 20000, -20000, -9000 };
    int16_t g5[4] = { 8000, 20000, -20000, -9000 };
    al_pcm_gain(g1, 2, AL_GAIN_ONE);
    al_pcm_gain(g2, 2, AL_GAIN_X2);
    al_pcm_gain(g4, 4, AL_GAIN_X4);
    al_pcm_gain(g5, 4, AL_GAIN_X2);
    printf("  load gain: x1 %d %d, x2 %d %d, x4 8000 -> %d, x2 20000 -> %d, -20000 -> %d, "
           "x4 -9000 -> %d\n", g1[0], g1[1], g2[0], g2[1], g4[0], g5[1], g5[2], g4[3]);
    CHECK(g1[0] == 1234 && g1[1] == -1234, "gain x1 identity");
    CHECK(g2[0] == 2468 && g2[1] == -2468, "gain x2 exact");
    CHECK(g4[0] == 32000, "gain x4 in range");
    CHECK(g5[1] == 32767 && g5[2] == -32768 && g4[3] == -32768, "gain held at full scale");

    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
