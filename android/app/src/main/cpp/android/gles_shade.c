/* The shadows of houses, trees and rocks (the switch "Object Shadows").
 *
 * A shadow map, but not one the graphics chip draws: a second picture of the whole scene costs the processor more than it has.
 * It draws the things' triangles by itself instead, in a thread of its own, into a plan of the country as the sun sees it: each
 * texel is one ray of the sun, numbered by where it meets the level z0, with the height of the highest thing on it, the land
 * among them. The programs of the land and of what stands on it look their places up there (gles_core.c, PF_SHADE), so there is
 * not one draw more.
 *
 * Every read of a texture counts on a Tegra 3: four of them, compared one by one, took 40 frames a second to 9. So the plan is one
 * byte a texel, which the chip filters by itself, and how much higher it is than a place says how dark it is there. The sun moves
 * slowly and what is drawn here stands still: a new plan every few seconds will do. The processor turns the one before into it,
 * so that no shadow jumps. The sails of a windmill and a mill's wheel are drawn into it again and again. */
#include "gles.h"
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include "core/log.h"
#include "gfx/gfx.h"
#include "world/idle_motion.h"
#include "world/world.h"

#define STEP 16.f        /* a texel of the plan */
#define SPAN 8192.f      /* how much land there are shadows on */
#define GRID 128.f       /* the land's own corners */
#define QN 1024          /* the plan, at most */
#define ABOVE 700.f      /* what stands on the land gets them up to that height */
#define EMPTY (-32768)
#define LEVEL 256.f      /* the plan's lowest height and how much it spans are multiples of it: so most of them have the same */
#define LIFT 12.f        /* a thing has to be that far above a place to darken it .. */
#define SOFT 72.f        /* .. and that much farther to darken it completely */
#define MIN_SUN .12f     /* the sun's height (sine) below which there are none .. */
#define FULL_SUN .22f    /* .. and from which on they are complete */
#define CASTERS 3072
#define FAR_OFF 3000.f   /* the player that far from the plan that is being drawn: it is of no use */
#define GONE 8000.f      /* .. and from the one that is shown */
#define CHANGE 8         /* from one plan to the next in so many steps .. */
#define CHANGE_US 90000u /* .. of this length */
#define TURNING 32
#define TURN_N 160       /* what turns, in texels, at most */
#define TURN_FAR 5000.f
#define TURN_US 60000u

typedef struct Caster { OskGpuMesh mesh; u32 sub, idle; f32 w[12]; } Caster;
typedef struct Corners { f32 (*v)[3]; u32 cap; } Corners; /* of one part */
typedef struct Rays { s16 *z, *leaf; f32 ox, oy, z0, sx, sy, span; int w, h; } Rays; /* the plan; leaf: what is see-through in places, see one_more; span: how much height a byte has */

static struct {
    int hidden;              /* the map is open */
    int on, state, shown;    /* state: 0 idle, 1 wants the casters, 2 the thread draws them, 4 turns the plan before into it */
    Rays r, now;             /* the one that is drawn, the one that is shown (no z) */
    u8 *next, *old, *map;    /* a byte a texel: drawn, the one before in its place, what is shown (without what turns) */
    int step;                /* of the change */
    GLuint tex[3];           /* by turns: one that the chip still reads would have to wait for */
    int tw[3], th[3];
    u32 at_tex, fresh, n, at; /* fresh: a bit for each texture that has the map as it is */
    Caster *c;
    f32 ox, oy, cx, cy, last_ox, last_oy, sun[3], map_sun[3], sx0, sy0, strength, next_strength, fade;
    u64 t_last, t_done, t_begin, t_step;
    u32 rest;                /* how long until the next plan */
    u32 tris, spent, hash, next_hash;
    Corners v;
    f32 q[4][4], qp[4];      /* a place as seen from the eye -> its ray, as a share of the plan, and its height; how dark, from where to where */
    struct {
        Caster c[TURNING], next[TURNING];
        u32 n, next_n;
        s16 *z;
        u8 *px;
        u64 t;
        f32 at[2];
        double time;
        u32 us, times;
    } T;
} S;
static struct { /* the thread; the picture's one only looks whether it is done */
    pthread_mutex_t lock, mesh; /* mesh: while it reads any */
    pthread_cond_t wake;
    int there, go, busy, done, wanted;
    Corners v;
} W = {.lock = PTHREAD_MUTEX_INITIALIZER, .mesh = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER};

static u64 now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000u + (u64)t.tv_nsec / 1000u;
}

void osk_gfx_set_thing_shadows(int on) {
    on = on != 0;
    if (on && !S.c) {
        S.c = (Caster *)malloc(CASTERS * sizeof *S.c);
        S.r.z = (s16 *)malloc(QN * QN * 2u), S.r.leaf = (s16 *)malloc(QN * QN * 2u), S.T.z = (s16 *)malloc(TURN_N * TURN_N * 2u), S.T.px = (u8 *)malloc(TURN_N * TURN_N);
        S.next = (u8 *)malloc(QN * QN), S.old = (u8 *)malloc(QN * QN), S.map = (u8 *)malloc(QN * QN);
        if (!S.c || !S.r.z || !S.r.leaf || !S.T.z || !S.T.px || !S.next || !S.old || !S.map) {
            OSK_LOGW("gles: no memory for the shadows of things");
            free(S.c), free(S.r.z), free(S.r.leaf), free(S.T.z), free(S.T.px), free(S.next), free(S.old), free(S.map);
            memset(&S, 0, sizeof S);
            return;
        }
    }
    if (on != S.on) S.shown = S.state = 0;
    S.on = on;
}

