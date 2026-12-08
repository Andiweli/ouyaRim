/* Built-in sky dome (owner: E3). Skyrim colours its sky dome per vertex (BlendColor rows weighted by the
 * dome mesh's vertex colours, inc_sky_vert.cg). The dome mesh is not converted yet (E2 converter request 7),
 * so gfx builds an equivalent sphere once at init: vertex colour = analytic weights (r upper, g horizon,
 * b lower) as a function of elevation, with the same curve as tools/oskview/shade.h sh_sky_weights, and
 * rings placed densely where the curve bends so the per-vertex gradient matches osk-view's per-pixel one.
 * It is drawn by osk_gfx_submit at the start of OSK_PASS_SKY (after every opaque pass, so early depth
 * rejects the covered pixels), on the far plane (z = w), depth test LESS_EQUAL, no depth write. */
#include <math.h>
#include <string.h>

#include "gfx_internal.h"
#include "shaders/embed_shaders.h"
#include "shaders/shader_abi.h"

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
    int clouds = s_prog_cloud >= 0 && s_cloud[0] && s_cloud[1];
    *program = clouds ? s_prog_cloud : s_prog_plain;
    m->subs[0].diffuse = clouds ? s_cloud[0] : 0;
    m->subs[0].layer[0] = clouds ? s_cloud[1] : 0;
    return s_dome;
}

void osk_gfx_set_sky_textures(OskGpuTexture cloud0, OskGpuTexture cloud1) {
    s_cloud[0] = cloud0;
    s_cloud[1] = cloud1;
}
