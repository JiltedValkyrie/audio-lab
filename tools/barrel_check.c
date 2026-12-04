/* barrel_check.c: host check for the walk demo's barrels (src/demo/walk/game_barrel.c).
 *
 * Checks the maths on the host against the baked level; says nothing about the PVR.
 * 1. Table: every barrel inside a room, on its floor; only the chain pair within GB_CHAIN_M.
 * 2. Trace order: a barrel before the wall is hit (side or lid, metal, unit normal), a wall
 *    before the barrel wins, the nearer of two barrels wins, a blown barrel is not hit.
 * 3. Chain timing: the pair's second barrel blows on the first 60 Hz step at or past
 *    GB_CHAIN_S, the others never; the blast light starts at its peak and decays a frame.
 * 4. Collision hold: walking into a barrel never brings the body circles closer than their radii
 *    sum, nor the player through a wall; a blown barrel holds nothing.
 * 5. Strips: unclipped counts (body sides and lid, scorch 26, fire 80), every vertex in front of
 *    the near plane; a yard and corridor sweep prints the most vertices, mirrored bodies too.
 * 6. Water: the chain pair stands in the flood (wet), the corridor pair does not; a wet barrel
 *    blown leaves no scorch and no translucent strip once its fire is out.
 *
 * Use: gcc -O2 -DAL_HOST -DGAME_BARREL=1 -Isrc/demo/walk plus the SH4ZAM and SH4DER-PVR
 *      includes and SH4ZAM software sources, tools/barrel_check.c and game_barrel.c,
 *      game_mirror.c, game_move.c, level_data.c -lm
 *      (tools/checks.py does this); exit 0 = PASS.
 */
#include <stdio.h>
#include "game_barrel.h"
#include "game_mirror.h"
#include "game_move.h"
#include "level_data.h"
#include <sh4zam/shz_sh4zam.h>

#define DT_S        (1.0f / 60.0f)
#define EPS_M       0.0005f
#define EYE_M       1.6f
#define WALK_M      0.05f           /* a frame's walk into a barrel */
#define WALK_STEPS  40
#define WALK_FROM_M 1.2f            /* walks start this far from a barrel's centre */
#define SWEEP_M     0.5f            /* sweep grid */
#define SWEEP_YAWS  16
#define SWEEP_PITCH 3
#define FIRE_AGE_S  0.12f           /* a fire at full size */
#define CHAIN_A     0               /* the chain pair, table order */
#define CHAIN_B     1
#define MIRROR_MAX  48              /* most mirrored body vertices a frame */

static int fails;
static int sent;
static int bad_vert;

#define CHECK(c, what)                         \
    do {                                       \
        if (!(c)) {                            \
            printf("  FAIL: %s\n", what);      \
            ++fails;                           \
        }                                      \
    } while (0)

/* Counts vertices; flags any behind the near plane or off the depth range. */
static void count_put(const gv_vert_t *v, int eol) {
    (void)eol;
    ++sent;
    if (!(v->z > 0.0f && v->z <= 1.0f / GV_NEAR + 0.01f) || v->x != v->x || v->y != v->y) {
        ++bad_vert;
    }
}

/* A shot from muzzle m to its traced end: the first wall along unit plan direction (dx, dy),
 * rising dz a metre of plan. */
static gg_shot_t shot_at(float mx, float my, float mz, float dx, float dy, float dz) {
    gg_shot_t sh = { 0 };
    float d = GG_RANGE_M;
    int tag = 0;
    const int wall = gm_ray(mx, my, dx, dy, GG_RANGE_M, &d, &tag);
    sh.mx = mx;
    sh.my = my;
    sh.mz = mz;
    sh.h1.kind = wall ? GG_WALL : GG_NONE;
    sh.h1.tag = tag;
    sh.h1.x = mx + dx * d;
    sh.h1.y = my + dy * d;
    sh.h1.z = mz + dz * d;
    return sh;
}

