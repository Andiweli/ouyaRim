/* osk_gfx_submit: frame block, sorting, per-draw uniforms. Lighting is done in object space (one matrix per draw). */
#include "gles.h"
#include "asset/mesh_runs.h"
#include "gfx/gfx_actorshade.h"
#include "gfx/gfx_drawblock.h"
#include "gfx/gfx_meshlod.h"
#include <stdlib.h>
#include <time.h>

static u32 now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u32)((u64)t.tv_sec * 1000000u + (u64)t.tv_nsec / 1000u);
}

static const OskFrameView *V;
static const OskDrawList *s_list;
static int s_veil; /* 1: only the depth of a see-through body, 2: its colour at that depth */
static f32 s_proj_scale;
static OskMeshLodCache s_lodc;
static OskRunView s_sides;
static int s_fp_now; /* the hands: their own camera slice, never cut */
static f32 (*s_snow)[4];
static u32 s_snow_n;
static f32 s_wind[2] = {1, 0}, s_wind_speed;

void osk_gfx_set_snow(const f32 (*ramp)[4], u32 n) {
    f32(*p)[4] = (f32(*)[4])malloc((n + 1) * 16);
    if (!p) return;
    if (n) memcpy(p, ramp, n * 16);
    osk_gfx_rt_sync();
    free(s_snow);
    s_snow = p, s_snow_n = n;
}
void osk_gfx_set_snow_noise(OskGpuTexture t) { (void)t; }
static OskGpuTexture s_snow_glow;
void osk_gfx_set_snow_glow(OskGpuTexture t) { s_snow_glow = t; }
static void unpack_rgb(f32 out[4], f32 c, f32 k) {
    const u32 v = (u32)c;
    out[0] = (f32)(v >> 16 & 255u) * k, out[1] = (f32)(v >> 8 & 255u) * k, out[2] = (f32)(v & 255u) * k, out[3] = 0.f;
}
void osk_gfx_set_weather(const OskGfxWeather *w) {
    if (!w) return;
    gl_fx_weather(w);
    s_wind[0] = w->wind_dir[0], s_wind[1] = w->wind_dir[1];
    s_wind_speed = w->wind_speed < 0.f ? 0.f : w->wind_speed > 1.f ? 1.f : w->wind_speed;
}

/* ---- frame block ---- */
static void grade_fold(f32 (*f)[4], const f32 (*M)[4]) { /* vita/gfx_submit.c grade_fold: M c + b = y + V (w . y), y = alpha c + beta */
    static const f32 w[3] = {.2125f, .7154f, .0721f};
    f32 u[3], a = 0.f, um = 0.f, wb = 0.f, wv = 0.f;
    for (int r = 0; r < 3; r++) {
        const int c1 = (r + 1) % 3, c2 = (r + 2) % 3;
        u[r] = (M[r][c1] * w[c1] + M[r][c2] * w[c2]) / (w[c1] * w[c1] + w[c2] * w[c2]);
        a += (M[r][r] - u[r] * w[r]) / 3.f;
        if (fabsf(u[r]) > um) um = fabsf(u[r]);
    }
    if (a < .05f * um) a = .05f * um;
    if (a < 1e-3f) a = 1e-3f;
    for (int r = 0; r < 3; r++) g_gl.V[r] = u[r] / a, wb += w[r] * M[r][3], wv += w[r] * g_gl.V[r];
    const f32 k = fabsf(1.f + wv) > 1e-3f ? wb / (1.f + wv) : 0.f;
    for (int r = 0; r < 3; r++) {
        f[F_GRADE1][r] = M[r][3] - g_gl.V[r] * k;
        f[F_FOGN][r] *= a;
        f[F_FOGF][r] *= a;
    }
    f[F_GRADE1][3] = a;
}

void gl_frame_block(const OskFrameView *v) {
    f32(*f)[4] = g_gl.fb.v;
    static const f32 id[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    static const f32 sky[3][4] = {{.30f, .45f, .70f, 0}, {.70f, .75f, .80f, 0}, {.45f, .50f, .55f, 0}};
    memset(f, 0, sizeof g_gl.fb);
    osk_viewproj_crw(g_gl.vp, v->view, v->proj, v->view_proj, v->cam_pos);
    memcpy(f[F_SUN], v->sun_color, 12);
    memcpy(f[F_SUNDIR], v->sun_dir, 12);
    memcpy(f[F_FOGN], v->env_valid ? v->fog_near_color : v->fog_color, 12);
    memcpy(f[F_FOGF], v->fog_color, 12);
    memcpy(f[F_CAM], v->cam_pos, 12);
    const f32 range = v->fog_far - v->fog_near;
    if (range > 1e-3f) f[F_FOGP][0] = v->fog_near / range, f[F_FOGP][1] = 1.f / range, f[F_FOGP][3] = v->env_valid ? v->fog_max : 1.f;
    f[F_FOGP][2] = v->env_valid ? (v->fog_power > 1e-3f ? v->fog_power : 1e-3f) : 1.f;
    if (v->env_valid) f[F_FOGN][3] = v->mist / OSK_MIST_FAR, f[F_FOGF][3] = v->mist;
    f[F_WIND][0] = fmodf(v->time_seconds, 4000.f);
    { /* grass wind (vita/gfx_weather.c) */
        static f32 ph, last = -1.f;
        f32 dt = last < 0.f ? 0.f : v->time_seconds - last;
        if (dt < 0.f || dt > .25f) dt = 0.f;
        last = v->time_seconds;
        ph = fmodf(ph + dt * (.35f + .9f * s_wind_speed), 1.f);
        f[F_GWIND][0] = s_wind[0], f[F_GWIND][1] = s_wind[1], f[F_GWIND][2] = 9.f * (.15f + .85f * s_wind_speed), f[F_GWIND][3] = ph;
    }
    memcpy(f[F_SKY0], v->env_valid ? v->sky_color : sky, 48);
    static const f32 disc[3] = {1.f, .95f, .85f};
    memcpy(f[F_DISC], v->env_valid ? v->sun_disc : disc, 12);
    grade_fold(f, v->env_valid ? v->grade : id);
    for (int i = 0; i < 3; i++) {
        f[F_EFF][i] = v->env_valid ? v->effect_light[i] : 1.f;
        f[F_WATER][i] = v->env_valid ? v->water_mult[i] : 1.f;
        const f32 z = v->sun_dir[2] > 0.f ? v->sun_dir[2] : 0.f;
        f[F_LOD][i] = v->env_valid ? v->tree_lod_light[i] : v->ambient_color[i] + v->sun_color[i] * z;
    }
    f32 mirror = 0.f; /* what the water of a room reflects in place of the sky, three bytes in one number */
    if (v->env_valid)
        for (int i = 0; i < 3; i++) mirror = mirror * 256.f + floorf(fminf(fmaxf(v->room_mirror[i], 0.f), 1.f) * 255.f + .5f);
    f[F_EFF][3] = mirror;
    f[F_WATER][3] = (v->interior || v->sky_mode == OSK_SKY_NONE) && !(mirror > 0.f) ? 0.f : 1.f;
    for (int i = 0; i < 3; i++) f[F_GRASS][i] = v->env_valid ? v->grass_light[1][i] : v->sun_color[i];
    const f32 sc = v->world_map == 2 ? 1.f : .5475f;
    f[F_LAND][0] = sc;
    f[F_LAND][1] = v->env_valid ? (v->ambient_matrix[0][2] + v->ambient_matrix[1][2] + v->ambient_matrix[2][2]) * sc / 3.f : 0.f;
    g_gl.block_gen++;
}

/* ---- point lights: up to 4 a draw, by what they add at its middle, ranked without their flicker (calm): by the brightness
 * of the moment, candles and a hearth took turns for the fourth place and whole walls went bright and dark ---- */
typedef struct Light { f32 p[3], r, c[3], calm; int cone; } Light;
static Light s_l[OSK_VIEW_LIGHTS];
static u32 s_nl;
static void lights_gather(const OskFrameView *v) {
    const f32(*s)[9] = v->light_sets ? v->light_set : v->point_lights;
    const u32 n = v->light_sets ? v->light_set_count : v->point_light_count, cap = v->light_sets ? OSK_VIEW_LIGHTS : 4;
    s_nl = 0;
    for (u32 i = 0; i < n && i < cap; i++) {
        if (s[i][3] < 1.f || s[i][4] + s[i][5] + s[i][6] < .01f) continue;
        Light *l = &s_l[s_nl++];
        for (int k = 0; k < 3; k++) l->p[k] = s[i][k] - v->cam_pos[k], l->c[k] = s[i][4 + k];
        l->r = s[i][3];
        const f32 lv = v->light_sets ? v->light_set_level[i] : 1.f;
        l->calm = (l->c[0] + l->c[1] + l->c[2]) / (lv > .05f && lv < 1.f ? lv : 1.f);
        l->cone = s[i][8] != 0.f;
    }
}
static u32 lights_pick(const f32 c[3], f32 r, const Light *out[4]) {
    f32 w[4];
    u32 n = 0;
    for (u32 i = 0; i < s_nl; i++) {
        const Light *l = &s_l[i];
        const f32 dx = l->p[0] - c[0], dy = l->p[1] - c[1], dz = l->p[2] - c[2];
        const f32 d2 = dx * dx + dy * dy + dz * dz, reach = l->r + r;
        if (d2 >= reach * reach) continue;
        f32 d = sqrtf(d2) - r;
        d = d < 0.f ? 0.f : d / l->r;
        if ((1.f - d * d) * l->calm < .02f) continue;
        const f32 k = (1.f - d2 / (reach * reach)) * l->calm; /* by the middle: at the edge equal lamps tie, and rounding picks */
        u32 at = n < 4 ? n++ : 4;
        while (at > 0 && w[at - 1] < k) {
            if (at < 4) w[at] = w[at - 1], out[at] = out[at - 1];
            at--;
        }
        if (at < 4) w[at] = k, out[at] = l;
    }
    return n;
}

void gl_light_at(const f32 at[3], const f32 n[3], f32 out[3]) {
    out[0] = out[1] = out[2] = 0.f;
    for (u32 i = 0; i < s_nl; i++) {
        const Light *l = &s_l[i];
        const f32 d[3] = {l->p[0] - at[0], l->p[1] - at[1], l->p[2] - at[2]}, d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        const f32 k = 1.f - d2 / (l->r * l->r), c = (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]) / sqrtf(d2 + 1e-6f);
        if (k > 0.f && c > 0.f) for (int a = 0; a < 3; a++) out[a] += l->c[a] * k * c;
    }
}

