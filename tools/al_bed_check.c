/* al_bed_check.c: host check for the ambient beds by position and the bed slew.
 *
 * Checks walk_bed.c and al_bed.c on the host; says nothing about the chip: no sound.
 * 1. Sweep the listener across each opening whose two rooms have different beds, 0.1 m steps
 *    over +-2.5 m: t, equal-power gains, bed TL per step; gains monotonic, power sum 1 (no dip),
 *    the same TL walking back at the same spot (reversible), standing still holds.
 * 2. Walk at 1.4 m/s across the hall door with the 1 ms al_bed slew: the largest TL change in
 *    1 ms, the TL the slew lags the target by.
 * 3. The reverb COEF and feed level along straight walks: step per 0.1 m against the spread.
 * 4. Outdoor beds (walk_out_eval): inside and outside power add to 1 per source across the yard
 *    opening, no TL jump over 6 a 0.1 m step near the source, spot levels by the area-source law,
 *    deep in the yard only the inside bed, the wind's direction steady on the junction midline.
 * 5. The old time ramp, printed for comparison.
 *
 * Use: gcc -O2 -DAL_HOST -Isrc/core -Isrc/demo/walk -Itools tools/al_bed_check.c
 *      src/demo/walk/walk_bed.c src/core/al_bed.c src/demo/walk/level_data.c
 *      src/demo/walk/al_rooms_data.c -o <scratch>/al_bed_check -lm (tools/checks.py does this);
 *      exit 0 = PASS.
 */
#include <stdio.h>
#include <string.h>
#include "al_host_kos.h"
#include <sh4zam/shz_sh4zam.h>
#include "al_shadow.h"
#include "al_rooms.h"
#include "level_data.h"
#include "walk_bed.h"

/* Stand-ins al_bed.c links against: no bed is loaded here, so none of these run in the checks. */

/* File stand-in. Returns -1. */
file_t fs_open(const char *p, int m) {
    (void)p;
    (void)m;
    return -1;
}

/* File stand-in. Returns 0. */
size_t fs_total(file_t f) {
    (void)f;
    return 0;
}

/* File stand-in. Returns -1. */
ssize_t fs_read(file_t f, void *b, size_t n) {
    (void)f;
    (void)b;
    (void)n;
    return -1;
}

/* File stand-in. Returns 0. */
int fs_close(file_t f) {
    (void)f;
    return 0;
}

/* Aligned allocation stand-in: plain malloc of n bytes. */
void *memalign(size_t a, size_t n) {
    (void)a;
    return malloc(n);
}

/* Channel stand-in: none free. Returns -1. */
int snd_sfx_chn_alloc(void) {
    return -1;
}

/* Sound memory stand-in. Returns 0. */
uint32_t snd_mem_malloc(size_t n) {
    (void)n;
    return 0;
}

/* Sound memory stand-in: nothing. */
void snd_mem_free(uint32_t a) {
    (void)a;
}

/* Sound memory stand-in: no copy. */
void spu_memload(uint32_t a, void *s, size_t n) {
    (void)a;
    (void)s;
    (void)n;
}

/* Sleep stand-in: nothing. */
void thd_sleep(int ms) {
    (void)ms;
}

/* Channel command stand-in. Returns 0. */
int snd_sh4_to_aica(void *p, uint32_t n) {
    (void)p;
    (void)n;
    return 0;
}

/* Register read stand-in. Returns 0. */
uint32_t aica_rd(uint32_t o) {
    (void)o;
    return 0;
}

/* Register write stand-in: nothing. */
void aica_wr(uint32_t o, uint32_t v) {
    (void)o;
    (void)v;
}

/* Key-on stand-in. Returns 0. */
int aica_keyon_single(const uint8_t *c, unsigned n) {
    (void)c;
    (void)n;
    return 0;
}

/* Key-off stand-in. Returns 0. */
int aica_keyoff_single(const uint8_t *c, unsigned n) {
    (void)c;
    (void)n;
    return 0;
}

/* Shadow stand-in: nothing. */
void al_sh_kos_start(int c) {
    (void)c;
}

/* Shadow stand-in: nothing. */
void al_sh_tl(int c, int t) {
    (void)c;
    (void)t;
}