int osk_gfx_shadow_wants_casters(void) { return S.on && S.state == 1 ? OSK_SH_WANT_STATIC : 0; }
void osk_gfx_shadow_area(OskFrameView *v) {
    v->shadow_center[0] = S.cx, v->shadow_center[1] = S.cy, v->shadow_center[2] = v->cam_pos[2];
    v->shadow_radius = SPAN * .6f, v->shadow_far = SPAN * .5f;
}

/* How much sun there is at a place, 0..1. */
f32 osk_gfx_sun_at(const f32 p[3]) {
    const Rays *r = &S.now;
    if (!S.on || !S.shown) return 1.f;
    const f32 h = p[2] - r->z0;
    const int x = (int)((p[0] - r->sx * h - r->ox) * (1.f / STEP)), y = (int)((p[1] - r->sy * h - r->oy) * (1.f / STEP));
    if (x < 1 || y < 1 || x >= r->w - 1 || y >= r->h - 1) return 1.f;
    const int top = (int)((h + LIFT + .5f * SOFT) * 255.f / r->span);
    u32 hit = 0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) hit += (int)S.map[(y + j) * r->w + x + i] > top;
    return 1.f - (f32)hit * (1.f / 9.f) * S.strength;
}

/* What is see-through in places (twigs with needles or leaves): its height in steps of 8, and in the three lowest bits how many lie
 * over each other there. One lets much of the sun through, five next to nothing. */
#define LAYERS 7
static inline s16 one_more(s16 q, s16 h) {
    const int n = q & LAYERS, top = h > q ? h : q;
    return (s16)((top & ~LAYERS) | (n < LAYERS ? n + 1 : n));
}

/* One triangle, corners in texels of the plan. under: it is see-through in places, and this is the plan of what is not. */
static void tri(const Rays *r, const f32 *a, const f32 *b, const f32 *c, const s16 *under) {
    f32 x0 = a[0], x1 = a[0], y0 = a[1], y1 = a[1];
    if (b[0] < x0) x0 = b[0]; else x1 = b[0];
    if (c[0] < x0) x0 = c[0]; else if (c[0] > x1) x1 = c[0];
    if (b[1] < y0) y0 = b[1]; else y1 = b[1];
    if (c[1] < y0) y0 = c[1]; else if (c[1] > y1) y1 = c[1];
    if (x1 < 0.f || y1 < 0.f || x0 >= (f32)r->w || y0 >= (f32)r->h) return;
    if (x0 < 0.f) x0 = 0.f;
    if (y0 < 0.f) y0 = 0.f;
    if (x1 > (f32)r->w) x1 = (f32)r->w;
    if (y1 > (f32)r->h) y1 = (f32)r->h;
    const int i0 = (int)(x0 + .5f), i1 = (int)(x1 + .5f), j0 = (int)(y0 + .5f), j1 = (int)(y1 + .5f);
    const f32 ex = b[0] - a[0], ey = b[1] - a[1], fx = c[0] - a[0], fy = c[1] - a[1], area = ex * fy - ey * fx;
    if (i0 >= i1 || j0 >= j1 || (area < .02f && area > -.02f)) { /* between the middles of the texels: the one it is in */
        if (x1 - x0 > 2.f || y1 - y0 > 2.f) return;
        const int x = (int)(.5f * (x0 + x1)), y = (int)(.5f * (y0 + y1));
        if (x >= r->w || y >= r->h) return;
        s16 *q = r->z + y * r->w + x;
        const s16 z = (s16)((a[2] + b[2] + c[2]) * (1.f / 3.f));
        if (under) { /* (many small ones are beside each other rather than over each other) */
            if (z > under[y * r->w + x] + (int)LIFT && ((*q & LAYERS) < 3 || z > *q)) *q = (*q & LAYERS) < 3 ? one_more(*q, z) : (s16)((z & ~LAYERS) | (*q & LAYERS));
        } else if (z > *q) *q = z;
        return;
    }
    const f32 k = 1.f / area, px = (f32)i0 + .5f - a[0], py = (f32)j0 + .5f - a[1];
    /* the shares of b and c, and the height, at the first texel, then what a step right and a step up add */
    const f32 ux = fy * k, uy = -fx * k, vx = -ey * k, vy = ex * k, zb = b[2] - a[2], zc = c[2] - a[2];
    const f32 zx = ux * zb + vx * zc, zy = uy * zb + vy * zc;
    f32 u = px * ux + py * uy, v = px * vx + py * vy, z = a[2] + px * zx + py * zy;
    s16 *row = r->z + j0 * r->w;
    if (under) under += j0 * r->w;
    for (int j = j0; j < j1; j++, u += uy, v += vy, z += zy, row += r->w, under = under ? under + r->w : NULL) {
        f32 u1 = u, v1 = v, z1 = z;
        for (int i = i0; i < i1; i++, u1 += ux, v1 += vx, z1 += zx) {
            if (u1 < 0.f || v1 < 0.f || u1 + v1 > 1.f) continue;
            const s16 h = (s16)z1;
            if (under) {
                if (h > under[i] + (int)LIFT) row[i] = one_more(row[i], h);
            } else if (h > row[i]) row[i] = h;
        }
    }
}

