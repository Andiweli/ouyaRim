/* Weather the renderer animates by itself: Skyrim's grass wind and visual rain / falling snow.
 *
 * Grass wind: the frame row OSK_F_GRASS_WIND (shader_abi.h) feeds grass_v's sway, offset = sin(((x + y) / 128 + phase)
 * 2 pi) * amplitude * vertex alpha^2 along the wind. The phase advances with the wind speed; the amplitude grows with it.
 *
 * Precipitation: Skyrim's own rain and snow (TESV.exe 0x4b2b10 the particles, 0x4b38e0 a frame, 0xcc1b43 the shader's
 * constants, 0x58e930 the weathers' share). A SPGD record says how many layers of 1000 particles fall (density) in a box
 * that wraps around the camera, half of it ahead of the eye; the density's fraction, and a weather coming or going, thins the
 * last layer. The particles stand on a shaken 10 x 10 x 10 grid; the whole field falls with the record's velocity and drifts
 * with the wind. A drop is a streak along the way it flies in a fifteenth of a second, a flake turns and swings round its
 * place with the record's rotation. Neither is lit; their light is added to
 * the picture. Drawn after the translucent pass, depth tested. Nothing indoors, on the maps or below a roof (OskGfxWeather.roof:
 * ours, Skyrim's falls through them). */
#include <math.h>
#include <string.h>

#include "env/roof_map.h"
#include "gfx_internal.h"
#include "world/synth_mesh.h"
#include "shaders/embed_shaders.h"
#include "shaders/shader_abi.h"

#define PRECIP_SIDE 10u
#define PRECIP_N (PRECIP_SIDE * PRECIP_SIDE * PRECIP_SIDE)
#define PRECIP_LAYERS 10u    /* Skyrim has as many random shifts; its denser fields (Blackreach 14, Sovngarde 90) read past them */
#define PRECIP_WIND 500.0f   /* fPrecipWindMult: units / s of a full wind */
#define PRECIP_STREAK (1.0f / 15.0f)
#define PRECIP_RAD (3.14159265f / 180.0f)
#define GRASS_SWAY 9.0f     /* amplitude at full wind, world units (blades are ~40-60 tall) */

