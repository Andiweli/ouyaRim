/* Weather the renderer animates by itself: Skyrim's grass wind and visual rain / falling snow.
 *
 * Grass wind: the frame row OSK_F_GRASS_WIND (shader_abi.h) feeds grass_v's sway, offset = sin(((x + y) / 128 + phase)
 * 2 pi) * amplitude * vertex alpha^2 along the wind. The phase advances with the wind speed; the amplitude grows with it.
 *
 * Precipitation: one static batch of PRECIP_N quads in GPU memory, each with a random seed. precip_v places them in a
 * box around the camera that wraps (world-stable: the field moves by the weather's fall + drift, not with the camera)
 * and shapes them as streaks along the fall direction (rain) or camera-facing flakes (snow); precip_f draws the shape
 * without a texture. One draw per frame, alpha blended after the translucent pass, depth tested (walls, roofs and the
 * ground hide it), index count scaled with the intensity: a drizzle costs a fraction of a storm. Nothing indoors, on
 * the maps, under cover (OskGfxWeather.cover from the producer's upward ray) or without precipitation.
 * C6: with the SPGD's texture resident (OskGfxWeather.spgd_texture: FXSnowSoftSub, IceShards01, FXPineDroppingsSM)
 * precip_tex_v / precip_tex_f draw each flake as one cell of its sub-texture grid, turning, instead of the plain dot.
 * Rain keeps the plain streak: FXRaindrops' streaks are one texel wide in 8-texel cells, so Skyrim's quads (SPGD size
 * 0.35 x 2.0) cost about 14 times the fill of the streak they show. */
#include <math.h>
#include <string.h>

#include "gfx_internal.h"
#include "shaders/embed_shaders.h"
#include "shaders/shader_abi.h"

#define PRECIP_N 960u      /* the batch; rain draws at most PRECIP_RAIN_N of it */
#define PRECIP_RAIN_N 480u
#define SNOW_AHEAD 0.35f    /* C6: the flakes' box is centred this many boxes ahead of the eye (none wasted behind it) */
#define RAIN_BOX 1100.0f
#define SNOW_BOX 740.0f /* C6: Skyrim's SPGD box (SnowParticlesMed 740); at 1400 the 480 flakes were a seventh as dense
                         * near the camera as Skyrim's (Riverwood, SkyrimOvercastSnow: a few flakes where it shows ~100) */
#define RAIN_SPEED 1500.0f  /* units / s */
#define SNOW_SPEED 110.0f
#define RAIN_STREAK 72.0f
#define RAIN_WIDTH 0.9f
#define SNOW_SIZE 3.2f
/* C6, a flake from the SPGD texture (FXSnowSoftSub, IceShards01, FXPineDroppingsSM): the cell's flake covers about half
 * of it and its alpha peaks at 0.53 (FXSnowSoftSub), so the quad is larger than the plain dot and the opacity above 1. */
#define SNOW_TEX_SIZE 1.25f
#define SNOW_TEX_ALPHA 2.0f
/* The constants above are the look of the shipped overcast records (SPGD RainParticles: gravity 675, size 0.35 x 2,
 * box 1300, density 1; SnowParticlesMed: gravity 100, size 1, box 740, density 3). Any other SPGD scales them by its
 * ratio to those: BlackreachSnow (gravity 0.1, size 0.4, density 14) floats, SovngardeStardust (11, 0.32, 90) drifts,
 * SnowParticlesLite (Skuldafn, density 1) is sparse. Denser than overcast stays at the cap (rain PRECIP_RAIN_N, flakes PRECIP_N). */
#define REF_RAIN_GRAVITY 675.0f
#define REF_RAIN_SIZE_X 0.35f
#define REF_RAIN_SIZE_Y 2.0f
#define REF_RAIN_BOX 1300.0f
#define REF_RAIN_DENSITY 1.0f
#define REF_SNOW_GRAVITY 100.0f
#define REF_SNOW_SIZE 1.0f
#define REF_SNOW_BOX 740.0f
#define REF_SNOW_DENSITY 3.0f
#define GRASS_SWAY 9.0f     /* amplitude at full wind, world units (blades are ~40-60 tall) */