/* Shadow stand-in: nothing. */
void al_sh_direct(int c, int d, int p) {
    (void)c;
    (void)d;
    (void)p;
}

/* Shadow stand-in: nothing. */
void al_sh_send(int c, uint16_t w) {
    (void)c;
    (void)w;
}

/* Shadow stand-in: nothing. */
void al_sh_lpf(int c, int o, int q) {
    (void)c;
    (void)o;
    (void)q;
}

/* Shadow stand-in: nothing. */
void al_sh_flv(int c, uint16_t f) {
    (void)c;
    (void)f;
}

/* Shadow stand-in: nothing. */
void al_sh_rates(int c, uint16_t a, uint16_t b) {
    (void)c;
    (void)a;
    (void)b;
}

/* Shadow stand-in. Returns 0 writes. */
unsigned al_sh_flush(void) {
    return 0;
}

/* Shadow stand-in. Returns 0 writes. */
unsigned al_sh_flush_voice(int c) {
    (void)c;
    return 0;
}

static int fails;

/* Room at plan point (x, y) m in the game's order: first plan hit in lv_room_order wins, -1
 * outside. */
static int room_at(float x, float y) {
    for (int k = 0; k < lv_room_count; ++k) {
        int r = lv_room_order[k];
        const float *p = lv_room[r].plan;
        if (x >= p[0] && x <= p[2] && y >= p[1] && y <= p[3]) {
            return r;
        }
    }
    return -1;
}

/* dB of bed TL tl at the working 0.375 dB a unit; -99 for silent. */
static float db(uint8_t tl) {
    return tl == AL_BED_SILENT ? -99.0f : -0.375f * tl;
}

/* Sweeps the listener across opening k and back; adds to fails. */
static void sweep(int k) {
    const lv_edge_t *e = &lv_edge[k];
    int ba = al_bed_rooms[e->a].bed;
    int bb = al_bed_rooms[e->b].bed;
    float mx = (e->x0 + e->x1) * 0.5f;
    float my = (e->y0 + e->y1) * 0.5f;
    float nx = -(e->y1 - e->y0);
    float ny = e->x1 - e->x0;
    float L = shz_sqrtf(nx * nx + ny * ny);
    nx /= L;
    ny /= L;
    const float *pb = lv_room[e->b].plan;
    if (((pb[0] + pb[2]) * 0.5f - mx) * nx + ((pb[1] + pb[3]) * 0.5f - my) * ny < 0) {
        nx = -nx;
        ny = -ny;
    }
    printf("\nopening %d: %s (bed %d) -> %s (bed %d), centre line, s = metres past the line "
           "toward %s\n", k, lv_room[e->a].id, ba, lv_room[e->b].id, bb, lv_room[e->b].id);
    printf("    s     room  t      g_a    g_b    power   TL bed%d  TL bed%d   dB bed%d  dB bed%d\n",
           ba, bb, ba, bb);
    uint8_t fwd[51][AL_BEDS];
    float prev_ga = 2.0f;
    float prev_gb = -1.0f;
    for (int i = 0; i <= 50; ++i) {
        float s = -2.5f + 0.1f * i;
        float x = mx + s * nx;
        float y = my + s * ny;
        int r = room_at(x, y);
        walk_bed_t o;
        walk_bed_eval(x, y, r, &o);
        float ga = shz_cosf(o.t * 3.14159265f * 0.5f);
        float gb = shz_sinf(o.t * 3.14159265f * 0.5f);
        if (o.rb < 0) {                          /* past the band: all of the listener's room */
            ga = (r == e->b) ? 0.0f : 1.0f;
            gb = 1.0f - ga;
        } else if (o.rb != e->b) {               /* another opening nearer: not this one's blend */
            ga = 1;
            gb = 0;
        }
        memcpy(fwd[i], o.tl, AL_BEDS);
        if (r < 0) {                             /* outside the level (past a narrow room) */
            continue;
        }
        if (ga > prev_ga + 1e-6f || gb < prev_gb - 1e-6f) {
            ++fails;
            printf("  NOT MONOTONIC at s %.1f\n", s);
        }
        prev_ga = ga;
        prev_gb = gb;
        if (i % 5 == 0 || (o.t > 0.0f && o.t < 1.0f && i % 2 == 0)) {
            printf("  %+5.1f  %-4s  %.3f  %.3f  %.3f  %.3f   %3u      %3u      %6.1f   %6.1f\n",
                   s, r >= 0 ? lv_room[r].id : "-", o.t, ga, gb, ga * ga + gb * gb,
                   o.tl[ba], o.tl[bb], db(o.tl[ba]), db(o.tl[bb]));
        }
    }
    int back_diff = 0;                                      /* walk back: same spot, same levels */
    for (int i = 50; i >= 0; --i) {
        float s = -2.5f + 0.1f * i;
        float x = mx + s * nx;
        float y = my + s * ny;
        walk_bed_t o;
        walk_bed_eval(x, y, room_at(x, y), &o);
        if (memcmp(fwd[i], o.tl, AL_BEDS)) {
            ++back_diff;
        }
        walk_bed_t o2;                                      /* standing still: same answer twice */
        walk_bed_eval(x, y, room_at(x, y), &o2);
        if (memcmp(o.tl, o2.tl, AL_BEDS)) {
            ++back_diff;
        }
    }
    printf("  walking back: %d spots differ (expect 0); standing still holds\n", back_diff);
    fails += back_diff;
}

