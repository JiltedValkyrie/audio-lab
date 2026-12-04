/* Host check for the ambient bed blend by position (src/demo/walk/walk_bed.c) and the bed slew (src/core/al_bed.c). Says nothing about the chip: no sound.
 * 1. Sweep the listener across each opening whose two rooms have different beds, 0.1 m steps over +-2.5 m: t, equal-power gains, bed TL per step;
 *    gains monotonic, power sum 1 (no dip), the same TL walking back at the same spot (reversible), standing still holds.
 * 2. Walk at 1.4 m/s across the hall door with the 1 ms al_bed slew: the largest TL change in 1 ms, the TL the slew lags the target by.
 * 3. The old time ramp (300 ms, 10 steps, linear in TL from 255 / to 255) for comparison: the level of both beds a step.
 * Build: gcc -O2 -DAL_HOST -Isrc/core -Isrc/demo/walk -Itools tools/al_bed_check.c src/demo/walk/walk_bed.c src/core/al_bed.c src/demo/walk/level_data.c src/demo/walk/al_rooms_data.c -o <scratch>/al_bed_check -lm
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "al_host_kos.h"
#include "al_shadow.h"
#include "al_rooms.h"
#include "level_data.h"
#include "walk_bed.h"

/* stand-ins al_bed.c links against: no bed is loaded here, so none of these run in the checks */
file_t fs_open(const char *p, int m) { (void)p; (void)m; return -1; }
size_t fs_total(file_t f) { (void)f; return 0; }
ssize_t fs_read(file_t f, void *b, size_t n) { (void)f; (void)b; (void)n; return -1; }
int fs_close(file_t f) { (void)f; return 0; }
void *memalign(size_t a, size_t n) { (void)a; return malloc(n); }
int snd_sfx_chn_alloc(void) { return -1; }
uint32_t snd_mem_malloc(size_t n) { (void)n; return 0; }
void snd_mem_free(uint32_t a) { (void)a; }
void spu_memload(uint32_t a, void *s, size_t n) { (void)a; (void)s; (void)n; }
void thd_sleep(int ms) { (void)ms; }
int snd_sh4_to_aica(void *p, uint32_t n) { (void)p; (void)n; return 0; }
uint32_t aica_rd(uint32_t o) { (void)o; return 0; }
void aica_wr(uint32_t o, uint32_t v) { (void)o; (void)v; }
int aica_keyon_single(const uint8_t *c, unsigned n) { (void)c; (void)n; return 0; }
int aica_keyoff_single(const uint8_t *c, unsigned n) { (void)c; (void)n; return 0; }
void al_sh_kos_start(int c) { (void)c; }
void al_sh_tl(int c, int t) { (void)c; (void)t; }
void al_sh_direct(int c, int d, int p) { (void)c; (void)d; (void)p; }
void al_sh_send(int c, uint16_t w) { (void)c; (void)w; }
void al_sh_lpf(int c, int o, int q) { (void)c; (void)o; (void)q; }
void al_sh_flv(int c, uint16_t f) { (void)c; (void)f; }
void al_sh_rates(int c, uint16_t a, uint16_t b) { (void)c; (void)a; (void)b; }
unsigned al_sh_flush(void) { return 0; }
unsigned al_sh_flush_voice(int c) { (void)c; return 0; }

static int fails;

static int room_at(float x, float y) {                     /* the game's order: first plan hit wins (lv_room_order) */
    for (int k = 0; k < lv_room_count; ++k) {
        int r = lv_room_order[k];
        const float *p = lv_room[r].plan;
        if (x >= p[0] && x <= p[2] && y >= p[1] && y <= p[3]) return r;
    }
    return -1;
}

static float db(uint8_t tl) { return tl == AL_BED_SILENT ? -99.0f : -0.375f * tl; }