/* A player state at (x, y) in its room, standing, facing yaw, pitch. */
static gm_state_t player_at(float x, float y, float yaw, float pitch) {
    gm_state_t s;
    gm_init(&s, x, y, yaw);
    s.eye = EYE_M;
    s.pitch = pitch;
    return s;
}

/* Check 1 on the barrels of b: each in a room, apart, only the pair within chain reach. */
static void check_table(const gb_state_t *b) {
    for (int i = 0; i < GB_COUNT; ++i) {
        CHECK(b->room[i] >= 0, "barrel inside a room");
        for (int j = i + 1; j < GB_COUNT; ++j) {
            const float d = shz_vec2_magnitude(shz_vec2_init(b->x[j] - b->x[i],
                                                             b->y[j] - b->y[i]));
            const int pair = i == CHAIN_A && j == CHAIN_B;
            CHECK(d >= 2.0f * GB_R_M, "barrels apart");
            CHECK(pair ? d < GB_CHAIN_M : d >= GB_CHAIN_M, "only the pair within chain reach");
        }
    }
}

/* Check 2: which barrel, wall or nothing a shot hits, and where. */
static void check_trace(void) {
    gb_state_t b;
    gb_init(&b);
    gg_hit_t h = { 0 };
    const float mz = b.z[CHAIN_A] + 0.5f;
    /* from the south along +y at B1: the barrel before the yard's north wall */
    gg_shot_t sh = shot_at(b.x[CHAIN_A], b.y[CHAIN_A] - 3.0f, mz, 0.0f, 1.0f, 0.0f);
    int i = gb_shot(&b, &sh, &h);
    CHECK(sh.h1.kind == GG_WALL && sh.h1.y > b.y[CHAIN_A], "a wall behind the barrel");
    CHECK(i == CHAIN_A, "side hit");
    CHECK(h.kind == GG_WALL && h.tag == LV_TAG_METAL, "metal impact");
    CHECK(shz_fabsf(h.y - (b.y[CHAIN_A] - GB_R_M)) < EPS_M, "hit on the near side");
    CHECK(shz_fabsf(h.ny + 1.0f) < EPS_M && shz_fabsf(h.nz) < EPS_M, "side normal");
    /* the same shot ending short of the barrel (a nearer wall) */
    gg_shot_t sh2 = sh;
    sh2.h1.y = b.y[CHAIN_A] - 1.0f;
    CHECK(gb_shot(&b, &sh2, &h) < 0, "wall before barrel wins");
    /* from the west along +x through both: B2 at 19.75 before B1 at 20.40 */
    sh = shot_at(b.x[CHAIN_B] - 3.0f, b.y[CHAIN_A] + 0.02f, mz, 1.0f, 0.0f, 0.0f);
    CHECK(gb_shot(&b, &sh, &h) == CHAIN_B, "nearer barrel wins");
    /* down onto the lid */
    sh.mx = b.x[CHAIN_B];
    sh.my = b.y[CHAIN_B] - 0.5f;
    sh.mz = b.z[CHAIN_B] + 1.5f;
    sh.h1.x = b.x[CHAIN_B];
    sh.h1.y = b.y[CHAIN_B] + 0.1f;
    sh.h1.z = b.z[CHAIN_B];
    i = gb_shot(&b, &sh, &h);
    CHECK(i == CHAIN_B && shz_fabsf(h.nz - 1.0f) < EPS_M, "lid hit");
    CHECK(shz_fabsf(h.z - (b.z[CHAIN_B] + GB_H_M)) < EPS_M, "lid height");
    /* over the lids, rising */
    sh = shot_at(b.x[CHAIN_A], b.y[CHAIN_A] - 3.0f, b.z[CHAIN_A] + 1.0f, 0.0f, 1.0f, 0.1f);
    CHECK(gb_shot(&b, &sh, &h) < 0, "over the barrel misses");
    /* blown: the shot passes */
    gb_blow(&b, CHAIN_A);
    sh = shot_at(b.x[CHAIN_A], b.y[CHAIN_A] - 3.0f, mz, 0.0f, 1.0f, 0.0f);
    CHECK(gb_shot(&b, &sh, &h) < 0, "blown barrel not hit");
}

