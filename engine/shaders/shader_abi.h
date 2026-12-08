/* OpenSK-Vita shader ABI (owner: Agent E). Shared by gfx C code and the Cg sources.
 *
 * C side : #include "shaders/shader_abi.h"
 * Cg side: inc_common.cg does `#define OSK_ABI_CG 1` then includes this file, so every slot index
 *          below is a single source of truth. Everything C-only is under #ifndef OSK_ABI_CG.
 *
 * ---------------------------------------------------------------------------------------------
 * UNIFORM MODEL (three sources, chosen so a draw uploads as few bytes as possible)
 *
 *   BUFFER[0]  OskShFrame     per frame, 64 float4 (1 KiB). Written once per frame into a
 *                             GPU-visible ring, bound with sceGxmSetVertexUniformBuffer(ctx, 0, p)
 *                             AND sceGxmSetFragmentUniformBuffer(ctx, 0, p) (same memory).
 *   BUFFER[1]  OskShMaterial  per material, 8 float4 (128 B). Built ONCE when a mesh/terrain is
 *                             created (OskMaterial + the mesh's pos_scale/pos_bias) and kept in GPU
 *                             memory next to the mesh; rebinding is a pointer set, no copy.
 *                             Bound to vertex AND fragment buffer 1.
 *   default    uModel[3]      the ONLY per-draw upload: 3 float4 = 48 B into the vertex default
 *                             uniform buffer (sceGxmReserveVertexDefaultUniformBuffer). Fragment
 *                             programs have no default-buffer uniforms at all.
 *
 * SPACE: "camera-relative world" (CRW). uModel is the reference's 3x4 world matrix with the
 * camera position subtracted from its translation column (row-major, column vectors, D-006):
 *     uModel[r] = { W[r][0], W[r][1], W[r][2], W[r][3] - cam_pos[r] }
 * and frame.viewProj is view_proj * translate(+cam_pos). This keeps vertex maths small-valued
 * (fp32 jitter-free at 250k units from the origin) and makes distance = length(position).
 * Positions are dequantised in the shader with the material block's posScale/posBias
 * (mesh.h: p = q.xyz * pos_scale + pos_bias), so uModel never contains the quantisation scale
 * and normals can be transformed by uModel's 3x3 (uniform-scale refs; shaders renormalise).
 *
 * ---------------------------------------------------------------------------------------------
 * VERTEX ATTRIBUTES (names = Cg parameter names; formats = SceGxmVertexAttribute.format)
 *   aPos      s16 x4  SCE_GXM_ATTRIBUTE_FORMAT_S16 (NOT normalised: the shader sees the integer
 *                     value, matching mesh.h's dequantisation formula), offset 0, w ignored
 *   aNormal   s8  x4  S8N   offset 8
 *   aUV       f16 x2  F16   offset 12 (STATIC/NM)
 *   aColor    u8  x4  U8N   offset 16 (STATIC/NM), 12 (TERRAIN)
 *   aTangent  s8  x4  S8N   offset 20 (STATIC_NM, SKINNED), w = bitangent sign
 *   aWeights  u8  x4  U8N   stream 1 (terrain splat weights of layers 1..4, world.h);
 *                           SKINNED: offset 28, bone weights (sum to 255/255)
 *   aBones    u8  x4  U8    offset 24 (SKINNED), palette indices, NOT normalised (shader sees 0..63)
 *   UI:  aPos f32 x2 (pixels) offset 0, aUV f32 x2 offset 8, aColor u8 x4 offset 16 (stride 20)
 *
 * TEXTURE UNITS (fragment samplers; non-dependent reads only unless noted)
 *   0 diffuse / terrain layer 0 (base) / sky cloud layer 0 / water normals / UI / effect base
 *   1 normal map / terrain layer 1 / cloud layer 1 / effect palette (dependent read, effect_pal*_f)
 *   2 glow (reserved) / terrain layer 2
 *   3 terrain layer 3
 *   4 terrain layer 4
 */
#ifndef OSK_SHADER_ABI_H
#define OSK_SHADER_ABI_H