/* ---- draws ---- */
static const f32 k_id34[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

/* M: object -> camera-relative world */
static void rel_matrix(f32 M[12], const f32 *W, const f32 cam[3]) {
    memcpy(M, W ? W : k_id34, 48);
    for (int r = 0; r < 3; r++) M[r * 4 + 3] -= cam[r];
}

/* the vertex program's fog at distance d: added colour in o[0..2], what is left of the surface in o[3] */
static void fog_at(f32 d, f32 o[4]) {
    const f32(*F)[4] = (const f32(*)[4])g_gl.fb.v;
    f32 q = d * F[F_FOGP][1] - F[F_FOGP][0];
    q = q < 1e-5f ? 1e-5f : q > 1.f ? 1.f : q;
    q = powf(q, F[F_FOGP][2]);
    if (q > F[F_FOGP][3]) q = F[F_FOGP][3];
    f32 m = d * F[F_FOGN][3];
    if (m > F[F_FOGF][3]) m = F[F_FOGF][3];
    q += (1.f - q) * m;
    for (int i = 0; i < 3; i++) o[i] = (F[F_FOGN][i] + (F[F_FOGF][i] - F[F_FOGN][i]) * q) * q + F[F_GRADE1][i];
    o[3] = F[F_GRADE1][3] * (1.f - q);
}
/* 1 when the fog hardly changes over the draw: it then costs nothing per vertex (Tegra 3 has one vertex unit) */
static int fog_flat(const f32 c[3], f32 r, f32 o[4], f32 slope[4], int always) { /* 2: linear in the distance, 0: neither fits (always: linear then, too) */
    f32 d2 = 0.f, a[4], b[4], m[4];
    for (int i = 0; i < 3; i++) {
        const f32 *q = g_gl.vp[i], x = q[0] * c[0] + q[1] * c[1] + q[2] * c[2] + q[3];
        d2 += x * x;
    }
    const f32 d = sqrtf(d2), e = r * 1.3f;
    const f32 d0 = d > e ? d - e : 0.f, d1 = d + e, al = g_gl.fb.v[F_GRADE1][3];
    fog_at(d0, a);
    fog_at(d1, b);
    if (a[3] - b[3] > .06f * al) {
        fog_at(.5f * (d0 + d1), m);
        if (!always && fabsf(m[3] - .5f * (a[3] + b[3])) > .06f * al) return 0;
        for (int i = 0; i < 4; i++) slope[i] = (b[i] - a[i]) / (d1 - d0), o[i] = a[i] - slope[i] * d0;
        return 2;
    }
    fog_at(d, o);
    return 1;
}

static void rows_of(f32 (*D)[4], const f32 M[12], f32 k) { /* clip rows 0..3, sun direction 4, ambient 5..7 in object space, ambient x k */
    const f32 s2 = M[0] * M[0] + M[4] * M[4] + M[8] * M[8], is = s2 > 1e-12f ? 1.f / sqrtf(s2) : 1.f;
    for (int r = 0; r < 4; r++) {
        const f32 *q = g_gl.vp[r];
        for (int c = 0; c < 4; c++) D[r][c] = q[0] * M[c] + q[1] * M[4 + c] + q[2] * M[8 + c] + (c == 3 ? q[3] : 0.f);
    }
    const f32 *L = g_gl.fb.v[F_SUNDIR];
    for (int c = 0; c < 3; c++) D[4][c] = (L[0] * M[c] + L[1] * M[4 + c] + L[2] * M[8 + c]) * is;
    for (int r = 0; r < 3; r++) {
        if (V->env_valid) {
            const f32 *a = V->ambient_matrix[r];
            for (int c = 0; c < 3; c++) D[5 + r][c] = (a[0] * M[c] + a[1] * M[4 + c] + a[2] * M[8 + c]) * is * k;
            D[5 + r][3] = a[3] * k;
        } else D[5 + r][0] = D[5 + r][1] = D[5 + r][2] = 0.f, D[5 + r][3] = V->ambient_color[r] * k;
    }
}
static void draw_uniforms(GlProg *p, const f32 M[12], f32 sun, int world_verts) {
    f32 D[8][4];
    rows_of(D, M, 1.f);
    D[4][3] = sun;
    if (world_verts == 2) /* grass: the weather's flat light */
        for (int c = 0; c < 3; c++) D[5 + c][0] = D[5 + c][1] = D[5 + c][2] = 0.f, D[5 + c][3] = V->env_valid ? V->grass_light[0][c] : V->ambient_color[c];
    if (world_verts) memcpy(D, g_gl.vp, 64); /* the shader goes through uW */
    glUniform4fv(p->uD, 8, D[0]);
    if (p->uW >= 0) glUniform4fv(p->uW, 3, M);
}
/* PF_FOLD: everything of the draw in one block (gles_core.c k_vs_head) */
static void fold_uniforms(GlProg *p, const f32 M[12], f32 sun, const f32 fog[4], const f32 *slope, const f32 (*mb)[4], int raw_pos, int need_pos) {
    f32 D[16][4];
    const f32 fa = slope ? 1.f : fog[3];
    rows_of(D, M, fa);
    for (int c = 0; c < 4; c++) D[2][c] = 2.f * D[2][c] - D[3][c]; /* GL depth range */
    if (raw_pos)
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 3; c++) D[r][3] += D[r][c] * mb[OSK_M_POS_BIAS][c], D[r][c] *= mb[OSK_M_POS_SCALE][c];
    D[4][3] = g_gl.fb.v[F_WIND][0];
    for (int r = 0; r < 3; r++) {
        D[5 + r][3] += mb[OSK_M_EMIT][r] * fa;
        D[10][r] = fog[r];
        D[11][r] = g_gl.fb.v[F_SUN][r] * sun * fa;
    }
    memcpy(D[8], mb[OSK_M_UV], 16);
    memcpy(D[9], mb[OSK_M_PARAMS], 16);
    D[10][3] = fog[3];
    D[11][3] = mb[OSK_M_EMIT][3];
    if (slope) memcpy(D[15], slope, 16);
    if (need_pos || slope) memcpy(D[12], mb[OSK_M_POS_SCALE], 16), memcpy(D[13], mb[OSK_M_POS_BIAS], 16), memcpy(D[14], mb[OSK_M_SPEC], 16);
    glUniform4fv(p->uD, slope ? 16 : need_pos ? 15 : 12, D[0]);
}

static void light_uniforms(GlProg *p, const f32 M[12], const Light **pick, u32 n, u32 slots, f32 k) {
    f32 L[8][4];
    memset(L, 0, sizeof L);
    const f32 s2 = M[0] * M[0] + M[4] * M[4] + M[8] * M[8], i2 = s2 > 1e-12f ? 1.f / s2 : 1.f, s = sqrtf(s2);
    for (u32 i = 0; i < n && i < slots; i++) {
        const Light *l = pick[i];
        const f32 d[3] = {l->p[0] - M[3], l->p[1] - M[7], l->p[2] - M[11]};
        for (int c = 0; c < 3; c++) L[i * 2][c] = (d[0] * M[c] + d[1] * M[4 + c] + d[2] * M[8 + c]) * i2;
        L[i * 2][3] = s / l->r;
        for (int c = 0; c < 3; c++) L[i * 2 + 1][c] = l->c[c] * k;
        L[i * 2 + 1][3] = l->cone ? 0.f : 1.f;
    }
    glUniform4fv(p->uL, (GLsizei)slots * 2, L[0]);
    const f32 is = 1.f / (s > 1e-6f ? s : 1.f), up[4] = {M[8] * is, M[9] * is, M[10] * is, 0.f};
    glUniform4fv(p->uUp, 1, up);
}

#ifndef GL_HALF_FLOAT_OES
#define GL_HALF_FLOAT_OES 0x8D61
#endif
static void mesh_pointers(const GlProg *p, const GlMesh *g, const GlSub *d) {
    static GLuint last_vbo;
    static u32 last_off, last_fmt;
    static u32 last_at, last_frame;
    const u32 a = p->attribs;
    const int same = g_gl.vbo == g->vbo; /* else something else (particles, sky) may have set the pointers since */
    gl_attribs(a);
    gl_vbo(g->vbo);
    gl_ibo(g->ibo);
    if (same && last_vbo == g->vbo && last_off == d->vertex_off && last_fmt == g->layout && (last_at & a) == a && last_frame == g_gl.block_gen) return;
    last_vbo = g->vbo, last_off = d->vertex_off, last_fmt = g->layout, last_at = a, last_frame = g_gl.block_gen;
    const u8 *b = (const u8 *)(uintptr_t)d->vertex_off;
    if (g->terrain) {
        glVertexAttribPointer(A_POS, 3, GL_SHORT, GL_FALSE, 16, b);
        if (a >> A_NRM & 1) glVertexAttribPointer(A_NRM, 4, GL_BYTE, GL_TRUE, 16, b + 8);
        if (a >> A_COL & 1) glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, 16, b + 12);
        if (a >> A_WT & 1) glVertexAttribPointer(A_WT, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, (const u8 *)(uintptr_t)d->weight_off);
        return;
    }
    const GLsizei st = (GLsizei)osk_vertex_stride(g->layout);
    glVertexAttribPointer(A_POS, 3, GL_SHORT, GL_FALSE, st, b);
    if (a >> A_NRM & 1) glVertexAttribPointer(A_NRM, 4, GL_BYTE, GL_TRUE, st, b + 8);
    if (a >> A_UV & 1) glVertexAttribPointer(A_UV, 2, GL_HALF_FLOAT_OES, GL_FALSE, st, b + 12);
    if (a >> A_COL & 1) glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, b + 16);
    if (a >> A_BONE & 1) glVertexAttribPointer(A_BONE, 4, GL_UNSIGNED_BYTE, GL_FALSE, st, b + 24);
    if (a >> A_WT & 1) glVertexAttribPointer(A_WT, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, b + 28);
}

static void sub_center(const GlMesh *g, const GlSub *d, const f32 M[12], f32 c[3], f32 *r) {
    const f32 *s = d->sphere[3] > 0.f ? d->sphere : g->sphere;
    for (int k = 0; k < 3; k++) c[k] = M[k * 4] * s[0] + M[k * 4 + 1] * s[1] + M[k * 4 + 2] * s[2] + M[k * 4 + 3];
    *r = s[3] * sqrtf(M[0] * M[0] + M[4] * M[4] + M[8] * M[8]);
}

/* The OUYA lowers the clock of its graphics chip from 520 to 200 MHz as soon as that has nothing to do for a moment, and brings it
 * back in steps. The driver hands work over when its buffer is full: the chip ran dry in every picture and worked at 390 to 470 MHz
 * on average. A hand-over every two milliseconds keeps it higher (Whiterun from the castle's stairs: 15 -> 20 pictures a second, less
 * where there is less to draw). Shorter steps cost more than they bring. */
#define HAND_OVER_US 2000u
static u32 s_handed;
static void hand_over(void) {
    const u32 t = now_us();
    if (t - s_handed < HAND_OVER_US) return;
    glFlush();
    s_handed = t;
}

static void elements(u32 first, u32 count) {
#ifdef OSK_PROF
    extern int g_prof_mode;
    if (g_prof_mode == 3) return;
    if (g_prof_mode == 5) glEnable(GL_CULL_FACE), glCullFace(GL_FRONT_AND_BACK);
    if (g_prof_mode == 6) { /* the same number of indices, all of them the same corner */
        static GLuint z;
        const GLuint keep = g_gl.ibo;
        if (!z) { void *m = calloc(1, 2000000); glGenBuffers(1, &z); gl_ibo(z); glBufferData(GL_ELEMENT_ARRAY_BUFFER, 2000000, m, GL_STATIC_DRAW); free(m); }
        gl_ibo(z);
        glDrawElements(GL_TRIANGLES, (GLsizei)count, GL_UNSIGNED_SHORT, (const void *)0);
        gl_count_draw(count / 3);
        gl_ibo(keep);
        return;
    }
    if (g_prof_mode == 7) count = count > 6 ? 6 : count; /* all draws, hardly any corners */
#endif
    glDrawElements(GL_TRIANGLES, (GLsizei)count, GL_UNSIGNED_SHORT, (const void *)(uintptr_t)(first * 2));
    gl_count_draw(count / 3);
    hand_over();
}

/* particles: camera-facing quads built here */
static GLuint s_pvb, s_pib;
typedef struct PVert { f32 p[3], uv[2]; u8 c[4]; } PVert;
#define PMAX 1024u
static void particle_buffers(void);
static void draw_particles(const GlSub *d, const OskParticleDraw *pd, GlProg *p, const f32 *W) {
    static PVert v[PMAX * 4];
    typedef struct Inst { f32 c[3], half; u8 col[4]; s16 rot[2]; u16 uv[4]; } Inst;
    if (!s_pvb) particle_buffers();
    const u32 n = pd->count < PMAX ? pd->count : PMAX;
    const Inst *in = (const Inst *)pd->inst;
    const f32 *R = V->view, *U = V->view + 4;
    for (u32 i = 0; i < n; i++, in++) {
        const f32 cs = in->rot[0] / 32767.f * in->half, sn = in->rot[1] / 32767.f * in->half;
        for (u32 k = 0; k < 4; k++) {
            const f32 kx = k & 1 ? 1.f : -1.f, ky = k & 2 ? -1.f : 1.f, x = kx * cs - ky * sn, y = kx * sn + ky * cs;
            PVert *o = &v[i * 4 + k];
            for (int a = 0; a < 3; a++) o->p[a] = in->c[a] + (W ? W[a * 4 + 3] : 0.f) - V->cam_pos[a] + R[a] * x + U[a] * y;
            o->uv[0] = in->uv[k & 1 ? 2 : 0] / 65535.f * d->mat[OSK_M_UV][0] + d->mat[OSK_M_UV][2];
            o->uv[1] = in->uv[k & 2 ? 3 : 1] / 65535.f * d->mat[OSK_M_UV][1] + d->mat[OSK_M_UV][3];
            memcpy(o->c, in->col, 4);
        }
    }
    gl_attribs(p->attribs);
    gl_vbo(s_pvb);
    gl_ibo(s_pib);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * 4 * sizeof *v), v, GL_STREAM_DRAW);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, sizeof *v, (void *)0);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof *v, (void *)12);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, (void *)20);
    elements(0, n * 6);
    g_gl.ex.particle_draws++, g_gl.ex.particles_drawn += n;
}

