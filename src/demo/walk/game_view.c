#include "game_view.h"
#include "game_nmap.h"
#include "level_data.h"
#ifdef GM_HOST
#include <math.h>
static float g_m[16];
static void xm_set(const float *m) { for (int i = 0; i < 16; ++i) g_m[i] = m[i]; }
static void xm_tf(float x, float y, float z, float *o) {
    for (int r = 0; r < 3; ++r) o[r] = g_m[r] * x + g_m[4 + r] * y + g_m[8 + r] * z + g_m[12 + r];
}
static void sincos_(float a, float *s, float *c) { *s = sinf(a); *c = cosf(a); }
static float inv_(float x) { return 1.0f / x; }
static float inv_sqrt_(float x) { return 1.0f / sqrtf(x); }
#else
#include <sh4zam/shz_sh4zam.h>
static shz_mat4x4_t g_mat;
static void xm_set(const float *m) { for (int i = 0; i < 16; ++i) g_mat.elem[i] = m[i]; shz_xmtrx_load_4x4(&g_mat); }
static void xm_tf(float x, float y, float z, float *o) { shz_vec4_t r = shz_xmtrx_transform_vec4(shz_vec4_init(x, y, z, 1.0f)); o[0] = r.x; o[1] = r.y; o[2] = r.z; }
static void sincos_(float a, float *s, float *c) { shz_sincos_t r = shz_sincosf(a); *s = r.sin; *c = r.cos; }
static float inv_(float x) { return shz_invf_fsrra(x); }
static float inv_sqrt_(float x) { return shz_inv_sqrtf_fsrra(x); }  /* FSRRA: 1 / sqrt(x) (shz_invf_fsrra is 1 / x) */
#endif

typedef struct { float x, y, z; float r, g, b; float u, v; } cv_t;       /* camera space + colour + texture coordinates */

static cv_t lerp_cv(const cv_t *a, const cv_t *b, float t) {
    cv_t o; o.x = a->x + (b->x - a->x) * t; o.y = a->y + (b->y - a->y) * t; o.z = a->z + (b->z - a->z) * t;
    o.r = a->r + (b->r - a->r) * t; o.g = a->g + (b->g - a->g) * t; o.b = a->b + (b->b - a->b) * t;
    o.u = a->u + (b->u - a->u) * t; o.v = a->v + (b->v - a->v) * t; return o;
}

static void emit(gv_frame_t *f, const cv_t *p, int n, int tex) {
    if (f->nv + n > GV_MAX_VERTS || f->ns >= GV_MAX_STRIPS) { ++f->dropped; return; }
    int i = 1, j = n - 1, k = 0;
    int order[8]; order[k++] = 0;
    while (k < n) { order[k++] = i++; if (k < n) order[k++] = j--; }
    for (k = 0; k < n; ++k) {
        const cv_t *c = &p[order[k]]; float iz = inv_(c->z);
        gv_vert_t *o = &f->v[f->nv++];
        o->x = 320.0f + GV_FOCAL * c->x * iz; o->y = 240.0f - GV_FOCAL * c->y * iz; o->z = iz;
        o->argb = 0xFF000000u | ((uint32_t)c->r << 16) | ((uint32_t)c->g << 8) | (uint32_t)c->b;
        o->u = c->u; o->v = c->v;
    }
    f->strip_tex[f->ns] = (uint8_t)tex;
    f->strip_len[f->ns++] = (uint16_t)n;
}

/* A wall face of the muzzle's room becomes a normal map cell (game_nmap.h) instead of a strip: its screen polygon (p, n corners, in order round the edge, camera space with the
 * baked + muzzle colour), the strength at each corner from the corner's distance to the muzzle (lc, camera space), the passes from the face's light and eye (world). 0 = not a cell
 * (nothing near enough, no pass would change a byte, or the cell list is full): the caller draws the face as a strip as before. */