static void sweep(int k) {
    const lv_edge_t *e = &lv_edge[k];
    int ba = al_bed_rooms[e->a].bed, bb = al_bed_rooms[e->b].bed;
    float mx = (e->x0 + e->x1) * 0.5f, my = (e->y0 + e->y1) * 0.5f;
    float nx = -(e->y1 - e->y0), ny = e->x1 - e->x0, L = sqrtf(nx * nx + ny * ny);
    nx /= L; ny /= L;
    const float *pb = lv_room[e->b].plan;
    if (((pb[0] + pb[2]) * 0.5f - mx) * nx + ((pb[1] + pb[3]) * 0.5f - my) * ny < 0) { nx = -nx; ny = -ny; }
    printf("\nopening %d: %s (bed %d) -> %s (bed %d), centre line, s = metres past the line toward %s\n", k, lv_room[e->a].id, ba, lv_room[e->b].id, bb, lv_room[e->b].id);
    printf("    s     room  t      g_a    g_b    power   TL bed%d  TL bed%d   dB bed%d  dB bed%d\n", ba, bb, ba, bb);
    uint8_t fwd[51][AL_BEDS];
    float prev_ga = 2.0f, prev_gb = -1.0f;
    for (int i = 0; i <= 50; ++i) {
        float s = -2.5f + 0.1f * i, x = mx + s * nx, y = my + s * ny;
        int r = room_at(x, y);
        walk_bed_t o;
        walk_bed_eval(x, y, r, &o);
        float ga = cosf(o.t * 3.14159265f * 0.5f), gb = sinf(o.t * 3.14159265f * 0.5f);
        if (o.rb < 0) { ga = (r == e->b) ? 0.0f : 1.0f; gb = 1.0f - ga; }   /* past the band: all of the room the listener is in */
        else if (o.rb != e->b) { ga = 1; gb = 0; }           /* another opening nearer: not this one's blend */
        memcpy(fwd[i], o.tl, AL_BEDS);
        if (r < 0) continue;                                  /* outside the level (past a narrow room): not a crossing */
        if (ga > prev_ga + 1e-6f || gb < prev_gb - 1e-6f) { ++fails; printf("  NOT MONOTONIC at s %.1f\n", s); }
        prev_ga = ga; prev_gb = gb;
        if (i % 5 == 0 || (o.t > 0.0f && o.t < 1.0f && i % 2 == 0))
            printf("  %+5.1f  %-4s  %.3f  %.3f  %.3f  %.3f   %3u      %3u      %6.1f   %6.1f\n", s, r >= 0 ? lv_room[r].id : "-", o.t, ga, gb, ga * ga + gb * gb, o.tl[ba], o.tl[bb], db(o.tl[ba]), db(o.tl[bb]));
    }
    int back_diff = 0;                                      /* walk back: same spot, same levels */
    for (int i = 50; i >= 0; --i) {
        float s = -2.5f + 0.1f * i, x = mx + s * nx, y = my + s * ny;
        walk_bed_t o;
        walk_bed_eval(x, y, room_at(x, y), &o);
        if (memcmp(fwd[i], o.tl, AL_BEDS)) ++back_diff;
        walk_bed_t o2;                                      /* standing still: same answer twice */
        walk_bed_eval(x, y, room_at(x, y), &o2);
        if (memcmp(o.tl, o2.tl, AL_BEDS)) ++back_diff;
    }
    printf("  walking back: %d spots differ (expect 0); standing still holds\n", back_diff);
    fails += back_diff;
}

static void walk_slew(int k) {
    const lv_edge_t *e = &lv_edge[k];
    float mx = (e->x0 + e->x1) * 0.5f, my = (e->y0 + e->y1) * 0.5f;
    int ba = al_bed_rooms[e->a].bed, bb = al_bed_rooms[e->b].bed;
    float dir = ((lv_room[e->b].plan[1] + lv_room[e->b].plan[3]) * 0.5f > my) ? 1.0f : -1.0f;   /* the hall door is a y line: walk a -> b */
    walk_bed_t o;
    walk_bed_eval(mx, my - 3.0f * dir, room_at(mx, my - 3.0f * dir), &o);
    al_bed_target(o.tl, o.flv);
    for (uint32_t ms = 0; ms < 2000; ++ms) al_bed_tick(ms);    /* settle */
    int maxstep = 0, maxlag = 0;
    uint8_t last[AL_BEDS];
    for (unsigned i = 0; i < AL_BEDS; ++i) last[i] = al_bed_tl(i);
    for (uint32_t ms = 2000; ms < 2000 + 6000 / 1.4f + 0.5f; ++ms) {
        float y = my - 3.0f * dir + dir * 1.4f * (ms - 2000) / 1000.0f;
        if (ms % 16 == 0) { walk_bed_eval(mx, y, room_at(mx, y), &o); al_bed_target(o.tl, o.flv); }   /* listener at 60 Hz */
        al_bed_tick(ms);
        for (unsigned i = 0; i < AL_BEDS; ++i) {
            int d = abs((int)al_bed_tl(i) - (int)last[i]), lag = abs((int)al_bed_tl(i) - (int)o.tl[i]);
            if (d > maxstep) maxstep = d;
            if (lag > maxlag && al_bed_tl(i) < 150 && o.tl[i] < 150) maxlag = lag;
            last[i] = al_bed_tl(i);
        }
        if ((ms - 2000) % 250 == 0)
            printf("  %5u ms  pos %+5.2f m  TL bed%d %3u  bed%d %3u\n", ms - 2000, (y - my) * dir, ba, al_bed_tl(ba), bb, al_bed_tl(bb));
    }
    printf("  1.4 m/s: largest TL change in 1 ms %d (limit %u = 0.375 dB), largest lag behind the position target %d TL (both under TL 150, about -26 dB under the bed: the band-edge entry from silence is not counted)\n", maxstep, AL_BED_SLEW_TL, maxlag);
    if (maxstep > (int)AL_BED_SLEW_TL) ++fails;
}