/* Walks at 1.4 m/s through opening k with the 1 ms slew; adds to fails. */
static void walk_slew(int k) {
    const lv_edge_t *e = &lv_edge[k];
    float mx = (e->x0 + e->x1) * 0.5f;
    float my = (e->y0 + e->y1) * 0.5f;
    int ba = al_bed_rooms[e->a].bed;
    int bb = al_bed_rooms[e->b].bed;
    /* the hall door is a y line: walk a -> b */
    float dir = ((lv_room[e->b].plan[1] + lv_room[e->b].plan[3]) * 0.5f > my) ? 1.0f : -1.0f;
    walk_bed_t o;
    walk_bed_eval(mx, my - 3.0f * dir, room_at(mx, my - 3.0f * dir), &o);
    al_bed_target(o.tl, o.flv);
    for (uint32_t ms = 0; ms < 2000; ++ms) {                   /* settle */
        al_bed_tick(ms);
    }
    int maxstep = 0;
    int maxlag = 0;
    uint8_t last[AL_BEDS];
    for (unsigned i = 0; i < AL_BEDS; ++i) {
        last[i] = al_bed_tl(i);
    }
    for (uint32_t ms = 2000; ms < 2000 + 6000 / 1.4f + 0.5f; ++ms) {
        float y = my - 3.0f * dir + dir * 1.4f * (ms - 2000) / 1000.0f;
        if (ms % 16 == 0) {                                    /* listener at 60 Hz */
            walk_bed_eval(mx, y, room_at(mx, y), &o);
            al_bed_target(o.tl, o.flv);
        }
        al_bed_tick(ms);
        for (unsigned i = 0; i < AL_BEDS; ++i) {
            int d = abs((int)al_bed_tl(i) - (int)last[i]);
            int lag = abs((int)al_bed_tl(i) - (int)o.tl[i]);
            if (d > maxstep) {
                maxstep = d;
            }
            if (lag > maxlag && al_bed_tl(i) < 150 && o.tl[i] < 150) {
                maxlag = lag;
            }
            last[i] = al_bed_tl(i);
        }
        if ((ms - 2000) % 250 == 0) {
            printf("  %5u ms  pos %+5.2f m  TL bed%d %3u  bed%d %3u\n",
                   ms - 2000, (y - my) * dir, ba, al_bed_tl(ba), bb, al_bed_tl(bb));
        }
    }
    printf("  1.4 m/s: largest TL change in 1 ms %d (limit %u = 0.375 dB), largest lag behind the "
           "position target %d TL (both under TL 150, about -26 dB under the bed: the band-edge "
           "entry from silence is not counted)\n", maxstep, AL_BED_SLEW_TL, maxlag);
    if (maxstep > (int)AL_BED_SLEW_TL) {
        ++fails;
    }
}

