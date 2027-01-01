/* Rain, falling snow, dynamic decals (blood, scorch marks, frost) and blood on the screen: ports of vita/gfx_weather.c,
 * gfx_decal.c and gfx_post.c. The weather's quads stand still in a buffer and are moved by the vertex program (precip_v.cg);
 * decals are built here, relative to the camera, and go through the particle program, lit at their middle. */
#include <osk/placed_marks.h>
#include "gles.h"
#include "env/roof_map.h"
#include <stdlib.h>

#define SIDE 10u
#define FLAKES (SIDE * SIDE * SIDE)
#define LAYERS 6u /* as many as fall at once here (Skyrim: up to 10) */
#define WIND 500.f
#define STREAK (1.f / 15.f)
#define RAD (3.14159265f / 180.f)
#define DECAL_RANGE 4096.f
#ifndef GL_HALF_FLOAT_OES
#define GL_HALF_FLOAT_OES 0x8D61
#endif

void gl_fx_quads(const void *verts, u32 quads, const f32 mul[4], OskGpuTexture t, int decal, int blend);

typedef struct V20 { f32 p[3], uv[2]; u8 c[4]; } V20; /* as PVert in gles_draw.c */
typedef struct PV { s16 pos[4]; s8 nrm[4]; u16 uv[2]; u8 col[4]; } PV;
static OskGfxWeather s_w = {.wind_dir = {1.f, 0.f}, .spgd_type = -1};
static OskGpuTexture s_splat;
static f32 s_disp[3], s_last = -1.f, s_spin, s_made[7], s_shift[LAYERS][3];
static GLuint s_vb, s_ib;
static u16 s_place[FLAKES][3]; /* the drops' places in the box, 0..32767, as in the buffer */

static f32 sat(f32 v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }
static u8 u8n(f32 v) { return (u8)(sat(v) * 255.f + .5f); }
static f32 wrap(f32 v, f32 b) {
    v = fmodf(v, b);
    return v < 0.f ? v + b : v;
}
static u32 s_seed = 0x5EEDu;
static f32 rnd01(void) {
    s_seed = s_seed * 1664525u + 1013904223u;
    return (f32)(s_seed >> 8) / 16777216.f;
}

void gl_fx_weather(const OskGfxWeather *w) {
    s_w = *w;
    const f32 l = sqrtf(s_w.wind_dir[0] * s_w.wind_dir[0] + s_w.wind_dir[1] * s_w.wind_dir[1]);
    if (l > 1e-4f) s_w.wind_dir[0] /= l, s_w.wind_dir[1] /= l;
    else s_w.wind_dir[0] = 1.f, s_w.wind_dir[1] = 0.f;
}

/* Half a drop's or flake's width. A streak of rain would be half a pixel wide on a picture as narrow as ours: as many
 * pixels as Skyrim's are at 1920 (vita/gfx_weather.c). */