/* Check 3: the chain pair's second blast on the 60 Hz step nearest GB_CHAIN_S, the light. */
static void check_chain(void) {
    gb_state_t b;
    gb_init(&b);
    gb_blow(&b, CHAIN_A);
    CHECK(b.blew == 1u << CHAIN_A, "shot blow bit");
    CHECK(b.lamp == GB_LAMP_PEAK, "light at its peak");
    float t = 0.0f;
    int at = -1;
    for (int n = 1; n <= 60; ++n) {
        gb_step(&b, DT_S);
        t += DT_S;
        if (n == 1) {
            CHECK(shz_fabsf(b.lamp - GB_LAMP_PEAK * GB_LAMP_DECAY) < 1e-5f, "light decay");
        }
        if (b.blew & (1u << CHAIN_B)) {
            CHECK(at < 0, "pair blows once");
            at = n;
            CHECK(shz_fabsf(t - GB_CHAIN_S) <= 0.5f * DT_S, "chain delay");
        }
    }
    printf("  chain: second blast on step %d (%.4f s)\n", at, (double)(at * DT_S));
    CHECK(at > 0, "pair chained");
    for (int i = 0; i < GB_COUNT; ++i) {
        CHECK(b.blown[i] == (i == CHAIN_A || i == CHAIN_B), "others untouched");
    }
    CHECK(b.lamp == 0.0f, "light off a second later");
}

/* Check 4: walks into every barrel hold the body circles apart and out of the walls. */
static void check_push(void) {
    gb_state_t b;
    gb_init(&b);
    const float need = GM_RADIUS + GB_R_M - EPS_M;
    float worst = 9.0f;
    int walks = 0;
    int wi = -1;
    int wa = -1;
    for (int i = 0; i < GB_COUNT; ++i) {
        for (int a = 0; a < 8; ++a) {
            const shz_sincos_t sc = shz_sincosf(SHZ_F_PI * 0.25f * (float)a);
            const float x0 = b.x[i] - sc.cos * WALK_FROM_M;
            const float y0 = b.y[i] - sc.sin * WALK_FROM_M;
            float wd = 0.0f;
            int tag = 0;
            int clear = gm_room_at(x0, y0) >= 0;
            for (int j = 0; j < GB_COUNT; ++j) {
                clear = clear && shz_vec2_magnitude(shz_vec2_init(x0 - b.x[j], y0 - b.y[j]))
                                 >= GM_RADIUS + GB_R_M;
            }
            for (int r = 0; r < 4 && clear; ++r) {
                const shz_sincos_t rs = shz_sincosf(SHZ_F_PI * 0.5f * (float)r);
                clear = !gm_ray(x0, y0, rs.cos, rs.sin, GM_RADIUS, &wd, &tag);
            }
            if (!clear || gm_ray(x0, y0, sc.cos, sc.sin, WALK_FROM_M - GB_R_M, &wd, &tag)) {
                continue;                   /* no room to stand there, or a wall between */
            }
            gm_state_t s = player_at(x0, y0, 0.0f, 0.0f);
            ++walks;
            for (int k = 0; k < WALK_STEPS; ++k) {
                if (!gm_ray(s.x, s.y, sc.cos, sc.sin, WALK_M + GM_RADIUS, &wd, &tag)) {
                    s.x += sc.cos * WALK_M;
                    s.y += sc.sin * WALK_M;
                }
                gb_push(&b, &s);
                for (int j = 0; j < GB_COUNT; ++j) {
                    const float d = shz_vec2_magnitude(shz_vec2_init(s.x - b.x[j],
                                                                     s.y - b.y[j]));
                    if (d < worst) {
                        worst = d;
                        wi = i;
                        wa = a;
                    }
                }
                const int in = gm_room_at(s.x, s.y) >= 0
                               && !gm_ray(s.x, s.y, 1.0f, 0.0f, GM_RADIUS - EPS_M, &wd, &tag)
                               && !gm_ray(s.x, s.y, -1.0f, 0.0f, GM_RADIUS - EPS_M, &wd, &tag)
                               && !gm_ray(s.x, s.y, 0.0f, 1.0f, GM_RADIUS - EPS_M, &wd, &tag)
                               && !gm_ray(s.x, s.y, 0.0f, -1.0f, GM_RADIUS - EPS_M, &wd, &tag);
                CHECK(in, "pushed into a wall");
            }
        }
    }
    printf("  push: %d walks, closest centres %.4f m (barrel %d, from %d) radii sum %.2f\n",
           walks, (double)worst, wi, wa, (double)(GM_RADIUS + GB_R_M));
    CHECK(worst >= need, "body circles hold");
    gb_blow(&b, 2);
    gm_state_t s = player_at(b.x[2], b.y[2] - 0.1f, 0.0f, 0.0f);
    const float y0 = s.y;
    gb_push(&b, &s);
    CHECK(s.y == y0, "blown barrel holds nothing");
}

