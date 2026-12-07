/* OSKM GPU-ready mesh payload v1. CONTRACT FILE.
 *
 * Payload layout (offsets from payload start, every section 16-byte aligned):
 *   OskMeshHeader
 *   OskSubmesh[submesh_count]          @ submesh_offset
 *   OskMaterial[material_count]        @ material_offset
 *   vertex data (vertex_count*stride)  @ vertex_offset   -> uploaded/mapped for GPU as-is
 *   u16 indices[index_count]           @ index_offset    -> uploaded/mapped for GPU as-is
 *
 * One mesh = one converted NIF (all static geometry under the root, transforms baked into
 * object space). Each submesh = one draw: one material, one contiguous index range, indices are
 * RELATIVE to submesh.vertex_first (so meshes with > 65535 vertices split into several submeshes;
 * the renderer offsets the vertex stream pointer by vertex_first*stride).
 * Triangle lists only, vertex-cache optimised by the converter.
 */
#ifndef OSK_MESH_H
#define OSK_MESH_H

#include "types.h"

#define OSK_MESH_MAGIC OSK_FOURCC('O', 'S', 'K', 'M')
#define OSK_MESH_VERSION 1

typedef enum OskVertexFormat {
    /* STATIC (stride 20):
     *   +0  s16 pos[4]   object position quantised: p = q.xyz * header.pos_scale + header.pos_bias (w = 0)
     *   +8  s8  nrm[4]   normalised normal xyz (/127), w = 0
     *   +12 f16 uv[2]    texcoord 0 (half float, may exceed [0,1] for tiling)
     *   +16 u8  col[4]   vertex colour RGBA (normalised); 255,255,255,255 when the NIF has none */
    OSK_VF_STATIC = 1,
    /* STATIC_NM (stride 24): STATIC + at +20 s8 tan[4] (tangent xyz, w = bitangent sign * 127) */
    OSK_VF_STATIC_NM = 2,
    /* SKINNED (stride 32): STATIC_NM + at +24 u8 bone_idx[4], +28 u8 bone_wt[4] (normalised).
     * bone indices index the submesh's bone palette (reserved for Milestone 5). */
    OSK_VF_SKINNED = 3,
    /* TERRAIN (stride 16):
     *   +0  s16 pos[4]   xyz quantised against OskTerrainHeader scale/bias, w = 0
     *   +8  s8  nrm[4]   normal xyz, w = 0
     *   +12 u8  col[4]   LAND vertex colour rgb, a = 255
     * splat weights live in a separate stream, see world.h. */
    OSK_VF_TERRAIN = 4
} OskVertexFormat;

static inline u32 osk_vertex_stride(u32 fmt) {
    switch (fmt) {
    case OSK_VF_STATIC: return 20;
    case OSK_VF_STATIC_NM: return 24;
    case OSK_VF_SKINNED: return 32;
    case OSK_VF_TERRAIN: return 16;
    default: return 0;
    }
}

/* Material flags (derived from BSLightingShaderProperty / BSEffectShaderProperty / NiAlphaProperty). */
enum {
    OSK_MAT_ALPHA_TEST = 1u << 0,   /* alpha_ref valid */
    OSK_MAT_ALPHA_BLEND = 1u << 1,  /* blend_src/blend_dst valid; drawn in the translucent pass */
    OSK_MAT_TWO_SIDED = 1u << 2,
    OSK_MAT_VERTEX_COLOR = 1u << 3, /* multiply diffuse by vertex colour */
    OSK_MAT_VERTEX_ALPHA = 1u << 4,
    OSK_MAT_NORMAL_MAP = 1u << 5,   /* normal_key valid */
    OSK_MAT_GLOW = 1u << 6,         /* glow_key valid or emissive used */
    OSK_MAT_ENV_MAP = 1u << 7,      /* env_key (cube) + env_mask_key */
    OSK_MAT_SPECULAR = 1u << 8,
    OSK_MAT_EFFECT = 1u << 9,       /* BSEffectShaderProperty (unlit FX) */
    OSK_MAT_TREE_ANIM = 1u << 10,   /* vertex colour alpha drives wind sway */
    OSK_MAT_DECAL = 1u << 11,
    OSK_MAT_NO_ZWRITE = 1u << 12,
    OSK_MAT_SKY = 1u << 13,
    OSK_MAT_WATER = 1u << 14,
    OSK_MAT_HAS_SKIN_TINT = 1u << 15,
    OSK_MAT_MODEL_SPACE_NORMALS = 1u << 16 /* normal map is model-space (_msn), no tangents */
};