/* Reverb COEF along a straight walk named name from (x0, y0) to (x1, y1) m: largest change of
 * any word per 0.1 m step against that word's spread over the walk, class swaps, feed step;
 * adds to fails. */
static void rev_walk(const char *name, float x0, float y0, float x1, float y1) {
    uint16_t prev[AL_DSP_STEPS];
    uint16_t c[AL_DSP_STEPS];
    float sdb_prev = 0.0f;
    float maxsdb = 0.0f;
    int lo[AL_DSP_STEPS];
    int hi[AL_DSP_STEPS];
    int maxstep = 0;
    int maxword = -1;
    int cls_prev = -1;
    int swaps = 0;
    int have = 0;
    int n = (int)(shz_sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)) / 0.1f + 0.5f);
    printf("\nreverb, %s, %d steps of 0.1 m:\n", name, n);
    for (int i = 0; i <= n; ++i) {
        float x = x0 + (x1 - x0) * i / n;
        float y = y0 + (y1 - y0) * i / n;
        int r = room_at(x, y);
        walk_bed_t o;
        uint8_t send = 0;
        walk_bed_eval(x, y, r, &o);
        uint8_t ftl = 0;
        int cls = walk_rev_mix(&o, cls_prev, c, &send, &ftl);
        /* feed level, dB re IMXL 15 */
        float sdb = cls < 0 ? sdb_prev : 3.0f * ((int)send - 15) - 0.375f * ftl;
        if (have && cls == cls_prev && shz_fabsf(sdb - sdb_prev) > maxsdb) {
            maxsdb = shz_fabsf(sdb - sdb_prev);
        }
        sdb_prev = sdb;
        if (cls < 0) {
            continue;
        }
        if (have && cls != cls_prev) {
            ++swaps;
            printf("  class %d -> %d at %+.1f %+.1f (%s)\n",
                   cls_prev, cls, x, y, r >= 0 ? lv_room[r].id : "-");
        }
        for (unsigned k = 0; k < AL_DSP_STEPS; ++k) {
            int v = (c[k] & 0x1000) ? (int)c[k] - 0x2000 : (int)c[k];
            if (!have) {
                lo[k] = hi[k] = v;
            }
            if (v < lo[k]) {
                lo[k] = v;
            }
            if (v > hi[k]) {
                hi[k] = v;
            }
            if (have && cls == cls_prev) {
                int p = (prev[k] & 0x1000) ? (int)prev[k] - 0x2000 : (int)prev[k];
                int d = abs(v - p);
                if (d > maxstep) {
                    maxstep = d;
                    maxword = (int)k;
                }
            }
        }
        if (i % 5 == 0) {
            printf("  %+5.1f %+5.1f  %-4s  rooms in reach %u  COEF[20] %5d  send %u + TL %2u = "
                   "%6.2f dB\n", x, y, r >= 0 ? lv_room[r].id : "-", o.rev_n,
                   (c[20] & 0x1000) ? (int)c[20] - 0x2000 : (int)c[20], send, ftl, sdb);
        }
        memcpy(prev, c, sizeof(prev));
        cls_prev = cls;
        have = 1;
    }
    int spread = maxword >= 0 ? hi[maxword] - lo[maxword] : 0;
    printf("  largest COEF step in 0.1 m: %d (word %d, its spread over the walk %d = %.1f %%), "
           "class swaps %d, largest feed step in 0.1 m (same class) %.3f dB\n",
           maxstep, maxword, spread, spread ? 100.0f * maxstep / spread : 0.0f, swaps, maxsdb);
    if (maxsdb > 0.75f + 1e-4f) {
        ++fails;
        printf("  FEED STEP over 0.75 dB\n");
    }
    if (spread && maxstep * 5 > spread) {
        ++fails;
        printf("  COEF STEP over 20 %% of the spread\n");
    }
}

/* Linear power of a bed TL against TL ref: 2^(-(tl - ref) / 8.0274), 0 for silent. */
static float pw(uint8_t tl, float ref) {
    return tl == AL_BED_SILENT ? 0.0f : shz_powf(2.0f, -((float)tl - ref) / 8.0274f);
}

