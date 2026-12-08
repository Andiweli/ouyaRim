/* Synthetic skinned mesh for the GXM bench (owner: E3): a 3-bone tube built as a real OSKM + OskSkinHeader
 * payload (osk/mesh.h, osk/skin.h) and loaded through the OskGpuApi zero-copy path, so the renderer's skinned
 * route (OSK_VF_SKINNED layout, lit_skin_v / lit_skin_pl4_v / litnm_skin_v, uBones palette upload) is exercised
 * exactly like converted actors will use it. */
#include "skin.h"

#include <math.h>
#include <string.h>

#include <osk/mesh.h>
#include <osk/skin.h>

#define RINGS 13
#define SEGS 16
#define RADIUS 60.0f
#define LENGTH 600.0f

typedef struct SkVert { /* OSK_VF_SKINNED, 32 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
    s8 tan[4];
    u8 bone[4];
    u8 wt[4];
} SkVert;
OSK_STATIC_ASSERT(sizeof(SkVert) == 32, "SkVert");

static u16 f16(float f) { /* small positive/negative values only (uv) */
    union { float f; u32 u; } v = {f};
    u32 s = (v.u >> 16) & 0x8000u, e = (v.u >> 23) & 0xFF, m = v.u & 0x7FFFFFu;
    if (e < 113) return (u16)s;
    if (e > 142) return (u16)(s | 0x7BFF);
    return (u16)(s | ((e - 112) << 10) | (m >> 13));
}

static u32 align16(u32 x) { return (x + 15u) & ~15u; }