/* Vertices one draw sends from s. */
static int draw_of(int (*draw)(const gb_state_t *, const gm_state_t *, gb_put_fn),
                   const gb_state_t *b, const gm_state_t *s) {
    sent = 0;
    const int n = draw(b, s, count_put);
    CHECK(n == sent, "returned count");
    return n;
}

/* Check 5: strip counts of one barrel's body, scorch and fire from a fixed view. */
static void check_strips(void) {
    gb_state_t b;
    gb_init(&b);
    /* B3 alone (the others marked blown in a copy for the body count) from 3 m east, looking
     * west and a little down */
    gm_state_t s = player_at(b.x[2] + 3.0f, b.y[2] - 0.3f, SHZ_F_PI * 0.5f, -0.2f);
    gb_state_t one = b;
    for (int i = 0; i < GB_COUNT; ++i) {
        one.blown[i] = i != 2;
    }
    const int nb = draw_of(gb_draw_body, &one, &s);
    printf("  one body from 3 m: %d verts\n", nb);
    CHECK(nb >= 2 * 4 + GB_SIDES && nb <= 4 * 4 + GB_SIDES, "one body: 2 to 4 sides and the lid");
    CHECK(draw_of(gb_draw_scorch, &b, &s) == 0 && !gb_tr_due(&b), "no scorch before a blast");
    const int all = draw_of(gb_draw_body, &b, &s);
    gb_blow(&b, 2);
    CHECK(draw_of(gb_draw_body, &b, &s) == all - nb, "blown body gone");
    CHECK(draw_of(gb_draw_scorch, &b, &s) == 26, "scorch 26");
    gb_step(&b, 0.05f);
    CHECK(draw_of(gb_draw_fire, &b, &s) == 80, "fire 80");
    gb_step(&b, GB_FIRE_S);
    CHECK(draw_of(gb_draw_fire, &b, &s) == 0, "fire out");
    CHECK(bad_vert == 0, "vertices before the near plane");
}

/* Check 6: the pair in the flood is wet, leaves no scorch, and shows in the mirror until
 * blown. */
static void check_wet(void) {
    gb_state_t b;
    gb_init(&b);
    for (int i = 0; i < GB_COUNT; ++i) {
        CHECK(b.wet[i] == (i == CHAIN_A || i == CHAIN_B), "only the chain pair in the water");
    }
    gm_state_t s = player_at(17.0f, 5.0f, -0.6f, -0.3f);
    gm_state_t m;
    gmi_mirror_state(&s, &m);
    const int both = draw_of(gb_draw_mirror, &b, &m);
    printf("  mirror: both wet bodies %d verts\n", both);
    CHECK(both > 0, "wet bodies in the mirror");
    gb_blow(&b, CHAIN_A);
    CHECK(draw_of(gb_draw_mirror, &b, &m) < both, "a blown body leaves the mirror");
    CHECK(draw_of(gb_draw_scorch, &b, &s) == 0, "no scorch in the water");
    CHECK(gb_tr_due(&b), "fire due in the water");
    for (int n = 0; n < 60; ++n) {                  /* the chain blast, then both fires out */
        gb_step(&b, DT_S);
    }
    CHECK(b.blown[CHAIN_B], "pair chained in the water");
    CHECK(draw_of(gb_draw_scorch, &b, &s) == 0, "no scorch after the chain");
    CHECK(!gb_tr_due(&b), "nothing due once the wet fires are out");
    CHECK(draw_of(gb_draw_mirror, &b, &m) == 0, "blown bodies leave the mirror");
}