/* gles_fx.c: quads of PVert, already relative to the camera; at most PMAX */
static void particle_buffers(void) {
    static u16 ix[PMAX * 6];
    for (u32 q = 0; q < PMAX; q++) {
        static const u8 k[6] = {0, 1, 2, 2, 1, 3};
        for (u32 i = 0; i < 6; i++) ix[q * 6 + i] = (u16)(q * 4 + k[i]);
    }
    glGenBuffers(1, &s_pvb);
    glGenBuffers(1, &s_pib);
    gl_ibo(s_pib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof ix, ix, GL_STATIC_DRAW);
}
static void draw_ribbon(const OskParticleDraw *pd, const GlProg *p) { /* a trail: its triangles are this frame's */
    static GLuint vb, ib;
    if (!vb) glGenBuffers(1, &vb), glGenBuffers(1, &ib);
    gl_attribs(p->attribs);
    gl_vbo(vb);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(pd->nverts * sizeof(OskSynthVert)), pd->verts, GL_STREAM_DRAW);
    gl_ibo(ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(pd->nidx * 2), pd->idx, GL_STREAM_DRAW);
    glVertexAttribPointer(A_POS, 3, GL_SHORT, GL_FALSE, 20, (void *)0);
    if (p->attribs >> A_NRM & 1) glVertexAttribPointer(A_NRM, 4, GL_BYTE, GL_TRUE, 20, (void *)8);
    if (p->attribs >> A_UV & 1) glVertexAttribPointer(A_UV, 2, GL_HALF_FLOAT_OES, GL_FALSE, 20, (void *)12);
    if (p->attribs >> A_COL & 1) glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20, (void *)16);
    elements(0, pd->nidx);
    g_gl.ex.particle_draws++;
}
/* gles_fx.c: triangles of PVert relative to `at` (from the camera), times mul */
void gl_fx_shape(GLuint vb, GLuint ib, u32 indices, const f32 at[3], const f32 mul[4], OskGpuTexture t, int blend) {
    const f32 M[12] = {1, 0, 0, at[0], 0, 1, 0, at[1], 0, 0, 1, at[2]};
    f32 mb[8][4];
    memset(mb, 0, sizeof mb);
    memcpy(mb[2], mul, 16);
    GlProg *p = gl_prog(K_PARTICLE | ((blend & 15) == 0 ? PF_ADD : 0u)); /* what only adds light takes no mist: its black would become a pale square */
    gl_use(p);
    draw_uniforms(p, M, 0.f, 0);
    if (p->uMt >= 0) glUniform4fv(p->uMt, 8, mb[0]);
    gl_bind_tex(0, t, g_gl.white_h, 0);
    gl_blend(blend);
    gl_depth(1, 0);
    gl_cull(0);
    gl_poly_offset(1);
    gl_attribs(p->attribs);
    gl_vbo(vb);
    gl_ibo(ib);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, sizeof(PVert), (void *)0);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof(PVert), (void *)12);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PVert), (void *)20);
    elements(0, indices);
}
void gl_fx_quads(const void *v, u32 quads, const f32 mul[4], OskGpuTexture t, int decal, int blend) {
    static const f32 id[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    f32 mb[8][4];
    memset(mb, 0, sizeof mb);
    memcpy(mb[2], mul, 16);
    GlProg *p = gl_prog(K_PARTICLE | ((blend & 15) == 0 ? PF_ADD : 0u));
    gl_use(p);
    draw_uniforms(p, id, 0.f, 1);
    if (p->uMt >= 0) glUniform4fv(p->uMt, 8, mb[0]);
    gl_bind_tex(0, t, g_gl.white_h, 3);
    gl_blend(blend);
    gl_depth(1, 0);
    gl_cull(0);
    gl_poly_offset(decal);
    if (!s_pvb) particle_buffers();
    gl_attribs(p->attribs);
    gl_vbo(s_pvb);
    gl_ibo(s_pib);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(quads * 4 * sizeof(PVert)), v, GL_STREAM_DRAW);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, sizeof(PVert), (void *)0);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof(PVert), (void *)12);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PVert), (void *)20);
    elements(0, quads * 6);
}

#ifdef OSK_PROF
u32 g_prof[12];
int g_prof_mode;
static u32 s_pt;
void gl_prof(int i) { const u32 n = now_us(); g_prof[i] += n - s_pt; s_pt = n; }
#define PROF(i) do { const u32 n_ = now_us(); g_prof[i] += n_ - s_pt; s_pt = n_; } while (0)
#else
#define PROF(i) ((void)0)
#endif
#ifdef OSK_PROF
static int s_stat_on;
static struct { u32 n, kind[16], lit_plain, lit_pl, lit_other, uniq, uniq_near, small, nh, ntri; u32 h[2048]; } ST;
static void stat_draw(const OskDrawItem *it, const GlSub *d, const GlMesh *g, u32 key, u32 count) {
    ST.n++, ST.kind[d->kind & 15]++;
    if (d->kind != K_LIT) return;
    if (g->layout == OSK_VF_SKINNED || it->tint[3] || d->track_count || (key & (PF_SNOW | PF_CUT))) { ST.lit_other++; return; }
    if (key & (PF_PL2 | PF_PL4)) ST.lit_pl++;
    else ST.lit_plain++;
    if (count < 600) ST.small++;
    u32 h = 2166136261u;
    const u32 v[2] = {key & ~(u32)(PF_PL2 | PF_PL4), d->tex};
    const u8 *q = (const u8 *)v;
    for (u32 i = 0; i < 8; i++) h = (h ^ q[i]) * 16777619u;
    q = (const u8 *)d->mat[OSK_M_EMIT];
    for (u32 i = 0; i < 16 * 4; i++) h = (h ^ q[i]) * 16777619u;
    ST.ntri += count / 3;
    for (u32 i = 0; i < ST.nh; i++) if (ST.h[i] == h) return;
    if (ST.nh < 2048) ST.h[ST.nh++] = h;
}
static struct { u32 tri[16], lod[6], big, miss, vt, tree, lodblk, list; struct { u32 tri, tex, mesh; u8 level, levels, at, tree, lod; u32 n; } top[256]; } S2;
static void stat_runs(const OskDrawItem *it, const GlSub *d, const GlMesh *g, u32 level, const OskMeshLodRange *runs, u32 nr) {
    u32 t = 0;
    for (u32 i = 0; i < nr; i++) t += runs[i].index_count / 3;
    S2.tri[d->kind & 15] += t;
    if (d->kind != K_LIT) return;
    S2.lod[level < 5 ? level : 5] += t;
    if (it->lod) S2.lodblk += t;
    if (d->pflags & PF_TREE) S2.tree += t;
    u32 k = 0;
    while (k < S2.list && !(S2.top[k].mesh == it->mesh && S2.top[k].level == level)) k++;
    if (k < 256) {
        if (k == S2.list) S2.list++;
        S2.top[k].tri += t, S2.top[k].tex = d->tex, S2.top[k].mesh = it->mesh, S2.top[k].level = (u8)level, S2.top[k].levels = g->levels, S2.top[k].n++, S2.top[k].tree = (d->pflags & PF_TREE) != 0, S2.top[k].at = d->at, S2.top[k].lod = it->lod;
    }
    if (!g->cpu) return;
    const u16 *ix = (const u16 *)(g->cpu + g->cpu_ib);
    u16 fifo[24]; u32 at = 0;
    memset(fifo, 255, sizeof fifo);
    for (u32 i = 0; i < nr; i++)
        for (u32 j = 0; j < runs[i].index_count; j++) {
            const u16 q = ix[runs[i].index_first + j];
            int hit = 0;
            for (u32 c = 0; c < 24; c++) hit |= fifo[c] == q;
            if (!hit) S2.miss++, fifo[at++ % 24] = q;
        }
    S2.vt += t;
}
static void stat_print(void) {
    OSK_LOGI("stat2 tris kinds %u %u %u %u %u %u %u | lit by level %u %u %u %u %u | lod blocks %u trees %u | vertices per triangle %.2f", S2.tri[0], S2.tri[1], S2.tri[2], S2.tri[3], S2.tri[4], S2.tri[5], S2.tri[6],
             S2.lod[0], S2.lod[1], S2.lod[2], S2.lod[3], S2.lod[4], S2.lodblk, S2.tree, (double)S2.miss / (S2.vt ? S2.vt : 1));
    for (u32 r = 0; r < 10; r++) {
        u32 b = 0;
        for (u32 k = 1; k < S2.list; k++) if (S2.top[k].tri > S2.top[b].tri) b = k;
        const GlMesh *g = gl_mesh_get(S2.top[b].mesh);
        if (g) OSK_LOGI("stat2 top %u tris in %u draws, level %u of %u, radius %.0f at %u tree %u lodblock %u skin %u", S2.top[b].tri, S2.top[b].n, S2.top[b].level, S2.top[b].levels, g->sphere[3], S2.top[b].at, S2.top[b].tree, S2.top[b].lod, g->layout == OSK_VF_SKINNED);
        S2.top[b].tri = 0;
    }
    memset(&S2, 0, sizeof S2);
    OSK_LOGI("stat draws %u | kinds %u %u %u %u %u %u %u %u %u %u %u %u | lit plain %u lights %u other %u, small %u, tris %u -> %u different states", ST.n, ST.kind[0], ST.kind[1], ST.kind[2], ST.kind[3],
             ST.kind[4], ST.kind[5], ST.kind[6], ST.kind[7], ST.kind[8], ST.kind[9], ST.kind[10], ST.kind[11], ST.lit_plain, ST.lit_pl, ST.lit_other, ST.small, ST.ntri, ST.nh);
    memset(&ST, 0, sizeof ST);
}
#endif
static void map_snow(f32 (*mb)[4]) { /* GFX_MAP_SNOW_EDGE, _WHITE of the Vita's renderer */
    if (V->world_map) mb[OSK_M_PARAMS][1] = -.56f, mb[OSK_M_PARAMS][2] = .42f;
}
static void snow_colour(GlProg *p, const f32 (*mb)[4]) { /* the vertices only bring how bright the snow is; its hue is that of the light from above */
    f32 l[4] = {0.f, 0.f, 0.f, 0.f}, m = 1e-6f;
    for (int i = 0; i < 3; i++) {
        l[i] = (V->env_valid ? V->ambient_matrix[i][2] + V->ambient_matrix[i][3] : V->ambient_color[i]) + g_gl.fb.v[F_SUN][i] * .7f;
        if (l[i] < 0.f) l[i] = 0.f;
        m += l[i] * .3333f;
    }
    for (int i = 0; i < 3; i++) l[i] *= mb[OSK_M_SPEC][i] * (1.f + mb[OSK_M_PARAMS][2]) / m;
    gl_frag4(p, 3, p->uX, l);
}
#define LODBLK_PX 28.f /* OSK_LODBLK_PX, 48, is meant for the Vita: near mountains lose their cliffs; 16 costs 2 to 3 frames a second here, 28 about 1 */
static void eye_uniform(GlProg *p, const f32 M[12]) { /* where the eye is in object space */
    const f32 s2 = M[0] * M[0] + M[4] * M[4] + M[8] * M[8], i2 = s2 > 1e-12f ? -1.f / s2 : -1.f;
    glUniform4f(p->uEye, (M[0] * M[3] + M[4] * M[7] + M[8] * M[11]) * i2, (M[1] * M[3] + M[5] * M[7] + M[9] * M[11]) * i2,
                (M[2] * M[3] + M[6] * M[7] + M[10] * M[11]) * i2, 0.f);
}
f32 gl_px_scale(void) { return s_proj_scale; }
/* Distant trees: up to forty groups of a few quads each, of a dozen blocks. Those of one block come one after another (submit) and
 * share all but their indices. */
