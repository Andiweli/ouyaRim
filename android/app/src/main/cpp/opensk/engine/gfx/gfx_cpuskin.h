/* T-NEON: ARM NEON CPU skinning + conservative skinned-actor point-light sphere culling.
 *
 * Portable C11 with ARM NEON fast path (#if defined(__ARM_NEON) || defined(__ARM_NEON__)) and
 * exact scalar fallback/reference so host builds, unit tests and microbenchmarks run the same logic.
 *
 * Design:
 * - Input vertices:  OSK_VF_SKINNED (32 B: s16 pos[4], s8 nrm[4], f16 uv[2], u8 col[4], s8 tan[4],
 *                    u8 bone_idx[4], u8 bone_wt[4]). Read from a cached MAIN-memory copy on Vita
 *                    (never CDRAM: 580 MB/s cached vs 108 MB/s CDRAM).
 * - Output vertices: OSK_VF_STATIC_NM (24 B: s16 pos[4], s8 nrm[4], f16 uv[2], u8 col[4], s8 tan[4]).
 *                    Written sequentially in 24 B coalesced bursts into a per-frame uncached
 *                    MAIN-memory ring (0 B CDRAM) and drawn with existing static uDraw[8] programs
 *                    (lit_v / litnm_v), cutting VS instructions ~3x and uniform buffer writes 24.5x.
 * - Bone palette preparation folds input (pos_scale, pos_bias) AND dynamic per-draw output
 *   quantisation (1 / out_pos_scale) into each bone matrix once per draw, guaranteeing zero s16
 *   overflow for any bone pose or creature size while preserving sub-millimetre precision.
 * - Exploits Skyrim NPC bone-weight sparsity (actors_npc.osk: 73.4% 1-bone, 17.6% 2-bone, 9.0% 3-4 bone)
 *   with branch-fast 1-bone unit-weight and 2-bone paths.
 */
#ifndef OSK_GFX_CPUSKIN_H
#define OSK_GFX_CPUSKIN_H

#include <math.h>
#include <stddef.h>

#include <osk/mesh.h>
#include <osk/skin.h>
#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Exact wire layouts matching shared/include/osk/mesh.h (OSK_VF_SKINNED / OSK_VF_STATIC_NM). */
typedef struct OskVertSkinned {
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
    s8 tan[4];
    u8 bone_idx[4];
    u8 bone_wt[4];
} OskVertSkinned;
OSK_STATIC_ASSERT(sizeof(OskVertSkinned) == 32, "OskVertSkinned size");

typedef struct OskVertStaticNm {
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
    s8 tan[4];
} OskVertStaticNm;
OSK_STATIC_ASSERT(sizeof(OskVertStaticNm) == 24, "OskVertStaticNm size");

/* Column-major pre-folded bone matrices for fast NEON / scalar vertex evaluation (112 B/bone). */
typedef struct OskCpuSkinBone {
    /* Position transform: quantized s16 input -> quantized s16 output (scale, bias and 1/out_scale folded). */
    f32 p0[4]; /* column 0: {m00, m10, m20, 0} */
    f32 p1[4]; /* column 1: {m01, m11, m21, 0} */
    f32 p2[4]; /* column 2: {m02, m12, m22, 0} */
    f32 p3[4]; /* column 3: {m03, m13, m23, 0} */
    /* Direction transform: raw linear 3x3 from the skin matrix (re-normalised per vertex). */
    f32 r0[4]; /* column 0: {b00, b10, b20, 0} */
    f32 r1[4]; /* column 1: {b01, b11, b21, 0} */
    f32 r2[4]; /* column 2: {b02, b12, b22, 0} */
} OskCpuSkinBone;
OSK_STATIC_ASSERT(sizeof(OskCpuSkinBone) == 112, "OskCpuSkinBone size");

typedef struct OskCpuSkinPalette {
    u32 bone_count;
    f32 out_pos_scale[3];
    OskCpuSkinBone bones[OSK_SKIN_MAX_PALETTE];
} OskCpuSkinPalette;

/* Prepares a bone palette from 3x4 row-major skin matrices `bones` (NULL or count 0 -> 1 identity bone),
 * folding `in_pos_scale`, `in_pos_bias`, and a conservative dynamic `out_pos_scale` (output bias is {0,0,0})
 * so every skinned vertex fits strictly inside [-32700, 32700]. */
void osk_cpuskin_prep_palette(OskCpuSkinPalette *pal, const f32 *bones, u32 bone_count,
                              const f32 in_pos_scale[3], const f32 in_pos_bias[3],
                              f32 out_pos_scale[3]);
/* T-NEON2 (inst_merge): same as osk_cpuskin_prep_palette, but floors out_pos_scale[r] at min_scale
 * so multiple BSDismemberSkinInstance partitions of one actor mesh share an identical uDraw[8] block
 * and can merge into one draw call. */
void osk_cpuskin_prep_palette_minscale(OskCpuSkinPalette *pal, const f32 *bones, u32 bone_count,
                                       const f32 in_pos_scale[3], const f32 in_pos_bias[3],
                                       f32 min_scale, f32 out_pos_scale[3]);