OskGpuMesh bench_skin_mesh(const OskGpuApi *api, OskGpuTexture diffuse, int normal_mapped) {
    const u32 nv = RINGS * (SEGS + 1), ni = (RINGS - 1) * SEGS * 6, nbones = 3;
    u32 off = align16(sizeof(OskMeshHeader));
    const u32 sub_off = off; off = align16(off + sizeof(OskSubmesh));
    const u32 mat_off = off; off = align16(off + sizeof(OskMaterial));
    const u32 skin_off = off; off = align16(off + sizeof(OskSkinHeader));
    const u32 hash_off = off; off = align16(off + nbones * 8);
    const u32 inv_off = off; off = align16(off + nbones * 48);
    const u32 pal_off = off; off = align16(off + sizeof(OskSkinSubmesh));
    const u32 pidx_off = off; off = align16(off + nbones * 2);
    const u32 vtx_off = off; off = align16(off + nv * 32);
    const u32 idx_off = off; off = align16(off + ni * 2);
    void *cookie;
    u8 *b = (u8 *)api->mesh_alloc(api->user, off, &cookie);
    if (!b) return 0;
    memset(b, 0, off);

    OskMeshHeader *h = (OskMeshHeader *)b;
    h->magic = OSK_MESH_MAGIC;
    h->version = OSK_MESH_VERSION;
    h->vertex_format = OSK_VF_SKINNED;
    h->vertex_count = nv;
    h->index_count = ni;
    h->submesh_count = 1;
    h->material_count = 1;
    h->vertex_stride = 32;
    h->flags = OSK_MESH_F_SKINNED;
    h->bounds_min[0] = h->bounds_min[1] = -RADIUS; h->bounds_max[0] = h->bounds_max[1] = RADIUS;
    h->bounds_max[2] = LENGTH;
    h->sphere[2] = LENGTH * 0.5f; h->sphere[3] = LENGTH * 0.6f;
    for (int i = 0; i < 3; i++) h->pos_scale[i] = (i == 2 ? LENGTH : RADIUS) / 32767.0f;
    h->submesh_offset = sub_off;
    h->material_offset = mat_off;
    h->vertex_offset = vtx_off;
    h->index_offset = idx_off;
    h->reserved[0] = skin_off;

    OskSubmesh *sm = (OskSubmesh *)(b + sub_off);
    sm->vertex_count = nv;
    sm->index_count = ni;
    memcpy(sm->sphere, h->sphere, sizeof sm->sphere);

    OskMaterial *mt = (OskMaterial *)(b + mat_off);
    mt->shader_class = normal_mapped ? OSK_SHADER_LIT_NM : OSK_SHADER_SKIN;
    mt->flags = OSK_MAT_VERTEX_COLOR | (normal_mapped ? OSK_MAT_NORMAL_MAP : 0);
    mt->uv_scale[0] = mt->uv_scale[1] = 1.0f;
    mt->alpha = 1.0f;

    OskSkinHeader *sk = (OskSkinHeader *)(b + skin_off);
    sk->magic = OSK_SKIN_MAGIC;
    sk->version = OSK_SKIN_VERSION;
    sk->bone_count = (u16)nbones;
    sk->submesh_count = 1;
    sk->max_palette = (u16)nbones;
    sk->bone_hash_offset = hash_off;
    sk->inv_bind_offset = inv_off;
    sk->palette_offset = pal_off;
    sk->palette_index_offset = pidx_off;
    sk->palette_index_count = nbones;
    float *inv = (float *)(b + inv_off);
    u16 *pidx = (u16 *)(b + pidx_off);
    for (u32 j = 0; j < nbones; j++) {
        inv[j * 12 + 0] = inv[j * 12 + 5] = inv[j * 12 + 10] = 1.0f;
        pidx[j] = (u16)j;
    }
    OskSkinSubmesh *ps = (OskSkinSubmesh *)(b + pal_off);
    ps->palette_count = (u16)nbones;
    ps->body_part = 0xFFFF;

    SkVert *v = (SkVert *)(b + vtx_off);
    for (int r = 0; r < RINGS; r++) {
        float t = (float)r / (RINGS - 1), z = t * LENGTH;
        /* weights: bone 0 below z = 150, bone 1 around 300, bone 2 above 450, linear blends between */
        float w0 = t < 0.25f ? 1.0f : (t < 0.5f ? (0.5f - t) * 4.0f : 0.0f);
        float w2 = t > 0.75f ? 1.0f : (t > 0.5f ? (t - 0.5f) * 4.0f : 0.0f);
        u8 b0 = (u8)lrintf(w0 * 255.0f), b2 = (u8)lrintf(w2 * 255.0f), b1 = (u8)(255 - b0 - b2);
        for (int s = 0; s <= SEGS; s++) {
            float a = (float)s / SEGS * 6.2831853f, ca = cosf(a), sa = sinf(a);
            SkVert *o = &v[r * (SEGS + 1) + s];
            o->pos[0] = (s16)lrintf(ca * 32767.0f);
            o->pos[1] = (s16)lrintf(sa * 32767.0f);
            o->pos[2] = (s16)lrintf(z / LENGTH * 32767.0f);
            o->nrm[0] = (s8)lrintf(ca * 127.0f);
            o->nrm[1] = (s8)lrintf(sa * 127.0f);
            o->tan[0] = (s8)lrintf(-sa * 127.0f);
            o->tan[1] = (s8)lrintf(ca * 127.0f);
            o->tan[3] = 127;
            o->uv[0] = f16((float)s / SEGS * 2.0f);
            o->uv[1] = f16(t * 4.0f);
            o->col[0] = o->col[1] = o->col[2] = o->col[3] = 255;
            o->bone[0] = 0; o->bone[1] = 1; o->bone[2] = 2; o->bone[3] = 0;
            o->wt[0] = b0; o->wt[1] = b1; o->wt[2] = b2; o->wt[3] = 0;
        }
    }
    u16 *ib = (u16 *)(b + idx_off);
    for (int r = 0; r < RINGS - 1; r++)
        for (int s = 0; s < SEGS; s++) { /* CCW seen from outside */
            u16 a = (u16)(r * (SEGS + 1) + s), c = (u16)(a + 1), d = (u16)(a + SEGS + 1), e = (u16)(d + 1);
            *ib++ = a; *ib++ = c; *ib++ = e;
            *ib++ = a; *ib++ = e; *ib++ = d;
        }
    OskMaterialTextures tex = {diffuse, 0, 0, 0, 0};
    OskGpuMesh m = api->mesh_create(api->user, cookie, &tex);
    if (!m) api->mesh_alloc_cancel(api->user, cookie);
    return m;
}

/* rotation about +x by `a` around the pivot (0, 0, pz): T(p) R T(-p), 3x4 row-major */
static void rot_x_about(float *m, float a, float pz) {
    float c = cosf(a), s = sinf(a);
    float M[12] = {1, 0, 0, 0, 0, c, -s, s * pz, 0, s, c, pz - c * pz};
    memcpy(m, M, sizeof M);
}

static void mul34(float *o, const float *A, const float *B) {
    float t[12];
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++)
            t[r * 4 + c] = A[r * 4 + 0] * B[c] + A[r * 4 + 1] * B[4 + c] + A[r * 4 + 2] * B[8 + c] + (c == 3 ? A[r * 4 + 3] : 0.0f);
    memcpy(o, t, sizeof t);
}

void bench_skin_pose(float *palette, float phase) {
    static const float I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    memcpy(palette, I, sizeof I);
    float a = sinf(phase) * 0.6f, r1[12], r2[12];
    rot_x_about(r1, a, 0.25f * LENGTH + 75.0f);
    memcpy(palette + 12, r1, sizeof r1);
    rot_x_about(r2, a, 0.75f * LENGTH - 75.0f);
    mul34(palette + 24, r1, r2);
}
