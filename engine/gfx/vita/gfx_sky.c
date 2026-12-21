/* Built-in sky dome (owner: E3). Skyrim colours its sky dome per vertex (BlendColor rows weighted by the
 * dome mesh's vertex colours, inc_sky_vert.cg). gfx builds an equivalent sphere once at init: vertex colour = weights
 * (r upper, g horizon, b lower) of the real dome's rows: horizon up to 2 degrees, lower at 18-19, upper from 60.
 * It is drawn by osk_gfx_submit at the start of OSK_PASS_SKY (after every opaque pass, so early depth
 * rejects the covered pixels), on the far plane (z = w), depth test LESS_EQUAL, no depth write.
 *
 * T-SKY cloud layers (osk/sky.h): with the OSKY payload set (osk_gfx_set_sky_cloud_mesh) the dome is drawn without
 * clouds (sky_v/sky_f) and every layer of osk_gfx_set_sky_clouds follows as its own alpha-blended draw on its
 * clouds.nif shape (skylayer_v/skylayer_f), in Skyrim's layer order. Without the payload the dome keeps the old
 * fallback: two layers projected on a plane inside the dome pass (skycloud_v/f), which shows the dome textures'
 * v seam as a wedge rising from the horizon (T-GLITCH "smoke column").
 *
 * Night sky (osk_gfx_set_sky_star_mesh / osk_gfx_set_sky_night): the star dome's shapes and one quad per moon, additive
 * (SRC_ALPHA, ONE), between the dome and the clouds. Nothing is drawn while the weather's
 * star colour is black and no moon is up (by day).
 *
 * C6 weather sky models (osk_gfx_set_sky_statics): drawn by gfx_submit.c draw_sky after the night sky, before the
 * clouds, as ordinary effect meshes (their own programs, material animation) centred on the camera. */
#include <math.h>
#include <string.h>

#include "gfx_internal.h"
#include "shaders/embed_shaders.h"
#include "shaders/shader_abi.h"

#include <osk/sky.h>

#define SKY_SEGS 32
/* ring elevations in degrees, bottom to top: the rows of the real game's dome mesh */
static const float k_rings[] = {-90, -30, -8, 0, 2.1f, 3.6f, 5.6f, 9.7f, 14.5f, 18, 19.4f, 26.8f, 34.9f, 47, 59.1f, 74, 90};
/* its vertex colours: how much of the horizon and of the upper sky colour, the rest is the lower sky colour (measured) */
static const float k_horizon[] = {1, 1, 1, 1, 1, 0.93f, 0.79f, 0.46f, 0.15f, 0.02f, 0.01f, 0, 0, 0, 0, 0, 0};
static const float k_upper[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0.02f, 0.02f, 0.29f, 0.55f, 0.82f, 0.94f, 0.99f, 1};
#define SKY_RINGS ((int)(sizeof k_rings / sizeof k_rings[0]))