#define OSK_SHADER_ABI_VERSION 1

/* ---- buffer indices ---- */
#define OSK_UB_FRAME 0
#define OSK_UB_MATERIAL 1

/* ---- OskShFrame float4 slots (BUFFER[0]) ---- */
#define OSK_F_VIEWPROJ 0      /* 0..3: rows of camera-relative view_proj */
#define OSK_F_SUN_DIR 4       /* xyz towards the sun (world, unit), w 0 */
#define OSK_F_SUN_COLOR 5     /* rgb directional colour * exposure, w 0 */
#define OSK_F_AMBIENT 6       /* 6..8: directional ambient, amb.c = dot(row_c, float4(n, 1)) */
#define OSK_F_FOG_NEAR 9      /* rgb fog near colour (Skyrim FogNearColor) */
#define OSK_F_FOG_FAR 10      /* rgb fog far colour (FogFarColor) */
#define OSK_F_FOG_PARAMS 11   /* x near/(far-near), y 1/(far-near), z power, w max (Skyrim FogParam) */
#define OSK_F_WIND 12         /* x tree time phase (seconds * speed), y 0, z 0, w seconds */
#define OSK_F_CAM_POS 13      /* xyz absolute camera position, w 0 */
#define OSK_F_SKY_COLOR 14    /* 14..16: sky BlendColor rows (weights = sky dome vertex colour rgb) */
#define OSK_F_SKY_PARAMS 17   /* x sky brightness (Skyrim VParams.x), y sun disc cos-inner,
                                  z sun disc cos-outer, w sun glow strength */
#define OSK_F_SUN_DISC 18     /* rgb sun disc colour, w glow exponent */
#define OSK_F_CLOUD_UV 19     /* xy cloud layer 0 scroll offset, zw layer 1 (already * time) */
#define OSK_F_CLOUD0 20       /* rgb cloud layer 0 colour, a layer alpha */
#define OSK_F_CLOUD1 21       /* rgb cloud layer 1 colour, a layer alpha */
#define OSK_F_GRADE 22        /* 22..24: affine colour grade rows, out.c = dot(row_c, float4(c, 1)) */
#define OSK_F_SCREEN 25       /* UI: x 2/width, y -2/height, z -1, w +1 (pixels -> NDC) */
#define OSK_F_POINT_LIGHT 26  /* 26..33: 4 point lights x {pos (CRW xyz, w 1/radius), colour rgb} */
#define OSK_F_SUN_DISC_DIR 34 /* xyz sun/moon disc direction (world, unit; OskFrameView.sun_disc_dir), w 0 */
#define OSK_F_COUNT 64        /* reserved size (1 KiB) */
#define OSK_MAX_POINT_LIGHTS 4
/* Skinned programs: palette uBones[OSK_SKIN_PALETTE * 3] (3x4 rows per bone, skin space -> object space)
 * in the VERTEX DEFAULT uniform buffer, written per draw after uModel (osk/skin.h OSK_SKIN_MAX_PALETTE). */
#define OSK_SKIN_PALETTE 64

/* ---- OskShMaterial float4 slots (BUFFER[1]) ---- */
#define OSK_M_POS_SCALE 0     /* xyz mesh pos_scale, w 0 */
#define OSK_M_POS_BIAS 1      /* xyz mesh pos_bias, w 1 (so p = aPos*scale + bias has w = 1) */
#define OSK_M_EMIT 2          /* rgb emissive * multiplier (Skyrim EmitColor), a material alpha */
#define OSK_M_SPEC 3          /* rgb specular colour * strength (SpecularColor * MaterialData.y), a glossiness */
#define OSK_M_PARAMS 4        /* x alpha ref (0..1), y tree sway amplitude, z soft-light wrap,
                                  w rim power (Skyrim LightingEffectParams.xy).
                                  Effects: y = 1 when OSK_MAT_PALETTE_ALPHA (alpha from the palette) */