/* The triangles of one part of a thing; returns how many. */
static u32 part(const Rays *r, const Caster *c, Corners *to_v) {
    const GlMesh *g = gl_mesh_get(c->mesh);
    const f32 k1 = 1.f / STEP;
    if (!g || !g->cpu || g->terrain || c->sub >= g->sub_count) return 0;
    const GlSub *d = &g->subs[c->sub];
    if (d->kind != K_LIT || d->blend || d->decal || !d->index_count) return 0;
    u32 first = d->index_first, count = d->index_count;
    const f32 *W = c->w, sc = sqrtf(W[0] * W[0] + W[4] * W[4] + W[8] * W[8]);
    for (u32 l = 0; l < g->levels && g->lod_err[l] * sc <= .7f * STEP && d->lod_count[l]; l++) first = d->lod_first[l], count = d->lod_count[l];
    /* the thing's own numbers -> texels of the plan */
    f32 M[3][4];
    for (int i = 0; i < 3; i++) {
        M[i][3] = W[i * 4 + 3];
        for (int j = 0; j < 3; j++) M[i][3] += W[i * 4 + j] * g->pos_bias[j], M[i][j] = W[i * 4 + j] * g->pos_scale[j];
    }
    M[2][3] -= r->z0;
    for (int j = 0; j < 4; j++) M[0][j] = (M[0][j] - r->sx * M[2][j]) * k1, M[1][j] = (M[1][j] - r->sy * M[2][j]) * k1;
    M[0][3] -= r->ox * k1, M[1][3] -= r->oy * k1;
    { /* beside the plan? */
        const f32 *o = d->sphere, reach = o[3] * sc * k1;
        f32 c[3];
        for (int i = 0; i < 3; i++) c[i] = W[i * 4] * o[0] + W[i * 4 + 1] * o[1] + W[i * 4 + 2] * o[2] + W[i * 4 + 3];
        const f32 h = c[2] - r->z0, x = (c[0] - r->sx * h - r->ox) * k1, y = (c[1] - r->sy * h - r->oy) * k1;
        const f32 rx = reach * (1.f + fabsf(r->sx)), ry = reach * (1.f + fabsf(r->sy));
        if (x + rx < 0.f || y + ry < 0.f || x - rx > (f32)r->w || y - ry > (f32)r->h) return 0;
    }
    const u16 *ix = (const u16 *)(const void *)(g->cpu + g->cpu_ib) + first;
    u32 lo = ~0u, hi = 0;
    for (u32 i = 0; i < count; i++) {
        if (ix[i] < lo) lo = ix[i];
        if (ix[i] > hi) hi = ix[i];
    }
    if (hi < lo) return 0;
    if (hi - lo + 1u > to_v->cap) {
        const u32 cap = hi - lo + 1025u;
        void *t = realloc(to_v->v, cap * sizeof *to_v->v);
        if (!t) return 0;
        to_v->v = (f32(*)[3])t, to_v->cap = cap;
    }
    f32(*const at)[3] = to_v->v;
    const u32 st = osk_vertex_stride(g->layout);
    const u8 *s = g->cpu + d->vertex_off + lo * st;
    for (u32 i = 0; i <= hi - lo; i++, s += st) {
        const s16 *q = (const s16 *)(const void *)s;
        const f32 x = q[0], y = q[1], z = q[2];
        for (int k = 0; k < 3; k++) at[i][k] = M[k][0] * x + M[k][1] * y + M[k][2] * z + M[k][3];
    }
    Rays to = *r;
    const s16 *under = NULL;
    if (r->leaf && (d->at || (d->pflags & PF_AT)) && !d->solid) to.z = r->leaf, under = r->z;
    for (u32 i = 0; i + 2 < count; i += 3) tri(&to, at[ix[i] - lo], at[ix[i + 1] - lo], at[ix[i + 2] - lo], under);
    return count / 3u;
}