static struct { u32 first, count; } s_quads[64];
static u32 s_nquads;
static int s_fx_try; /* 1 = into a batch or not at all; 2 = it was not taken */
static void draw_item(const OskDrawItem *it, int far_plane) {
    PROF(0);
    GlMesh *g = gl_mesh_get(it->mesh);
    if (!g || it->submesh >= g->sub_count) return;
    GlSub *d = &g->subs[it->submesh];
    const int ribbon = g->synth == OSK_SYNTH_RIBBON;
    if (ribbon ? !it->particles || !it->particles->nidx : !d->index_count) return;
    if (d->kind == K_PARTICLE && !it->particles) return;
    /* a body or a thing that fades in or out, or a ghost; and what of a body is not as its material says */
    const u32 fades = !it->lod && it->dither_fade ? it->dither_fade & 0xFFu : 255u;
    const int veiled = !it->lod && (it->dither_fade & OSK_FADE_VEIL);
    /* an effect without Effect_Lighting takes no emittance colour, one with it leaves the room's light then */
    static const u8 k_none[4];
    const int emit = (d->kind == K_EFFECT || d->kind == K_PARTICLE) && osk_draw_emittance(it), plain = emit && !(d->mflags & OSK_MAT_EFFECT_LIT);
    const u8 *tint = plain ? k_none : it->tint;
    const int fade = fades < 255u && (veiled || it->pass < OSK_PASS_WATER || d->kind == K_EFFECT);
    const OskBodyLook *look = osk_look_of(s_list, it);
    if (s_veil == 1 && d->blend) return;
    if (g->layout == OSK_VF_SKINNED && (!it->bones || !d->palette)) return;
    f32 M[12], c[3], r;
    rel_matrix(M, it->world, V->cam_pos);
    if (far_plane) M[3] = M[7] = M[11] = 0.f;
    sub_center(g, d, M, c, &r);

    u32 key = d->kind | d->pflags;
    const Light *pick[4];
    u32 nl = 0, slots = 0;
    if ((d->kind == K_LIT || d->kind == K_TERRAIN) && s_nl && !it->lod) {
        if (g->layout == OSK_VF_SKINNED) r = r * 1.5f + 40.f;
        nl = lights_pick(c, r, pick);
        slots = nl > 2 ? 4 : nl ? 2 : 0;
        key |= slots == 4 ? PF_PL4 : slots ? PF_PL2 : 0;
        if (nl) g_gl.ex.pl_draws++;
    }
    if (d->kind == K_TERRAIN) key |= PF_LAYERS(d->layers);
    if (key & PF_SKIN) {
        /* A part that hangs on one bone needs no bones: the bone goes into its matrix. (Measured in a crowd: neither this
         * nor the smaller arrays change the frame rate much; the number of draws does.) */
        if (d->palette == 1) {
            const f32 *B = it->bones;
            f32 N[12];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 4; j++)
                    N[i * 4 + j] = M[i * 4] * B[j] + M[i * 4 + 1] * B[4 + j] + M[i * 4 + 2] * B[8 + j] + (j == 3 ? M[i * 4 + 3] : 0.f);
            memcpy(M, N, sizeof N);
            key &= ~PF_SKIN;
        } else key |= d->palette <= 8 ? PF_BONE8 : d->palette <= 24 ? PF_BONE24 : 0;
    }
    if (d->kind == K_LIT && it->snow && it->snow != OSK_DRAW_BODY && it->snow <= s_snow_n && s_snow[it->snow - 1][3] == 0.f /* (else draw_lichen) */ && !(key & (PF_GLOW | PF_SKIN | PF_LODSNOW))) key |= PF_SNOW;
    if ((key & PF_LODSNOW) && gl_tex_get(d->normal)) key |= PF_SNOWPX;
    if (d->solid && !look) key &= ~PF_AT;
    if (d->kind == K_LIT && g_gl.fb.v[F_SUN][0] + g_gl.fb.v[F_SUN][1] + g_gl.fb.v[F_SUN][2] < .02f) key &= ~PF_EDGE;
    if (look && look->holes && d->kind == K_LIT && gl_tex_get(look->holes)) key |= PF_HOLES;
    if ((key & PF_TINT) && !it->actor_tint[3]) key &= ~PF_TINT;
    if ((key & PF_GLOW) && !gl_tex_get(d->glow)) key &= ~PF_GLOW;
    if ((key & PF_FACE) && !gl_tex_get(d->glow)) key &= ~(PF_FACE | PF_DETAIL);
    if ((key & PF_DETAIL) && !gl_tex_get(d->env)) key &= ~PF_DETAIL;
    if ((d->kind == K_EFFECT || d->kind == K_PARTICLE) && gl_tex_get(d->env) && !(key & (PF_AT | PF_LODSNOW /* PF_VEIL */))) {
        if (d->mflags & OSK_MAT_PALETTE_COLOR) key |= PF_PALC;
        if (d->blend && (d->mflags & OSK_MAT_PALETTE_ALPHA)) key |= PF_PALA;
    }
    const int skin = g->layout == OSK_VF_SKINNED;
    OskMeshLodRange runs[17];
    u32 nr = 1, first = d->index_first, count = d->index_count, level = 0;
    if (g->levels && d->kind != K_PARTICLE && !ribbon && !(skin && s_fp_now)) {
        const f32 k = it->lod ? osk_meshlod_k_block(it->world, g->sphere, g->bmin, g->bmax, V->cam_pos, s_proj_scale)
                              : osk_meshlod_k(it->world, g->sphere, V->cam_pos, s_proj_scale);
        if (skin) { /* people: heads and anyone close stay whole (h = a person's height in pixels) */
            const f32 h = 128.f * k, px = 3.f;
            const int face = (key & PF_FACE) != 0;
            level = h > 200.f || (face && h > 45.f) ? 0u : osk_meshlod_select(g->lod_err, g->levels, k, px, ~0u);
            if (h >= 110.f && level > 1u) level = 1u;
        } else level = osk_meshlod_select_cached(&s_lodc, it->world, it->mesh, g->lod_err, g->levels, k, it->lod ? LODBLK_PX : 5.f);
        if (level) {
            first = d->lod_first[level - 1], count = d->lod_count[level - 1];
            g_gl.ex.mesh_lod_draws[level > 1]++;
            if (!count) return;
        }
    }
    const OskLodCut *cut = it->lod && !skin && d->kind != K_PARTICLE ? it->lod_cut : NULL;
    if (it->lod && it->lod_cell_mask && g->cells) {
        u32 sk = 0;
        nr = osk_mesh_cell_runs(&g->cells[level * g->sub_count + it->submesh], it->lod_cell_mask, runs, &sk);
        g_gl.ex.lod_range_draws += nr, g_gl.ex.lod_range_tris_skipped += sk;
        if (!nr) return;
        cut = NULL;
    } else runs[0].index_first = first, runs[0].index_count = count;
    if (cut && (d->kind == K_LIT || d->kind == K_LODLAND)) key |= PF_CUT, g_gl.ex.lod_cut_draws++;
    if (far_plane && (d->kind == K_EFFECT || d->kind == K_LIT)) key |= PF_FAR;

    f32 fog[4], c0[3], r0;
    sub_center(g, d, M, c0, &r0);
    if (skin && !s_fp_now) { /* parts of figures (eyes, teeth, brows) too small to see; a head, hair, a helmet as long as the rest */
        const f32 dist = sqrtf(c0[0] * c0[0] + c0[1] * c0[1] + c0[2] * c0[2]), pr = r0 * s_proj_scale / (dist > 1.f ? dist : 1.f);
        if (pr < (r0 < 7.f ? 4.f : 1.f)) return;
    }
    if (!skin && !it->lod && !far_plane && !s_fp_now && !ribbon && d->kind != K_PARTICLE && !V->local_map && !V->world_map) { /* smaller than a pixel */
        const f32 pr = r0 * s_proj_scale;
        if (pr * pr < .16f * (c0[0] * c0[0] + c0[1] * c0[1] + c0[2] * c0[2])) return;
    }
    if (g->runs && !far_plane && !it->bones && !it->particles && level < g->runs->levels && it->submesh < g->runs->submeshes && !s_fp_now) {
        /* leave out the parts of a big mesh beyond the edges of the picture */
        const u32 *rf = osk_mesh_runs_first(g->runs) + level * g->runs->submeshes + it->submesh, n = rf[1] - rf[0];
        if (n > 1u && osk_run_sphere(&s_sides, (const f32[3]){c0[0] + V->cam_pos[0], c0[1] + V->cam_pos[1], c0[2] + V->cam_pos[2]}, r0) != 1) {
            OskRunView rv;
            OskRunSpan sp[8], part[16];
            osk_run_view(&rv, &s_sides, it->world, g->pos_scale, g->pos_bias);
            const u32 ns = osk_mesh_runs_visible(&rv, osk_mesh_runs_run(g->runs) + rf[0], n, count, sp, 8);
            u32 out = 0;
            OskMeshLodRange cut_runs[16];
            for (u32 i = 0; i < nr; i++) {
                const u32 m = osk_mesh_runs_part(sp, ns, runs[i].index_first - first, runs[i].index_count, part);
                for (u32 k = 0; k < m; k++) {
                    if (out == 16) { out = ~0u; break; }
                    cut_runs[out].index_first = runs[i].index_first + part[k].first, cut_runs[out++].index_count = part[k].count;
                }
                if (out == ~0u) break;
            }
            if (!out) return;
            if (out != ~0u) memcpy(runs, cut_runs, out * sizeof *runs), nr = out;
        }
    }
#ifdef OSK_PROF
    if (s_stat_on) stat_runs(it, d, g, level, runs, nr);
#endif
    if (s_fx_try) {
        if (!gl_batch_add(it, d, g, key, runs, nr, c0, r0, V->time_seconds)) s_fx_try = 2;
        return;
    }
    if (d->kind == K_LIT && !skin && !far_plane && !s_fp_now && !fade && !look && !d->no_test && !d->track_count && (!d->no_z || d->decal || d->blend) && it->snow != OSK_DRAW_LODRIM &&
        !(key & (PF_SKIN | PF_PL2 | PF_PL4 | PF_HAIR | PF_TINT | PF_FACE | PF_DETAIL | PF_SNOW | PF_CUT | PF_FAR)) &&
        gl_batch_add(it, d, g, key, runs, nr, c0, r0, 0.f)) return;
    f32 slope[4];
    const int shaded = gl_shade_on() && !it->lod && !far_plane && c0[0] * c0[0] + c0[1] * c0[1] + c0[2] * c0[2] < (SHADE_FAR + r0) * (SHADE_FAR + r0); /* only the folded programs have the shadows of things */
    const int fold = d->kind == K_LIT && !(key & (PF_FAR | PF_GLOW)) ? fog_flat(c0, r0, fog, slope, shaded) : 0;
    if (fold == 2) key |= PF_LINFOG;
    if (fold) key |= PF_FOLD;
    const int shade = shaded && !s_fp_now && !(d->smflags & OSK_SUBMESH_NO_SUN) && gl_shade_on_it(key);
    if (shade) key |= PF_SHADE;
    PROF(1);
#ifdef OSK_PROF
    if (s_stat_on) stat_draw(it, d, g, key, count);
    s_pt = now_us();