/* reverb COEF along a straight walk: largest change of any word per 0.1 m step, against the largest spread of that word over the whole walk; class swaps */
static void rev_walk(const char *name, float x0, float y0, float x1, float y1) {
    uint16_t prev[AL_DSP_STEPS], c[AL_DSP_STEPS];
    float sdb_prev = 0.0f, maxsdb = 0.0f;
    int lo[AL_DSP_STEPS], hi[AL_DSP_STEPS], maxstep = 0, maxword = -1, cls_prev = -1, swaps = 0, have = 0;
    int n = (int)(sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)) / 0.1f + 0.5f);
    printf("\nreverb, %s, %d steps of 0.1 m:\n", name, n);
    for (int i = 0; i <= n; ++i) {
        float x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n;
        int r = room_at(x, y);
        walk_bed_t o;
        uint8_t send = 0;
        walk_bed_eval(x, y, r, &o);
        uint8_t ftl = 0;
        int cls = walk_rev_mix(&o, cls_prev, c, &send, &ftl);
        float sdb = cls < 0 ? sdb_prev : 3.0f * ((int)send - 15) - 0.375f * ftl;   /* feed level, dB re IMXL 15 */
        if (have && cls == cls_prev && fabsf(sdb - sdb_prev) > maxsdb) maxsdb = fabsf(sdb - sdb_prev);
        sdb_prev = sdb;
        if (cls < 0) continue;
        if (have && cls != cls_prev) { ++swaps; printf("  class %d -> %d at %+.1f %+.1f (%s)\n", cls_prev, cls, x, y, r >= 0 ? lv_room[r].id : "-"); }
        for (unsigned k = 0; k < AL_DSP_STEPS; ++k) {
            int v = (c[k] & 0x1000) ? (int)c[k] - 0x2000 : (int)c[k];
            if (!have) lo[k] = hi[k] = v;
            if (v < lo[k]) lo[k] = v;
            if (v > hi[k]) hi[k] = v;
            if (have && cls == cls_prev) {
                int p = (prev[k] & 0x1000) ? (int)prev[k] - 0x2000 : (int)prev[k], d = abs(v - p);
                if (d > maxstep) { maxstep = d; maxword = (int)k; }
            }
        }
        if (i % 5 == 0) printf("  %+5.1f %+5.1f  %-4s  rooms in reach %u  COEF[20] %5d  send %u + TL %2u = %6.2f dB\n", x, y, r >= 0 ? lv_room[r].id : "-", o.rev_n, (c[20] & 0x1000) ? (int)c[20] - 0x2000 : (int)c[20], send, ftl, sdb);
        memcpy(prev, c, sizeof(prev));
        cls_prev = cls; have = 1;
    }
    int spread = maxword >= 0 ? hi[maxword] - lo[maxword] : 0;
    printf("  largest COEF step in 0.1 m: %d (word %d, its spread over the walk %d = %.1f %%), class swaps %d, largest feed step in 0.1 m (same class) %.3f dB\n", maxstep, maxword, spread, spread ? 100.0f * maxstep / spread : 0.0f, swaps, maxsdb);
    if (maxsdb > 0.75f + 1e-4f) { ++fails; printf("  FEED STEP over 0.75 dB\n"); }
    if (spread && maxstep * 5 > spread) { ++fails; printf("  COEF STEP over 20 %% of the spread\n"); }
}

static void old_ramp(void) {
    printf("\nold time ramp (al_bed_go, 300 ms, linear in TL), corridor bed 84 -> 255, hall bed 255 -> 80:\n  ms    out TL  out dB   in TL  in dB\n");
    for (int k = 0; k <= 10; ++k) {
        int o = 84 + (255 - 84) * k / 10, n = 255 + (80 - 255) * k / 10;
        printf("  %3d   %3d   %6.1f    %3d   %6.1f\n", k * 30, o, o >= 255 ? -99.0 : -0.375 * o, n, n >= 255 ? -99.0 : -0.375 * n);
    }
}

int main(void) {
    printf("ambient beds by position, band +-%.1f m, equal power\n", WALK_BED_BAND_M);
    for (int k = 0; k < lv_edge_count; ++k)
        if (al_bed_rooms[lv_edge[k].a].bed != al_bed_rooms[lv_edge[k].b].bed) sweep(k);
    for (int k = 0; k < lv_edge_count; ++k)
        if (lv_edge[k].portal == 1) { printf("\nslew, walking through opening %d (hall door) at 1.4 m/s, 1 ms ticks:\n", k); walk_slew(k); }
    rev_walk("junction along x = 0 (C08 -> J06 -> C07)", 0.0f, -4.0f, 0.0f, 4.0f);
    rev_walk("junction along y = 0 (C09 -> J06 -> C10)", -4.0f, 0.0f, 4.0f, 0.0f);
    rev_walk("hall door forward (C07 -> R01)", 0.0f, 16.0f, 0.0f, 22.0f);
    rev_walk("hall door back (R01 -> C07)", 0.0f, 22.0f, 0.0f, 16.0f);
    old_ramp();
    printf("\n%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