/* The plan that has every ray that meets the land around the player, or what stands on it. */
static int begin(const OskFrameView *v) {
    Rays *r = &S.r;
    f32 lo = 1e9f, hi = -1e9f, x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    r->sx = S.sun[0] / S.sun[2], r->sy = S.sun[1] / S.sun[2];
    const int c0 = (int)floorf(S.ox / 4096.f), c1 = (int)floorf((S.ox + SPAN - 1.f) / 4096.f), d0 = (int)floorf(S.oy / 4096.f), d1 = (int)floorf((S.oy + SPAN - 1.f) / 4096.f);
    for (int cy = d0; cy <= d1; cy++)
        for (int cx = c0; cx <= c1; cx++) {
            const f32 *z = gl_land(cx, cy);
            for (int y = 0; z && y < 33; y += 2)
                for (int x = 0; x < 33; x += 2) {
                    const f32 wx = (f32)cx * 4096.f + (f32)x * GRID, wy = (f32)cy * 4096.f + (f32)y * GRID, h = z[y * 33 + x];
                    if (wx < S.ox || wy < S.oy || wx > S.ox + SPAN || wy > S.oy + SPAN) continue;
                    lo = fminf(lo, h), hi = fmaxf(hi, h);
                    for (int k = 0; k < 2; k++) {
                        const f32 up = h + (f32)k * ABOVE, qx = wx - r->sx * up, qy = wy - r->sy * up;
                        x0 = fminf(x0, qx), x1 = fmaxf(x1, qx), y0 = fminf(y0, qy), y1 = fmaxf(y1, qy);
                    }
                }
        }
    if (hi < lo) return 0;
    r->z0 = floorf((lo - 32.f) / LEVEL) * LEVEL;
    r->span = ceilf((hi + .5f * ABOVE - r->z0) / LEVEL) * LEVEL;
    x0 += r->sx * r->z0, x1 += r->sx * r->z0, y0 += r->sy * r->z0, y1 += r->sy * r->z0;
    const f32 most = (QN - 4) * STEP, mx = v->cam_pos[0] - r->sx * (v->cam_pos[2] - r->z0), my = v->cam_pos[1] - r->sy * (v->cam_pos[2] - r->z0);
    if (x1 - x0 > most) x0 = fminf(fmaxf(mx - .5f * most, x0), x1 - most), x1 = x0 + most;
    if (y1 - y0 > most) y0 = fminf(fmaxf(my - .5f * most, y0), y1 - most), y1 = y0 + most;
    r->ox = floorf(x0 / STEP) * STEP - STEP, r->oy = floorf(y0 / STEP) * STEP - STEP;
    r->w = ((int)((x1 - r->ox) / STEP) + 5) & ~3, r->h = (int)((y1 - r->oy) / STEP) + 2;
    if (r->w > QN) r->w = QN;
    if (r->h > QN) r->h = QN;
    return 1;
}
/* One row of the land's squares; it is in the plan as well, so that a place is compared with what is there without any thing. */
#define LAND_ROWS ((u32)(SPAN / GRID))
static void land_row(u32 row) {
    const Rays *r = &S.r;
    const f32 k = 1.f / STEP, wy = S.oy + (f32)row * GRID;
    const int cy = (int)floorf(wy / 4096.f), y = (int)((wy - (f32)cy * 4096.f) / GRID + .5f), nx = (int)(SPAN / GRID);
    f32 a[2][(int)(SPAN / GRID) + 1][3];
    u8 there[(int)(SPAN / GRID) + 1];
    const f32 *z = NULL;
    int have = 1 << 30;
    for (int i = 0; i <= nx; i++) {
        const f32 wx = S.ox + (f32)i * GRID;
        int cx = (int)floorf(wx / 4096.f);
        if (i == nx && wx == (f32)cx * 4096.f) cx--;
        if (cx != have) z = gl_land(cx, cy), have = cx;
        const int x = (int)((wx - (f32)cx * 4096.f) / GRID + .5f);
        there[i] = z != NULL;
        for (int j = 0; z && j < 2; j++) {
            const f32 h = z[(y + j) * 33 + x] - r->z0;
            a[j][i][0] = (wx - r->sx * h - r->ox) * k, a[j][i][1] = (wy + (f32)j * GRID - r->sy * h - r->oy) * k, a[j][i][2] = h;
        }
        if (i && there[i] && there[i - 1]) {
            tri(r, a[0][i - 1], a[0][i], a[1][i], NULL);
            tri(r, a[0][i - 1], a[1][i], a[1][i - 1], NULL);
        }
    }
}

static void tex_bind(GLuint id) {
    if (g_gl.unit != 5) glActiveTexture(GL_TEXTURE5), g_gl.unit = 5;
    if (g_gl.tex[5] != id) glBindTexture(GL_TEXTURE_2D, id), g_gl.tex[5] = id;
}
/* The map into the texture that has not been read for longest. all: it is another one than before. */
static void upload(int all) {
    const u32 k = S.at_tex = (S.at_tex + 1u) % 3u;
    if (all) S.fresh = 0;
    if (S.fresh >> k & 1u) return;
    S.fresh |= 1u << k;
    if (!S.tex[k]) glGenTextures(1, &S.tex[k]);
    tex_bind(S.tex[k]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (S.tw[k] != S.now.w || S.th[k] != S.now.h) {
        S.tw[k] = S.now.w, S.th[k] = S.now.h;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, S.now.w, S.now.h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, S.map);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, S.now.w, S.now.h, GL_LUMINANCE, GL_UNSIGNED_BYTE, S.map);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}
static inline u8 byte_of(int z, int k) { const int b = z < 0 ? 0 : z * k >> 16; return (u8)(b > 255 ? 255 : b); }

static void from_eye(const OskFrameView *v) {
    const Rays *r = &S.now;
    const f32 k = 1.f / STEP, up = v->cam_pos[2] - r->z0, w = k / (f32)r->w, h = k / (f32)r->h, s = 1.f / SOFT;
    const f32 q[4][4] = {{w, 0.f, -r->sx * w, (v->cam_pos[0] - r->sx * up - r->ox) * w}, {0.f, h, -r->sy * h, (v->cam_pos[1] - r->sy * up - r->oy) * h}, {0.f, 0.f, s, (up + LIFT) * s},
                         {S.strength * S.fade, SHADE_FAR, 1.f / 640.f, 0.f}};
    memcpy(S.q, q, sizeof q);
    S.qp[0] = r->span * s;
}