#endif
    GlProg *p = gl_prog(key);
    gl_use(p);
    PROF(2);
    const f32 sun = d->smflags & OSK_SUBMESH_NO_SUN ? 0.f : 1.f - it->sun_shade / 255.f;
    f32 blk[OSK_M_COUNT][4];
    const f32(*mb)[4] = (const f32(*)[4])d->mat;
    if (d->track_count || tint[3] || look || (fade && d->blend) || ((key & PF_SNOWPX) && V->world_map)) {
        memcpy(blk, d->mat, sizeof blk);
        if (key & PF_SNOWPX) map_snow(blk);
        if (d->track_count) {
            osk_matanim_eval(blk, &g->mats[d->material], d->tracks, d->track_count, g->keys, g->anim_time >= 0.f ? g->anim_time : V->time_seconds, g->anim_state);
            g_gl.ex.matanim_evals++;
        }
        if (tint[3] && it->snow == OSK_DRAW_BODY && fades < 255u) { /* a ghost's own colour (lit_dither_f's film, roughly) */
            for (int i = 0; i < 3; i++) blk[OSK_M_EMIT][i] += tint[i] * tint[3] * (1.2f / 65025.f);
        } else if (tint[3]) {
            for (int i = 0; i < 4; i++) blk[OSK_M_EMIT][i] *= tint[i] / 255.f;
            if (emit) blk[OSK_M_PARAMS][2] = 0.f;
        }
        if (look) {
            if (look->cut >= 0.f && d->at) blk[OSK_M_PARAMS][0] = look->cut / 255.f;
            if (look->glow[0] >= 0.f) memcpy(blk[OSK_M_EMIT], look->glow, 12);
            if (look->alpha >= 0.f) blk[OSK_M_EMIT][3] = look->alpha;
        }
        if (fade && d->blend) blk[OSK_M_EMIT][3] *= fades / 255.f;
        mb = (const f32(*)[4])blk;
    }
    if (d->sheer && mb[OSK_M_EMIT][3] <= 0.f) return;
    if (shade) gl_shade_bind(p, M);
    if (fold) fold_uniforms(p, M, sun, fog, fold == 2 ? slope : NULL, mb, !(key & (PF_SKIN | PF_TREE)), (key & (PF_SKIN | PF_TREE | PF_PL2 | PF_PL4 | PF_CUT)) || (d->kind == K_LIT && (key & PF_EDGE)));
    else {
        draw_uniforms(p, M, sun, d->kind == K_GRASS ? 2 : d->kind == K_WATER || d->kind == K_TREELOD || d->kind == K_MAPCLOUD || d->kind == K_PARTICLE);
        if (p->uMt >= 0) glUniform4fv(p->uMt, 8, mb[0]);
    }
    if (slots) light_uniforms(p, M, pick, nl, slots, fold == 1 ? fog[3] : 1.f);
    if (key & PF_SKIN) {
        const u32 nb = d->palette < 64 ? d->palette : 64;
        static struct { const GlProg *p; u32 n; f32 v[768]; } last;
        if (last.p != p || last.n < nb || memcmp(last.v, it->bones, nb * 48)) {
            glUniform4fv(p->uB, (GLsizei)nb * 3, it->bones);
            last.p = p, last.n = nb;
            memcpy(last.v, it->bones, nb * 48);
        }
    }
    if (p->uTint >= 0) {
        f32 t[4];
        osk_actorshade_tint_uniform(t, it->actor_tint);
        if ((key & PF_HAIR) && t[3] == 0.f) memcpy(t, mb[OSK_M_EXTRA0], 12);
        glUniform4fv(p->uTint, 1, t);
    }
    if (key & PF_SNOW) {
        const f32 *q = s_snow[it->snow - 1], l = sqrtf(M[8] * M[8] + M[9] * M[9] + M[10] * M[10]), k = q[0] / (l > 1e-6f ? l : 1.f);
        const f32 s[4] = {M[8] * k, M[9] * k, M[10] * k, q[1]};
        glUniform4fv(p->uSn, 1, s);
        f32 e[4];
        unpack_rgb(e, q[2], 2.f / 255.f);
        glUniform4fv(p->uEd, 1, e);
    }
    if (d->kind == K_LIT && (key & PF_EDGE)) {
        f32 e[2][4];
        unpack_rgb(e[0], d->mat[OSK_M_EXTRA1][2], 1.f / 255.f), unpack_rgb(e[1], d->mat[OSK_M_EXTRA1][3], 1.f / 255.f);
        glUniform4fv(p->uEd, 2, e[0]);
    }
    if (key & PF_CUT) { /* blocks stand unrotated: cell = object xy * scale + offset */
        const f32 *W = it->world ? it->world : k_id34;
        const f32 u[4] = {W[0] * cut->inv_cell, (W[3] - cut->origin[0]) * cut->inv_cell, (W[7] - cut->origin[1]) * cut->inv_cell, 0.f};
        glUniform4fv(p->uCut, 1, u);
        glUniform4fv(p->uRows, 1, cut->rows);
    }
    if (p->uEye >= 0) eye_uniform(p, M);
    PROF(3);
    OskGpuTexture base = d->tex;
    u8 clamp = d->clamp;
    switch (d->kind) {
    case K_LODLAND: {
        const f32 *L = g_gl.fb.v[F_SUNDIR]; /* 2 n - 1 unpacked into the constants; the texture's y is up */
        const f32 u[4] = {2.f * L[0], 2.f * L[2], 2.f * L[1], -(L[0] + L[1] + L[2])};
        gl_frag4(p, 2, p->uSun, u);
        gl_bind_tex(1, d->normal, g_gl.flat_h, clamp);
        break;
    }
    case K_WATER: {
        const f32 *u = mb[OSK_M_UV], *e = mb[OSK_M_EXTRA0], t = V->time_seconds;
        f32 o[4];
        for (int i = 0; i < 4; i++) {
            const double x = (d->pflags & PF_FLOW ? 0. : (double)V->cam_pos[i & 1] * u[i >> 1]) + (double)e[i] * t;
            o[i] = (f32)(x - floor(x));
        }
        glUniform4fv(p->uOff, 1, o);
        gl_frag4(p, 2, p->uSun, g_gl.fb.v[F_SUNDIR]);
        gl_frag4(p, 3, p->uX, mb[OSK_M_EXTRA1]);
        if (gl_tex_get(d->normal)) base = d->normal;
        if (!gl_tex_get(base)) base = g_gl.flat_h;
        clamp = 0;
        break;
    }
    case K_EFFECT: case K_PARTICLE:
        if (p->uX >= 0) { /* (as in gl_batch_draw_veil) */
            const f32 w = mb[OSK_M_PARAMS][3] > 0.f ? mb[OSK_M_PARAMS][3] : 1.f;
            const GlTex *e = gl_tex_get(d->env);
            const f32 u[4] = {w * ((d->kind == K_PARTICLE || ribbon) && it->world && it->world[0] > 0.f && d->kind == K_PARTICLE ? it->world[0] : 1.f), 1.f / w, e ? .5f / e->w : 0.f, e ? .5f / e->h : 0.f};
            gl_frag4(p, 3, p->uX, u);
            gl_bind_tex(1, d->env, g_gl.white_h, 3);
        }
        break;
    case K_LIT:
        if (key & PF_SNOWPX) snow_colour(p, mb), gl_bind_tex(1, d->normal, g_gl.flat_h, clamp);
        if (key & (PF_GLOW | PF_FACE)) gl_bind_tex(1, d->glow, g_gl.white_h, clamp);
        if (key & PF_DETAIL) gl_bind_tex(2, d->env, g_gl.white_h, clamp);
        if (key & PF_HOLES) {
            const f32 u[4] = {look->holes_at / 255.f, 0.f, 0.f, 0.f};
            gl_frag4(p, 3, p->uX, u);
            gl_bind_tex(3, look->holes, g_gl.white_h, clamp);
        }
        break;
    case K_MAPCLOUD: gl_bind_tex(1, d->normal, g_gl.white_h, 3); break;
    case K_TERRAIN:
        for (u32 l = 1; l < d->layers; l++) gl_bind_tex((int)l, d->layer[l], d->layer[0], 0);
        base = d->layer[0], clamp = 0;
        g_gl.ex.terrain_draws++;
        break;
    default: break;
    }
    gl_bind_tex(0, base, g_gl.white_h, clamp);
    if (fade && !d->blend) glBlendColor(0.f, 0.f, 0.f, fades / 255.f), gl_blend(BL_CONST);
    else gl_blend(d->blend ? BL(d->bsrc, d->bdst) : -1);
    gl_depth(!d->no_test, !d->no_z && !far_plane);
    gl_cull(!d->two_sided);
    gl_poly_offset(d->decal);
    if (skin) g_gl.ex.skinned_draws++;
    if (d->blend) g_gl.ex.translucent_draws++;
    if (d->kind == K_PARTICLE) { draw_particles(d, it->particles, p, it->world); return; }
    if (ribbon) { draw_ribbon(it->particles, p); return; }
    PROF(4);
    mesh_pointers(p, g, d);
    PROF(5);
    if (s_nquads) for (u32 i = 0; i < s_nquads; i++) elements(s_quads[i].first, s_quads[i].count);
    else for (u32 i = 0; i < nr; i++) elements(runs[i].index_first, runs[i].index_count);
    PROF(6);

}

/* ---- effect shaders over bodies (vita/gfx_submit.c draw_membranes): the body's own triangles once more ---- */
static int d3d_blend(u8 s, u8 dd) {
    static const u8 ni[11] = {0, 1, 0, 2, 3, 6, 7, 0, 1, 4, 5};
    return BL(s < 11 ? ni[s] : 6, dd < 11 ? ni[dd] : 7);
}
static void draw_membrane(const OskMembraneItem *mi) {
    const OskDrawItem *it = &mi->item;
    const OskMembrane *k = mi->look;
    const GlMesh *g = gl_mesh_get(it->mesh);
    if (!k || !g || g->terrain || it->submesh >= g->sub_count) return;
    const GlSub *d = &g->subs[it->submesh];
    const int skin = g->layout == OSK_VF_SKINNED;
    if (!d->index_count || d->kind != K_LIT || (skin && (!it->bones || !d->palette))) return;
    f32 M[12], c[3], r;
    rel_matrix(M, it->world, V->cam_pos);
    sub_center(g, d, M, c, &r);
    const f32 dist = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (!mi->first_person && r * s_proj_scale < 4.f * dist) return;
    u32 key = K_MEMBRANE;
    if (skin && d->palette == 1) {
        const f32 *B = it->bones;
        f32 N[12];
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 4; j++)
                N[i * 4 + j] = M[i * 4] * B[j] + M[i * 4 + 1] * B[4 + j] + M[i * 4 + 2] * B[8 + j] + (j == 3 ? M[i * 4 + 3] : 0.f);
        memcpy(M, N, sizeof N);
    } else if (skin) key |= PF_SKIN | (d->palette <= 8 ? PF_BONE8 : d->palette <= 24 ? PF_BONE24 : 0);
    const int blend = d3d_blend(k->src, k->dst);
    const int pal = (k->flags & 6u) && gl_tex_get(k->palette);
    if ((blend & 15) == 0) key |= PF_ADD;
    if (pal && (k->flags & 2u)) key |= PF_PALC;
    if (pal && (k->flags & 4u)) key |= PF_PALA;
    const OskBodyLook *own = osk_look_of(s_list, it);
    const f32 ref = own && own->cut >= 0.f ? own->cut / 255.f : d->mat[OSK_M_PARAMS][0];
    f32 cut = 0.f;
    if (own && gl_tex_get(own->holes)) key |= PF_HOLES, cut = (own->holes_at + .5f) / 255.f;
    else if (d->at && !d->solid && !(k->flags & 0x100u) && ref > 0.f) key |= PF_AT, cut = ref;
    GlProg *p = gl_prog(key);
    gl_use(p);
    draw_uniforms(p, M, 0.f, 0);
    f32 mb[OSK_M_COUNT][4];
    memcpy(mb, d->mat, sizeof mb);
    memcpy(mb[OSK_M_EXTRA0], d->mat[OSK_M_UV], 16);
    memcpy(mb[OSK_M_EMIT], k->fill, 16);
    memcpy(mb[OSK_M_SPEC], k->edge, 16);
    mb[OSK_M_PARAMS][0] = k->falloff;
    memcpy(mb[OSK_M_UV], k->uv, 16);
    memset(mb[OSK_M_EXTRA1], 0, 16);
    if ((k->flags & 0x80u) && it->world) { /* round the body and up it */
        const f32 *w = it->world;
        mb[OSK_M_UV][0] = mb[OSK_M_UV][1] = mb[OSK_M_UV][3] = 0.f;
        mb[OSK_M_UV][2] = fabsf(atan2f(w[7] - V->cam_pos[1], w[3] - V->cam_pos[0])) * .318309f * k->uv[0] + k->uv[2];
        mb[OSK_M_EXTRA1][0] = k->up[0];
        mb[OSK_M_EXTRA1][1] = (V->cam_pos[2] - k->up[1]) * k->up[0];
    }
    glUniform4fv(p->uMt, 8, mb[0]);
    if (key & PF_SKIN) glUniform4fv(p->uB, (GLsizei)(d->palette < 64 ? d->palette : 64) * 3, it->bones);
    if (p->uEye >= 0) eye_uniform(p, M);
    const GlTex *e = pal ? gl_tex_get(k->palette) : NULL;
    const f32 u[4] = {pal && (k->flags & 2u) ? k->scale : 1.f, cut, e ? .5f / e->w : 0.f, e ? .5f / e->h : 0.f};
    gl_frag4(p, 3, p->uX, u);
    gl_bind_tex(0, k->texture, g_gl.black_h, 0);
    if (pal) gl_bind_tex(1, k->palette, g_gl.white_h, 3);
    if (key & PF_HOLES) gl_bind_tex(2, own->holes, g_gl.white_h, d->clamp);
    else if (key & PF_AT) gl_bind_tex(2, d->tex, g_gl.white_h, d->clamp);
    gl_blend(blend);
    gl_depth(1, 0);
    gl_cull(!d->two_sided);
    gl_poly_offset(1);
    mesh_pointers(p, g, d);
    elements(d->index_first, d->index_count);
    g_gl.ex.membrane_draws++;
}

