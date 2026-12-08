/* OSKM GPU-ready mesh payload v1 (contract v1.3: material/submesh flags only, layout unchanged; v1.5 (T-E6): optional
 * per-mesh LOD index ranges, see OskMeshLodTable below, layout of the base sections unchanged; v1.6 (T-CHARS): shader
 * class FACEGEN + SKIN/HAIR tint bytes, layout unchanged). CONTRACT FILE.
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
 *
 * [v1.5] Optional LOD levels (OskMeshHeader.flags & OSK_MESH_F_LODS, static meshes only):
 *   u16 LOD indices                     @ after the base indices (inside the payload, GPU-visible like them)
 *   OskMeshLodTable + ranges            @ header.reserved[0] (16-byte aligned)
 * A level re-uses the submesh's vertices (same vertex_first / vertex_count / material); only the index range
 * differs. header.index_count keeps counting the base indices, so readers that ignore LODs see v1 unchanged.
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
    OSK_MAT_MODEL_SPACE_NORMALS = 1u << 16, /* normal map is model-space (_msn), no tangents */
    /* ---- contract v1.3 (B5, 2026-12-08): fields marked [v1.3] below; layout sizes unchanged ---- */
    OSK_MAT_REFRACTION = 1u << 17,      /* refraction-only surface (SLSF1 Refraction, bit 15, on a lighting shader, or
                                           diffuse == normal map; e.g. campfire/torch/forge heat shimmer). Skyrim draws it
                                           only as a screen-space distortion: a runtime without a distortion pass must
                                           SKIP it. env_scale = refraction strength. */
    OSK_MAT_EFFECT_FALLOFF = 1u << 18,  /* EFFECT, SLSF1 Use_Falloff: specular[0..3] = falloff start, falloff stop
                                           (cosines of the view angle, compared with |dot(N, V)|), start opacity, stop
                                           opacity. f = sat((|N.V| - stop) / (start - stop));
                                           alpha *= lerp(stop_opacity, start_opacity, f). (Formula from community
                                           reconstructions of Skyrim's effect shader, not verified on LE binaries.) */
    OSK_MAT_SOFT_EFFECT = 1u << 19,     /* EFFECT, SLSF1 Soft_Effect: soft-particle depth fade,
                                           alpha *= sat((scene_depth - frag_depth) / param_h[0]) (units) */
    OSK_MAT_EFFECT_LIT = 1u << 20,      /* EFFECT, SLSF2 Effect_Lighting: colour *= lerp(1, scene light (ambient + sun),
                                           effect_lighting / 255) */
    OSK_MAT_PALETTE_COLOR = 1u << 21,   /* EFFECT, greyscale-to-palette colour: rgb comes from the palette texture
                                           (key in env_mask_key) indexed by the source texture's grey value (u);
                                           v = base colour red (vertex colour x BaseColor x scale; community
                                           reconstruction, unverified on LE binaries) */
    OSK_MAT_PALETTE_ALPHA = 1u << 22,   /* EFFECT, greyscale-to-palette alpha: alpha from the palette, same lookup */
    OSK_MAT_SOFT_LIGHT = 1u << 23,      /* LIT, SLSF2 Soft_Lighting: wrap term, param_h[0] = LightingEffect1 */
    OSK_MAT_RIM_LIGHT = 1u << 24,       /* LIT, SLSF2 Rim_Lighting: rim power param_h[1] = LightingEffect2 */
    OSK_MAT_SHADER_ANIM = 1u << 25      /* the shader property has a controller (UV scroll, colour/alpha fade, e.g.
                                           clouds, fire). Stored values are the rest state. */
};

/* OskMaterial.clamp_mode bits (0 = wrap S and T, the common case). From Skyrim's TextureClampMode v
 * (0 clampS/clampT, 1 clampS/wrapT, 2 wrapS/clampT, 3 wrapS/wrapT): CLAMP_S = !(v & 2), CLAMP_T = !(v & 1). */
enum { OSK_CLAMP_S = 1u << 0, OSK_CLAMP_T = 1u << 1 };