static f32 precip_width(void) { return s_w.spgd_type == 0 && g_gl.w > 0 && g_gl.w < 1920 ? s_w.spgd_size[0] * (1920.f / (f32)g_gl.w) : s_w.spgd_size[0]; }
static int precip_make(void) { /* anew when another record's particles start to fall */
    const f32 want[7] = {precip_width(), s_w.spgd_size[1], s_w.spgd_swing, s_w.spgd_rotation[1], s_w.spgd_subtex[0], s_w.spgd_subtex[1], 1.f};
    if (!memcmp(want, s_made, sizeof want)) return 1;
    PV *v = (PV *)calloc(FLAKES * 4u, sizeof *v);
    u16 *ib = (u16 *)malloc(FLAKES * 12u);
    if (!v || !ib) { free(v), free(ib); return 0; }
    const f32 sx = want[0], sy = want[1], r = sqrtf(sx * sx + sy * sy);
    const u32 nu = want[4] >= 1.f ? (u32)want[4] : 1u, nv = want[5] >= 1.f ? (u32)want[5] : 1u;
    static const f32 k_c[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
    for (u32 i = 0; i < FLAKES; i++) {
        const u32 at[3] = {i / (SIDE * SIDE), i / SIDE % SIDE, i % SIDE};
        s16 p[3];
        for (int a = 0; a < 3; a++) p[a] = (s16)(wrap(((f32)at[a] + rnd01() - .5f) / (f32)(SIDE - 1u), 1.f) * 32767.f);
        for (int a = 0; a < 3; a++) s_place[i][a] = (u16)p[a];
        const f32 ang = (rnd01() - .5f) * want[3] * RAD, ca = cosf(ang), sa = sinf(ang), swing = rnd01();
        const u32 cu = (u32)(rnd01() * (f32)nu) % nu, cv = (u32)(rnd01() * (f32)nv) % nv;
        for (u32 c = 0; c < 4; c++) {
            PV *o = &v[i * 4u + c];
            const f32 x = k_c[c][0] * sx, y = k_c[c][1] * sy;
            memcpy(o->pos, p, sizeof p);
            if (r > 0.f) o->nrm[0] = (s8)lrintf((x * ca + y * sa) / r * 127.f), o->nrm[1] = (s8)lrintf((y * ca - x * sa) / r * 127.f);
            o->uv[0] = osk_f32_to_f16((f32)(cu + (k_c[c][0] > 0.f)) / (f32)nu);
            o->uv[1] = osk_f32_to_f16((f32)(cv + (k_c[c][1] > 0.f)) / (f32)nv);
            o->col[0] = u8n(swing * ca * .5f + .5f), o->col[1] = u8n(-swing * sa * .5f + .5f);
        }
        const u16 b = (u16)(i * 4u), q[6] = {(u16)(b + 1), b, (u16)(b + 2), (u16)(b + 2), b, (u16)(b + 3)};
        memcpy(ib + i * 6u, q, sizeof q);
    }
    if (!s_vb) glGenBuffers(1, &s_vb), glGenBuffers(1, &s_ib);
    gl_vbo(s_vb);
    glBufferData(GL_ARRAY_BUFFER, FLAKES * 4u * sizeof *v, v, GL_STATIC_DRAW);
    gl_ibo(s_ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, FLAKES * 12u, ib, GL_STATIC_DRAW);
    free(v), free(ib);
    for (u32 l = 0; l < LAYERS; l++)
        for (int a = 0; a < 3; a++) s_shift[l][a] = rnd01();
    memcpy(s_made, want, sizeof want);
    return 1;
}

/* The corners of a layer's drops with nothing above them (vita/gfx_weather.c precip_open; the vertex program's sum: place + shift,
 * wrapped, from the box's corner `from`). NULL = all of them. */
static const u16 *precip_open(const f32 shift[3], const f32 from[3], f32 box, u32 *count) {
    static u16 ib[FLAKES * 6u];
    const OskRoofMap *m = s_w.roof;
    if (!m || !m->roofs || box > OSK_ROOF_CELL * (f32)(OSK_ROOF_N / 2u - 2u)) return NULL;
    const u32 sx = (u32)(shift[0] * 32768.f), sy = (u32)(shift[1] * 32768.f), sz = (u32)(shift[2] * 32768.f);
    const f32 unit = box * (1.f / 32768.f), sq = unit * (1.f / OSK_ROOF_CELL), x0 = from[0] * (1.f / OSK_ROOF_CELL), y0 = from[1] * (1.f / OSK_ROOF_CELL);
    const s32 bx = (s32)floorf(x0), by = (s32)floorf(y0);
    const f32 fx = x0 - (f32)bx, fy = y0 - (f32)by;
    u16 *q = ib;
    for (u32 i = 0; i < FLAKES; i++) {
        const u16 *p = s_place[i];
        const s32 x = bx + (s32)(fx + (f32)((p[0] + sx) & 32767u) * sq), y = by + (s32)(fy + (f32)((p[1] + sy) & 32767u) * sq);
        if (from[2] + (f32)((p[2] + sz) & 32767u) * unit < osk_roof_top(m, x, y)) continue;
        const u16 b = (u16)(i * 4u);
        q[0] = (u16)(b + 1u), q[1] = b, q[2] = (u16)(b + 2u), q[3] = (u16)(b + 2u), q[4] = b, q[5] = (u16)(b + 3u);
        q += 6;
    }
    *count = (u32)(q - ib);
    return ib;
}

void gl_fx_precip(const OskFrameView *v) {
    const f32 t = v->time_seconds;
    f32 dt = s_last < 0.f ? 0.f : t - s_last;
    if (dt < 0.f || dt > .25f) dt = 0.f;
    s_last = t;
    const f32 density = s_w.spgd_type >= 0 ? s_w.spgd_density * sat(s_w.precip) * (1.f - sat(s_w.cover)) : 0.f;
    if (v->interior || v->local_map || v->world_map || density < .004f || !gl_tex_get(s_w.spgd_texture) || s_w.spgd_box < 1.f || !precip_make()) return;
    const int rain = s_w.spgd_type == 0;
    const f32 box = s_w.spgd_box, wind = WIND * sat(s_w.wind_speed);
    const f32 vel[3] = {s_w.wind_dir[0] * wind, s_w.wind_dir[1] * wind, -s_w.spgd_gravity};
    s_spin = fmodf(s_spin + s_w.spgd_rotation[0] * RAD * dt, 6.28318531f);
    f32 mb[8][4], D[8][4], base[3], from[3];
    memset(mb, 0, sizeof mb), memset(D, 0, sizeof D);
    memcpy(D, g_gl.vp, 64);
    for (int a = 0; a < 3; a++) {
        s_disp[a] = wrap(s_disp[a] + vel[a] * dt, box);
        mb[OSK_M_POS_BIAS][a] = -v->view[8 + a] * .5f * box; /* half a box ahead */
        base[a] = wrap(s_disp[a] - v->cam_pos[a] - mb[OSK_M_POS_BIAS][a], box) / box;
        from[a] = v->cam_pos[a] + mb[OSK_M_POS_BIAS][a] - .5f * box;
        mb[OSK_M_EXTRA1][a] = rain ? vel[a] * STREAK : 0.f;
    }
    mb[OSK_M_EXTRA0][3] = box;
    mb[OSK_M_PARAMS][0] = sqrtf(precip_width() * precip_width() + s_w.spgd_size[1] * s_w.spgd_size[1]);
    mb[OSK_M_PARAMS][1] = rain ? 0.f : s_w.spgd_swing;
    mb[OSK_M_UV][0] = rain ? 1.f : cosf(s_spin), mb[OSK_M_UV][1] = rain ? 0.f : sinf(s_spin), mb[OSK_M_UV][2] = rain ? 1.f : (f32)UI_W / UI_H;
    GlProg *p = gl_prog(K_PRECIP);
    gl_use(p);
    glUniform4fv(p->uD, 8, D[0]);
    gl_bind_tex(0, s_w.spgd_texture, g_gl.white_h, 3);
    gl_blend(BL_ADD_A);
    gl_depth(1, 0);
    gl_cull(0);
    gl_poly_offset(0);
    gl_attribs(p->attribs);
    gl_vbo(s_vb);
    glVertexAttribPointer(A_POS, 3, GL_SHORT, GL_FALSE, sizeof(PV), (void *)0);
    glVertexAttribPointer(A_NRM, 4, GL_BYTE, GL_TRUE, sizeof(PV), (void *)8);
    glVertexAttribPointer(A_UV, 2, GL_HALF_FLOAT_OES, GL_FALSE, sizeof(PV), (void *)12);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PV), (void *)16);
    for (u32 n = 0; n < LAYERS && density > (f32)n; n++) {
        for (int a = 0; a < 3; a++) mb[OSK_M_EXTRA0][a] = wrap(base[a] + s_shift[n][a], 1.f);
        mb[OSK_M_PARAMS][2] = sat(density - (f32)n);
        glUniform4fv(p->uMt, 8, mb[0]);
        u32 count = FLAKES * 6u;
        const u16 *open = precip_open(mb[OSK_M_EXTRA0], from, box, &count);
        if (!count) continue;
        gl_ibo(open ? 0 : s_ib);
        glDrawElements(GL_TRIANGLES, (GLsizei)count, GL_UNSIGNED_SHORT, open ? (const void *)open : (void *)0);
        gl_count_draw(count / 3u);
        g_gl.ex.precip_draws++;
    }
}