/* ---- weather sky models (an aurora): ordinary effect meshes on the far plane ---- */
void gl_draw_far(const OskSkyStaticDraw *s) {
    const GlMesh *g = gl_mesh_get(s->mesh);
    if (!g || !s->tint[3]) return;
    OskDrawItem it;
    memset(&it, 0, sizeof it);
    it.mesh = s->mesh;
    memcpy(it.tint, s->tint, 4);
    for (u32 i = 0; i < g->sub_count; i++) it.submesh = (u16)i, draw_item(&it, 1);
}

/* ---- the shadows of bodies (app/mover_shadows.c): closed prisms counted in the stencil buffer, then one tint ---- */
static int s_stencil;
static GLuint s_shadow_ib, s_shadow_full;
static void shadow_buffers(void) { /* all prisms are built alike: their corners' numbers never change */
    static const f32 full[9] = {-1.f, -1.f, 0.f, 3.f, -1.f, 0.f, -1.f, 3.f, 0.f};
    static u16 ix[OSK_SHADOW_MAX * OSK_SHADOW_TRIS * 3];
    u16 *o = ix;
    for (u32 k = 0; k < OSK_SHADOW_MAX; k++) {
        const u32 a = k * 2 * OSK_SHADOW_RING, b = a + OSK_SHADOW_RING;
        for (u32 i = 0; i < OSK_SHADOW_RING; i++) {
            const u32 j = (i + 1) % OSK_SHADOW_RING;
            *o++ = (u16)(a + i), *o++ = (u16)(b + i), *o++ = (u16)(b + j);
            *o++ = (u16)(a + i), *o++ = (u16)(b + j), *o++ = (u16)(a + j);
        }
        for (u32 i = 1; i + 1 < OSK_SHADOW_RING; i++) {
            *o++ = (u16)a, *o++ = (u16)(a + i), *o++ = (u16)(a + i + 1);
            *o++ = (u16)b, *o++ = (u16)(b + i + 1), *o++ = (u16)(b + i);
        }
    }
    glGenBuffers(1, &s_shadow_ib), glGenBuffers(1, &s_shadow_full);
    gl_ibo(s_shadow_ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof ix, ix, GL_STATIC_DRAW);
    gl_vbo(s_shadow_full);
    glBufferData(GL_ARRAY_BUFFER, sizeof full, full, GL_STATIC_DRAW);
}
static void draw_shadows(const OskShadowDraw *sh) {
    static GLuint vb[3];
    static u32 turn;
    s_stencil = 0;
    if (!vb[0]) glGenBuffers(3, vb), shadow_buffers();
    GlProg *p = gl_prog(K_SHADOW);
    gl_use(p);
    f32 D[4][4]; /* from the sun's space */
    for (int r = 0; r < 4; r++) {
        for (int k = 0; k < 3; k++) D[r][k] = g_gl.vp[r][0] * sh->axis[k][0] + g_gl.vp[r][1] * sh->axis[k][1] + g_gl.vp[r][2] * sh->axis[k][2];
        D[r][3] = g_gl.vp[r][3];
    }
    gl_attribs(1u << A_POS);
    gl_vbo(vb[turn = (turn + 1) % 3]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sh->n * 2 * OSK_SHADOW_RING * 12), sh->verts, GL_STREAM_DRAW);
    gl_ibo(s_shadow_ib);
    gl_cull(0);
    gl_poly_offset(0);
    glStencilMask(0x7f);
    for (u32 g = 0; g < sh->groups; g++) { /* those that come or go have a tint of their own */
        glUniform4fv(p->uD, 4, D[0]);
        gl_vbo(vb[turn]);
        glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, 12, (void *)0);
        gl_blend(-1);
        gl_depth(1, 0);
        glColorMask(0, 0, 0, 0);
        glStencilFunc(GL_EQUAL, 0, 0x80);
        for (int in = 0; in < 2; in++) {
            const u32 out = sh->group[g].n - sh->group[g].inside, first = sh->group[g].first + (in ? out : 0), n = in ? sh->group[g].inside : out;
            if (!n) continue;
            if (in) { /* the camera is in the shadow: what lies behind the surfaces is counted */
                glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_DECR_WRAP, GL_KEEP);
                glStencilOpSeparate(GL_BACK, GL_KEEP, GL_INCR_WRAP, GL_KEEP);
            } else {
                glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
                glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
            }
            glDrawElements(GL_TRIANGLES, (GLsizei)(n * OSK_SHADOW_TRIS * 3), GL_UNSIGNED_SHORT, (void *)(uintptr_t)(first * OSK_SHADOW_TRIS * 6));
            gl_count_draw(n * OSK_SHADOW_TRIS);
        }
        glColorMask(1, 1, 1, 1);
        glStencilFunc(GL_NOTEQUAL, 0, 0x7f);
        glStencilOp(GL_KEEP, GL_KEEP, g + 1 < sh->groups ? GL_ZERO : GL_KEEP); /* (the next ones count from nothing) */
        const f32 flat[4] = {0.f, 0.f, 0.f, 1e9f}, *t = sh->group[g].tint, tint[4] = {t[0], t[1], t[2], 1.f};
        glUniform4fv(p->uD, 1, flat);
        glUniform4fv(p->uX, 1, tint);
        gl_blend(BL(4, 1)); /* what is there times the tint */
        gl_depth(0, 0);
        gl_vbo(s_shadow_full);
        glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, 12, (void *)0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        gl_count_draw(1);
    }
    glStencilMask(0xff);
    glDisable(GL_STENCIL_TEST);
}

/* ---- sorting ---- */
typedef struct Key { u64 k; const OskDrawItem *it; } Key;
static int key_cmp(const void *a, const void *b) {
    const Key *x = (const Key *)a, *y = (const Key *)b;
    if (x->k != y->k) return x->k < y->k ? -1 : 1;
    /* alike: as listed. The layers of one model have the same distance, and qsort laid a stream's foam now over, now under
     * its water, by whatever else was in view */
    return x->it < y->it ? -1 : x->it > y->it;
}

/* The hands come closer than the world's near distance (15 units), which cut the arm open when a weapon is drawn or swung:
 * they have their own slice of the depth range, so they can have a near distance of their own. Row 2 of clip space, D3D. */