/* OskSubmesh.flags */
enum {
    OSK_SUBMESH_BILLBOARD = 1u << 0, /* came from NiBillboardNode: geometry stored static, runtime may face camera */
    OSK_SUBMESH_ANIMATED = 1u << 1,  /* [v1.3] the shape or an ancestor node has a controller (transform/visibility/
                                        morph, NiBSAnimationNode; e.g. birds, bats, catapult arms, shrine rings,
                                        sharpening wheels): stored at the bind pose. Sequence managers alone (doors,
                                        chests: NiControllerManager / NiMultiTargetTransformController) do not set
                                        it. Informational: draw at the bind pose unless the runtime animates it. */
    OSK_SUBMESH_SKIN_BAKED = 1u << 2 /* [v1.3] from a skinned shape in a static NIF (pine-tree wind bones, cloth
                                        banners, cobwebs, dead animals): baked at the skin BIND pose into static
                                        geometry. Draw as static. */
};

/* Shapes the converter DROPS since v1.3 (never drawn by Skyrim in game, counted in meshes_report):
 *  - shapes named "EditorMarker*" or under such a node (Creation Kit previews: furniture horses/drivers, FX bird
 *    and pine-dropping volumes, cloud placement beams, critter paths);
 *  - shapes referenced by a NiPSysMeshEmitter (particle emitter source meshes).
 * Particle systems (NiParticleSystem) were never converted. */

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
    OSK_SHADER_LOD = 8,      /* distant LOD (.btr/.bto), cheapest path */
    OSK_SHADER_FACEGEN = 9   /* [v1.6] BSLightingShaderProperty type 4 (FaceGen head) WITH a FaceGen tint texture (texture
                                set slot 6): glow_key = facetint texture, env_key = detail map (slot 3, 0 = none), see
                                "[v1.6] actor shading" below. Type 4 without a tint texture keeps LIT / LIT_NM. */
} OskShaderClass;

/* ---- [v1.6] actor shading (T-CHARS, 2026-12-09) ----
 * Shader classes SKIN (BSLightingShaderProperty type 5, skin tint) and HAIR (type 6, hair tint) store the NIF's tint colour
 * (nif.xml "Skin Tint Color" / "Hair Tint Color", Color3) as bytes min(round(c * 128), 255) (range 0 .. 1.99: FaceGen hair
 * tints are 2 * the NPC's HCLF colour / 255, so light hair exceeds 1) in the three u8 fields after clamp_mode, which are
 * EFFECT / SKY only otherwise: effect_lighting = r, sky_object = g, sky_layer = b (osk_material_tint).
 * Converters before v1.6 wrote 0, 0, 0 there; readers treat 0,0,0 as "no tint" (white).
 * Shading (reconstruction of Skyrim's BSLightingShader, Community Shaders package/Shaders/Lighting.hlsl):
 *   HAIR     base.rgb *= lerp(1, tint, vertex colour green)  (the vertex colour is the tint mask, not a multiplier)
 *   SKIN     base.rgb = c*c + 2*T*c*(1 - c)  (FACEGEN_RGB_TINT, overall ~1.01 scale dropped), T = the ACTOR's skin colour
 *            (NPC_ QNAM, per draw); the NIF value (white on vanilla bodies) is NOT used as T.
 *   FACEGEN  base.rgb = (c*c + 2*t*c*(1 - c)) * detail, t = facetint texture, detail = 3.984375 * (detail map + 1/255)
 *            (1 without a detail map). */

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
    u8 effect_lighting; /* [v1.3] EFFECT: BSEffectShaderProperty lighting influence 0..255 (see OSK_MAT_EFFECT_LIT).
                           [v1.6] SKIN / HAIR: tint red (osk_material_tint) */
    u8 sky_object;     /* [v1.3] SKY (BSSkyShaderProperty) sky object type: 0 texture, 1 sun glare, 2 sky (dome),
                          3 clouds, 5 stars, 7 moon/stars mask; [v1.6] SKIN / HAIR: tint green; 0 otherwise */
    u8 sky_layer;      /* [v1.3] SKY clouds (sky_object 3): index of the cloud shape in scene-graph order within the
                          NIF (meshes/sky/clouds.nif: 29 shapes "01_CDUpper_04" .. "15_...", sorted by name = 29
                          WTHR cloud layers ?0TX, OskEnvCloud.layer 0..28). Shape index == WTHR layer is inferred
                          from the matching count, not verified in game. [v1.6] SKIN / HAIR: tint blue. 0 otherwise. */
    u16 param_h[2];    /* [v1.3] half floats. LIT/LIT_NM/FOLIAGE/SKIN/HAIR: [0] LightingEffect1 (soft-light wrap),
                          [1] LightingEffect2 (rim power), always stored (OSK_MAT_SOFT_LIGHT / RIM_LIGHT say whether
                          Skyrim enables the term). EFFECT: [0] soft falloff depth (units), [1] 0. */
} OskMaterial;
OSK_STATIC_ASSERT(sizeof(OskMaterial) == 112, "OskMaterial size");