/* ---- decals ---- */
typedef struct Decal { OskGfxDecal d; f32 age, at[9][3]; u32 seq; } Decal;
static Decal s_pool[OSK_GFX_MAX_DECALS];
static u32 s_seq;
static V20 s_v[OSK_GFX_MAX_DECALS * 16];

u32 osk_gfx_decal_add(const OskGfxDecal *d) { /* the game thread, before the frame is handed over */
    if (!d) return 0;
    if (d->was) {
        for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++)
            if (s_pool[i].seq) {
                OskGpuTexture *t[3] = {&s_pool[i].d.texture, &s_pool[i].d.relief, &s_pool[i].d.glow};
                for (int k = 0; k < 3; k++) if (*t[k] == d->was) *t[k] = d->texture;
            }
        return 0;
    }
    for (u32 i = 0; d->id && i < OSK_GFX_MAX_DECALS; i++)
        if (s_pool[i].seq && s_pool[i].d.id == d->id) memset(&s_pool[i], 0, sizeof s_pool[i]);
    if (!(d->size[0] > .01f) || !(d->size[1] > .01f)) return 0;
    const f32 nl = sqrtf(d->normal[0] * d->normal[0] + d->normal[1] * d->normal[1] + d->normal[2] * d->normal[2]);
    if (!(nl > 1e-3f)) return 0;
    u32 best = 0, oldest = ~0u;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        if (!s_pool[i].seq) { best = i; break; }
        if (!s_pool[i].d.id && s_pool[i].seq < oldest) oldest = s_pool[i].seq, best = i;
    }
    Decal *o = &s_pool[best];
    o->d = *d;
    for (int a = 0; a < 3; a++) o->d.normal[a] /= nl;
    f32 u[3], v[3];
    osk_gfx_decal_frame(o->d.normal, d->angle, u, v);
    for (int k = 0; k < 9; k++)
        for (int a = 0; a < 3; a++)
            o->at[k][a] = d->pos[a] + u[a] * d->size[0] * (f32)(k % 3 - 1) + v[a] * d->size[1] * (f32)(k / 3 - 1) + o->d.normal[a] * (d->lift[k] + .4f);
    o->age = 0.f, o->seq = ++s_seq;
    return best + 1u;
}
void osk_gfx_decal_clear(void) { memset(s_pool, 0, sizeof s_pool); }
u32 osk_gfx_decal_count(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) n += s_pool[i].seq != 0;
    return n;
}
void gl_light_at(const f32 rel[3], const f32 n[3], f32 out[3]); /* gles_draw.c: the lamps there */
void gl_fx_shape(GLuint vb, GLuint ib, u32 indices, const f32 at[3], const f32 mul[4], OskGpuTexture t, int blend);