typedef struct SkyVert { /* OSK_VF_STATIC, 20 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
} SkyVert;

static OskGpuMesh s_dome;
static int s_prog_plain = -1, s_prog_cloud = -1, s_prog_sun = -1;
static GfxSubDraw s_sun_sub;
static f32 s_sun_world[12];
static OskGpuTexture s_cloud[2];
static GfxMem s_mem;

/* T-SKY cloud layers */
typedef struct SkyLayerGeo {
    const void *vb;
    const u16 *ib;
    u32 index_count;
    f32 uv_scale[2], uv_offset[2];
} SkyLayerGeo;
static int s_prog_layer = -1;
static GfxMem s_cmem;
static u32 s_clayers;                       /* 0 = no payload: fallback path */
static SkyLayerGeo s_cgeo[OSK_SKY_MAX_LAYERS];
static OskSkyCloudDraw s_cdraw[32];
static u32 s_cdraw_count;
static GfxSubDraw s_csub[32];               /* this frame's cloud draws (gfx_sky_cloud_draws) */

/* night sky: the star dome's layers, then a quad per moon (4 vertices, 6 indices after the dome's indices) */
#define NIGHT_DRAWS (OSK_SKY_MAX_STAR_LAYERS + 2u)
static int s_prog_stars = -1, s_prog_moon = -1;
static GfxMem s_smem;
static u32 s_slayers;                       /* 0 = no star payload: no night sky */
static SkyLayerGeo s_sgeo[OSK_SKY_MAX_STAR_LAYERS], s_moon_geo;
static OskSkyNightDraw s_night;
static GfxSubDraw s_nsub[NIGHT_DRAWS];
static f32 s_nworld[NIGHT_DRAWS][12];

static float sat(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }

static u8 unorm8(float v) { return (u8)(sat(v) * 255.0f + 0.5f); }

int gfx_sky_init(void) {
    const u32 nv = SKY_RINGS * (SKY_SEGS + 1), ni = (SKY_RINGS - 1) * SKY_SEGS * 6;
    const u32 vb_size = (nv + 4) * (u32)sizeof(SkyVert), ib_off = (vb_size + 15) & ~15u; /* + the moon quad */
    const u32 mat_off = (ib_off + (ni + 6) * 2 + 15) & ~15u;
    if (gfx_mem_alloc(mat_off + (u32)sizeof(OskShMaterial), 16, GFX_POOL_CDRAM, &s_mem) < 0) return -1;
    u8 *base = (u8 *)s_mem.ptr;
    SkyVert *v = (SkyVert *)base;
    for (int r = 0; r < SKY_RINGS; r++) {
        float el = k_rings[r] * 3.14159265f / 180.0f, z = sinf(el), c = cosf(el);
        /* SKY_COLOR rows: upper, horizon, lower */
        float w[3] = {k_upper[r], k_horizon[r], 1.0f - k_upper[r] - k_horizon[r]};
        for (int s = 0; s <= SKY_SEGS; s++) {
            float az = (float)s / SKY_SEGS * 6.2831853f;
            float d[3] = {c * cosf(az), c * sinf(az), z};
            SkyVert *o = &v[r * (SKY_SEGS + 1) + s];
            for (int i = 0; i < 3; i++) {
                o->pos[i] = (s16)lrintf(d[i] * 32767.0f);
                o->nrm[i] = (s8)lrintf(-d[i] * 127.0f);
            }
            o->pos[3] = 0;
            o->nrm[3] = 0;
            o->uv[0] = o->uv[1] = 0;
            o->col[0] = unorm8(w[0]);
            o->col[1] = unorm8(w[1]);
            o->col[2] = unorm8(w[2]);
            o->col[3] = 255;
        }
    }
    u16 *ib = (u16 *)(base + ib_off);
    for (int r = 0; r < SKY_RINGS - 1; r++)
        for (int s = 0; s < SKY_SEGS; s++) {
            u16 a = (u16)(r * (SKY_SEGS + 1) + s), b = (u16)(a + 1), c = (u16)(a + SKY_SEGS + 1), d = (u16)(c + 1);
            *ib++ = a; *ib++ = d; *ib++ = b;
            *ib++ = a; *ib++ = c; *ib++ = d;
        }
    for (u32 i = 0; i < 4; i++) { /* moon quad: (+-1, +-1, 1), u to the right, v down */
        SkyVert *o = &v[nv + i];
        memset(o, 0, sizeof *o);
        o->pos[0] = (i & 1) ? 16384 : -16384;
        o->pos[1] = (i & 2) ? -16384 : 16384;
        o->pos[2] = 16384;
        o->uv[0] = (i & 1) ? 0x3C00 : 0; /* f16 1.0 */
        o->uv[1] = (i & 2) ? 0x3C00 : 0;
        memset(o->col, 255, 4);
    }
    static const u16 k_quad[6] = {0, 1, 2, 2, 1, 3};
    memcpy(ib, k_quad, sizeof k_quad);
    s_moon_geo.vb = v + nv;
    s_moon_geo.ib = ib;
    s_moon_geo.index_count = 6;
    s_moon_geo.uv_scale[0] = s_moon_geo.uv_scale[1] = 1.0f;
    OskShMaterial *mb = (OskShMaterial *)(base + mat_off);
    memset(mb, 0, sizeof *mb);
    for (int i = 0; i < 3; i++) mb->v[OSK_M_POS_SCALE][i] = 1.0f / 32767.0f;
    mb->v[OSK_M_POS_BIAS][3] = 1.0f;
    mb->v[OSK_M_EMIT][3] = 1.0f;
    /* cloud uv = dir.xy / (dir.z + 0.15) * scale + scroll (inc_sky_vert.cg). ASSUMPTION: one texture repeat
     * per ~4 units of the projected plane (~3 repeats from zenith to horizon); not yet compared with Skyrim. */
    mb->v[OSK_M_UV][0] = mb->v[OSK_M_UV][1] = 0.25f;
    mb->v[OSK_M_UV][2] = mb->v[OSK_M_UV][3] = 0.25f;

    if (osk_shader_blob("sky_v", NULL) && osk_shader_blob("sky_f", NULL))
        s_prog_plain = gfx_program_get("sky_v", "sky_f", GFX_VL_STATIC, GFX_BLEND_NONE);
    if (osk_shader_blob("skysun_v", NULL) && osk_shader_blob("skysun_f", NULL))
        s_prog_sun = gfx_program_get("skysun_v", "skysun_f", GFX_VL_STATIC, GFX_BLEND_ADD_ALPHA);
    if (osk_shader_blob("skycloud_v", NULL) && osk_shader_blob("skycloud_f", NULL))
        s_prog_cloud = gfx_program_get("skycloud_v", "skycloud_f", GFX_VL_STATIC, GFX_BLEND_NONE);
    if (osk_shader_blob("skylayer_v", NULL) && osk_shader_blob("skylayer_f", NULL))
        s_prog_layer = gfx_program_get("skylayer_v", "skylayer_f", GFX_VL_STATIC, GFX_BLEND_ALPHA);
    if (s_prog_plain < 0) { GFX_LOGE("sky: sky_v/sky_f unavailable, sky pass disabled"); return 0; }
    s_dome = gfx_mesh_create_raw(base, (const u16 *)(base + ib_off), ni, GFX_VL_STATIC, s_prog_plain, 0,
                                 GFX_ST_NO_ZWRITE | GFX_ST_TWO_SIDED, 0.0f);
    GfxMeshObj *m = gfx_mesh_get(s_dome);
    if (!m) return -1;
    m->subs[0].mat_ub = mb;
    GFX_LOGI("sky dome: %u verts %u tris (cloud program %s)", nv, ni / 3, s_prog_cloud >= 0 ? "ok" : "missing");
    return 0;
}

OskGpuMesh gfx_sky_mesh(int *program) {
    GfxMeshObj *m = gfx_mesh_get(s_dome);
    if (!m) return 0;
    int clouds = !s_clayers && s_prog_cloud >= 0 && s_cloud[0] && s_cloud[1]; /* planar fallback */
    *program = clouds ? s_prog_cloud : s_prog_plain;
    m->subs[0].diffuse = clouds ? s_cloud[0] : 0;
    m->subs[0].layer[0] = clouds ? s_cloud[1] : 0;
    return s_dome;
}

void osk_gfx_set_sky_textures(OskGpuTexture cloud0, OskGpuTexture cloud1) {
    s_cloud[0] = cloud0;
    s_cloud[1] = cloud1;
}

/* ---- T-SKY cloud layers and the star dome (OSKY payloads) ---------------------------------------------------- */

/* Copies a payload's vertices and indices to GPU memory. Returns its layer count (<= max_layers), or < 0. */
static int load_layers(const void *payload, u32 size, GfxMem *mem, SkyLayerGeo *geo, u32 max_layers, const char *what) {
    int v = osk_sky_validate(payload, size);
    const OskSkyHeader *h = (const OskSkyHeader *)payload;
    if (v < 0 || h->layer_count > max_layers) { GFX_LOGE("sky: invalid OSKY payload (%s, %d)", what, v); return -1; }
    if (s_prog_layer < 0) { GFX_LOGE("sky: skylayer_v/skylayer_f unavailable (%s)", what); return -2; }
    const u32 vbytes = h->vertex_count * OSK_SKY_VERTEX_STRIDE, ioff = (vbytes + 15) & ~15u;
    if (gfx_mem_alloc(ioff + h->index_count * 2u + 16u, 16, GFX_POOL_CDRAM, mem) < 0) {
        memset(mem, 0, sizeof *mem);
        GFX_LOGE("sky: no GPU memory (%s)", what);
        return -3;
    }
    u8 *dst = (u8 *)mem->ptr;
    memcpy(dst, (const u8 *)payload + h->vertex_offset, vbytes);
    memcpy(dst + ioff, (const u8 *)payload + h->index_offset, h->index_count * 2u);
    const OskSkyLayer *l = (const OskSkyLayer *)((const u8 *)payload + h->layer_offset);
    u32 tris = 0;
    for (u32 i = 0; i < h->layer_count; i++) {
        SkyLayerGeo *g = &geo[i];
        g->vb = dst + (size_t)l[i].vertex_first * OSK_SKY_VERTEX_STRIDE;
        g->ib = (const u16 *)(dst + ioff) + l[i].index_first;
        g->index_count = l[i].index_count;
        g->uv_scale[0] = l[i].uv_scale[0]; g->uv_scale[1] = l[i].uv_scale[1];
        g->uv_offset[0] = l[i].uv_offset[0]; g->uv_offset[1] = l[i].uv_offset[1];
        tris += l[i].index_count / 3;
    }
    GFX_LOGI("sky: %s: %u layers, %u verts %u tris", what, h->layer_count, h->vertex_count, tris);
    return (int)h->layer_count;
}

/* Replaces the geometry in *mem; the layer count goes to *count (0 = none). */
static int set_layers(const void *payload, u32 size, GfxMem *mem, u32 *count, SkyLayerGeo *geo, u32 max_layers,
                      const char *what) {
    if (mem->ptr) gfx_mem_free_deferred(mem);
    memset(mem, 0, sizeof *mem);
    *count = 0;
    if (!payload) return 0;
    const int n = load_layers(payload, size, mem, geo, max_layers, what);
    if (n < 0) return n;
    *count = (u32)n;
    return 0;
}

int osk_gfx_set_sky_cloud_mesh(const void *payload, u32 size) {
    return set_layers(payload, size, &s_cmem, &s_clayers, s_cgeo, OSK_SKY_MAX_LAYERS, "clouds");
}

int osk_gfx_set_sky_star_mesh(const void *payload, u32 size) {
    const int r = set_layers(payload, size, &s_smem, &s_slayers, s_sgeo, OSK_SKY_MAX_STAR_LAYERS, "stars");
    if (s_slayers && s_prog_stars < 0) s_prog_stars = gfx_program_get("skylayer_v", "skylayer_f", GFX_VL_STATIC, GFX_BLEND_ADD_ALPHA);
    if (s_slayers && s_prog_moon < 0 && osk_shader_blob("skymoon_f", NULL))
        s_prog_moon = gfx_program_get("skylayer_v", "skymoon_f", GFX_VL_STATIC, GFX_BLEND_ADD_ALPHA);
    return r;
}

void osk_gfx_set_sky_night(const OskSkyNightDraw *night) {
    s_night = *night;
}

static OskSkyStaticDraw s_statics[OSK_SKY_STATIC_DRAWS];
static u32 s_static_count;

void osk_gfx_set_sky_statics(const OskSkyStaticDraw *draws, u32 count) {
    if (count > OSK_SKY_STATIC_DRAWS) count = OSK_SKY_STATIC_DRAWS;
    if (count && draws) memcpy(s_statics, draws, count * sizeof *draws);
    s_static_count = draws ? count : 0;
}

u32 gfx_sky_static_draws(const OskSkyStaticDraw **out) {
    *out = s_statics;
    return s_static_count;
}

void osk_gfx_set_sky_clouds(const OskSkyCloudDraw *layers, u32 count) {
    if (count > 32) count = 32;
    if (count && layers) memcpy(s_cdraw, layers, count * sizeof *layers);
    s_cdraw_count = layers ? count : 0;
}

/* One sky layer's draw: the geometry, a material block from the frame ring (OSK_M_UV and EMIT.a = 1 filled in) and the
 * shared state. Returns the block, NULL when the ring is full. */
static OskShMaterial *layer_draw(GfxSubDraw *d, const SkyLayerGeo *g, OskGpuTexture texture, int program) {
    OskShMaterial *mb = (OskShMaterial *)gfx_frame_alloc(sizeof(OskShMaterial), 16);
    if (!mb) return NULL;
    memset(mb, 0, sizeof *mb);
    mb->v[OSK_M_EMIT][3] = 1.0f;
    for (int k = 0; k < 2; k++) {
        mb->v[OSK_M_UV][k] = g->uv_scale[k];
        mb->v[OSK_M_UV][2 + k] = g->uv_offset[k];
    }
    memset(d, 0, sizeof *d);
    d->vb = g->vb;
    d->ib = g->ib;
    d->index_count = g->index_count;
    d->program = (s16)program;
    d->program_pl = d->program_pal = -1;
    d->state = GFX_ST_NO_ZWRITE | GFX_ST_TWO_SIDED;
    d->diffuse = texture;
    d->mat_ub = mb;
    d->mat_slot = GFX_MAT_SLOT_NONE;
    d->sphere[3] = -1.0f;
    return mb;
}

static const f32 k_grade_id[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};

/* This frame's cloud draws in order (material blocks from the frame ring). The colour grade (affine rows G | g) is
 * folded per layer: graded(t * K) = G (t * K) + g, and for a grey texel t = (s, s, s) that is s * (G K) + g, so the
 * fragment program is tex * (G K, alpha) + (g, 0): exact for the grey cloud textures, a per-channel approximation of
 * the grade for tinted texels. */
u32 gfx_sky_sun_draw(const OskFrameView *view, const GfxSubDraw **out, const f32 **world) {
    *out = &s_sun_sub;
    *world = s_sun_world;
    if (s_prog_sun < 0 || !s_dome) return 0;
    /* Only needed when the plain sky dome is used (skycloud_f fallback computes the sun itself). */
    if (!s_clayers && s_prog_cloud >= 0 && s_cloud[0] && s_cloud[1]) return 0;
    const f32 *dir = view->env_valid ? view->sun_disc_dir : view->sun_dir;
    const f32 *col = view->env_valid ? view->sun_disc : NULL;
    if (col && col[0] <= 0.004f && col[1] <= 0.004f && col[2] <= 0.004f) return 0;
    if (dir[2] < -0.25f) return 0; /* well below horizon */
    /* Skip when sun + 28.8 deg glow cone is entirely behind camera (>95.7 deg from view forward). */
    const f32 fwd[3] = {-view->view[8], -view->view[9], -view->view[10]};
    if (dir[0] * fwd[0] + dir[1] * fwd[1] + dir[2] * fwd[2] < -0.10f) return 0;
    const f32 h = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
    f32 right[3], up[3];
    if (h > 1e-3f) {
        right[0] = dir[1] / h; right[1] = -dir[0] / h; right[2] = 0.0f;
        up[0] = -dir[0] * dir[2] / h; up[1] = -dir[1] * dir[2] / h; up[2] = h;
    } else {
        right[0] = 1.0f; right[1] = 0.0f; right[2] = 0.0f;
        up[0] = 0.0f; up[1] = 1.0f; up[2] = 0.0f;
    }
    const f32 half_size = 0.55f; /* tan(28.8 deg): cos^64(28.8 deg) = 0.0002 -> exact zero at quad edge */
    for (int r = 0; r < 3; r++) {
        s_sun_world[r * 4 + 0] = right[r] * half_size;
        s_sun_world[r * 4 + 1] = up[r] * half_size;
        s_sun_world[r * 4 + 2] = dir[r];
        s_sun_world[r * 4 + 3] = 0.0f;
    }
    GfxMeshObj *dm = gfx_mesh_get(s_dome);
    memset(&s_sun_sub, 0, sizeof s_sun_sub);
    s_sun_sub.vb = s_moon_geo.vb;
    s_sun_sub.ib = s_moon_geo.ib;
    s_sun_sub.index_count = s_moon_geo.index_count;
    s_sun_sub.program = (s16)s_prog_sun;
    s_sun_sub.program_pl = s_sun_sub.program_pal = -1;
    s_sun_sub.state = GFX_ST_NO_ZWRITE | GFX_ST_TWO_SIDED;
    s_sun_sub.mat_ub = dm ? dm->subs[0].mat_ub : NULL;
    s_sun_sub.mat_slot = GFX_MAT_SLOT_NONE;
    s_sun_sub.sphere[3] = -1.0f;
    return s_sun_sub.mat_ub ? 1u : 0u;
}

u32 gfx_sky_cloud_draws(const OskFrameView *view, const GfxSubDraw **out) {
    *out = s_csub;
    if (!s_clayers || s_prog_layer < 0) return 0;
    const f32(*G)[4] = view->env_valid ? (const f32(*)[4])view->grade : k_grade_id;
    const f32 sky_scale = view->env_valid ? view->sky_color[0][3] : 0.f;
    u32 n = 0;
    for (u32 i = 0; i < s_cdraw_count; i++) {
        const OskSkyCloudDraw *c = &s_cdraw[i];
        if (c->layer >= s_clayers || !c->texture || !(c->alpha > 0.02f)) continue;
        const SkyLayerGeo *g = &s_cgeo[c->layer];
        if (!g->index_count) continue;
        OskShMaterial *mb = layer_draw(&s_csub[n], g, c->texture, s_prog_layer);
        if (!mb) break;
        n++;
        for (int r = 0; r < 3; r++) {
            mb->v[OSK_M_EMIT][r] = G[r][0] * c->color[0] + G[r][1] * c->color[1] + G[r][2] * c->color[2];
            mb->v[OSK_M_EXTRA0][r] = G[r][3] + (G[r][0] + G[r][1] + G[r][2]) * sky_scale;
        }
        mb->v[OSK_M_EMIT][3] = c->alpha > 1.0f ? 1.0f : c->alpha;
        mb->v[OSK_M_UV][2] = g->uv_offset[0] + c->scroll[0];
        mb->v[OSK_M_UV][3] = g->uv_offset[1] + c->scroll[1];
    }
    return n;
}

static int visible(const f32 c[3]) { return c[0] > 0.03f || c[1] > 0.03f || c[2] > 0.03f; }

/* The stars and the moons. The dome already carries the grade's offset, so these added layers get its matrix only: the
 * stars per channel as the clouds (they cover the sky, 2 instructions), the moons exactly: skymoon_f adds the luminance
 * term, grade_alpha (the frame block's OSK_F_GRADE + 1 .w) is the rest. */
u32 gfx_sky_night_draws(const OskFrameView *view, f32 grade_alpha, const GfxSubDraw **out, const f32 **worlds) {
    *out = s_nsub;
    *worlds = s_nworld[0];
    if (!s_slayers) return 0;
    const OskSkyNightDraw *nd = &s_night;
    u32 n = 0;
    if (s_prog_stars >= 0 && visible(nd->stars_color)) {
        const f32(*G)[4] = view->env_valid ? (const f32(*)[4])view->grade : k_grade_id;
        const f32 sky_scale = view->env_valid ? view->sky_color[0][3] : 0.f;
        for (u32 i = 0; i < s_slayers && i < nd->star_layers; i++) {
            if (!nd->stars_tex[i] || !s_sgeo[i].index_count) continue;
            OskShMaterial *mb = layer_draw(&s_nsub[n], &s_sgeo[i], nd->stars_tex[i], s_prog_stars);
            if (!mb) return n;
            f32 *W = s_nworld[n++];
            for (int r = 0; r < 3; r++) {
                mb->v[OSK_M_EMIT][r] = G[r][0] * nd->stars_color[0] + G[r][1] * nd->stars_color[1] + G[r][2] * nd->stars_color[2];
                mb->v[OSK_M_EXTRA0][r] = (G[r][0] + G[r][1] + G[r][2]) * sky_scale;
                for (int c = 0; c < 3; c++) W[r * 4 + c] = nd->stars_rot[r * 3 + c];
                W[r * 4 + 3] = 0.0f;
            }
        }
    }
    for (u32 i = 0; s_prog_moon >= 0 && i < nd->moon_count && i < 2; i++) {
        const OskSkyMoonDraw *o = &nd->moons[i];
        const f32 h = sqrtf(o->dir[0] * o->dir[0] + o->dir[1] * o->dir[1]);
        if (!o->texture || !visible(o->color) || h < 1e-3f) continue; /* never straight up: the quad has no up there */
        OskShMaterial *mb = layer_draw(&s_nsub[n], &s_moon_geo, o->texture, s_prog_moon);
        if (!mb) return n;
        s_nsub[n].clamp = OSK_CLAMP_S | OSK_CLAMP_T;
        f32 *W = s_nworld[n++];
        const f32 right[3] = {o->dir[1] / h, -o->dir[0] / h, 0.0f};
        const f32 up[3] = {-o->dir[0] * o->dir[2] / h, -o->dir[1] * o->dir[2] / h, h};
        for (int r = 0; r < 3; r++) {
            mb->v[OSK_M_EMIT][r] = o->color[r] * grade_alpha;
            W[r * 4] = right[r] * o->half_size;
            W[r * 4 + 1] = up[r] * o->half_size;
            W[r * 4 + 2] = o->dir[r];
            W[r * 4 + 3] = 0.0f;
        }
    }
    return n;
}
