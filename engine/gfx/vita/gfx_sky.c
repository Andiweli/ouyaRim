/* Built-in sky dome (owner: E3). Skyrim colours its sky dome per vertex (BlendColor rows weighted by the
 * dome mesh's vertex colours, inc_sky_vert.cg). The dome mesh is not converted yet (E2 converter request 7),
 * so gfx builds an equivalent sphere once at init: vertex colour = analytic weights (r upper, g horizon,
 * b lower) as a function of elevation, with the same curve as tools/oskview/shade.h sh_sky_weights, and
 * rings placed densely where the curve bends so the per-vertex gradient matches osk-view's per-pixel one.
 * It is drawn by osk_gfx_submit at the start of OSK_PASS_SKY (after every opaque pass, so early depth
 * rejects the covered pixels), on the far plane (z = w), depth test LESS_EQUAL, no depth write.
 *
 * T-SKY cloud layers (osk/sky.h): with the OSKY payload set (osk_gfx_set_sky_cloud_mesh) the dome is drawn without
 * clouds (sky_v/sky_f) and every layer of osk_gfx_set_sky_clouds follows as its own alpha-blended draw on its
 * clouds.nif shape (skylayer_v/skylayer_f), in Skyrim's layer order. Without the payload the dome keeps the old
 * fallback: two layers projected on a plane inside the dome pass (skycloud_v/f), which shows the dome textures'
 * v seam as a wedge rising from the horizon (T-GLITCH "smoke column"). */
#include <math.h>
#include <string.h>

#include "gfx_internal.h"
#include "shaders/embed_shaders.h"
#include "shaders/shader_abi.h"

#include <osk/sky.h>

#define SKY_SEGS 32
/* ring elevations in degrees, bottom to top (sin(8.63 deg) = 0.15, sin(20.5 deg) = 0.35: curve knees) */
static const float k_rings[] = {-90, -45, -25, -14, -8.63f, -5.5f, -3, -1, 0, 1.5f, 3.5f, 6, 9, 12.5f, 16.5f, 20.5f,
                                26, 34, 45, 60, 75, 90};
#define SKY_RINGS ((int)(sizeof k_rings / sizeof k_rings[0]))