static int add_cell(gv_frame_t *f, const cv_t *p, int n, const lv_face_t *F, const lv_room_t *R, const float lc[3], float strength, const float lw[3], const float ew[3]) {
    if (n > GV_NM_VERTS) return 0;
    float sv[GV_NM_VERTS], vmax = 0.0f;
    for (int k = 0; k < n; ++k) {
        const float dx = p[k].x - lc[0], dy = p[k].y - lc[1], dz = p[k].z - lc[2], d2 = dx * dx + dy * dy + dz * dz;
        const float fall = d2 < GV_LIGHT_R * GV_LIGHT_R && d2 > 1e-6f ? 1.0f - d2 * inv_sqrt_(d2) * (1.0f / GV_LIGHT_R) : 1.0f;
        sv[k] = d2 < GV_LIGHT_R * GV_LIGHT_R ? strength * fall * fall : 0.0f;
        if (sv[k] > vmax) vmax = sv[k];
    }
    if (vmax < 0.004f) return 0;
    float c[3] = { 0.0f, 0.0f, 0.0f };
    for (int k = 0; k < F->n; ++k) { const lv_vert_t *V = &lv_vert[R->v0 + F->v + k]; c[0] += V->x; c[1] += V->y; c[2] += V->z; }
    for (int k = 0; k < 3; ++k) c[k] *= 1.0f / (float)F->n;
    const float nrm[3] = { F->nx, F->ny, F->nz };
    gn_pass_t gp;
    gn_cell_passes(gn_scale(), c, ew, lw, (F->nx * F->nx >= F->ny * F->ny && F->nx * F->nx >= F->nz * F->nz) ? 0 : F->ny * F->ny >= F->nz * F->nz ? 1 : 2, nrm, &gp);   /* face_tex's argmax: first of x, y, z on a tie */
    if (!gp.np) return 0;
    if (f->ncell >= GV_NM_CELLS) { ++f->cells_dropped; return 0; }
    gv_cell_t *cl = &f->cell[f->ncell++];
    for (int k = 0; k < n; ++k) {
        const float iz = inv_(p[k].z);
        cl->v[k].x = 320.0f + GV_FOCAL * p[k].x * iz; cl->v[k].y = 240.0f - GV_FOCAL * p[k].y * iz; cl->v[k].z = iz;
        cl->v[k].u = p[k].u; cl->v[k].v = p[k].v;
        cl->v[k].argb = 0xFF000000u | ((uint32_t)p[k].r << 16) | ((uint32_t)p[k].g << 8) | (uint32_t)p[k].b;
        cl->sv[k] = sv[k];
    }
    cl->n = (uint8_t)n; cl->np = gp.np; cl->k = gp.k;
    for (int i = 0; i < GV_NM_PASSES; ++i) { cl->map[i] = gp.map[i]; cl->w[i] = gp.w[i]; }
    return 1;
}