/* The marks an editor laid (osk/placed_marks.h) bring the triangles they lie on: once into a buffer, then a draw each. */
static struct { u32 seq; GLuint vb, ib; } s_shape[OSK_GFX_MAX_DECALS];
static f32 uv_half(u16 h) {
    const int e = h >> 10 & 31, m = h & 1023;
    const f32 v = e ? ldexpf(1.f + m / 1024.f, e - 15) : m / 16777216.f;
    return h & 0x8000 ? -v : v;
}
static int shape_ready(u32 i) {
    const Decal *o = &s_pool[i];
    if (s_shape[i].seq == o->seq) return 1;
    V20 *v = (V20 *)malloc((o->d.verts + 1u) * sizeof *v);
    if (!v) return 0;
    for (u32 k = 0; k < o->d.verts; k++) {
        const OskMarkVert *q = &o->d.vert[k];
        for (int a = 0; a < 3; a++) v[k].p[a] = (f32)q->pos[a] * OSK_MARK_VERT_SCALE + o->d.normal[a] * .4f;
        v[k].uv[0] = uv_half(q->uv[0]), v[k].uv[1] = uv_half(q->uv[1]);
        memset(v[k].c, 255, 4);
    }
    if (!s_shape[i].vb) glGenBuffers(1, &s_shape[i].vb), glGenBuffers(1, &s_shape[i].ib);
    gl_vbo(s_shape[i].vb);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(o->d.verts * sizeof *v), v, GL_STATIC_DRAW);
    gl_ibo(s_shape[i].ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(o->d.indices * 2u), o->d.index, GL_STATIC_DRAW);
    free(v);
    s_shape[i].seq = o->seq;
    return 1;
}
static int in_view(const OskFrameView *v, const f32 at[3], f32 r) { /* does the camera see any of a sphere? */
    const f32 *m = v->view_proj;
    for (int side = 0; side < 5; side++) { /* left, right, bottom, top, behind */
        f32 p[4];
        for (int k = 0; k < 4; k++) p[k] = m[12 + k] + (side == 4 ? 0.f : (side & 1 ? -1.f : 1.f) * m[(side >> 1) * 4 + k]);
        if (p[0] * at[0] + p[1] * at[1] + p[2] * at[2] + p[3] < -r * sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2])) return 0;
    }
    return 1;
}
static void decal_light(const Decal *o, const OskFrameView *v, f32 li[3]) {
    const f32 *N = o->d.normal, *L = g_gl.fb.v[F_SUNDIR];
    f32 rel[3];
    for (int a = 0; a < 3; a++) rel[a] = o->d.pos[a] - v->cam_pos[a];
    gl_light_at(rel, N, li);
    const f32 sun = sat(N[0] * L[0] + N[1] * L[1] + N[2] * L[2]);
    for (int c = 0; c < 3; c++) {
        const f32 *m = v->ambient_matrix[c], am = v->env_valid ? m[0] * N[0] + m[1] * N[1] + m[2] * N[2] + m[3] : v->ambient_color[c];
        li[c] = o->d.color[c] * (am + g_gl.fb.v[F_SUN][c] * sun + li[c]);
    }
}
static void draw_shape(u32 i, const OskFrameView *v) {
    const Decal *o = &s_pool[i];
    if (!gl_tex_get(o->d.texture) || !shape_ready(i)) return;
    const f32 left = o->d.life - o->age;
    f32 at[3], mul[4];
    for (int a = 0; a < 3; a++) at[a] = o->d.pos[a] - v->cam_pos[a];
    decal_light(o, v, mul);
    mul[3] = o->d.color[3] * (o->d.life > 0.f && left < 1.f ? left : 1.f);
    gl_fx_shape(s_shape[i].vb, s_shape[i].ib, o->d.indices, at, mul, o->d.texture, BL_ALPHA);
    if (gl_tex_get(o->d.glow)) {
        const f32 one[4] = {1.f, 1.f, 1.f, mul[3]};
        gl_fx_shape(s_shape[i].vb, s_shape[i].ib, o->d.indices, at, one, o->d.glow, BL_ADD_A);
    }
    g_gl.ex.decal_draws++;
}