/* OskMaterial.clamp_mode bits (0 = wrap S and T, the common case). From Skyrim's TextureClampMode v
 * (0 clampS/clampT, 1 clampS/wrapT, 2 wrapS/clampT, 3 wrapS/wrapT): CLAMP_S = !(v & 2), CLAMP_T = !(v & 1). */
enum { OSK_CLAMP_S = 1u << 0, OSK_CLAMP_T = 1u << 1 };

/* OskSubmesh.flags */
enum { OSK_SUBMESH_BILLBOARD = 1u << 0 /* came from NiBillboardNode: geometry stored static, runtime may face camera */ };

/* Coarse shader class, picks the GXP program family (see engine/shaders). */
typedef enum OskShaderClass {
    OSK_SHADER_LIT = 0,      /* default BSLightingShader */
    OSK_SHADER_LIT_NM = 1,   /* normal mapped */
    OSK_SHADER_FOLIAGE = 2,  /* alpha-tested, two-sided, wind */
    OSK_SHADER_EFFECT = 3,   /* unlit / additive FX */
    OSK_SHADER_SKIN = 4,
    OSK_SHADER_HAIR = 5,
    OSK_SHADER_WATER = 6,
    OSK_SHADER_SKY = 7,
    OSK_SHADER_LOD = 8       /* distant LOD (.btr/.bto), cheapest path */
} OskShaderClass;

typedef struct OskMaterial {
    u64 diffuse_key;   /* texture key (osk_path_key of the .dds path), 0 = none (white) */
    u64 normal_key;
    u64 glow_key;
    u64 env_key;
    u64 env_mask_key;
    u32 flags;         /* OSK_MAT_* */
    u8 shader_class;   /* OskShaderClass */
    u8 alpha_ref;      /* 0..255 */
    u8 blend_src;      /* NiAlphaProperty src blend (0..10, NiAlphaProperty::AlphaFunction) */
    u8 blend_dst;
    f32 uv_offset[2];
    f32 uv_scale[2];
    f32 emissive[4];   /* rgb, multiplier */
    f32 specular[4];   /* rgb, glossiness */
    f32 alpha;         /* material alpha */
    f32 env_scale;
    u8 clamp_mode;     /* OSK_CLAMP_* bits, 0 = wrap both */
    u8 reserved_b[3];
    u32 reserved;
} OskMaterial;
OSK_STATIC_ASSERT(sizeof(OskMaterial) == 112, "OskMaterial size");

typedef struct OskSubmesh {
    u32 vertex_first;   /* first vertex of this submesh's range */
    u32 vertex_count;   /* <= 65536 */
    u32 index_first;    /* first index in the mesh index array */
    u32 index_count;    /* multiple of 3 */
    u16 material;       /* index into OskMaterial[] */
    u16 flags;          /* OSK_SUBMESH_* */
    f32 sphere[4];      /* object-space bounding sphere (xyz, r) */
} OskSubmesh;
OSK_STATIC_ASSERT(sizeof(OskSubmesh) == 36, "OskSubmesh size");

typedef struct OskMeshHeader {
    u32 magic;          /* OSK_MESH_MAGIC */
    u16 version;        /* OSK_MESH_VERSION */
    u16 vertex_format;  /* OskVertexFormat */
    u32 vertex_count;
    u32 index_count;
    u16 submesh_count;
    u16 material_count;
    u16 vertex_stride;
    u16 flags;
    f32 bounds_min[3];  /* object-space AABB, Skyrim units */
    f32 bounds_max[3];
    f32 sphere[4];
    f32 pos_scale[3];   /* dequantisation, see OSK_VF_STATIC */
    f32 pos_bias[3];
    u32 submesh_offset;
    u32 material_offset;
    u32 vertex_offset;
    u32 index_offset;
    u32 reserved[2];
} OskMeshHeader;
OSK_STATIC_ASSERT(sizeof(OskMeshHeader) == 112, "OskMeshHeader size");

#endif
