/* Rain, falling snow and dynamic decals (blood, scorch marks): ports of vita/gfx_weather.c and vita/gfx_decal.c. The quads are
 * built here, relative to the camera, and go through the particle program: one draw for the weather, one for the decals. */
#include "gles.h"
#include <stdlib.h>

#define FLAKES 960u
#define DROPS 900u
#define SNOW_AHEAD 0.35f
#define DECAL_RANGE 4096.f

void gl_fx_quads(const void *verts, u32 quads, const f32 mul[4], OskGpuTexture t, int decal);

typedef struct V20 { f32 p[3], uv[2]; u8 c[4]; } V20; /* as PVert in gles_draw.c */
static V20 s_v[FLAKES * 4];
static OskGfxWeather s_w = {.wind_dir = {1.f, 0.f}, .spgd_type = -1};
static OskGpuTexture s_dot, s_streak, s_splat;
static f32 s_disp[3], s_last = -1.f;

static f32 sat(f32 v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }
static u8 u8n(f32 v) { return (u8)(sat(v) * 255.f + .5f); }
static f32 fract(f32 v) { return v - floorf(v); }

static void shapes(void) {
    static u32 t[3][32 * 32];
    if (s_dot) return;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            const f32 u = (x + .5f) / 16.f - 1.f, v = (y + .5f) / 16.f - 1.f;
            const f32 a[3] = {sat(1.f - u * u - v * v), sat(1.f - v * v * .9f), sat((1.f - u * u - v * v) * 2.5f)};
            for (int i = 0; i < 3; i++) t[i][y * 32 + x] = 0xFFFFFFu | (u32)u8n(a[i]) << 24;
        }
    s_dot = gl_tex_make(t[0], 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    s_streak = gl_tex_make(t[1], 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    s_splat = gl_tex_make(t[2], 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, 1);
}

void gl_fx_weather(const OskGfxWeather *w) {
    s_w = *w;
    const f32 l = sqrtf(s_w.wind_dir[0] * s_w.wind_dir[0] + s_w.wind_dir[1] * s_w.wind_dir[1]);
    if (l > 1e-4f) s_w.wind_dir[0] /= l, s_w.wind_dir[1] /= l;
    else s_w.wind_dir[0] = 1.f, s_w.wind_dir[1] = 0.f;
}

static f32 wrap(f32 v, f32 b) {
    v = fmodf(v, b);
    return v < 0.f ? v + b : v;
}

/* Constants and formulas: vita/gfx_weather.c, shaders/inc_precip_vert.cg */
void gl_fx_precip(const OskFrameView *v) {
    const f32 t = v->time_seconds;
    f32 dt = s_last < 0.f ? 0.f : t - s_last;
    if (dt < 0.f || dt > .25f) dt = 0.f;
    s_last = t;
    const int spgd = s_w.spgd_type >= 0 && s_w.precip > 0.f, snow = spgd ? s_w.spgd_type != 0 : s_w.snow > s_w.rain;
    const f32 amount = sat(spgd ? s_w.precip : snow ? s_w.snow : s_w.rain) * (1.f - sat(s_w.cover));
    if (v->interior || v->local_map || v->world_map || amount < .02f) return;
    f32 grav = 1.f, sx = 1.f, sy = 1.f, kbox = 1.f, dens = 1.f;
    if (spgd) {
        grav = s_w.spgd_gravity / (snow ? 100.f : 675.f);
        if (s_w.spgd_size[0] > 0.f) sx = s_w.spgd_size[0] / (snow ? 1.f : .35f);
        if (s_w.spgd_size[1] > 0.f) sy = s_w.spgd_size[1] / (snow ? 1.f : 2.f);
        if (s_w.spgd_box > 0.f) kbox = s_w.spgd_box / (snow ? 740.f : 1300.f);
        if (s_w.spgd_density > 0.f) dens = s_w.spgd_density / (snow ? 3.f : 1.f);
        kbox = kbox < .5f ? .5f : kbox > 2.f ? 2.f : kbox;
        if (dens > 1.f) dens = 1.f;
    }
    const f32 box = (snow ? 740.f : 800.f) * kbox, sp = sat(s_w.wind_speed), lean = (snow ? .9f : .25f) * sp;
    f32 fd[3] = {s_w.wind_dir[0] * lean, s_w.wind_dir[1] * lean, grav < 0.f ? 1.f : -1.f};
    const f32 fl = 1.f / sqrtf(fd[0] * fd[0] + fd[1] * fd[1] + 1.f), kg = fabsf(grav);
    const f32 speed = snow ? 110.f * (kg + .6f * sp) : 1500.f * kg;
    for (int a = 0; a < 3; a++) fd[a] *= fl, s_disp[a] = wrap(s_disp[a] + fd[a] * speed * dt, box);
    const int tex = spgd && snow && gl_tex_get(s_w.spgd_texture) != NULL;
    const f32 width = snow ? 3.2f * sx * (tex ? 1.25f : 1.f) : .9f * sx, len = 72.f * sy;
    f32 mul[4];
    for (int c = 0; c < 3; c++) {
        const f32 light = v->env_valid ? v->effect_light[c] : v->ambient_color[c] + .45f * v->sun_color[c];
        mul[c] = (snow ? 1.9f : 1.0f + .06f * (f32)c) * light;
        if (mul[c] > 1.f) mul[c] = 1.f;
    }
    mul[3] = tex ? 2.f : snow ? .85f : .4f + .25f * amount;
    const f32 cols = s_w.spgd_subtex[0] >= 1.f ? s_w.spgd_subtex[0] : 1.f, rows = s_w.spgd_subtex[1] >= 1.f ? s_w.spgd_subtex[1] : 1.f;
    const f32 spin = s_w.spgd_rotation[0] * .017453293f, turn = s_w.spgd_rotation[1] * .017453293f, tm = fmodf(t, 1000.f);
    const f32 *R = v->view, *U = v->view + 4, *B = v->view + 8; /* row 2 looks backwards */
    f32 ahead[3], at[3];
    for (int a = 0; a < 3; a++) {
        ahead[a] = snow ? -B[a] * SNOW_AHEAD * box : 0.f;
        at[a] = fract((s_disp[a] - wrap(v->cam_pos[a], box) - ahead[a]) / box);
    }
    const u32 cap = snow ? FLAKES : DROPS;
    u32 n = (u32)(cap * (.25f + .75f * amount) * dens), out = 0, seed = 0x5EEDu;
    if (n > cap) n = cap;
    for (u32 i = 0; i < n; i++) {
        f32 s[3], bx[3], rel[3], l2 = 0.f, d2 = 0.f, front = 0.f;
        for (int a = 0; a < 3; a++) {
            seed = seed * 1664525u + 1013904223u;
            s[a] = (f32)(seed >> 8 & 32767u) / 32767.f;
            bx[a] = (fract(s[a] + at[a]) - .5f) * box;
            rel[a] = bx[a] + ahead[a];
            l2 += bx[a] * bx[a];
        }
        seed = seed * 1664525u + 1013904223u;
        const f32 vis = (140.f + (f32)((seed >> 8) % 116u)) / 255.f;
        if (snow) {
            const f32 ph = tm * 1.7f + s[2] * 37.f;
            rel[0] += sinf(ph) * 6.f, rel[1] += cosf(ph * .8f) * 6.f;
        }
        for (int a = 0; a < 3; a++) d2 += rel[a] * rel[a], front -= rel[a] * B[a];
        if (front < -len) continue;
        const f32 fade = sat(2.2f - sqrtf(l2) * 4.f / box) * sat(sqrtf(d2) / (snow ? 40.f : 120.f) - .4f);
        if (fade <= .01f) continue;
        f32 e[2][3], uv[4] = {0.f, 0.f, 1.f, 1.f};
        if (snow) {
            const f32 ang = tex ? (fract(s[0] * 13.7f + s[2] * 5.3f) - .5f) * turn + tm * spin * (fract(s[1] * 7.1f) > .5f ? 1.f : -1.f) : 0.f;
            const f32 ca = cosf(ang) * width, sa = sinf(ang) * width;
            for (int a = 0; a < 3; a++) e[0][a] = R[a] * ca + U[a] * sa, e[1][a] = U[a] * ca - R[a] * sa;
            for (int a = 0; a < 3; a++) rel[a] -= .5f * (e[0][a] + e[1][a]);
            if (tex) {
                const f32 cx = floorf(fract(s[0] * 31.3f + s[1] * 7.9f) * cols), cy = floorf(fract(s[1] * 17.1f + s[2] * 3.7f) * rows);
                uv[0] = cx / cols, uv[2] = (cx + 1.f) / cols, uv[1] = (cy + 1.f) / rows, uv[3] = cy / rows;
            }
        } else {
            f32 q[3] = {fd[1] * rel[2] - fd[2] * rel[1], fd[2] * rel[0] - fd[0] * rel[2], fd[0] * rel[1] - fd[1] * rel[0]};
            const f32 ql = 1.f / sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + 1e-6f);
            const f32 px = sqrtf(d2) * 1.5f / 750.f, wd = width < px ? px : width > px * 2.f ? px * 2.f : width; /* 1.5 to 3 pixels: no gaps in it, no posts */
            for (int a = 0; a < 3; a++) e[0][a] = q[a] * ql * wd, e[1][a] = fd[a] * len, rel[a] -= .5f * e[0][a];
        }
        const u8 al = u8n(vis * fade);
        for (u32 c = 0; c < 4; c++) {
            V20 *o = &s_v[out * 4 + c];
            for (int a = 0; a < 3; a++) o->p[a] = rel[a] + (c & 1 ? e[0][a] : 0.f) + (c & 2 ? e[1][a] : 0.f);
            o->uv[0] = uv[c & 1 ? 2 : 0], o->uv[1] = uv[c & 2 ? 3 : 1];
            o->c[0] = o->c[1] = o->c[2] = 255, o->c[3] = al;
        }
        out++;
    }
#ifdef OSK_PROF
    static u32 lf;
    if (++lf % 200 == 0) OSK_LOGI("precip snow %d amount %.2f cover %.2f of %u drawn %u, colour %.2f %.2f %.2f a %.2f, width %.2f len %.1f box %.0f tex %d speed %.0f", snow, amount, s_w.cover, n, out, mul[0], mul[1], mul[2], mul[3], width, len, box, tex, speed);
#endif
    if (!out) return;
    shapes();
    gl_fx_quads(s_v, out, mul, tex ? s_w.spgd_texture : snow ? s_dot : s_streak, 0);
    g_gl.ex.precip_draws = 1;
}