/* The most vertices each draw sends, and the most TA bytes a frame (vertices and the two
 * translucent headers; the bodies share the level's header), over a grid of views in each
 * barrel room and every set of blown barrels, the two youngest fires at full size. */
static void sweep(void) {
    gb_state_t base;
    gb_init(&base);
    int mb = 0;
    int ms = 0;
    int mf = 0;
    int mm = 0;
    long views = 0;
    for (int i = 0; i < GB_COUNT; ++i) {
        int seen = 0;
        for (int k = 0; k < i; ++k) {
            seen = seen || base.room[k] == base.room[i];
        }
        if (seen) {
            continue;
        }
        unsigned most = 0;
        unsigned most_mask = 0;
        const float *pl = lv_room[base.room[i]].plan;
        for (unsigned mask = 0; mask < (1u << GB_COUNT); ++mask) {
            gb_state_t b = base;
            int fires = 0;
            for (int k = 0; k < GB_COUNT; ++k) {
                b.blown[k] = (mask >> k) & 1u;
                b.age[k] = fires < GB_FIRES ? FIRE_AGE_S : GB_FIRE_S;
                fires += b.blown[k];
            }
            for (float x = pl[0] + GM_RADIUS; x < pl[2] - GM_RADIUS; x += SWEEP_M) {
                for (float y = pl[1] + GM_RADIUS; y < pl[3] - GM_RADIUS; y += SWEEP_M) {
                    for (int a = 0; a < SWEEP_YAWS; ++a) {
                        for (int p = 0; p < SWEEP_PITCH; ++p) {
                            const float yaw = SHZ_F_PI * 2.0f * (float)a / (float)SWEEP_YAWS;
                            const float pitch = 0.6f * (float)(p - 1);
                            gm_state_t s = player_at(x, y, yaw, pitch);
                            gb_push(&b, &s);
                            const int nb = draw_of(gb_draw_body, &b, &s);
                            const int ns = draw_of(gb_draw_scorch, &b, &s);
                            const int nf = draw_of(gb_draw_fire, &b, &s);
                            gm_state_t m;
                            gmi_mirror_state(&s, &m);
                            const int nm = draw_of(gb_draw_mirror, &b, &m);
                            mm = nm > mm ? nm : mm;
                            const unsigned ta = 32u * (unsigned)(nb + ns + nf)
                                                + (ns ? 32u : 0u) + (nf ? 32u : 0u);
                            mb = nb > mb ? nb : mb;
                            ms = ns > ms ? ns : ms;
                            mf = nf > mf ? nf : mf;
                            if (ta > most) {
                                most = ta;
                                most_mask = mask;
                            }
                            ++views;
                        }
                    }
                }
            }
        }
        printf("  sweep %s: most TA a frame %u B (blown mask 0x%x)\n", lv_room[base.room[i]].id,
               most, most_mask);
    }
    printf("  sweep: %ld views, most verts: body %d, scorch %d, fire %d, mirror %d\n", views, mb,
           ms, mf, mm);
    CHECK(bad_vert == 0, "sweep vertices before the near plane");
    CHECK(mm <= MIRROR_MAX, "mirrored bodies within MIRROR_MAX");
}

/* Runs every check and the sweep. Returns 0 when all pass, else 1. */
int main(void) {
    gb_state_t b;
    gb_init(&b);
    check_table(&b);
    check_trace();
    check_chain();
    check_push();
    check_strips();
    check_wet();
    sweep();
    printf("barrel_check: %s (%d fails)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