/* The outdoor beds of listener (x, y) facing yaw into *o, with no memory of the last opening. */
static void out_at(float x, float y, float yaw, walk_bed_t *o) {
    int r = room_at(x, y);
    walk_out_reset();
    walk_bed_eval(x, y, r, o);
    walk_out_eval(x, y, yaw, r, o);
}

/* Prints the wind at spot name (x, y) m against the law TL want_tl; behind = the doorway lies
 * behind the listener. Adds to fails when off by more than 1 TL or not behind. */
static void out_spot(const char *name, float x, float y, int want_tl, int behind) {
    walk_bed_t o;
    out_at(x, y, 0.0f, &o);
    const al_out_src_t *S = &al_out_src[0];
    int ok = abs((int)o.tl[S->out_bed] - want_tl) <= 1;
    int az_ok = 1;
    if (behind) {
        unsigned p = o.pan[S->out_bed];
        az_ok = p != AL_BED_CENTRE && (p <= 5u || p >= AL_PAN_N - 5u);    /* within 34 deg */
    }
    printf("  %-34s room %-4s  out TL %3u (law %3d)  in TL %3u  cutoff 0x%04X  pan %2u%s\n", name,
           room_at(x, y) >= 0 ? lv_room[room_at(x, y)].id : "-", o.tl[S->out_bed], want_tl,
           o.tl[S->in_bed], o.flv[S->out_bed], o.pan[S->out_bed],
           ok && az_ok ? "" : "  <- WRONG");
    if (!ok || !az_ok) {
        ++fails;
    }
}

/* Midline of the junction J06 where the wind's opening changes: along a line 0.4 m inside its
 * north wall, bisect for the point where the chosen opening (with no memory) switches, then step
 * the listener +-0.05 m across it 40 times. With the memory of the last opening the direction
 * must not change; without it, it flips every step. */
static void out_midline(void) {
    int j = -1;
    for (int r = 0; r < lv_room_count; ++r) {
        if (strcmp(lv_room[r].id, "J06") == 0) {
            j = r;
        }
    }
    if (j < 0) {
        printf("  midline: no J06 in this level, skipped\n");
        return;
    }
    const float *pb = lv_room[j].plan;
    float y = pb[3] - 0.4f;                                    /* over 0.3 m from an opening */
    float x0 = pb[0] + 0.1f;
    float x1 = pb[2] - 0.5f;
    unsigned ob = al_out_src[0].out_bed;
    walk_bed_t o;
    out_at(x0, y, 0.0f, &o);
    uint8_t p0 = o.pan[ob];
    out_at(x1, y, 0.0f, &o);
    if (o.pan[ob] == p0) {
        printf("  midline: one opening wins all along J06's north wall, skipped\n");
        return;
    }
    float lo = x0;
    float hi = x1;
    for (int i = 0; i < 40; ++i) {
        float m = (lo + hi) * 0.5f;
        out_at(m, y, 0.0f, &o);
        if (o.pan[ob] == p0) {
            lo = m;
        } else {
            hi = m;
        }
    }
    float xm = (lo + hi) * 0.5f;
    int flips_mem = 0;
    int flips_none = 0;
    uint8_t p_mem = 0;
    uint8_t p_none = 0;
    walk_out_reset();
    for (int i = 0; i < 40; ++i) {                                      /* memory kept */
        float x = xm + (i & 1 ? 0.05f : -0.05f);
        walk_bed_eval(x, y, j, &o);
        walk_out_eval(x, y, 0.0f, j, &o);
        flips_mem += i && o.pan[ob] != p_mem;
        p_mem = o.pan[ob];
    }
    for (int i = 0; i < 40; ++i) {                                      /* no memory */
        out_at(xm + (i & 1 ? 0.05f : -0.05f), y, 0.0f, &o);
        flips_none += i && o.pan[ob] != p_none;
        p_none = o.pan[ob];
    }
    printf("  midline of J06 at (%.2f, %.2f), where the wind's opening switches; 40 steps of "
           "+-0.05 m: direction changes %d with memory (limit 0), %d without (expect 39)\n",
           xm, y, flips_mem, flips_none);
    if (flips_mem != 0 || flips_none != 39) {
        ++fails;
    }
}