/* [v1.6] SKIN / HAIR tint colour (see "[v1.6] actor shading"); white for other classes and pre-v1.6 data. */
static inline void osk_material_tint(const OskMaterial *m, f32 rgb[3]) {
    if ((m->shader_class == OSK_SHADER_SKIN || m->shader_class == OSK_SHADER_HAIR) &&
        (m->effect_lighting | m->sky_object | m->sky_layer)) {
        rgb[0] = m->effect_lighting / 128.0f;
        rgb[1] = m->sky_object / 128.0f;
        rgb[2] = m->sky_layer / 128.0f;
    } else {
        rgb[0] = rgb[1] = rgb[2] = 1.0f;
    }
}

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

/* ---- [v1.5] per-mesh LOD levels (T-E6, 2026-12-08) ----
 * Built offline by the converter (meshoptimizer simplification of each submesh's index list over the same vertices,
 * vertex-cache optimised). OskMeshHeader.flags & OSK_MESH_F_LODS => header.reserved[0] = payload offset of an
 * OskMeshLodTable (never set together with OSK_MESH_F_SKINNED, whose reserved[0] is the skin header). After the
 * table: OskMeshLodRange ranges[level_count][submesh_count]; index_first is into the same u16 index array as the
 * base submeshes (header.index_offset), indices relative to OskSubmesh.vertex_first.
 * error[l] = largest object-space geometric deviation (Skyrim units, before the ref's scale) of level l + 1 from
 * full detail, the same value for every submesh so they switch together. A renderer may draw level l + 1 when
 * error[l] * ref_scale * proj_scale / distance (projected error in pixels) is below its threshold. error[] is
 * non-decreasing. A level whose range has index_count 0 draws nothing for that submesh. */
#define OSK_MESH_F_LODS 0x0002u     /* OskMeshHeader.flags (OSK_MESH_F_SKINNED = 0x0001 in skin.h) */
#define OSK_MESH_LOD_MAGIC OSK_FOURCC('O', 'S', 'K', 'D')
#define OSK_MESH_MAX_LODS 2

typedef struct OskMeshLodTable {
    u32 magic;          /* OSK_MESH_LOD_MAGIC */
    u16 level_count;    /* 1..OSK_MESH_MAX_LODS */
    u16 submesh_count;  /* == header.submesh_count */
    f32 error[OSK_MESH_MAX_LODS]; /* object-space error of level 1..level_count (units); unused entries 0 */
    u32 reserved[2];
} OskMeshLodTable;      /* 24 B, followed by OskMeshLodRange[level_count * submesh_count] */
OSK_STATIC_ASSERT(sizeof(OskMeshLodTable) == 24, "OskMeshLodTable size");

typedef struct OskMeshLodRange {
    u32 index_first;    /* into the mesh index array */
    u32 index_count;    /* multiple of 3 */
} OskMeshLodRange;
OSK_STATIC_ASSERT(sizeof(OskMeshLodRange) == 8, "OskMeshLodRange size");

#endif