/* ---- decals (the engine gives them no texture: soft round marks) ---- */
typedef struct Decal { OskGfxDecal d; f32 age; u32 seq; } Decal;
static Decal s_pool[OSK_GFX_MAX_DECALS];
static u32 s_seq;

u32 osk_gfx_decal_add(const OskGfxDecal *d) { /* the game thread, before the frame is handed over */
    if (!d || !(d->size > .01f)) return 0;
    const f32 nl = sqrtf(d->normal[0] * d->normal[0] + d->normal[1] * d->normal[1] + d->normal[2] * d->normal[2]);
    if (!(nl > 1e-3f)) return 0;
    u32 best = 0, oldest = ~0u;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        if (!s_pool[i].seq) { best = i; break; }
        if (s_pool[i].seq < oldest) oldest = s_pool[i].seq, best = i;
    }
    Decal *o = &s_pool[best];
    o->d = *d;
    for (int a = 0; a < 3; a++) o->d.normal[a] /= nl;
    o->age = 0.f, o->seq = ++s_seq;
    return best + 1u;
}
void osk_gfx_decal_clear(void) { memset(s_pool, 0, sizeof s_pool); }
u32 osk_gfx_decal_count(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) n += s_pool[i].seq != 0;
    return n;
}

void gl_fx_decals(const OskFrameView *v) {
    static f32 last = -1.f;
    f32 dt = last < 0.f ? 0.f : v->time_seconds - last;
    if (dt < 0.f || dt > 1.f) dt = 0.f;
    last = v->time_seconds;
    u32 out = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        Decal *o = &s_pool[i];
        if (!o->seq) continue;
        o->age += dt;
        if (o->d.life > 0.f && o->age >= o->d.life) { o->seq = 0; continue; }
        if (v->local_map || v->world_map) continue;
        f32 rel[3];
        const f32 *n = o->d.normal;
        for (int a = 0; a < 3; a++) rel[a] = o->d.pos[a] - v->cam_pos[a] + n[a] * .4f;
        if (rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2] > DECAL_RANGE * DECAL_RANGE) continue;
        const int flat = fabsf(n[2]) > .9f;
        const f32 ref[3] = {flat ? 1.f : 0.f, 0.f, flat ? 0.f : 1.f};
        f32 u[3] = {ref[1] * n[2] - ref[2] * n[1], ref[2] * n[0] - ref[0] * n[2], ref[0] * n[1] - ref[1] * n[0]};
        const f32 ul = 1.f / sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        for (int a = 0; a < 3; a++) u[a] *= ul;
        const f32 w[3] = {n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0]};
        const f32 ca = cosf(o->d.angle) * o->d.size, sa = sinf(o->d.angle) * o->d.size, left = o->d.life - o->age, q = o->d.life * .25f;
        const f32 fade = o->d.life > 0.f && left < q ? left / q : 1.f, *L = g_gl.fb.v[F_SUNDIR];
        const f32 sun = sat(n[0] * L[0] + n[1] * L[1] + n[2] * L[2]);
        u8 col[4];
        for (int c = 0; c < 3; c++) {
            const f32 *m = v->ambient_matrix[c];
            const f32 am = v->env_valid ? m[0] * n[0] + m[1] * n[1] + m[2] * n[2] + m[3] : v->ambient_color[c];
            col[c] = u8n(o->d.color[c] * (am + g_gl.fb.v[F_SUN][c] * sun));
        }
        col[3] = u8n(o->d.color[3] * fade);
        for (u32 c = 0; c < 4; c++) {
            const f32 su = c & 1 ? 1.f : -1.f, sv = c & 2 ? 1.f : -1.f;
            V20 *x = &s_v[out * 4 + c];
            for (int a = 0; a < 3; a++) x->p[a] = rel[a] + (u[a] * ca + w[a] * sa) * su + (w[a] * ca - u[a] * sa) * sv;
            x->uv[0] = c & 1, x->uv[1] = c >> 1;
            memcpy(x->c, col, 4);
        }
        out++;
    }
    if (!out) return;
    static const f32 one[4] = {1.f, 1.f, 1.f, 1.f};
    shapes();
    gl_fx_quads(s_v, out, one, s_splat, 1);
    g_gl.ex.decal_draws = 1;
}