/* Outdoor bed checks across the yard opening, spot levels, deep in the yard and the midline;
 * adds to fails. */
static void outdoor(void) {
    if (al_out_room < 0) {
        printf("\noutdoor beds: none in this level\n");
        return;
    }
    printf("\noutdoor beds, room %s (wind TL %u, rain TL %u):\n",
           lv_room[al_out_room].id, al_out_src[0].tl, al_out_src[1].tl);
    if (al_out_edge_count != lv_edge_count) {
        printf("  OUTDOOR TABLE for %d openings, level has %d\n", al_out_edge_count, lv_edge_count);
        ++fails;
        return;
    }
    int k = -1;
    for (int i = 0; i < lv_edge_count; ++i) {
        if (lv_edge[i].a == al_out_room || lv_edge[i].b == al_out_room) {
            k = i;
        }
    }
    const lv_edge_t *e = &lv_edge[k];
    float mx = (e->x0 + e->x1) * 0.5f;
    float my = (e->y0 + e->y1) * 0.5f;
    float nx = -(e->y1 - e->y0);
    float ny = e->x1 - e->x0;
    float L = shz_sqrtf(nx * nx + ny * ny);
    nx /= L;
    ny /= L;
    const float *pb = lv_room[al_out_room].plan;
    if (((pb[0] + pb[2]) * 0.5f - mx) * nx + ((pb[1] + pb[3]) * 0.5f - my) * ny < 0) {
        nx = -nx;
        ny = -ny;
    }
    printf("  across opening %d, s = metres past the line into the yard:\n    s     room  wind in  "
           "wind out  sum dB   rain in  rain out  sum dB\n", k);
    uint8_t last[AL_BEDS];
    int maxjump = 0;
    float worst = 0.0f;
    for (int i = 0; i <= 50; ++i) {
        float sd = -2.5f + 0.1f * i;
        float x = mx + sd * nx;
        float y = my + sd * ny;
        walk_bed_t o;
        out_at(x, y, 0.0f, &o);
        float sum[AL_OUT_SRC];
        for (unsigned q = 0; q < AL_OUT_SRC; ++q) {
            const al_out_src_t *S = &al_out_src[q];
            sum[q] = 10.0f * shz_log10f(pw(o.tl[S->in_bed], S->tl) + pw(o.tl[S->out_bed], S->tl));
            if (sd >= -1.5f && shz_fabsf(sum[q]) > shz_fabsf(worst)) {
                worst = sum[q];
            }
            if (i) {
                for (int b = 0; b < 2; ++b) {
                    uint8_t bed = b ? S->out_bed : S->in_bed;
                    int lt = last[bed] == AL_BED_SILENT ? 255 : last[bed];
                    int nt = o.tl[bed] == AL_BED_SILENT ? 255 : o.tl[bed];
                    int loud = (int)S->tl + 40;                 /* within 15 dB of the source */
                    if (lt < loud && nt < loud && abs(nt - lt) > maxjump) {
                        maxjump = abs(nt - lt);
                    }
                }
            }
        }
        memcpy(last, o.tl, AL_BEDS);
        if (i % 5 == 0) {
            printf("  %+5.1f  %-4s   %3u      %3u     %+5.2f     %3u      %3u     %+5.2f\n",
                   sd, room_at(x, y) >= 0 ? lv_room[room_at(x, y)].id : "-",
                   o.tl[al_out_src[0].in_bed], o.tl[al_out_src[0].out_bed], sum[0],
                   o.tl[al_out_src[1].in_bed], o.tl[al_out_src[1].out_bed], sum[1]);
        }
    }
    printf("  power sum inside + outside within 1.5 m of the line and in the yard: worst %+.2f dB "
           "(limit 0.5 dB: shz_log2f error plus TL rounding, per bed); largest TL step a 0.1 m "
           "within 15 dB of the source %d (limit 6)\n", worst, maxjump);
    if (shz_fabsf(worst) > 0.5f || maxjump > 6) {
        ++fails;
    }
    printf("  spot levels, wind (listener facing north):\n");
    float ofs = 3.0f;
    int law3 = (int)(al_out_src[0].tl + 8.0274f * shz_log2f(ofs / 1.5f) + 0.5f);
    out_spot("corridor, 3 m from the yard opening", mx - nx * ofs, my - ny * ofs, law3, 0);
    for (int i = 0; i < lv_edge_count; ++i) {          /* other rooms: exit opening centre + 3 m */
        const lv_edge_t *x = &lv_edge[i];
        if (x->a == al_out_room || x->b == al_out_room) {
            continue;
        }
        if (strcmp(lv_room[x->b].id, "R01") == 0 || strcmp(lv_room[x->b].id, "R02") == 0) {
            float cx = (x->x0 + x->x1) * 0.5f;
            float cy = (x->y0 + x->y1) * 0.5f;
            const float *q = lv_room[x->b].plan;
            float ux = (q[0] + q[2]) * 0.5f - cx;
            float uy = (q[1] + q[3]) * 0.5f - cy;
            float ul = shz_sqrtf(ux * ux + uy * uy);
            float px = cx + ux / ul * 5.0f;
            float py = cy + uy / ul * 5.0f;
            float d = 5.0f + al_out_edge[i].path_m;
            int law = (int)(al_out_src[0].tl + 8.0274f * shz_log2f(d / 1.5f)
                            + 2.6667f * al_out_edge[i].hops + 0.5f);
            char name[64];
            snprintf(name, sizeof(name), "%s, 5 m in from its doorway", lv_room[x->b].id);
            out_spot(name, px, py, law, uy > 0.0f);          /* doorway south of the listener */
        }
    }
    walk_bed_t o;
    out_at(pb[2] - 1.0f, pb[3] - 1.0f, 0.0f, &o);
    printf("  deep in the yard: wind in TL %u, out TL %u (expect %u and silent)\n",
           o.tl[al_out_src[0].in_bed], o.tl[al_out_src[0].out_bed], al_out_src[0].tl);
    if (o.tl[al_out_src[0].in_bed] != al_out_src[0].tl
        || o.tl[al_out_src[0].out_bed] != AL_BED_SILENT) {
        ++fails;
    }
    out_midline();
}