typedef struct PrecipVert { /* OSK_VF_STATIC, 20 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
} PrecipVert;

static OskGfxWeather s_w = {{0.7071f, 0.7071f}, 0.25f, 0.f, 0.f, -1, 0.f, {0.f, 0.f}, 0.f, 0.f, 0, {0.f, 0.f}, {0.f, 0.f}, 0.f, NULL};
static GfxMem s_mem;
static u16 s_place[PRECIP_N][3]; /* the drops' places in the box, 0..32767, as in the batch */
static int s_prog = -2;   /* -2 = not tried, -1 = unavailable */
static const u16 *s_ib;
static f32 s_made[7];     /* the record's values the batch was made for (size x 2, offset, rotation, subtex x 2; 1 = made) */
static f32 s_shift[PRECIP_LAYERS][3];
static GfxSubDraw s_sub[PRECIP_LAYERS];
static f32 s_spin;
static f32 s_disp[3], s_last_t = -1.0f, s_phase, s_phase_t = -1.0f;

void osk_gfx_set_weather(const OskGfxWeather *w) {
    if (!w) return;
    s_w = *w;
    const f32 l = sqrtf(s_w.wind_dir[0] * s_w.wind_dir[0] + s_w.wind_dir[1] * s_w.wind_dir[1]);
    if (l > 1e-4f) s_w.wind_dir[0] /= l, s_w.wind_dir[1] /= l;
    else s_w.wind_dir[0] = 1.0f, s_w.wind_dir[1] = 0.0f;
}

/* Half a drop's or flake's width. A streak of rain is half a pixel wide on a picture as narrow as ours, and most of them would
 * fall between two pixels: as many pixels wide as Skyrim's are at 1920. */
static f32 precip_width(void) {
    return s_w.spgd_type == 0 && GFX_W < 1920 ? s_w.spgd_size[0] * (1920.0f / (f32)GFX_W) : s_w.spgd_size[0];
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

static u32 s_seed = 0x5EEDu;
static f32 rnd01(void) {
    s_seed = s_seed * 1664525u + 1013904223u;
    return (f32)(s_seed >> 8) / 16777216.f;
}
static f32 wrap(f32 v, f32 b) {
    v = fmodf(v, b);
    return v < 0.f ? v + b : v;
}

/* The batch for this record (0x4b2b10): made anew when another record's particles start to fall. */
static int precip_make(void) {
    const f32 want[7] = {precip_width(), s_w.spgd_size[1], s_w.spgd_swing, s_w.spgd_rotation[1], s_w.spgd_subtex[0],
                         s_w.spgd_subtex[1], 1.f};
    if (s_mem.ptr && !memcmp(want, s_made, sizeof want)) return 1;
    if (s_prog == -2) s_prog = gfx_program_get("precip_v", "precip_f", GFX_VL_STATIC, GFX_BLEND_ADD_ALPHA);
    if (s_prog < 0) return 0;
    if (s_mem.ptr) gfx_mem_free_deferred(&s_mem);
    memset(&s_mem, 0, sizeof s_mem);
    const u32 vbytes = PRECIP_N * 4u * (u32)sizeof(PrecipVert), ibytes = PRECIP_N * 6u * 2u;
    if (gfx_mem_alloc(vbytes + ibytes, 16, GFX_POOL_CDRAM, &s_mem) < 0) return 0;
    PrecipVert *v = (PrecipVert *)s_mem.ptr;
    u16 *ib = (u16 *)((u8 *)s_mem.ptr + vbytes);
    const f32 sx = want[0], sy = want[1], r = sqrtf(sx * sx + sy * sy);
    const u32 nu = want[4] >= 1.f ? (u32)want[4] : 1u, nv = want[5] >= 1.f ? (u32)want[5] : 1u;
    static const f32 k_c[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}}; /* v runs down the streak */
    for (u32 i = 0; i < PRECIP_N; i++) {
        const u32 at[3] = {i / (PRECIP_SIDE * PRECIP_SIDE), i / PRECIP_SIDE % PRECIP_SIDE, i % PRECIP_SIDE};
        s16 p[3];
        for (int a = 0; a < 3; a++) p[a] = (s16)(wrap(((f32)at[a] + rnd01() - 0.5f) / (f32)(PRECIP_SIDE - 1u), 1.f) * 32767.f);
        for (int a = 0; a < 3; a++) s_place[i][a] = (u16)p[a];
        const f32 ang = (rnd01() - 0.5f) * want[3] * PRECIP_RAD, ca = cosf(ang), sa = sinf(ang), swing = rnd01();
        const u32 cu = (u32)(rnd01() * (f32)nu) % nu, cv = (u32)(rnd01() * (f32)nv) % nv;
        for (u32 c = 0; c < 4; c++) {
            PrecipVert *o = &v[i * 4u + c];
            const f32 x = k_c[c][0] * sx, y = k_c[c][1] * sy;
            memset(o, 0, sizeof *o);
            o->pos[0] = p[0], o->pos[1] = p[1], o->pos[2] = p[2];
            if (r > 0.f) {
                o->nrm[0] = (s8)lrintf((x * ca + y * sa) / r * 127.f);
                o->nrm[1] = (s8)lrintf((y * ca - x * sa) / r * 127.f);
            }
            o->uv[0] = osk_f32_to_f16((f32)(cu + (k_c[c][0] > 0.f)) / (f32)nu);
            o->uv[1] = osk_f32_to_f16((f32)(cv + (k_c[c][1] > 0.f)) / (f32)nv);
            o->col[0] = (u8)lrintf((swing * ca * 0.5f + 0.5f) * 255.f);
            o->col[1] = (u8)lrintf((-swing * sa * 0.5f + 0.5f) * 255.f);
        }
        const u16 b = (u16)(i * 4u);
        u16 *q = ib + i * 6u;
        q[0] = (u16)(b + 1), q[1] = b, q[2] = (u16)(b + 2), q[3] = (u16)(b + 2), q[4] = b, q[5] = (u16)(b + 3);
    }
    s_ib = ib;
    for (u32 l = 0; l < PRECIP_LAYERS; l++)
        for (int a = 0; a < 3; a++) s_shift[l][a] = rnd01();
    memcpy(s_made, want, sizeof want);
    return 1;
}

/* The indices of a layer's drops with nothing above them (the vertex shader's sum: place + shift, wrapped, from the box's corner
 * `from`). NULL = all of them, or no room. */
static const u16 *precip_open(const f32 shift[3], const f32 from[3], f32 box, u32 *count) {
    const OskRoofMap *m = s_w.roof;
    u16 *ib = m && m->roofs && box <= OSK_ROOF_CELL * (f32)(OSK_ROOF_N / 2u - 2u) ? (u16 *)gfx_frame_alloc(PRECIP_N * 6u * 2u, 16) : NULL;
    if (!ib) return NULL;
    const u32 sx = (u32)(shift[0] * 32768.f), sy = (u32)(shift[1] * 32768.f), sz = (u32)(shift[2] * 32768.f);
    const f32 unit = box * (1.f / 32768.f), sq = unit * (1.f / OSK_ROOF_CELL), x0 = from[0] * (1.f / OSK_ROOF_CELL), y0 = from[1] * (1.f / OSK_ROOF_CELL);
    const s32 bx = (s32)floorf(x0), by = (s32)floorf(y0);
    const f32 fx = x0 - (f32)bx, fy = y0 - (f32)by;
    u16 *q = ib;
    for (u32 i = 0; i < PRECIP_N; i++) {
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

u32 gfx_weather_precip_draw(const OskFrameView *v, const GfxSubDraw **out) {
    *out = s_sub;
    const f32 t = v->time_seconds;
    f32 dt = s_last_t < 0.f ? 0.f : t - s_last_t;
    if (dt < 0.f || dt > 0.25f) dt = 0.f;
    s_last_t = t;
    const f32 density = s_w.spgd_type >= 0 ? s_w.spgd_density * clamp01(s_w.precip) * (1.0f - clamp01(s_w.cover)) : 0.f;
    if (v->interior || v->local_map || v->world_map || density < 0.004f || !s_w.spgd_texture || s_w.spgd_box < 1.f) return 0;
    if (!precip_make()) return 0;
    const int rain = s_w.spgd_type == 0;
    const f32 box = s_w.spgd_box, wind = PRECIP_WIND * clamp01(s_w.wind_speed);
    const f32 vel[3] = {s_w.wind_dir[0] * wind, s_w.wind_dir[1] * wind, -s_w.spgd_gravity};
    s_spin = fmodf(s_spin + s_w.spgd_rotation[0] * PRECIP_RAD * dt, 6.28318531f);
    f32 ahead[3], base[3], from[3];
    for (int a = 0; a < 3; a++) {
        s_disp[a] = wrap(s_disp[a] + vel[a] * dt, box);
        ahead[a] = -v->view[8 + a] * 0.5f * box; /* half a box along the view (row 2 is backwards) */
        base[a] = wrap(s_disp[a] - v->cam_pos[a] - ahead[a], box) / box;
        from[a] = v->cam_pos[a] + ahead[a] - 0.5f * box;
    }
    u32 n = 0;
    for (; n < PRECIP_LAYERS && density > (f32)n; n++) {
        OskShMaterial *mb = (OskShMaterial *)gfx_frame_alloc(sizeof(OskShMaterial), 16);
        if (!mb) break;
        memset(mb, 0, sizeof *mb);
        for (int a = 0; a < 3; a++) {
            mb->v[OSK_M_EXTRA0][a] = wrap(base[a] + s_shift[n][a], 1.f);
            mb->v[OSK_M_EXTRA1][a] = rain ? vel[a] * PRECIP_STREAK : 0.f;
            mb->v[OSK_M_POS_BIAS][a] = ahead[a];
        }
        mb->v[OSK_M_EXTRA0][3] = box;
        mb->v[OSK_M_PARAMS][0] = sqrtf(precip_width() * precip_width() + s_w.spgd_size[1] * s_w.spgd_size[1]);
        mb->v[OSK_M_PARAMS][1] = rain ? 0.f : s_w.spgd_swing;
        mb->v[OSK_M_PARAMS][2] = clamp01(density - (f32)n);
        mb->v[OSK_M_UV][0] = rain ? 1.f : cosf(s_spin);
        mb->v[OSK_M_UV][1] = rain ? 0.f : sinf(s_spin);
        mb->v[OSK_M_UV][2] = rain ? 1.f : (f32)GFX_W / (f32)GFX_H;
        GfxSubDraw *d = &s_sub[n];
        memset(d, 0, sizeof *d);
        d->diffuse = s_w.spgd_texture;
        d->vb = s_mem.ptr;
        d->index_count = PRECIP_N * 6u;
        const u16 *open = precip_open(mb->v[OSK_M_EXTRA0], from, box, &d->index_count);
        d->ib = open ? open : s_ib;
        d->vertex_count = PRECIP_N * 4u;
        d->program = (s16)s_prog;
        d->program_pl = d->program_pal = -1;
        d->state = GFX_ST_NO_ZWRITE | GFX_ST_TWO_SIDED;
        d->mat_ub = mb;
        d->mat_slot = GFX_MAT_SLOT_NONE;
        d->sphere[3] = -1.0f;
    }
    return n;
}