void gv_build(gv_frame_t *f, const gm_state_t *s, const gv_light_t *light) {
    f->nv = f->ns = 0; f->faces_in = f->faces_back = f->faces_clip = f->faces_side = f->rooms_drawn = f->dropped = 0;
    f->ncell = f->cells_dropped = 0;
    if (s->room < 0) return;
    float sy, cy, sp, cp; sincos_(s->yaw, &sy, &cy); sincos_(s->pitch, &sp, &cp);
    float ex = s->x, ey = s->y, ez = s->z + GM_EYE;
    float rx = cy, ry = sy, rz = 0.0f;                          /* right */
    float fx = -sy * cp, fy = cy * cp, fz = sp;                 /* forward */
    float ux = sy * sp, uy = -cy * sp, uz = cp;                 /* up */
    /* column-major view matrix: camera x = r.(p-e), y = u.(p-e), z = f.(p-e) */
    float m[16] = { rx, ux, fx, 0, ry, uy, fy, 0, rz, uz, fz, 0,
                    -(rx * ex + ry * ey + rz * ez), -(ux * ex + uy * ey + uz * ez), -(fx * ex + fy * ey + fz * ez), 1 };
    xm_set(m);
    /* Portal narrowing: screen rectangle per room, grown through the open edges. The room the player is in sees the whole screen; a neighbour only sees
     * the screen box of the opening between them (clipped by the rectangle of the room it is entered from). An opening that cannot be projected
     * (a corner behind the near plane) passes the rectangle on whole. */
    float rr[16][4]; uint16_t vis = 0;
    rr[s->room][0] = 0.0f; rr[s->room][1] = 0.0f; rr[s->room][2] = 640.0f; rr[s->room][3] = 480.0f; vis = (uint16_t)(1u << s->room);
    for (int pass = 0; pass < 4; ++pass) {
        int grown = 0;
        for (int e = 0; e < lv_edge_count; ++e) {
            const lv_edge_t *E = &lv_edge[e];
            if (!E->open) continue;
            for (int dir = 0; dir < 2; ++dir) {
                int from = dir ? E->b : E->a, to = dir ? E->a : E->b;
                if (!(vis & (1u << from))) continue;
                float nr[4] = { rr[from][0], rr[from][1], rr[from][2], rr[from][3] };
                float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f; int ok = 1, behind = 0;
                for (int c = 0; c < 4; ++c) {
                    float o[3];
                    xm_tf((c & 1) ? E->x1 : E->x0, (c & 1) ? E->y1 : E->y0, (c & 2) ? E->h : 0.0f, o);
                    if (o[2] < GV_NEAR) { behind = 1; continue; }
                    float iz = inv_(o[2]), px = 320.0f + GV_FOCAL * o[0] * iz, py = 240.0f - GV_FOCAL * o[1] * iz;
                    if (px < bx0) bx0 = px;
                    if (px > bx1) bx1 = px;
                    if (py < by0) by0 = py;
                    if (py > by1) by1 = py;
                }
                if (!behind) {
                    if (bx0 > nr[0]) nr[0] = bx0;
                    if (by0 > nr[1]) nr[1] = by0;
                    if (bx1 < nr[2]) nr[2] = bx1;
                    if (by1 < nr[3]) nr[3] = by1;
                    ok = nr[0] < nr[2] && nr[1] < nr[3];
                }
                if (!ok) continue;
                if (!(vis & (1u << to))) { for (int k = 0; k < 4; ++k) rr[to][k] = nr[k]; vis |= (uint16_t)(1u << to); grown = 1; }
                else {
                    if (nr[0] < rr[to][0]) { rr[to][0] = nr[0]; grown = 1; }
                    if (nr[1] < rr[to][1]) { rr[to][1] = nr[1]; grown = 1; }
                    if (nr[2] > rr[to][2]) { rr[to][2] = nr[2]; grown = 1; }
                    if (nr[3] > rr[to][3]) { rr[to][3] = nr[3]; grown = 1; }
                }
            }
        }
        if (!grown) break;
    }
    uint16_t nbr = 0;                                           /* rooms joined to the muzzle's room by an open edge: lit at GV_LIGHT_NEAR */
    if (light && light->k > 0.0f && light->room >= 0)
        for (int e = 0; e < lv_edge_count; ++e) {
            if (!lv_edge[e].open) continue;
            if (lv_edge[e].a == light->room) nbr |= (uint16_t)(1u << lv_edge[e].b);
            if (lv_edge[e].b == light->room) nbr |= (uint16_t)(1u << lv_edge[e].a);
        }
    for (int ri = 0; ri < lv_room_count; ++ri) {
        if (!(vis & (1u << ri))) continue;
        const lv_room_t *R = &lv_room[ri];
        /* room behind the near plane is skipped whole: forward . (centre - eye) + box half-extent sum (>= radius, conservative) */
        float cx = (R->bmin[0] + R->bmax[0]) * 0.5f - ex, cyy = (R->bmin[1] + R->bmax[1]) * 0.5f - ey, cz = (R->bmin[2] + R->bmax[2]) * 0.5f - ez;
        float rad = (R->bmax[0] - R->bmin[0] + R->bmax[1] - R->bmin[1] + R->bmax[2] - R->bmin[2]) * 0.5f;
        if (fx * cx + fy * cyy + fz * cz + rad < GV_NEAR) continue;
        ++f->rooms_drawn;
        const float lk = !light || light->k <= 0.0f ? 0.0f : light->room == ri ? light->k : (nbr & (1u << ri)) ? light->k * GV_LIGHT_NEAR : 0.0f;   /* its own room whole, the rooms through open edges less, no ray */
        const int lit = lk > 0.0f;
        const int nm = lit && light->room == ri && gn_ready();             /* wall cells for the normal map: the muzzle's own room */
        float lc[3] = { 0.0f, 0.0f, 0.0f }, lw[3] = { 0.0f, 0.0f, 0.0f }, ew[3] = { ex, ey, ez };
        if (nm) { xm_tf(light->x, light->y, light->z, lc); lw[0] = light->x; lw[1] = light->y; lw[2] = light->z; }
        for (int fi = R->f0; fi < R->f0 + R->fn; ++fi) {
            const lv_face_t *F = &lv_face[fi]; ++f->faces_in;
            if (F->nx * ex + F->ny * ey + F->nz * ez + F->d <= 0.0f) { ++f->faces_back; continue; }
            cv_t p[4]; int behind = 0; unsigned all = 15;
            for (int k = 0; k < F->n; ++k) {
                const lv_vert_t *V = &lv_vert[R->v0 + F->v + k]; float o[3];
                xm_tf(V->x, V->y, V->z, o);
                p[k].x = o[0]; p[k].y = o[1]; p[k].z = o[2];
                p[k].r = (float)((V->argb >> 16) & 255); p[k].g = (float)((V->argb >> 8) & 255); p[k].b = (float)(V->argb & 255);
                p[k].u = (float)V->u * (1.0f / 256.0f); p[k].v = (float)V->v * (1.0f / 256.0f);
                if (lit) {                                           /* added to the baked colour: k (1 - d/R)^2 n.l, the face normal, no ray */
                    float dx = light->x - V->x, dy = light->y - V->y, dz = light->z - V->z, d2 = dx * dx + dy * dy + dz * dz;
                    if (d2 < GV_LIGHT_R * GV_LIGHT_R && d2 > 1e-4f) {
                        float iv = inv_sqrt_(d2), nl = (F->nx * dx + F->ny * dy + F->nz * dz) * iv, fall = 1.0f - d2 * iv * (1.0f / GV_LIGHT_R);
                        if (nl > 0.0f) {
                            float w = 255.0f * lk * fall * fall * nl;
                            p[k].r += w * GV_LIGHT_R_C; p[k].g += w * GV_LIGHT_G_C; p[k].b += w * GV_LIGHT_B_C;
                            if (p[k].r > 255.0f) p[k].r = 255.0f;
                            if (p[k].g > 255.0f) p[k].g = 255.0f;
                            if (p[k].b > 255.0f) p[k].b = 255.0f;
                        }
                    }
                }
                behind += o[2] < GV_NEAR;
                all &= (o[0] > GV_TANX * o[2] ? 1u : 0u) | (o[0] < -GV_TANX * o[2] ? 2u : 0u) | (o[1] > GV_TANY * o[2] ? 4u : 0u) | (o[1] < -GV_TANY * o[2] ? 8u : 0u);
            }
            if (behind == F->n) continue;
            if (all) { ++f->faces_side; continue; }                  /* wholly outside one side plane */
            if (!behind) {
                float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;      /* screen box of the face against the room's portal rectangle */
                for (int k = 0; k < F->n; ++k) {
                    float iz = inv_(p[k].z), px = 320.0f + GV_FOCAL * p[k].x * iz, py = 240.0f - GV_FOCAL * p[k].y * iz;
                    if (px < x0) x0 = px;
                    if (px > x1) x1 = px;
                    if (py < y0) y0 = py;
                    if (py > y1) y1 = py;
                }
                if (x1 < rr[ri][0] || x0 > rr[ri][2] || y1 < rr[ri][1] || y0 > rr[ri][3]) { ++f->faces_side; continue; }
                if (!(nm && F->tex == LV_TEX_WALL && add_cell(f, p, F->n, F, R, lc, light->k * (1.0f / GV_LIGHT_PEAK), lw, ew))) emit(f, p, F->n, F->tex);
                continue;
            }
            cv_t q[8]; int nq = 0; ++f->faces_clip;             /* clip against z = GV_NEAR */
            for (int k = 0; k < F->n; ++k) {
                const cv_t *a = &p[k], *b = &p[(k + 1) % F->n];
                int ia = a->z >= GV_NEAR, ib = b->z >= GV_NEAR;
                if (ia) q[nq++] = *a;
                if (ia != ib) q[nq++] = lerp_cv(a, b, (GV_NEAR - a->z) / (b->z - a->z));
            }
            if (nq >= 3 && !(nm && F->tex == LV_TEX_WALL && add_cell(f, q, nq, F, R, lc, light->k * (1.0f / GV_LIGHT_PEAK), lw, ew))) emit(f, q, nq, F->tex);
        }
    }
}