/* The map, and the nearest thing that turns as it stands now on top of it. all: the map is another one than before. */
static void show(const OskFrameView *v, u64 t0, int all) {
    const Rays *p = &S.now;
    const Caster *best = NULL;
    f32 far = TURN_FAR * TURN_FAR;
    for (u32 i = 0; i < S.T.n; i++) {
        const f32 x = S.T.c[i].w[3] - v->cam_pos[0], y = S.T.c[i].w[7] - v->cam_pos[1], d = x * x + y * y;
        if (d < far) far = d, best = &S.T.c[i];
    }
    if (!best && !all) return;
    if (best && (best->w[3] != S.T.at[0] || best->w[7] != S.T.at[1])) all = 1, S.T.at[0] = best->w[3], S.T.at[1] = best->w[7];
    upload(all);
    S.T.t = t0;
    if (!best) return;
    const OskIdleRotor *o = &osk_idle_rotors[best->idle - 1u];
    const f32 *W = best->w, sc = sqrtf(W[0] * W[0] + W[4] * W[4] + W[8] * W[8]);
    f32 reach = 0.f, hub[3], a[3];
    for (u32 i = 0; i < S.T.n; i++) {
        const Caster *c = &S.T.c[i];
        const GlMesh *g = gl_mesh_get(c->mesh);
        if (!g || c->w[3] != W[3] || c->w[7] != W[7] || c->w[11] != W[11] || c->sub >= g->sub_count) continue;
        const f32 *q = g->subs[c->sub].sphere, x = q[0] - o->pivot[0], y = q[1] - o->pivot[1], z = q[2] - o->pivot[2];
        reach = fmaxf(reach, sqrtf(x * x + y * y + z * z) + q[3]);
    }
    if (reach <= 0.f) return; /* its mesh is not there yet, or no longer */
    reach *= sc;
    for (int i = 0; i < 3; i++) {
        hub[i] = W[i * 4] * o->pivot[0] + W[i * 4 + 1] * o->pivot[1] + W[i * 4 + 2] * o->pivot[2] + W[i * 4 + 3];
        a[i] = (W[i * 4] * o->axis[0] + W[i * 4 + 1] * o->axis[1] + W[i * 4 + 2] * o->axis[2]) / sc;
    }
    /* how far the disc reaches in the plan, on either side of its middle */
    const f32 up = hub[2] - p->z0, fx = a[0] - p->sx * a[2], fy = a[1] - p->sy * a[2], x = hub[0] - p->sx * up, y = hub[1] - p->sy * up;
    const f32 rx = reach * sqrtf(fmaxf(1.f + p->sx * p->sx - fx * fx, 0.f)) + 100.f * fabsf(fx) + 32.f, ry = reach * sqrtf(fmaxf(1.f + p->sy * p->sy - fy * fy, 0.f)) + 100.f * fabsf(fy) + 32.f;
    if (-v->view[8] * (x - v->cam_pos[0]) - v->view[9] * (y - v->cam_pos[1]) < -(rx + ry)) return; /* behind who looks */
    int x0 = (int)((x - rx - p->ox) * (1.f / STEP)), y0 = (int)((y - ry - p->oy) * (1.f / STEP)), x1 = (int)((x + rx - p->ox) * (1.f / STEP)) + 2, y1 = (int)((y + ry - p->oy) * (1.f / STEP)) + 2;
    x0 = x0 < 1 ? 1 : x0, y0 = y0 < 1 ? 1 : y0, x1 = x1 > p->w - 1 ? p->w - 1 : x1, y1 = y1 > p->h - 1 ? p->h - 1 : y1;
    if (x1 - x0 > TURN_N) x1 = x0 + TURN_N;
    if (y1 - y0 > TURN_N) y1 = y0 + TURN_N;
    if (x1 - x0 < 2 || y1 - y0 < 2) return;
    Rays t = *p;
    t.z = S.T.z, t.leaf = NULL, t.w = x1 - x0, t.h = y1 - y0, t.ox = p->ox + (f32)x0 * STEP, t.oy = p->oy + (f32)y0 * STEP;
    for (int i = 0, n = t.w * t.h; i < n; i++) t.z[i] = EMPTY;
    const double time = osk_world_idle_time();
    for (u32 i = 0; i < S.T.n; i++) {
        const Caster *c = &S.T.c[i];
        if (c->w[3] != W[3] || c->w[7] != W[7] || c->w[11] != W[11]) continue;
        Caster m = *c;
        osk_idle_world(m.w, c->w, (u8)c->idle, time);
        part(&t, &m, &S.v);
    }
    const int k = (int)(255.f * 65536.f / p->span);
    for (int j = 0; j < t.h; j++)
        for (int i = 0; i < t.w; i++) {
            const u8 there = S.map[(y0 + j) * p->w + x0 + i], b = byte_of(t.z[j * t.w + i], k);
            S.T.px[j * t.w + i] = b > there ? b : there;
        }
    tex_bind(S.tex[S.at_tex]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, t.w, t.h, GL_LUMINANCE, GL_UNSIGNED_BYTE, S.T.px);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    S.T.us += (u32)(now_us() - t0);
    if (++S.T.times == 200u) {
        static int said;
        if (said++ < 4) OSK_LOGI("gles: the shadow of what turns, %dx%d: %u us each", t.w, t.h, (unsigned)(S.T.us / S.T.times));
        S.T.us = S.T.times = 0;
    }
}