typedef struct SkyVert { /* OSK_VF_STATIC, 20 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
} SkyVert;

static OskGpuMesh s_dome;
static int s_prog_plain = -1, s_prog_cloud = -1;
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

static float smooth01(float x) { return x * x * (3.0f - 2.0f * x); }
static float sat(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }

/* tools/oskview/shade.h sh_sky_weights */
static void sky_weights(float z, float w[3]) {
    if (z >= 0) {
        float t = smooth01(sat(z / 0.35f));
        w[0] = t; w[1] = 1 - t; w[2] = 0;
    } else {
        float t = smooth01(sat(-z / 0.15f));
        w[0] = 0; w[1] = 1 - t; w[2] = t;
    }
}

static u8 unorm8(float v) { return (u8)(sat(v) * 255.0f + 0.5f); }

int gfx_sky_init(void) {
    const u32 nv = SKY_RINGS * (SKY_SEGS + 1), ni = (SKY_RINGS - 1) * SKY_SEGS * 6;
    const u32 vb_size = nv * (u32)sizeof(SkyVert), ib_off = (vb_size + 15) & ~15u;
    const u32 mat_off = (ib_off + ni * 2 + 15) & ~15u;
    if (gfx_mem_alloc(mat_off + (u32)sizeof(OskShMaterial), 16, GFX_POOL_CDRAM, &s_mem) < 0) return -1;
    u8 *base = (u8 *)s_mem.ptr;
    SkyVert *v = (SkyVert *)base;
    for (int r = 0; r < SKY_RINGS; r++) {
        float el = k_rings[r] * 3.14159265f / 180.0f, z = sinf(el), c = cosf(el);
        float w[3];
        sky_weights(z, w);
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

/* ---- T-SKY cloud layers ------------------------------------------------------------------------------------- */

int osk_gfx_set_sky_cloud_mesh(const void *payload, u32 size) {
    if (s_cmem.ptr) gfx_mem_free_deferred(&s_cmem);
    memset(&s_cmem, 0, sizeof s_cmem);
    s_clayers = 0;
    if (!payload) return 0;
    int v = osk_sky_validate(payload, size);
    if (v < 0) { GFX_LOGE("sky: invalid OSKY cloud payload (%d), planar fallback", v); return -1; }
    if (s_prog_layer < 0) { GFX_LOGE("sky: skylayer_v/skylayer_f unavailable, planar fallback"); return -2; }
    const OskSkyHeader *h = (const OskSkyHeader *)payload;
    const u32 vbytes = h->vertex_count * OSK_SKY_VERTEX_STRIDE, ioff = (vbytes + 15) & ~15u;
    if (gfx_mem_alloc(ioff + h->index_count * 2u + 16u, 16, GFX_POOL_CDRAM, &s_cmem) < 0) {
        memset(&s_cmem, 0, sizeof s_cmem);
        GFX_LOGE("sky: no GPU memory for the cloud layers, planar fallback");
        return -3;
    }
    u8 *dst = (u8 *)s_cmem.ptr;
    memcpy(dst, (const u8 *)payload + h->vertex_offset, vbytes);
    memcpy(dst + ioff, (const u8 *)payload + h->index_offset, h->index_count * 2u);
    const OskSkyLayer *l = (const OskSkyLayer *)((const u8 *)payload + h->layer_offset);
    u32 tris = 0;
    for (u32 i = 0; i < h->layer_count; i++) {
        SkyLayerGeo *g = &s_cgeo[i];
        g->vb = dst + (size_t)l[i].vertex_first * OSK_SKY_VERTEX_STRIDE;
        g->ib = (const u16 *)(dst + ioff) + l[i].index_first;
        g->index_count = l[i].index_count;
        g->uv_scale[0] = l[i].uv_scale[0]; g->uv_scale[1] = l[i].uv_scale[1];
        g->uv_offset[0] = l[i].uv_offset[0]; g->uv_offset[1] = l[i].uv_offset[1];
        tris += l[i].index_count / 3;
    }
    s_clayers = h->layer_count;
    GFX_LOGI("sky: %u cloud layers (clouds.nif shapes), %u verts %u tris", s_clayers, h->vertex_count, tris);
    return 0;
}

void osk_gfx_set_sky_clouds(const OskSkyCloudDraw *layers, u32 count) {
    if (count > 32) count = 32;
    if (count && layers) memcpy(s_cdraw, layers, count * sizeof *layers);
    s_cdraw_count = layers ? count : 0;
}

/* This frame's cloud draws in order (material blocks from the frame ring). The colour grade (affine rows G | g) is
 * folded per layer: graded(t * K) = G (t * K) + g, and for a grey texel t = (s, s, s) that is s * (G K) + g, so the
 * fragment program is tex * (G K, alpha) + (g, 0): exact for the grey cloud textures, a per-channel approximation of
 * the grade for tinted texels. */
u32 gfx_sky_cloud_draws(const OskFrameView *view, const GfxSubDraw **out) {
    *out = s_csub;
    if (!s_clayers || s_prog_layer < 0) return 0;
    static const f32 k_id[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    const f32(*G)[4] = view->env_valid ? (const f32(*)[4])view->grade : k_id;
    const f32 sky_scale = view->env_valid ? view->sky_color[0][3] : 0.f;
    u32 n = 0;
    for (u32 i = 0; i < s_cdraw_count; i++) {
        const OskSkyCloudDraw *c = &s_cdraw[i];
        if (c->layer >= s_clayers || !c->texture || !(c->alpha > 1.0f / 255.0f)) continue;
        const SkyLayerGeo *g = &s_cgeo[c->layer];
        if (!g->index_count) continue;
        OskShMaterial *mb = (OskShMaterial *)gfx_frame_alloc(sizeof(OskShMaterial), 16);
        if (!mb) break;
        memset(mb, 0, sizeof *mb);
        f32 a = c->alpha > 1.0f ? 1.0f : c->alpha;
        for (int r = 0; r < 3; r++) {
            mb->v[OSK_M_EMIT][r] = G[r][0] * c->color[0] + G[r][1] * c->color[1] + G[r][2] * c->color[2];
            mb->v[OSK_M_EXTRA0][r] = G[r][3] + (G[r][0] + G[r][1] + G[r][2]) * sky_scale;
        }
        mb->v[OSK_M_EMIT][3] = a;
        mb->v[OSK_M_UV][0] = g->uv_scale[0];
        mb->v[OSK_M_UV][1] = g->uv_scale[1];
        mb->v[OSK_M_UV][2] = g->uv_offset[0] + c->scroll[0];
        mb->v[OSK_M_UV][3] = g->uv_offset[1] + c->scroll[1];
        GfxSubDraw *d = &s_csub[n++];
        memset(d, 0, sizeof *d);
        d->vb = g->vb;
        d->ib = g->ib;
        d->index_count = g->index_count;
        d->program = (s16)s_prog_layer;
        d->program_pl = d->program_pal = -1;
        d->state = GFX_ST_NO_ZWRITE | GFX_ST_TWO_SIDED;
        d->diffuse = c->texture;
        d->mat_ub = mb;
        d->mat_slot = GFX_MAT_SLOT_NONE;
        d->sphere[3] = -1.0f;
    }
    return n;
}