static void decal_quads(const Decal *o, const OskFrameView *v, const u8 col[4], V20 *x) {
    static const f32 zero[2];
    const f32 qx = o->d.quarter ? .5f * (f32)((o->d.quarter - 1u) & 1u) : zero[0], qy = o->d.quarter ? .5f * (f32)((o->d.quarter - 1u) >> 1) : zero[1];
    const f32 part = o->d.quarter ? .25f : .5f;
    for (u32 q = 0; q < 4; q++)
        for (u32 c = 0; c < 4; c++, x++) {
            const u32 k = (q & 1u) + (c & 1u) + ((q >> 1) + (c >> 1)) * 3u;
            for (int a = 0; a < 3; a++) x->p[a] = o->at[k][a] - v->cam_pos[a];
            x->uv[0] = qx + part * (f32)(k % 3u), x->uv[1] = qy + part * (f32)(2u - k / 3u);
            memcpy(x->c, col, 4);
            if (o->d.bare >> k & 1u) x->c[3] = 0; /* no surface there */
        }
}
void gl_fx_decals(const OskFrameView *v) {
    static f32 last = -1.f;
    static const f32 one[4] = {1.f, 1.f, 1.f, 1.f};
    f32 dt = last < 0.f ? 0.f : v->time_seconds - last;
    if (dt < 0.f || dt > 1.f) dt = 0.f;
    last = v->time_seconds;
    u8 order[OSK_GFX_MAX_DECALS], done[OSK_GFX_MAX_DECALS] = {0};
    u32 n = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        Decal *o = &s_pool[i];
        if (!o->seq) continue;
        o->age += dt;
        if (o->d.life > 0.f && o->age >= o->d.life) { memset(o, 0, sizeof *o); continue; }
        f32 d2 = 0.f;
        for (int a = 0; a < 3; a++) d2 += (o->d.pos[a] - v->cam_pos[a]) * (o->d.pos[a] - v->cam_pos[a]);
        if (d2 >= DECAL_RANGE * DECAL_RANGE || v->local_map || v->world_map || !in_view(v, o->d.pos, o->d.size[0] + o->d.size[1] + 64.f)) continue;
        if (o->d.vert) draw_shape(i, v);
        else order[n++] = (u8)i;
    }
    if (!n) return;
    if (!s_splat) {
        static u32 t[32 * 32];
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                const f32 a = (x + .5f) / 16.f - 1.f, b = (y + .5f) / 16.f - 1.f;
                t[y * 32 + x] = 0xFFFFFFu | (u32)u8n((1.f - a * a - b * b) * 2.5f) << 24;
            }
        s_splat = gl_tex_make(t, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    }
    for (u32 lead = 0; lead < n; lead++) { /* one draw for all with the same picture */
        if (done[lead]) continue;
        const OskGfxDecal *g = &s_pool[order[lead]].d;
        for (int glow = 0; glow < (gl_tex_get(g->glow) ? 2 : 1); glow++) {
            u32 out = 0;
            for (u32 k = lead; k < n; k++) {
                const Decal *o = &s_pool[order[k]];
                if ((done[k] && !glow) || o->d.texture != g->texture || o->d.glow != g->glow) continue;
                done[k] = 1;
                const f32 left = o->d.life - o->age, fade = o->d.life > 0.f && left < 1.f ? left : 1.f;
                u8 col[4] = {255, 255, 255, u8n(o->d.color[3] * fade)};
                if (!glow) {
                    f32 li[3];
                    decal_light(o, v, li);
                    for (int c = 0; c < 3; c++) col[c] = u8n(li[c]);
                }
                decal_quads(o, v, col, &s_v[out * 16u]);
                out++;
            }
            if (!out) continue;
            gl_fx_quads(s_v, out * 4u, one, glow ? g->glow : gl_tex_get(g->texture) ? g->texture : s_splat, 1, glow ? BL_ADD_A : BL_ALPHA);
            g_gl.ex.decal_draws++;
        }
    }
}
void osk_gfx_decal_update(f32 dt) { (void)dt; } /* gl_fx_decals does it */