#define FP_NEAR 1.5f
#define FP_FAR 4096.f
static void fp_near(f32 keep[4], int on) {
    f32 *z = g_gl.vp[2];
    if (!on) { memcpy(z, keep, 16); return; }
    memcpy(keep, z, 16);
#ifdef OSK_PROF
    if (!osk_gfx_rt_on()) return; /* render_thread.txt 0: before, to compare */
#endif
    const f32 *w = g_gl.vp[3], a = FP_FAR / (FP_FAR - FP_NEAR);
    for (int c = 0; c < 4; c++) z[c] = w[c] * a;
    z[3] -= FP_NEAR * a;
}
f32 gl_clip_dist(const f32 c[3]) { /* what the vertex programs take for the distance */
    f32 d2 = 0.f;
    for (int i = 0; i < 3; i++) {
        const f32 *q = g_gl.vp[i], x = q[0] * c[0] + q[1] * c[1] + q[2] * c[2] + q[3];
        d2 += x * x;
    }
    return sqrtf(d2);
}
static void fog_cubic(f32 d0, f32 d1, f32 o[4][4]) { /* o[0] + o[1] d + o[2] d^2 + o[3] d^3 meets the fog at four distances */
    static const f32 k[4] = {.038f, .309f, .691f, .962f};
    f32 x[4], y[4][4];
    if (d1 < d0 + 64.f) d1 = d0 + 64.f;
    for (int i = 0; i < 4; i++) fog_at(x[i] = d0 + (d1 - d0) * k[i], y[i]);
    for (int j = 1; j < 4; j++) /* divided differences */
        for (int i = 3; i >= j; i--)
            for (int c = 0; c < 4; c++) y[i][c] = (y[i][c] - y[i - 1][c]) / (x[i] - x[i - j]);
    memcpy(o[0], y[3], 16);
    memset(o[1], 0, 48);
    for (int i = 2; i >= 0; i--) /* times (d - x[i]), plus y[i] */
        for (int c = 0; c < 4; c++) {
            for (int q = 3; q > 0; q--) o[q][c] = o[q - 1][c] - x[i] * o[q][c];
            o[0][c] = y[i][c] - x[i] * o[0][c];
        }
}
static void batch_uniforms(GlProg *p, const f32 M[12], const f32 (*mb)[4], f32 d0, f32 d1) { /* as fold_uniforms */
    f32 D[16][4], F[4][4];
    rows_of(D, M, 1.f);
    for (int c = 0; c < 4; c++) D[2][c] = 2.f * D[2][c] - D[3][c];
    D[4][3] = g_gl.fb.v[F_WIND][0];
    for (int r = 0; r < 3; r++) D[5 + r][3] += mb[OSK_M_EMIT][r], D[11][r] = g_gl.fb.v[F_SUN][r];
    D[11][3] = mb[OSK_M_EMIT][3];
    memcpy(D[8], mb[OSK_M_UV], 16);
    memcpy(D[9], mb[OSK_M_PARAMS], 16);
    memcpy(D[14], mb[OSK_M_SPEC], 16);
    fog_cubic(d0, d1, F);
    memcpy(D[10], F[0], 16), memcpy(D[12], F[1], 16), memcpy(D[13], F[2], 16), memcpy(D[15], F[3], 16);
    glUniform4fv(p->uD, 16, D[0]);
}
static void batch_pointers(const GlProg *p, GLuint vbo) {
    gl_attribs(p->attribs);
    gl_vbo(vbo);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, 24, (void *)0);
    if (p->attribs >> A_NRM & 1) glVertexAttribPointer(A_NRM, 4, GL_BYTE, GL_TRUE, 24, (void *)12);
    if (p->attribs >> A_UV & 1) glVertexAttribPointer(A_UV, 2, GL_HALF_FLOAT_OES, GL_FALSE, 24, (void *)16);
    if (p->attribs >> A_COL & 1) glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, 24, (void *)20);
}
void gl_batch_draw(const GlSub *d, u32 key, const u8 *tint, const f32 org[3], GLuint vbo, u32 first, u32 count, f32 d0, f32 d1, int shade) {
    const f32 M[12] = {1, 0, 0, org[0] - V->cam_pos[0], 0, 1, 0, org[1] - V->cam_pos[1], 0, 0, 1, org[2] - V->cam_pos[2]};
    f32 mb[OSK_M_COUNT][4];
    memcpy(mb, d->mat, sizeof mb);
    for (int i = 0; i < 3; i++) mb[OSK_M_POS_SCALE][i] = 1.f, mb[OSK_M_POS_BIAS][i] = 0.f;
    if (key & PF_SNOWPX) map_snow(mb);
    if (tint) for (int i = 0; i < 4; i++) mb[OSK_M_EMIT][i] *= tint[i] / 255.f; /* as in draw_item */
    if (d->blend && d->sheer && mb[OSK_M_EMIT][3] <= 0.f) return;
    const int fold = !(key & (PF_GLOW));
    key |= PF_BATCH | (fold ? PF_FOLD : 0);
    if (shade) key |= PF_SHADE;
    GlProg *p = gl_prog(key);
    gl_use(p);
    if (shade) gl_shade_bind(p, M);
    if (fold) batch_uniforms(p, M, (const f32(*)[4])mb, d0, d1);
    else draw_uniforms(p, M, 1.f, 0);
    if (p->uMt >= 0) glUniform4fv(p->uMt, 8, mb[0]);
    if (key & PF_SNOWPX) snow_colour(p, (const f32(*)[4])mb), gl_bind_tex(1, d->normal, g_gl.flat_h, d->clamp);
    if (key & PF_GLOW) gl_bind_tex(1, d->glow, g_gl.white_h, d->clamp);
    gl_bind_tex(0, d->tex, g_gl.white_h, d->clamp);
    gl_blend(d->blend ? BL(d->bsrc, d->bdst) : -1);
    gl_depth(1, !d->no_z);
    gl_cull(!d->two_sided);
    gl_poly_offset(d->decal);
    if (d->blend) g_gl.ex.translucent_draws++;
    batch_pointers(p, vbo);
    elements(first, count);
}
void gl_batch_draw_veil(const GlSub *d, u32 key, const f32 (*from)[4], const f32 org[3], GLuint vbo, u32 first, u32 count) {
    const f32 M[12] = {1, 0, 0, org[0] - V->cam_pos[0], 0, 1, 0, org[1] - V->cam_pos[1], 0, 0, 1, org[2] - V->cam_pos[2]};
    f32 mb[OSK_M_COUNT][4];
    memcpy(mb, from, sizeof mb);
    if (d->sheer && mb[OSK_M_EMIT][3] <= 0.f) return;
    for (int i = 0; i < 3; i++) mb[OSK_M_POS_SCALE][i] = 1.f, mb[OSK_M_POS_BIAS][i] = 0.f;
    GlProg *p = gl_prog(key);
    gl_use(p);
    draw_uniforms(p, M, 1.f, 0);
    if (p->uMt >= 0) glUniform4fv(p->uMt, 8, mb[0]);
    if (p->uEye >= 0) eye_uniform(p, M);
    if (p->uX >= 0) {
        const f32 w = mb[OSK_M_PARAMS][3] > 0.f ? mb[OSK_M_PARAMS][3] : 1.f;
        const GlTex *e = gl_tex_get(d->env);
        const f32 u[4] = {w, 1.f / w, e ? .5f / e->w : 0.f, e ? .5f / e->h : 0.f};
        gl_frag4(p, 3, p->uX, u);
        gl_bind_tex(1, d->env, g_gl.white_h, 3);
    }
    gl_bind_tex(0, d->tex, g_gl.white_h, d->clamp);
    gl_blend(BL(d->bsrc, d->bdst));
    gl_depth(1, 0);
    gl_cull(!d->two_sided);
    gl_poly_offset(0);
    batch_pointers(p, vbo);
    g_gl.ex.translucent_draws++;
    elements(first, count);
}
static int fx_add(const OskDrawItem *it, int far) { /* 1 = a batch draws it, or there is nothing of it to see */
    const GlMesh *g = gl_mesh_get(it->mesh);
    const GlSub *d = g && it->submesh < g->sub_count ? &g->subs[it->submesh] : NULL;
    if (!d || !gl_fx_kind(d) || g->synth || g->layout == OSK_VF_SKINNED || !it->world || it->lod || it->dither_fade || it->snow == OSK_DRAW_BODY ||
        it->bones || it->particles || g->anim_time >= 0.f || g->anim_state || osk_look_of(s_list, it)) return 0;
    if (!far && (!gl_veil_kind(d, d->kind | d->pflags) || !it->tint[3] || (d->mflags & OSK_MAT_EFFECT_LIT) == 0)) return 0;
    s_fx_try = 1;
    draw_item(it, 0);
    const int took = s_fx_try == 1;
    s_fx_try = 0;
    return took;
}
static const OskDrawList *s_fp_list;
static u32 s_fp_first, s_fp_count;
void gl_first_person_moved(const OskDrawList *from, const OskDrawList *to) { if (s_fp_list == from) s_fp_list = to; }
void osk_gfx_set_first_person(const OskDrawList *l, u32 first, u32 count) { s_fp_list = l, s_fp_first = first, s_fp_count = count; }

static void draw_membranes(const OskDrawList *l, int first_person, s32 veiled) { /* veiled: right after such a body (the low bits of its sort key), < 0: over the solid ones */
    if (!l->membranes || V->local_map || V->world_map) return;
    for (u32 i = 0; i < l->membrane_count; i++)
        if ((l->membranes[i].first_person != 0) == first_person) {
            const OskDrawItem *it = &l->membranes[i].item;
            const int veil = !first_person && (it->dither_fade & OSK_FADE_VEIL);
            if (veil ? veiled < 0 || ((u32)it->sort_key & 0xFFFFFFu) != (u32)veiled : veiled >= 0) continue;
            draw_membrane(&l->membranes[i]);
        }
}
/* The lichen of Falmer caves (vita/gfx_submit.c draw_lichen): the triangles of the rock once more, its light added. */
#define LICHEN_FAR 3000.f
static void draw_lichen(const OskDrawItem *it) {
    if (!it->snow || it->snow > s_snow_n || s_snow[it->snow - 1][3] == 0.f || it->pass >= OSK_PASS_SKY) return;
    const GlMesh *g = gl_mesh_get(it->mesh);
    const GlSub *d = g && it->submesh < g->sub_count ? &g->subs[it->submesh] : NULL;
    if (!d || !d->index_count || d->kind != K_LIT || d->at || g->layout == OSK_VF_SKINNED) return;
    f32 M[12], c[3], r;
    rel_matrix(M, it->world, V->cam_pos);
    sub_center(g, d, M, c, &r);
    const f32 full = (LICHEN_FAR - (sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) - r)) * (1.f / 600.f);
    if (full <= 0.f || !osk_run_sphere(&s_sides, (const f32[3]){c[0] + V->cam_pos[0], c[1] + V->cam_pos[1], c[2] + V->cam_pos[2]}, r)) return;
    u32 first = d->index_first, count = d->index_count, level = 0;
    if (g->levels) level = osk_meshlod_select_cached(&s_lodc, it->world, it->mesh, g->lod_err, g->levels, osk_meshlod_k(it->world, g->sphere, V->cam_pos, s_proj_scale), 3.f);
    if (level) first = d->lod_first[level - 1], count = d->lod_count[level - 1];
    if (!count) return;
    GlProg *p = gl_prog(K_EFFECT | PF_LICHEN);
    gl_use(p);
    draw_uniforms(p, M, 0.f, 0);
    if (p->uMt >= 0) glUniform4fv(p->uMt, 8, d->mat[0]);
    const f32 *q = s_snow[it->snow - 1], l = sqrtf(M[8] * M[8] + M[9] * M[9] + M[10] * M[10]), k = q[0] / (l > 1e-6f ? l : 1.f);
    const f32 e[2][4] = {{M[8] * k, M[9] * k, M[10] * k, q[1]}, {full < 1.f ? full : 1.f, 0.f, 0.f, 0.f}};
    glUniform4fv(p->uEd, 2, e[0]);
    gl_bind_tex(0, s_snow_glow, g_gl.black_h, 0);
    gl_blend(BL(0, 0));
    gl_depth(1, 0);
    gl_cull(!d->two_sided);
    gl_poly_offset(1);
    mesh_pointers(p, g, d);
    elements(first, count);
    g_gl.ex.shine_draws++;
}
static void draw_laid(const OskFrameView *view, const OskDrawList *list, const struct Key *k, u32 n);
static int dbg_skip(const GlSub *d, const OskDrawItem *it) {
    const u32 f = g_gl.dbg;
    if (!f) return 0;
    if (f & OSK_GFX_DBG_SKIP_ALL) return 1;
    switch (d->kind) {
    case K_TERRAIN: return (f & OSK_GFX_DBG_SKIP_TERRAIN) != 0;
    case K_WATER: return (f & OSK_GFX_DBG_SKIP_WATER) != 0;
    case K_GRASS: return (f & OSK_GFX_DBG_SKIP_GRASS) != 0;
    case K_TREELOD: return (f & OSK_GFX_DBG_SKIP_TREELOD) != 0;
    default: return (it->lod && (f & OSK_GFX_DBG_SKIP_LOD)) || (d->blend && (f & OSK_GFX_DBG_SKIP_BLENDED));
    }
}

static void draw_laid(const OskFrameView *view, const OskDrawList *list, const struct Key *k, u32 n) { /* what lies on the solid things */
    if (s_snow_glow && gl_tex_get(s_snow_glow) && !view->local_map && !view->world_map)
        for (u32 i = 0; i < n; i++) if (k[i].it->snow) draw_lichen(k[i].it);
    gl_fx_decals(view);
    draw_membranes(list, 0, -1);
}
/* What is see-through goes back to front, and a river's foam, spray and water then changed the program for nearly every
 * piece: 120 small draws took half the frame on a Tegra 3, which pays for each change. Beyond FX_NEAR nobody sees which of two
 * thin layers lies on top: those go by program and texture, always in the same order (so nothing flickers), then the rest as before. */