#define OSK_M_UV 5            /* xy uv scale, zw uv offset */
#define OSK_M_EXTRA0 6        /* class specific, see below */
#define OSK_M_EXTRA1 7
#define OSK_M_COUNT 8
/* Terrain quadrant block: EXTRA0/EXTRA1 = rows mapping float4(q.xyz, 1) to layer uv (u, v).
 * Water block: EMIT = shallow rgb + fresnel R0, SPEC = deep rgb + min alpha,
 *              PARAMS = reflection rgb + reflection amount, UV = (layer 0 tile scale, layer 1 tile scale, 0, 0),
 *              EXTRA0 = normal scroll velocity in uv/s (layer0 xy, layer1 zw; water_v multiplies by WIND.w),
 *              EXTRA1 = x spec power, y normal amplitude, z sun spec scale, w 0.
 *              Filled from the OSKQ water type (W2, gfx_resource.c water_block) when the table is set.
 * Tree LOD block (treelod_v): EXTRA0.x = max half width of the block's billboards (units).
 * Grass block (grass_v): EXTRA0.x = fade_end / fade_band, EXTRA0.y = 1 / fade_band. */

/* ---- shader programs (GXP blob names = file stem; osk_shader_blob("lit_v", &size)) ---- */
#define OSK_PROGRAM_LIST(X)                                                                          \
    X(lit_v) X(lit_pl4_v) X(foliage_v) X(foliage_pl4_v) X(lod_v) X(lit_f) X(lit_at_f)                \
    X(litnm_v) X(litnm_spec_v) X(litnm_pl2_v) X(litnm_f) X(litnm_spec_f) X(litnm_pl2_f)              \
    X(terrain_v) X(terrain_f) X(lodmsn_v) X(lodmsn_f)                                                \
    X(sky_v) X(sky_f) X(skycloud_v) X(skycloud_f) X(water_v) X(water_f)                              \
    X(effect_v) X(effect_f) X(effect_add_f) X(effect_at_f) X(effect_pal_f) X(effect_pal_add_f) X(blob_f) X(ui_v) X(ui_f)                 \
    X(lit_skin_v) X(lit_skin_pl4_v) X(litnm_skin_v) X(litnm_skin_pl2_v) X(treelod_v) X(grass_v)

/* Valid vertex -> fragment pairings (varyings match exactly):
 *   lit_v | lit_pl4_v | lod_v             -> lit_f (opaque) | lit_at_f (alpha test)
 *   treelod_v | grass_v (W2)              -> lit_at_f
 *   foliage_v | foliage_pl4_v             -> lit_at_f (or lit_f for opaque bark)
 *   litnm_v -> litnm_f, litnm_spec_v -> litnm_spec_f, litnm_pl2_v -> litnm_pl2_f
 *   terrain_v -> terrain_f, lodmsn_v -> lodmsn_f
 *   sky_v -> sky_f, skycloud_v -> skycloud_f, water_v -> water_f
 *   effect_v -> effect_f | effect_add_f | effect_at_f | effect_pal_f | effect_pal_add_f | blob_f, ui_v -> ui_f
 *   lit_skin_v | lit_skin_pl4_v -> lit_f | lit_at_f, litnm_skin_v -> litnm_f,
 *   litnm_skin_pl2_v -> litnm_pl2_f   (OSK_VF_SKINNED)
 * Sampler parameter names: uDiffuse, uNormal, uLayer0..4, uCloud0/1, uNormals, uBase, uPalette, uTex. */

#ifndef OSK_ABI_CG
#include <osk/types.h>

typedef struct OskShFrame {
    f32 v[OSK_F_COUNT][4];
} OskShFrame;

typedef struct OskShMaterial {
    f32 v[OSK_M_COUNT][4];
} OskShMaterial;

OSK_STATIC_ASSERT(sizeof(OskShFrame) == 1024, "OskShFrame size");
OSK_STATIC_ASSERT(sizeof(OskShMaterial) == 128, "OskShMaterial size");

/* Per-draw default uniform (vertex): name and size. */
#define OSK_U_MODEL "uModel"
#define OSK_U_MODEL_VEC4 3
#endif

#endif