/* ---- blood on the screen: over the world, under the fades (gfx_post.c) ---- */
static OskScreenBlood s_blood;
void osk_gfx_blood(const OskScreenBlood *b) {
    if (b && b->n) s_blood = *b;
    else s_blood.n = 0;
}
/* How far what there is to see of each of the picture's four drops goes from its middle, 1 = the edge of its quarter, along k_side:
 * outside they change nothing, and 25 whole squares are a lot of pixels (vita/gfx_post.c). */
static const f32 k_side[8][2] = {{1, 0}, {.70711f, .70711f}, {0, 1}, {-.70711f, .70711f}, {-1, 0}, {-.70711f, -.70711f}, {0, -1}, {.70711f, -.70711f}};
static const f32 k_drop[4][8] = {{.94f, .94f, .94f, .95f, .94f, .94f, .94f, .95f},
                                 {.89f, .95f, 1.f, 1.02f, 1.f, .95f, .87f, .84f},
                                 {.84f, .76f, .84f, .89f, .86f, .81f, .84f, .91f},
                                 {.75f, .68f, .73f, .80f, .75f, .72f, .76f, .80f}};
void gl_fx_blood(void) {
    const OskScreenBlood *b = &s_blood;
    const u32 n = b->n < OSK_SCREEN_DROPS ? b->n : OSK_SCREEN_DROPS;
    static GLuint vb, ib;
    if (!n || !gl_tex_get(b->thick) || !gl_tex_get(b->glow)) return;
    V20 v[OSK_SCREEN_DROPS * 8];
    if (!vb) {
        u16 ix[OSK_SCREEN_DROPS * 18];
        for (u32 i = 0; i < OSK_SCREEN_DROPS * 18; i++) ix[i] = (u16)(i / 18 * 8 + (i % 3 ? i % 18 / 3 + i % 3 : 0));
        glGenBuffers(1, &vb), glGenBuffers(1, &ib);
        gl_ibo(ib);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof ix, ix, GL_STATIC_DRAW);
    }
    for (u32 i = 0; i < n * 8; i++) { /* the corner between two sides; (the program turns the pictures upside down) */
        const u32 j = i / 8, c = i & 7u, e = (c + 1u) & 7u;
        const f32 h = b->d[j].half * 2.f, w = h * (f32)UI_H / (f32)UI_W, *far = k_drop[(b->d[j].v > .25f ? 2u : 0u) + (b->d[j].u > .25f ? 1u : 0u)];
        const f32 *s = k_side[c], *t = k_side[e], d = 1.f / (s[0] * t[1] - s[1] * t[0]);
        const f32 x = (far[c] * t[1] - far[e] * s[1]) * d, y = (far[e] * s[0] - far[c] * t[0]) * d;
        v[i] = (V20){{b->d[j].x - w * x, b->d[j].y + h * y, 0.f}, {b->d[j].u + .25f + .25f * x, b->d[j].v + .25f + .25f * y}, {255, 255, 255, u8n(b->d[j].a)}};
    }
    GlProg *p = gl_prog(K_BLOOD);
    gl_use(p);
    glUniform4f(p->uOff, b->light[0], b->light[1], 0.f, 0.f);
    gl_bind_tex(0, b->thick, g_gl.white_h, 0);
    gl_bind_tex(1, b->glow, g_gl.white_h, 0);
    gl_blend(BL_MUL);
    gl_depth(0, 0);
    gl_cull(0);
    gl_poly_offset(0);
    gl_attribs(p->attribs);
    gl_vbo(vb);
    gl_ibo(ib);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * 8 * sizeof *v), v, GL_STREAM_DRAW);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, sizeof *v, (void *)0);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof *v, (void *)12);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, (void *)20);
    glDrawElements(GL_TRIANGLES, (GLsizei)n * 18, GL_UNSIGNED_SHORT, (void *)0);
    gl_count_draw(n * 6);
}