/* Prints the old time ramp (al_bed_go, 300 ms, linear in TL) for comparison. */
static void old_ramp(void) {
    printf("\nold time ramp (al_bed_go, 300 ms, linear in TL), corridor bed 84 -> 255, hall bed "
           "255 -> 80:\n  ms    out TL  out dB   in TL  in dB\n");
    for (int k = 0; k <= 10; ++k) {
        int o = 84 + (255 - 84) * k / 10;
        int n = 255 + (80 - 255) * k / 10;
        printf("  %3d   %3d   %6.1f    %3d   %6.1f\n",
               k * 30, o, o >= 255 ? -99.0 : -0.375 * o, n, n >= 255 ? -99.0 : -0.375 * n);
    }
}

/* Runs every check. Returns 0 on PASS, 1 on FAIL. */
int main(void) {
    printf("ambient beds by position, band +-%.1f m, equal power\n", WALK_BED_BAND_M);
    for (int k = 0; k < lv_edge_count; ++k) {
        if (al_bed_rooms[lv_edge[k].a].bed != al_bed_rooms[lv_edge[k].b].bed
            && al_bed_rooms[lv_edge[k].a].bed < AL_BEDS
            && al_bed_rooms[lv_edge[k].b].bed < AL_BEDS) {
            sweep(k);
        }
    }
    for (int k = 0; k < lv_edge_count; ++k) {
        if (lv_edge[k].portal == 1) {
            printf("\nslew, walking through opening %d (hall door) at 1.4 m/s, 1 ms ticks:\n", k);
            walk_slew(k);
        }
    }
    rev_walk("junction along x = 0 (C08 -> J06 -> C07)", 0.0f, -4.0f, 0.0f, 4.0f);
    rev_walk("junction along y = 0 (C09 -> J06 -> C10)", -4.0f, 0.0f, 4.0f, 0.0f);
    rev_walk("hall door forward (C07 -> R01)", 0.0f, 16.0f, 0.0f, 22.0f);
    rev_walk("hall door back (R01 -> C07)", 0.0f, 22.0f, 0.0f, 16.0f);
    outdoor();
    old_ramp();
    printf("\n%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