#define FX_NEAR 3000.f
static u64 fx_key(const GlSub *d, const OskDrawItem *it, u32 near_depth) {
    const u64 pass = (u64)OSK_PASS_TRANSLUCENT << 60;
    const u32 depth = (u32)it->sort_key & 0xFFFFFFu; /* the larger the closer */
    if (depth >= near_depth) return pass | 1ull << 59 | depth;
    if (d->kind != K_EFFECT || it->lod || (it->dither_fade & OSK_FADE_VEIL)) return pass | 1ull << 58 | depth;
    const u32 pal = gl_tex_get(d->env) ? (d->mflags & OSK_MAT_PALETTE_COLOR ? 1u : 0u) | (d->mflags & OSK_MAT_PALETTE_ALPHA ? 2u : 0u) : 0u;
    return pass | (u64)(d->pflags >> 4 & 0xFFFFFFu) << 34 | (u64)pal << 32 | (u64)(BL(d->bsrc, d->bdst) & 0xFFu) << 24 | (u64)(d->tex & 0x3FFFFFu) << 2 | (d->two_sided ? 1u : 0u);
}
static u32 tree_groups(const Key *k, u32 i, u32 n) { /* those of one block from k[i] on, neighbours joined; how many entries that takes */
    const OskDrawItem *a = k[i].it;
    const GlMesh *g = gl_mesh_get(a->mesh);
    u32 m = 0, e = i;
    s_nquads = 0;
    if (!g || g->synth != OSK_SYNTH_TREELOD || g->levels) return 0;
    for (; e < n && m < 64; e++) {
        const OskDrawItem *b = k[e].it;
        if (b->mesh != a->mesh || b->world != a->world || b->pass != a->pass || b->dither_fade || b->submesh >= g->sub_count || g->subs[b->submesh].kind != K_TREELOD || g->subs[b->submesh].vertex_off) break;
        const u32 f = g->subs[b->submesh].index_first, c = g->subs[b->submesh].index_count;
        u32 j = m++;
        for (; j && s_quads[j - 1].first > f; j--) s_quads[j] = s_quads[j - 1];
        s_quads[j].first = f, s_quads[j].count = c;
    }
    if (e < i + 2) return 0;
    for (u32 j = 0; j < m; j++)
        if (s_nquads && s_quads[s_nquads - 1].first + s_quads[s_nquads - 1].count == s_quads[j].first) s_quads[s_nquads - 1].count += s_quads[j].count;
        else s_quads[s_nquads++] = s_quads[j];
    return e - i;
}
static void submit(const OskFrameView *view, OskDrawList *list) {
    static Key *k;
    static u32 cap;
    if (!g_gl.in_frame) return;
    const u32 t0 = now_us();
    s_handed = t0;
    V = view, s_list = list, s_veil = 0;
    s_proj_scale = UI_H * .5f / tanf(.5f * (view->fov_y > .01f ? view->fov_y : 1.134f));
    gl_frame_block(view);
    gl_shade_frame(view, list);
    osk_run_sides(&s_sides, view->view_proj);
    lights_gather(view);
    { /* indoors nothing covers the far fog's colour (from the next frame's clear on) */
        const f32 *m = g_gl.fb.v[F_FOGP];
        const int in = (view->interior && view->sky_mode != OSK_SKY_INDOORS) || view->sky_mode == OSK_SKY_NONE;
        f32 y[3], l = 0.f;
        static const f32 w[3] = {.2125f, .7154f, .0721f};
        for (int i = 0; i < 3; i++) {
            y[i] = in ? g_gl.fb.v[F_FOGF][i] * m[3] + g_gl.fb.v[F_GRADE1][i] : g_gl.fb.v[F_SKY1][i] * g_gl.fb.v[F_GRADE1][3] + g_gl.fb.v[F_GRADE1][i];
            l += y[i] * w[i];
        }
        for (int i = 0; i < 3; i++) {
            const f32 q = y[i] + g_gl.V[i] * l;
            g_gl.clear[i] = q < 0.f ? 0.f : q > 1.f ? 1.f : q;
        }
    }
    if (cap < list->count) {
        free(k);
        cap = list->count + 1024;
        k = (Key *)malloc(cap * sizeof *k);
        if (!k) { cap = 0; return; }
    }
    u32 n = 0, fx_near = 0; /* in the terms of the engine's sort keys */
    if (!view->local_map && !view->world_map && view->z_far > view->z_near) {
        const f32 t = (FX_NEAR - view->z_near) / (view->z_far - view->z_near);
        if (t > 0.f && t < 1.f) fx_near = 0xFFFFFFu - (u32)(t * 16777215.f);
    }
    const int fp = s_fp_list == list && s_fp_count;
    for (u32 i = 0; i < list->count; i++) {
        const OskDrawItem *it = &list->items[i];
        if (fp && i - s_fp_first < s_fp_count) continue;
        if (i - list->through_first < list->through_count) continue; /* those come last */
        const GlMesh *g = gl_mesh_get(it->mesh);
        if (!g || it->submesh >= g->sub_count) continue;
        const GlSub *d = &g->subs[it->submesh];
        if ((!d->index_count && g->synth != OSK_SYNTH_RIBBON) || dbg_skip(d, it)) continue;
        u64 key;
        const u32 pass = d->solid && it->pass == OSK_PASS_ALPHA_TEST ? OSK_PASS_OPAQUE : it->pass;
        if (pass == OSK_PASS_TRANSLUCENT && fx_near) key = fx_key(d, it, fx_near);
        else if (pass >= OSK_PASS_WATER) key = (u64)pass << 60 | (it->sort_key & 0x0FFFFFFFFFFFFFFFull);
        else { /* front to back in bands that double, then by program and texture */
            const f32 *W = it->world, *s = d->sphere[3] > 0.f ? d->sphere : g->sphere;
            f32 q[3];
            for (int a = 0; a < 3; a++)
                q[a] = (W ? W[a * 4] * s[0] + W[a * 4 + 1] * s[1] + W[a * 4 + 2] * s[2] + W[a * 4 + 3] : s[a]) - view->cam_pos[a];
            const f32 dist = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]) - s[3] * .7f;
            union { f32 f; u32 u; } b = {.f = dist > 64.f ? dist : 64.f};
            u32 band = (b.u >> 22) - (133u << 1); /* half octaves from 64 units */
            if (band > 31 || d->kind == K_TREELOD) band = 31; /* (the groups of a block stay together) */
            const u32 decal = d->decal || d->blend;
            key = (u64)pass << 60 | (u64)decal << 59 | (u64)band << 54 | (u64)((d->kind | d->pflags >> 1) & 0x3FFF) << 40 |
                  (u64)((d->kind == K_TERRAIN ? d->layer[0] : d->tex) & 0xFFFFF) << 20 | (it->mesh & 0xFFFFF);
        }
        k[n].k = key;
        k[n++].it = it;
    }
    qsort(k, n, sizeof *k, key_cmp);
    const u32 t1 = now_us();
#ifdef OSK_PROF
    static u32 statf;
    s_stat_on = ++statf % 200 == 0;
#endif
    const int sky = (!view->interior || view->sky_mode == OSK_SKY_INDOORS) && view->sky_mode != OSK_SKY_NONE && !view->local_map &&
                    !(g_gl.dbg & (OSK_GFX_DBG_SKIP_SKY | OSK_GFX_DBG_SKIP_ALL));
    gl_batch_begin();
#ifdef OSK_PROF
    if (g_prof_mode == 2) glEnable(GL_SCISSOR_TEST), glScissor(0, 0, 8, 8);
    if (g_prof_mode == 4) glViewport(0, 0, g_gl.w / 2, g_gl.h / 2);
    PROF(9);
#endif
    s_stencil = list->shadow && list->shadow->n;
    if (s_stencil) { /* bit 7: a body is what is seen here, no shadow falls on it (as vita/gfx_submit.c) */
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0x80);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glStencilFunc(GL_ALWAYS, 0, 0xff);
    }
    int sky_done = !sky, batched = 0, land = 0, fp_done = !fp, decals_done = 0, veils = 0;
    if (fp) { /* the hands first: they hide what is behind them; their own slice of the depth range */
        f32 keep[4];
        fp_near(keep, 1);
        glDepthRangef(0.f, .1f);
        if (s_stencil) glStencilFunc(GL_ALWAYS, 0x80, 0xff);
        for (u32 i = 0; i < s_fp_count && s_fp_first + i < list->count; i++) {
            const OskDrawItem *it = &list->items[s_fp_first + i];
            if (it->pass < OSK_PASS_WATER) s_fp_now = 1, draw_item(it, 0), s_fp_now = 0, g_gl.ex.fp_draws++;
        }
        if (s_stencil) glStencilFunc(GL_ALWAYS, 0, 0xff);
        glDepthRangef(.1f, 1.f);
        fp_near(keep, 0);
    }
    for (u32 i = 0; i < n; i++) {
        /* what is laid on surfaces needs them drawn: the first of it in each pass, and the end of the solid passes */
        const u32 late = k[i].k >> 60 >= OSK_PASS_SKY ? 99u : k[i].k >> 59 & 1 ? 1u + (u32)(k[i].k >> 60) : 0u;
        if (!land && k[i].k >> 60 >= OSK_PASS_TERRAIN) { /* houses and rocks before the land: they hide much of it, and its pixels cost the most */
            land = 1;
            gl_batch_flush();
        }
        if (late && late != (u32)batched) gl_batch_flush(), batched = (int)late;
        if (!sky_done && late == 1u + OSK_PASS_ALPHA_TEST) { /* what is laid on and writes no depth: the sky goes before it, or it would cover the
                                                              * ones with nothing behind them (the bars of a skylight, roots and moss that hang free) */
            const GlMesh *g = gl_mesh_get(k[i].it->mesh);
            if (g && k[i].it->submesh < g->sub_count && g->subs[k[i].it->submesh].no_z) gl_draw_sky(view), sky_done = 1;
        }
        if (s_stencil && k[i].k >> 60 >= OSK_PASS_SKY) draw_shadows(list->shadow);
        if (!decals_done && k[i].k >> 60 >= OSK_PASS_SKY) { draw_laid(view, list, k, n); decals_done = 1; }
        if (!sky_done && k[i].k >> 60 >= OSK_PASS_SKY) { gl_draw_sky(view); sky_done = 1; }
        if (!veils && k[i].k >> 60 >= OSK_PASS_TRANSLUCENT) { /* the cloud banks first of all that is see-through, then the far effects (fx_key) */
            veils = 1;
            u32 m = i;
            for (u32 j = i; j < n; j++) if (k[j].k >> 60 != OSK_PASS_TRANSLUCENT || !fx_add(k[j].it, fx_near && !(k[j].k >> 58 & 3))) k[m++] = k[j];
            if (m != n) gl_batch_flush(), n = m;
            if (i >= n) break;
        }
        const int body = s_stencil && k[i].it->snow == OSK_DRAW_BODY;
        if (!k[i].it->lod && (k[i].it->dither_fade & OSK_FADE_VEIL) && k[i].k >> 60 == OSK_PASS_TRANSLUCENT) {
            /* a see-through body: the depth of all its pieces, then their colour where they are the nearest */
            u32 e = i + 1;
            while (e < n && !k[e].it->lod && (k[e].it->dither_fade & OSK_FADE_VEIL) && !((k[e].k ^ k[i].k) & 0xFFFFFFu)) e++;
            for (s_veil = 1; s_veil < 3; s_veil++) {
                if (s_veil == 1) glColorMask(0, 0, 0, 0);
                for (u32 j = i; j < e; j++) draw_item(k[j].it, 0);
                if (s_veil == 1) glColorMask(1, 1, 1, 1);
            }
            s_veil = 0;
            draw_membranes(list, 0, (s32)(k[i].k & 0xFFFFFFu));
            i = e - 1;
            continue;
        }
        const u32 trees = tree_groups(k, i, n);
        if (trees) {
            draw_item(k[i].it, 0);
            s_nquads = 0;
            i += trees - 1;
            continue;
        }
        const int rim = k[i].it->lod && k[i].it->snow == OSK_DRAW_LODRIM; /* behind all but the sky: it closes gaps and never sticks out */
        if (rim) glDepthRangef(.999f, 1.f);
        if (body) glStencilFunc(GL_ALWAYS, 0x80, 0xff);
        draw_item(k[i].it, 0);
        if (rim) glDepthRangef(fp ? .1f : 0.f, 1.f);
        if (body) glStencilFunc(GL_ALWAYS, 0, 0xff);
    }
    gl_batch_flush();
    if (s_stencil) draw_shadows(list->shadow);
    if (!decals_done) draw_laid(view, list, k, n);
    if (!sky_done) gl_draw_sky(view);
    for (u32 i = 0; i < list->through_count && list->through_first + i < list->count; i++) { /* seen through everything */
        glDepthRangef(0.f, 0.f);
        draw_item(&list->items[list->through_first + i], 0);
        glDepthRangef(fp ? .1f : 0.f, 1.f);
    }
    gl_fx_precip(view);
    if (!fp_done) {
        f32 keep[4];
        fp_near(keep, 1);
        glDepthRangef(0.f, .1f);
        for (u32 i = 0; i < s_fp_count && s_fp_first + i < list->count; i++) {
            const OskDrawItem *it = &list->items[s_fp_first + i];
            if (it->pass >= OSK_PASS_WATER) draw_item(it, 0);
        }
        draw_membranes(list, 1, -1);
        fp_near(keep, 0);
        glDepthRangef(0.f, 1.f);
    }
#ifdef OSK_PROF
    if (s_stat_on) stat_print(), s_stat_on = 0;
#endif
#ifdef OSK_PROF
    if (g_prof_mode == 2) glDisable(GL_SCISSOR_TEST);
    if (g_prof_mode == 4) glViewport(0, 0, g_gl.w, g_gl.h);
#endif
    s_fp_list = NULL, s_fp_count = 0;
    g_gl.st.visible_objects = n;
    g_gl.ex.point_lights = s_nl;
    g_gl.ex.sort_us = t1 - t0, g_gl.ex.draw_us = now_us() - t1;
    gl_submit_time(now_us() - t0);
}
typedef struct SubmitCall { const OskFrameView *v; OskDrawList *l; } SubmitCall;
static void submit_run(void *a) { submit(((SubmitCall *)a)->v, ((SubmitCall *)a)->l); }
void osk_gfx_submit(const OskFrameView *view, OskDrawList *list) {
    SubmitCall c = {view, list};
    gl_call(submit_run, &c);
}