/* The rim of a thing is as low as makes the filter's middle between it and what is beside it the middle of the shadow's edge: so
 * the edge is a line, and soft, instead of stairs. */
static void rims(u8 *restrict o, const u8 *restrict a, int w, int h, int most) {
    for (int y = 1; y < h - 1; y++) {
        const u8 *restrict q = a + y * w;
        u8 *restrict p = o + y * w;
        for (int x = 1; x < w - 1; x++) {
            u8 m = q[x - 1] < q[x + 1] ? q[x - 1] : q[x + 1];
            const u8 n = q[x - w] < q[x + w] ? q[x - w] : q[x + w];
            m = m < n ? m : n;
            m = m > 255 - most ? 255 : (u8)(m + most);
            p[x] = q[x] < m ? q[x] : m;
        }
    }
}
/* The programs look 16 units off the surface (SHADE_AT), or it would throw shadows on itself. How much higher than the surface
 * that is on the same ray of the sun: 16 on flat land, two or three times that where the sun only grazes a slope. q: a place in
 * the plan; its neighbours say how the land lies there (the nearer one of two, for beside it there may be a trunk). */
#define OFF 16.f
static inline int off_surface(const Rays *r, const s16 *q) {
    const int z = *q, a = z - q[-1], b = q[1] - z, c = z - q[-r->w], d = q[r->w] - z;
    const f32 x = (f32)(abs(a) < abs(b) ? a : b) * (1.f / STEP), y = (f32)(abs(c) < abs(d) ? c : d) * (1.f / STEP), s = 1.f + r->sx * x + r->sy * y, l = x * x + y * y + s * s;
    return (int)(OFF * (l < 16.f ? sqrtf(l) : 4.f));
}
/* The heights as bytes, and the plan that is shown in the place and in the numbers of this one. */
static void next_map(void) {
    const Rays *r = &S.r, *b = &S.now;
    const int w = r->w, h = r->h, k = (int)(255.f * 65536.f / r->span);
    /* Under leaves it is dark in part, the darker the more there are over each other, and here more and there less: they are as high
     * above what is below them as makes it so. In hilly country a byte is up to 25 units of height: where it falls between two of
     * them the places differ by that much, so that together they are as dark as they should be. What a Tegra 3 reads from a texture
     * is rounded down to 256ths, though a byte is a 255th: half a byte more, and a 256th of the height. */
    static const f32 dark[LAYERS + 1] = {0.f, .3f, .42f, .52f, .6f, .66f, .7f, .72f};
    s16 much[LAYERS + 1][16];
    const f32 byte = r->span * (1.f / 255.f), differ = fmaxf(byte, .3f * SOFT);
    for (int n = 0; n <= LAYERS; n++)
        for (int i = 0; i < 16; i++) much[n][i] = (s16)(LIFT + SOFT * dark[n] + byte + differ * (((f32)i + .5f) * (1.f / 16.f) - .5f));
    const u32 ax = (u32)(s32)floorf(r->ox / STEP + .5f), ay = (u32)(s32)floorf(r->oy / STEP + .5f); /* the same place looks the same in the next plan */
    for (int y = 0; y < h; y++)
        for (int x = 0, off = 0, of = -2; x < w; x++) {
            const int i = y * w + x, z = r->z[i], l = r->leaf[i];
            int top = z;
            if (l > z && x && y && x < w - 1 && y < h - 1) {
                const u32 g = (((u32)x + ax) / 2u * 0x9E3779B1u ^ ((u32)y + ay) / 2u * 0x85EBCA6Bu) * 0xC2B2AE35u;
                if (x - of > 1) off = off_surface(r, r->z + i), of = x; /* it will do for the one beside it, too */
                const int m = z + much[l & LAYERS][g >> 28] + (z >> 8) + off;
                top = l < m ? l : m;
            }
            S.next[i] = byte_of(top, k);
        }
    memset(S.next, 0, (size_t)w), memset(S.next + (h - 1) * w, 0, (size_t)w); /* what is beside the plan gets its edge */
    for (int y = 0; y < h; y++) S.next[y * w] = S.next[y * w + w - 1] = 0;
    memcpy(S.old, S.next, (size_t)(w * h));
    rims(S.next, S.old, w, h, (int)((2.f * LIFT + SOFT) * 255.f / r->span + .5f));
    memcpy(S.old, S.next, (size_t)(w * h));
    if (!S.shown) return;
    u8 as[256];
    for (int i = 0; i < 256; i++) {
        const f32 z = ((f32)i * b->span * (1.f / 255.f) + b->z0 - r->z0) * 255.f / r->span;
        as[i] = (u8)(!i || z < 0.f ? 0.f : z > 255.f ? 255.f : z + .5f);
    }
    const int dx = (int)floorf((r->ox - b->ox + b->sx * (b->z0 - r->z0)) * (1.f / STEP) + .5f), dy = (int)floorf((r->oy - b->oy + b->sy * (b->z0 - r->z0)) * (1.f / STEP) + .5f);
    const int x0 = dx < 0 ? 1 - dx : 1, x1 = b->w - 1 - dx < w - 1 ? b->w - 1 - dx : w - 1;
    for (int y = 1; y < h - 1; y++) {
        if (y + dy < 1 || y + dy >= b->h - 1) continue;
        const u8 *q = S.map + (y + dy) * b->w + dx;
        u8 *o = S.old + y * w;
        for (int x = x0; x < x1; x++) o[x] = as[q[x]];
    }
}
static void mix(int t) { /* t of CHANGE steps from the old one to the next */
    const u8 *a = S.old, *b = S.next;
    const int m = t * 256 / CHANGE;
    for (int i = 0, n = S.r.w * S.r.h; i < n; i++) S.map[i] = (u8)((a[i] * (256 - m) + b[i] * m) >> 8);
}