/* Skins `vertex_count` OSK_VF_SKINNED vertices from `src` into OSK_VF_STATIC_NM `dst`.
 * - `skin_tangent`: non-zero for normal-mapped draws (skins tangent xyz, preserves tan[3] sign);
 *                   0 for per-vertex lit draws (skips tangent math, zeros out.tan).
 * - `hair_tint`:    optional RGB tint in [0, 1]^3 for OSK_SHADER_HAIR materials; when non-NULL,
 *                   bakes lerp(1, hair_tint, aColor.g) into out.col[0..2] (preserving aColor.a).
 * Uses ARM NEON when compiled with __ARM_NEON / __ARM_NEON__, else scalar fallback. */
void osk_cpuskin_submesh(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                         const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]);

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
/* T-NEON first NEON kernel, kept only for the on-device A/B (gfx_cpuskin_selftime) and the parity test: same output
 * as osk_cpuskin_submesh bit for bit, but it reads NEON results back on the ARM side per vertex (Cortex-A9 stalls,
 * HARDWARE 1.68 us/vertex). */
void osk_cpuskin_submesh_v1(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                            const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]);
#endif

/* Scalar reference implementation (always compiled, used by tests to verify NEON parity). */
void osk_cpuskin_submesh_ref(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                             const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]);

/* Returns 1 if the compiled osk_cpuskin_submesh uses the ARM NEON path, 0 for scalar. */
int osk_cpuskin_is_neon(void);

/* ---- Skinned-actor conservative point-light sphere culling (T-NEON, actor_pl_cull.txt) ----
 * Any rigid rotation of a bind-pose vertex around the actor's root origin (0,0,0) stays within
 * |mesh_sphere.xyz| + mesh_sphere[3] of the root; OSK_ACTOR_PL_PAD absorbs root-motion / furniture /
 * idle bone translations conservatively. Returns 1 if any frame point light reaches the sphere
 * (or if mesh_sphere[3] <= 0 = unknown bounds). */
#define OSK_ACTOR_PL_PAD 96.0f

/* World bounding sphere of an object-space one (xyz, r): c = centre, returns the radius (largest column scale). */
static inline f32 osk_draw_world_sphere(const f32 *W, const f32 sphere[4], f32 c[3]) {
    if (!W) {
        c[0] = sphere[0]; c[1] = sphere[1]; c[2] = sphere[2];
        return sphere[3];
    }
    f32 s2 = 0.0f; /* refs are uniformly scaled; max keeps it conservative */
    for (int k = 0; k < 3; k++) {
        c[k] = W[k * 4] * sphere[0] + W[k * 4 + 1] * sphere[1] + W[k * 4 + 2] * sphere[2] + W[k * 4 + 3];
        f32 l2 = W[k] * W[k] + W[4 + k] * W[4 + k] + W[8 + k] * W[8 + k];
        if (l2 > s2) s2 = l2;
    }
    return sphere[3] * sqrtf(s2);
}

/* The actor sphere above: c = centre (the root), returns the radius, < 0 = unknown bounds. */
static inline f32 osk_actor_pl_sphere(const f32 mesh_sphere[4], const f32 *W, f32 c[3]) {
    c[0] = W ? W[3] : 0.0f;
    c[1] = W ? W[7] : 0.0f;
    c[2] = W ? W[11] : 0.0f;
    if (!mesh_sphere || !(mesh_sphere[3] > 0.0f)) return -1.0f;
    f32 root[4] = {0.0f, 0.0f, 0.0f, mesh_sphere[3] + OSK_ACTOR_PL_PAD +
                   sqrtf(mesh_sphere[0] * mesh_sphere[0] + mesh_sphere[1] * mesh_sphere[1] + mesh_sphere[2] * mesh_sphere[2])};
    f32 t[3];
    return osk_draw_world_sphere(W, root, t);
}

static inline u8 osk_actor_pl_sphere_mask(const f32 mesh_sphere[4], const f32 *W,
                                          const f32 (*lights)[9], u32 nl) {
    if (!nl) return 0;
    if (nl > 4u) nl = 4u;
    f32 c[3];
    const f32 r = osk_actor_pl_sphere(mesh_sphere, W, c);
    if (r < 0.0f) return (u8)((1u << nl) - 1u); /* unknown bounds: conservative lit */
    const f32 wx = c[0], wy = c[1], wz = c[2];
    u8 mask = 0;
    for (u32 l = 0; l < nl; l++) {
        const f32 *L = lights[l];
        f32 dx = wx - L[0], dy = wy - L[1], dz = wz - L[2], rr = r + L[3];
        if (dx * dx + dy * dy + dz * dz < rr * rr) mask |= (u8)(1u << l);
    }
    return mask;
}

static inline int osk_actor_pl_sphere_hit(const f32 mesh_sphere[4], const f32 *W,
                                          const f32 (*lights)[9], u32 nl) {
    return osk_actor_pl_sphere_mask(mesh_sphere, W, lights, nl) != 0;
}

#ifdef __cplusplus
}
#endif

#endif