typedef struct PrecipVert { /* OSK_VF_STATIC, 20 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
} PrecipVert;

static OskGfxWeather s_w = {{0.7071f, 0.7071f}, 0.25f, 0.f, 0.f, 0.f, 0.f, -1, 0.f, {0.f, 0.f}, 0.f, 0.f, 0, {0.f, 0.f}, {0.f, 0.f}};
static GfxMem s_mem;
static int s_prog = -2;   /* -2 = not tried, -1 = unavailable */
static int s_prog_tex = -1; /* C6: precip_tex_v / precip_tex_f, -1 = unavailable (the plain shapes stay) */
static const u16 *s_ib;
static GfxSubDraw s_sub;
static f32 s_disp[3], s_last_t = -1.0f, s_phase, s_phase_t = -1.0f;

void osk_gfx_set_weather(const OskGfxWeather *w) {
    if (!w) return;
    s_w = *w;
    const f32 l = sqrtf(s_w.wind_dir[0] * s_w.wind_dir[0] + s_w.wind_dir[1] * s_w.wind_dir[1]);
    if (l > 1e-4f) s_w.wind_dir[0] /= l, s_w.wind_dir[1] /= l;
    else s_w.wind_dir[0] = 1.0f, s_w.wind_dir[1] = 0.0f;
}

static f32 clamp01(f32 v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }

void gfx_weather_grass_wind(f32 out[4], f32 t) {
    const f32 sp = clamp01(s_w.wind_speed);
    /* phase in cycles, integrated so a change of wind speed does not jump the blades */
    f32 dt = s_phase_t < 0.f ? 0.f : t - s_phase_t;
    if (dt < 0.f || dt > 0.25f) dt = 0.f;
    s_phase_t = t;
    s_phase = fmodf(s_phase + dt * (0.35f + 0.9f * sp), 1.0f);
    out[0] = s_w.wind_dir[0];
    out[1] = s_w.wind_dir[1];
    out[2] = GRASS_SWAY * (0.15f + 0.85f * sp);
    out[3] = s_phase;
}

static u32 rnd(u32 *s) {
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}

static int precip_init(void) {
    if (s_prog != -2) return s_prog >= 0;
    s_prog = -1;
    if (!osk_shader_blob("precip_v", NULL) || !osk_shader_blob("precip_f", NULL)) return 0;
    const u32 vbytes = PRECIP_N * 4u * (u32)sizeof(PrecipVert), ibytes = PRECIP_N * 6u * 2u;
    if (gfx_mem_alloc(vbytes + ibytes, 16, GFX_POOL_CDRAM, &s_mem) < 0) return 0;
    PrecipVert *v = (PrecipVert *)s_mem.ptr;
    u16 *ib = (u16 *)((u8 *)s_mem.ptr + vbytes);
    u32 seed = 0x5EEDu;
    for (u32 i = 0; i < PRECIP_N; i++) {
        s16 p[3];
        for (int a = 0; a < 3; a++) p[a] = (s16)(rnd(&seed) % 32768u);
        const u8 alpha = (u8)(140u + rnd(&seed) % 116u);
        for (u32 c = 0; c < 4; c++) {
            PrecipVert *o = &v[i * 4u + c];
            memset(o, 0, sizeof *o);
            o->pos[0] = p[0], o->pos[1] = p[1], o->pos[2] = p[2];
            o->uv[0] = (c & 1u) ? 0x3C00 : 0; /* f16 1.0 */
            o->uv[1] = (c & 2u) ? 0x3C00 : 0;
            o->col[0] = o->col[1] = o->col[2] = 255;
            o->col[3] = alpha;
        }
        const u16 b = (u16)(i * 4u);
        u16 *q = ib + i * 6u;
        q[0] = b, q[1] = (u16)(b + 1), q[2] = (u16)(b + 2), q[3] = (u16)(b + 2), q[4] = (u16)(b + 1), q[5] = (u16)(b + 3);
    }
    s_ib = ib;
    s_prog = gfx_program_get("precip_v", "precip_f", GFX_VL_STATIC, GFX_BLEND_ALPHA);
    if (osk_shader_blob("precip_tex_v", NULL) && osk_shader_blob("precip_tex_f", NULL))
        s_prog_tex = gfx_program_get("precip_tex_v", "precip_tex_f", GFX_VL_STATIC, GFX_BLEND_ALPHA);
    if (s_prog < 0) {
        gfx_mem_free_deferred(&s_mem);
        memset(&s_mem, 0, sizeof s_mem);
        GFX_LOGE("weather: precip_v/precip_f unavailable, no rain or snow");
        return 0;
    }
    GFX_LOGI("weather: precipitation batch %u quads", PRECIP_N);
    return 1;
}

static f32 wrap(f32 v, f32 b) {
    v = fmodf(v, b);
    return v < 0.f ? v + b : v;
}

u32 gfx_weather_precip_draw(const OskFrameView *v, const GfxSubDraw **out) {
    *out = &s_sub;
    const f32 t = v->time_seconds;
    f32 dt = s_last_t < 0.f ? 0.f : t - s_last_t;
    if (dt < 0.f || dt > 0.25f) dt = 0.f;
    s_last_t = t;
    const int spgd = s_w.spgd_type >= 0 && s_w.precip > 0.f;
    const int snow = spgd ? s_w.spgd_type != 0 : s_w.snow > s_w.rain;
    const f32 amount = clamp01(spgd ? s_w.precip : snow ? s_w.snow : s_w.rain) * (1.0f - clamp01(s_w.cover));
    if (v->interior || v->local_map || v->world_map || amount < 0.02f) return 0;
    if (!precip_init()) return 0;
    /* this SPGD relative to the overcast record the constants were drawn for (1 without an SPGD) */
    f32 k_grav = 1.0f, k_sx = 1.0f, k_sy = 1.0f, k_box = 1.0f, k_dens = 1.0f;
    if (spgd) {
        const f32 rg = snow ? REF_SNOW_GRAVITY : REF_RAIN_GRAVITY, rx = snow ? REF_SNOW_SIZE : REF_RAIN_SIZE_X;
        const f32 ry = snow ? REF_SNOW_SIZE : REF_RAIN_SIZE_Y, rb = snow ? REF_SNOW_BOX : REF_RAIN_BOX;
        const f32 rd = snow ? REF_SNOW_DENSITY : REF_RAIN_DENSITY;
        k_grav = s_w.spgd_gravity / rg;
        if (s_w.spgd_size[0] > 0.f) k_sx = s_w.spgd_size[0] / rx;
        if (s_w.spgd_size[1] > 0.f) k_sy = s_w.spgd_size[1] / ry;
        if (s_w.spgd_box > 0.f) k_box = s_w.spgd_box / rb;
        if (s_w.spgd_density > 0.f) k_dens = s_w.spgd_density / rd;
        if (k_box < 0.5f) k_box = 0.5f;
        if (k_box > 2.0f) k_box = 2.0f;
        if (k_dens > 1.0f) k_dens = 1.0f;
    }
    const f32 box = (snow ? SNOW_BOX : RAIN_BOX) * k_box;
    const f32 sp = clamp01(s_w.wind_speed);
    /* fall direction: down (up for a negative gravity), leaning with the wind (rain a little, snow a lot) */
    const f32 lean = snow ? 0.9f * sp : 0.25f * sp;
    f32 fd[3] = {s_w.wind_dir[0] * lean, s_w.wind_dir[1] * lean, k_grav < 0.f ? 1.0f : -1.0f};
    const f32 fl = sqrtf(fd[0] * fd[0] + fd[1] * fd[1] + 1.0f);
    for (int a = 0; a < 3; a++) fd[a] /= fl;
    const f32 kg = fabsf(k_grav);
    /* snow drifts with the wind even when it hardly falls (Blackreach's spores): the wind part is not scaled down */
    const f32 speed = snow ? SNOW_SPEED * (kg + 0.6f * sp) : RAIN_SPEED * kg;
    for (int a = 0; a < 3; a++) s_disp[a] = wrap(s_disp[a] + fd[a] * speed * dt, box);
    OskShMaterial *mb = (OskShMaterial *)gfx_frame_alloc(sizeof(OskShMaterial), 16);
    if (!mb) return 0;
    memset(mb, 0, sizeof *mb);
    for (int a = 0; a < 3; a++) {
        mb->v[OSK_M_EXTRA0][a] = s_disp[a];
        mb->v[OSK_M_EXTRA1][a] = fd[a];
    }
    mb->v[OSK_M_EXTRA0][3] = box;
    if (snow) /* box centre ahead of the eye (view row 2 is backwards) */
        for (int a = 0; a < 3; a++) mb->v[OSK_M_POS_BIAS][a] = -v->view[8 + a] * SNOW_AHEAD * box;
    mb->v[OSK_M_EXTRA1][3] = snow ? 0.0f : RAIN_STREAK * k_sy;
    mb->v[OSK_M_PARAMS][0] = snow ? SNOW_SIZE * k_sx : RAIN_WIDTH * k_sx;
    mb->v[OSK_M_PARAMS][1] = fmodf(t, 1000.0f);
    mb->v[OSK_M_PARAMS][2] = snow ? 1.0f : 0.0f;
    /* lit by the weather's effect lighting (WTHR NAM0, what Skyrim lights effects, particles and precipitation with;
     * pre-grade, like the scene). C6: it was ambient + 0.45 sun, about the same under the overcast weathers (snow 0.53
     * either way) but black in Blackreach (no sun, ambient 0.04), whose spores Skyrim shows in its teal (13,133,142). */
    for (int c = 0; c < 3; c++) {
        const f32 light = v->env_valid ? v->effect_light[c] : v->ambient_color[c] + 0.45f * v->sun_color[c];
        mb->v[OSK_M_EMIT][c] = snow ? 0.95f * light : (0.55f + 0.05f * (f32)c) * light;
    }
    mb->v[OSK_M_EMIT][3] = snow ? 0.85f : 0.30f + 0.25f * amount;
    const int tex = spgd && snow && s_w.spgd_texture && s_prog_tex >= 0;
    if (tex) { /* the SPGD's sub-texture grid and flake spin; the flake fills about half its cell, at most 0.53 alpha */
        mb->v[OSK_M_PARAMS][0] *= SNOW_TEX_SIZE;
        mb->v[OSK_M_EMIT][3] = SNOW_TEX_ALPHA;
        const f32 kd = 3.14159265f / 180.0f;
        mb->v[OSK_M_UV][0] = s_w.spgd_subtex[0] >= 1.0f ? s_w.spgd_subtex[0] : 1.0f;
        mb->v[OSK_M_UV][1] = s_w.spgd_subtex[1] >= 1.0f ? s_w.spgd_subtex[1] : 1.0f;
        mb->v[OSK_M_UV][2] = s_w.spgd_rotation[0] * kd;
        mb->v[OSK_M_UV][3] = s_w.spgd_rotation[1] * kd;
    }
    memset(&s_sub, 0, sizeof s_sub);
    s_sub.diffuse = tex ? s_w.spgd_texture : 0;
    s_sub.clamp = tex ? (OSK_CLAMP_S | OSK_CLAMP_T) : 0;
    s_sub.vb = s_mem.ptr;
    s_sub.ib = s_ib;
    const u32 cap = snow ? PRECIP_N : PRECIP_RAIN_N;
    u32 quads = (u32)(cap * (0.25f + 0.75f * amount) * k_dens);
    if (quads > cap) quads = cap;
    s_sub.index_count = quads * 6u;
    s_sub.vertex_count = quads * 4u;
    s_sub.program = (s16)(tex ? s_prog_tex : s_prog);
    s_sub.program_pl = s_sub.program_pal = -1;
    s_sub.state = GFX_ST_NO_ZWRITE | GFX_ST_TWO_SIDED;
    s_sub.mat_ub = mb;
    s_sub.mat_slot = GFX_MAT_SLOT_NONE;
    s_sub.sphere[3] = -1.0f;
    return 1;
}