/* Before a mesh goes, or new land comes: the thread may be reading there. It asks between two things whether anybody waits. */
void gl_shade_hold(int on) {
    if (!on) { pthread_mutex_unlock(&W.mesh); return; }
    __atomic_add_fetch(&W.wanted, 1, __ATOMIC_SEQ_CST);
    pthread_mutex_lock(&W.mesh);
    __atomic_sub_fetch(&W.wanted, 1, __ATOMIC_SEQ_CST);
}
static int drawing(void) { return __atomic_load_n(&S.state, __ATOMIC_ACQUIRE) == 2; }
static void draw_plan(void) {
    const Rays *r = &S.r;
    const u64 t0 = now_us();
    for (int i = 0, n = r->w * r->h; i < n; i++) r->z[i] = r->leaf[i] = EMPTY;
    pthread_mutex_lock(&W.mesh);
    for (; S.at < LAND_ROWS + S.n && drawing(); S.at++) {
        if (S.at < LAND_ROWS) land_row(S.at);
        else S.tris += part(r, &S.c[S.at - LAND_ROWS], &W.v);
        if (!__atomic_load_n(&W.wanted, __ATOMIC_SEQ_CST)) continue;
        pthread_mutex_unlock(&W.mesh);
        while (__atomic_load_n(&W.wanted, __ATOMIC_SEQ_CST)) nanosleep(&(struct timespec){0, 100000}, NULL);
        pthread_mutex_lock(&W.mesh);
    }
    pthread_mutex_unlock(&W.mesh);
    if (!drawing()) return;
    next_map();
    S.spent = (u32)(now_us() - t0);
    W.done = 1;
}
static void *shade_main(void *a) {
    (void)a;
    setpriority(PRIO_PROCESS, 0, 5); /* (this thread) after the game, the picture and the sound */
    for (;;) {
        pthread_mutex_lock(&W.lock);
        while (!W.go) pthread_cond_wait(&W.wake, &W.lock);
        W.go = 0;
        pthread_mutex_unlock(&W.lock);
        draw_plan();
        __atomic_store_n(&W.busy, 0, __ATOMIC_RELEASE);
    }
    return NULL;
}
static void draw_plan_there(void) {
    if (!W.there) {
        pthread_t th;
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setstacksize(&at, 256u << 10);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        W.there = pthread_create(&th, &at, shade_main, NULL) == 0 ? 1 : -1;
        pthread_attr_destroy(&at);
        if (W.there < 0) OSK_LOGW("gles: no thread for the shadows of things");
    }
    W.done = 0;
    if (W.there < 0) { draw_plan(); return; }
    __atomic_store_n(&W.busy, 1, __ATOMIC_RELEASE);
    pthread_mutex_lock(&W.lock);
    W.go = 1;
    pthread_cond_signal(&W.wake);
    pthread_mutex_unlock(&W.lock);
}

/* Called with every picture of the game, before anything is drawn. */
void gl_shade_frame(const OskFrameView *v, const OskDrawList *list) {
    if (!S.on) return;
    const u64 t0 = now_us();
    const f32 dt = S.t_last ? fminf((f32)(t0 - S.t_last) * 1e-6f, .2f) : 0.f;
    S.t_last = t0;
    S.hidden = v->world_map || v->local_map;
    if (S.hidden) return;
    if (v->interior || v->sun_dir[2] < MIN_SUN) {
        S.shown = S.state = 0;
        return;
    }
    const f32 mx = v->cam_pos[0], my = v->cam_pos[1];
    f32 far = S.shown ? fmaxf(fabsf(mx - (S.last_ox + .5f * SPAN)), fabsf(my - (S.last_oy + .5f * SPAN))) : 1e9f;
    if (far > GONE) S.shown = 0, far = 1e9f; /* another place */
    if (S.state == 2 && (fabsf(mx - S.cx) > FAR_OFF || fabsf(my - S.cy) > FAR_OFF)) S.state = 0;
    if (S.state == 4) { /* (of what turns there may be another list) */
        if (!S.step || t0 - S.t_step >= CHANGE_US) {
            S.step = S.shown ? S.step + 1 : CHANGE;
            S.t_step = t0;
            mix(S.step);
            const f32 t = (f32)S.step / CHANGE;
            s16 *const none = NULL;
            S.now = S.r, S.now.z = S.now.leaf = none, S.now.sx = S.sx0 + (S.r.sx - S.sx0) * t, S.now.sy = S.sy0 + (S.r.sy - S.sy0) * t;
            if (S.step == 1 || !S.shown) memcpy(S.T.c, S.T.next, S.T.next_n * sizeof(Caster)), S.T.n = S.T.next_n;
            if (!S.shown) S.fade = 0.f, S.strength = S.next_strength;
            S.shown = 1;
            show(v, t0, 1);
            if (S.step == CHANGE) S.state = 0, S.t_done = t0;
        }
    } else if (S.shown && S.T.n && t0 - S.T.t >= TURN_US) show(v, t0, 0);
    if (S.shown) {
        S.strength += fminf(fmaxf(S.next_strength - S.strength, -dt), dt);
        S.fade = fminf(S.fade + dt, 1.f);
        from_eye(v);
    }
    if (S.state == 4 || __atomic_load_n(&W.busy, __ATOMIC_ACQUIRE)) return; /* (also busy with one that is of no use any more) */
    if (S.state == 0) {
        if (!S.shown || far > 700.f || t0 - S.t_done > S.rest) {
            /* the middle on a corner of the land, a little ahead of who walks */
            const f32 fx = -v->view[8], fy = -v->view[9], l = sqrtf(fx * fx + fy * fy), k = l > 1e-3f && far > 700.f ? 500.f / l : 0.f;
            S.ox = S.last_ox, S.oy = S.last_oy;
            if (far > 700.f) S.ox = floorf((mx + fx * k - .5f * SPAN) / GRID) * GRID, S.oy = floorf((my + fy * k - .5f * SPAN) / GRID) * GRID;
            S.cx = S.ox + .5f * SPAN, S.cy = S.oy + .5f * SPAN;
            S.state = 1, S.t_begin = t0;
        }
        return;
    }
    if (S.state == 1) {
        if (!list->shadow_has_static || !list->shadow_casters) return;
        const f32 *d = v->sun_dir, l = 1.f / sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (int i = 0; i < 3; i++) S.sun[i] = d[i] * l;
        S.next_strength = fminf((S.sun[2] - MIN_SUN) * (1.f / (FULL_SUN - MIN_SUN)), 1.f);
        u32 hash = 0;
        S.n = S.T.next_n = 0;
        for (u32 i = 0; i < list->shadow_static_count && S.n < CASTERS; i++) {
            const OskDrawItem *it = &list->shadow_casters[i];
            if (it->pass == OSK_PASS_TERRAIN || !it->world) continue;
            const int turns = it->snow && it->snow <= OSK_IDLE_ROTORS;
            if (turns && S.T.next_n == TURNING) continue;
            Caster *c = turns ? &S.T.next[S.T.next_n++] : &S.c[S.n++];
            c->mesh = it->mesh, c->sub = it->submesh, c->idle = it->snow;
            memcpy(c->w, it->world, sizeof c->w);
            hash = (hash ^ c->mesh ^ c->sub << 12) * 0x9E3779B1u + (u32)(s32)c->w[3] + ((u32)(s32)c->w[7] << 16);
        }
        /* nothing has come or gone, the player is where he was and so is the sun: it can stay as it is */
        if (S.shown && hash == S.hash && S.ox == S.last_ox && S.oy == S.last_oy && S.sun[0] * S.map_sun[0] + S.sun[1] * S.map_sun[1] + S.sun[2] * S.map_sun[2] > .9998f) {
            S.state = 0, S.t_done = t0;
            return;
        }
        S.rest = hash == S.hash ? 5000000u : 2500000u; /* sooner while things are still coming */
        S.next_hash = hash;
        S.at = S.tris = 0;
        S.state = begin(v) ? 2 : 0;
        if (S.state == 2) draw_plan_there();
    } else if (!W.done) S.state = 0;
    else {
        S.last_ox = S.ox, S.last_oy = S.oy, S.hash = S.next_hash;
        memcpy(S.map_sun, S.sun, sizeof S.sun);
        S.sx0 = S.shown ? S.now.sx : S.r.sx, S.sy0 = S.shown ? S.now.sy : S.r.sy;
        S.state = 4, S.step = 0;
        static u32 said;
        if (said++ < 6u || !(said & 31u))
            OSK_LOGI("gles: shadows of %u things, %u triangles, plan %dx%d of %.0f: %u us in the thread, there after %u ms", (unsigned)S.n, (unsigned)S.tris, S.r.w, S.r.h, (double)S.r.span,
                     (unsigned)S.spent, (unsigned)((t0 - S.t_begin) / 1000u));
    }
}

int gl_shade_on(void) { return S.on && S.shown && !S.hidden; }
void gl_shade_bind(GlProg *p, const f32 M[12]) { /* M: the thing's own numbers -> place - eye */
    if (p->uQ < 0) return;
    f32 q[4][4];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++) q[i][j] = S.q[i][0] * M[j] + S.q[i][1] * M[4 + j] + S.q[i][2] * M[8 + j] + (j == 3 ? S.q[i][3] : 0.f);
    memcpy(q[3], S.q[3], 16);
    glUniform4fv(p->uQ, 4, q[0]);
    gl_frag4(p, 2, p->uQp, S.qp);
    tex_bind(S.tex[S.at_tex]);
}
