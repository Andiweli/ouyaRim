/* Landscape payloads, contract v1.4 (Agent B6, 2026-12-08): tree LOD billboards (OSKB), water types (OSKQ),
 * procedural grass descriptions (OSKG). CONTRACT FILE. Additive: no existing layout changes (world.h v1.4 only
 * names reserved fields). All payloads live in the world pak of their worldspace (world_<ws>.osk; interiors.osk for
 * interior water), pak entry type OSK_ASSET_WORLD, little-endian, used in place after one read; every offset is from
 * the payload start and 16-byte aligned. Format facts: tools/oskc/B6_FORMAT_NOTES.md.
 */
#ifndef OSK_LANDSCAPE_H
#define OSK_LANDSCAPE_H

#include "hash.h"
#include "pak.h"
#include "types.h"

/* =====================================================================================================
 * Tree LOD (Skyrim meshes/terrain/<ws>/trees/<ws>.4.X.Y.btt + <ws>.lst + textures/terrain/<ws>/trees/<ws>treelod.dds)
 *
 * One OSKB payload per .btt block (Skyrim LE ships level 4 only: 4x4 cells). Indexed by the world index as
 * OskWorldLodEntry kind 2 (level, grid_x/y = SW cell; mesh_key = the OSKB key below).
 *
 * Drawing (how Skyrim LE draws them: camera-facing quads that turn about world Z; a crossed-quad pair rotated by
 * `rot` is an acceptable cheaper alternative on Vita):
 *   quad width  = type.width  * scale, centred on pos.xy
 *   quad height = type.height * scale, bottom edge at pos.z (pos = the tree reference's position = its base)
 *   texcoords: (uv_min.x, uv_max.y) bottom-left .. (uv_max.x, uv_min.y) top-right (v grows downward in the atlas,
 *   uv_min.y is the top of the tree). Alpha-tested (the atlas has alpha; use ref 0.5), no normal map; light it as
 *   foliage with a fixed up-facing normal (ambient + sun).
 *   Hide instances inside cells that show full-detail references (OskTreeLodCell ranges make that a per-cell skip).
 * Measured placement/orientation facts and the instance semantics are in B6_FORMAT_NOTES.md.
 * ===================================================================================================== */
#define OSK_TREELOD_MAGIC OSK_FOURCC('O', 'S', 'K', 'B')
#define OSK_TREELOD_VERSION 1
#define OSK_TREELOD_KIND OSK_FOURCC('T', 'L', 'O', 'D')

/* key = osk_synth_key(OSK_ASSET_WORLD, lod_world_form_id, OSK_TREELOD_KIND + level, (u16)x | (u16)y << 16) */
static inline u64 osk_treelod_key(u32 lod_world, u32 level, s32 grid_x, s32 grid_y) {
    return osk_synth_key(OSK_ASSET_WORLD, lod_world, OSK_TREELOD_KIND + level,
                         (u32)(u16)(s16)grid_x | ((u32)(u16)(s16)grid_y << 16));
}

typedef struct OskTreeLodType { /* one billboard of the atlas (= one .lst entry) */
    f32 width, height;          /* world units at scale 1 */
    f32 uv_min[2], uv_max[2];   /* atlas rectangle (may exceed [0,1] by < 0.001 in the source; clamp) */
    u32 lst_index;              /* index in the source .lst (traceability) */
    u32 reserved;
} OskTreeLodType;               /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskTreeLodType) == 32, "OskTreeLodType size");

typedef struct OskTreeLodInstance {
    f32 pos[3];                 /* world-space base of the tree (= the TREE REFR position, verified to 0.001 units) */
    u16 type;                   /* index into this block's OskTreeLodType[] */
    u8 rot;                     /* the .btt instance's 4th float ([0, 2pi)) quantised to 256 steps per turn. It is NOT the
                                   reference's z rotation (uniformly unrelated over 705 matched refs); meaning unknown, use
                                   it only to vary crossed quads */
    u8 scale_q;                 /* reference scale * 64 (1..255); equals the REFR XSCL (max error 0.0075, 705 refs) */
} OskTreeLodInstance;           /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskTreeLodInstance) == 16, "OskTreeLodInstance size");

typedef struct OskTreeLodCell { /* instances of one exterior cell: instance[first .. first + count) */
    s16 grid_x, grid_y;
    u32 first;
    u32 count;
} OskTreeLodCell;               /* 12 B */
OSK_STATIC_ASSERT(sizeof(OskTreeLodCell) == 12, "OskTreeLodCell size");

typedef struct OskTreeLodHeader {
    u32 magic;                  /* OSK_TREELOD_MAGIC */
    u16 version;
    u16 flags;
    u32 world_form_id;          /* the LOD world (Tamriel for WhiterunWorld) */
    s16 grid_x, grid_y;         /* SW cell of the block */
    u32 level;                  /* cells per side (4) */
    u64 atlas_key;              /* texture key of the billboard atlas (OSKT in textures.osk) */
    f32 bounds_min[3];          /* world AABB of all billboards (pos +- width/2, z .. z + height) */
    f32 bounds_max[3];
    u32 type_count, type_offset;         /* OskTreeLodType[] (only the types this block uses) */
    u32 instance_count, instance_offset; /* OskTreeLodInstance[], sorted by cell (grid_y, grid_x), then type */
    u32 ref_offset;                      /* u32 ref_form_id[instance_count] (parallel; TREE refs, load-order resolved) */
    u32 cell_count, cell_offset;         /* OskTreeLodCell[], sorted by (grid_y, grid_x) */
    u32 reserved[3];
} OskTreeLodHeader;             /* 96 B */
OSK_STATIC_ASSERT(sizeof(OskTreeLodHeader) == 96, "OskTreeLodHeader size");

/* =====================================================================================================
 * Water types (WATR) + world water settings. One OSKQ payload per world pak:
 *   key = osk_synth_key(OSK_ASSET_WORLD, world_form_id, OSK_WATER_KIND, 0)   (interiors.osk: world_form_id = 0)
 * Cells name their water with OskCellHeader.water_form_id (world.h v1.4) at OskCellHeader.water_height when
 * OSK_CELLF_HAS_WATER is set. Distant (LOD) water is drawn by the .btr water shapes (OSK_MAT_WATER) at
 * lod_water_height with lod_water_form_id's parameters.
 * Field sources are Skyrim LE WATR subrecords; DNAM offsets per xEdit wbDefinitionsTES5 (228-byte LE layout). Values
 * are stored as authored; their shading meaning is Skyrim's and is described per field only where it is known.
 * ===================================================================================================== */
#define OSK_WATER_MAGIC OSK_FOURCC('O', 'S', 'K', 'Q')
#define OSK_WATER_VERSION 1
#define OSK_WATER_KIND OSK_FOURCC('W', 'A', 'T', 'R')

static inline u64 osk_water_table_key(u32 world_form_id) {
    return osk_synth_key(OSK_ASSET_WORLD, world_form_id, OSK_WATER_KIND, 0);
}

enum { OSK_WATERF_CAUSES_DAMAGE = 1u << 0 }; /* OskWaterType.flags = WATR FNAM */

typedef struct OskWaterType {
    u32 form_id;
    u8 opacity;                /* ANAM (0..100, default 75) */
    u8 flags;                  /* FNAM, OSK_WATERF_* */
    u8 texture_blend;          /* DNAM@52 (0..100) */
    u8 pad0;
    u8 shallow_color[4];       /* DNAM@40 rgb (a unused) */
    u8 deep_color[4];          /* DNAM@44 */
    u8 reflection_color[4];    /* DNAM@48 */
    f32 fog_above_near, fog_above_far, fog_above_amount;  /* DNAM@32, @36, @132 */
    f32 fog_under_near, fog_under_far, fog_under_amount;  /* DNAM@144, @148, @140 */
    f32 reflectivity;          /* DNAM@20 "Reflectivity Amount" */
    f32 fresnel;               /* DNAM@24 "Fresnel Amount" */
    f32 sun_specular_power;    /* DNAM@16 */
    f32 sun_specular_magnitude;/* DNAM@204 */
    f32 sun_sparkle_power;     /* DNAM@224 */
    f32 sun_sparkle_magnitude; /* DNAM@200 */
    f32 specular_power;        /* DNAM@156 */
    f32 specular_radius;       /* DNAM@164 */
    f32 specular_brightness;   /* DNAM@168 */
    f32 refraction_magnitude;  /* DNAM@152 */
    f32 reflection_magnitude;  /* DNAM@196 */
    f32 noise_falloff;         /* DNAM@96 */
    f32 depth[4];              /* DNAM@208..220: depth weights for reflections, refraction, normals, specular */
    f32 noise_uv_scale[3];     /* DNAM@172..180, per noise layer */
    f32 noise_amplitude[3];    /* DNAM@184..192 */
    f32 noise_wind_dir[3];     /* DNAM@100..108 (as authored; degrees assumed, unverified) */
    f32 noise_wind_speed[3];   /* DNAM@112..120 */
    f32 linear_velocity[3];    /* NAM0 */
    f32 angular_velocity[3];   /* NAM1 */
    u32 pad1;
    u64 noise_texture_key[3];  /* NAM2..NAM4 normal-map noise layers: osk_path_key("textures/..."), 0 = none
                                  (converted into textures.osk as normal maps) */
    u32 image_space_form_id;   /* INAM (underwater image space), 0 = none */
    u32 material_form_id;      /* TNAM (MATT) */
    char editor_id[32];
    u32 reserved[2];
} OskWaterType;                /* 256 B */
OSK_STATIC_ASSERT(sizeof(OskWaterType) == 256, "OskWaterType size");

typedef struct OskWaterHeader {
    u32 magic;                 /* OSK_WATER_MAGIC */
    u16 version;
    u16 flags;                 /* WRLD DATA flags (bit 3 = no LOD water) */
    u32 world_form_id;
    u32 default_water_form_id; /* WRLD NAM2 (parent's when PNAM use-water 0x08), 0 if none */
    u32 lod_water_form_id;     /* WRLD NAM3 (0 if none) */
    f32 lod_water_height;      /* WRLD NAM4 (default_water_height if absent) */
    f32 default_water_height;  /* WRLD DNAM water height */
    u32 type_count, type_offset; /* OskWaterType[], sorted by form_id */
    u32 reserved[7];
} OskWaterHeader;              /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskWaterHeader) == 64, "OskWaterHeader size");

/* =====================================================================================================
 * Procedural grass (GRAS + LTEX grass lists). One OSKG payload per world pak:
 *   key = osk_synth_key(OSK_ASSET_WORLD, world_form_id, OSK_GRASS_KIND, 0)
 * No per-blade instances are stored. A runtime expands grass near the camera from:
 *   - OskGrassCell.set[q][slot]: for terrain quadrant q (OskTerrainHeader quad order) and layer slot (0 = base
 *     texture, 1..4 = layer_keys[1..4] = the terrain weight channels of that quadrant), the OskGrassSet (LTEX grass
 *     list) of the LTEX painted in that slot, 0xFFFF = none;
 *   - per point of a grid around the camera (spacing S, radius R): layer weights w (terrain weights; base = 1 - sum);
 *     ONE uniform roll u per point walks the candidates (slots in order, the set's types in order) accumulating
 *     p = w * t.density / 100 * k and picks the first type with u < sum, so at most one instance per point;
 *     k = 1 keeps Skyrim's per-point probability (sparser than Skyrim when S > 20: budget mode), k =
 *     (S / OSK_GRASS_SKYRIM_SPACING)^2 approximates Skyrim's instance count (density-matched mode). Reject by slope
 *     (min/max_slope vs. the terrain normal's angle from vertical, degrees)
 *     and by water (units_from_water / water_mode vs. the cell water height), jitter by position_range, random
 *     scale 1 +- height_range (uniform when flag UNIFORM_SCALE), random z rotation, tint by color_range, tilt to the
 *     terrain normal when FIT_TO_SLOPE; random numbers from OskGrassCell.seed (osk_fnv1a64 of {world, gx, gy}) and the
 *     point's integer coordinates within the cell, so grass is stable while the camera moves. The reference
 *     implementation is tools/oskview (draw_grass). Density semantics (percent per 20-unit candidate point) are an
 *     assumption, not verified against the game.
 * Budget guidance for Vita and the measured density statistics: tools/oskc/B6_FORMAT_NOTES.md (recommended_* below).
 * Layers the terrain converter dropped (more than 4 per quadrant) lose their grass; a quadrant whose dropped layer
 * carried grass is counted in the converter report.
 * ===================================================================================================== */
#define OSK_GRASS_MAGIC OSK_FOURCC('O', 'S', 'K', 'G')
#define OSK_GRASS_VERSION 1
#define OSK_GRASS_KIND OSK_FOURCC('G', 'R', 'A', 'S')
#define OSK_GRASS_SKYRIM_SPACING 20.0f /* Skyrim.ini [Grass] iMinGrassSize default (candidate grid, units) */
#define OSK_GRASS_NONE 0xFFFFu

static inline u64 osk_grass_table_key(u32 world_form_id) {
    return osk_synth_key(OSK_ASSET_WORLD, world_form_id, OSK_GRASS_KIND, 0);
}

enum { /* OskGrassType.flags = GRAS DATA flags */
    OSK_GRASSF_VERTEX_LIGHTING = 1u << 0,
    OSK_GRASSF_UNIFORM_SCALE = 1u << 1,
    OSK_GRASSF_FIT_TO_SLOPE = 1u << 2
};

typedef struct OskGrassType {
    u64 mesh_key;              /* OSKM in meshes.osk (osk_path_key of the GRAS model) */
    u32 form_id;
    u8 density;                /* DATA@0, 0..100 */
    u8 min_slope, max_slope;   /* DATA@1, @2 (degrees) */
    u8 flags;                  /* DATA@28, OSK_GRASSF_* */
    u16 units_from_water;      /* DATA@4 */
    u16 water_mode;            /* DATA@8: 0 above-at-least, 1 above-at-most, 2 below-at-least, 3 below-at-most,
                                  4 either-at-least, 5 either-at-most, 6 either-at-most-above, 7 either-at-most-below */
    f32 position_range;        /* DATA@12 */
    f32 height_range;          /* DATA@16 */
    f32 color_range;           /* DATA@20 */
    f32 wave_period;           /* DATA@24 */
    s16 bounds[6];             /* OBND min xyz, max xyz */
    char editor_id[32];
} OskGrassType;                /* 80 B */
OSK_STATIC_ASSERT(sizeof(OskGrassType) == 80, "OskGrassType size");

typedef struct OskGrassSet {   /* one LTEX grass list */
    u32 ltex_form_id;
    u16 first, count;          /* range in the u16 type-index list */
} OskGrassSet;                 /* 8 B */

typedef struct OskGrassCell {
    s16 grid_x, grid_y;
    u32 seed;
    u16 set[4][5];             /* see above; OSK_GRASS_NONE = no grass */
} OskGrassCell;                /* 48 B */
OSK_STATIC_ASSERT(sizeof(OskGrassCell) == 48, "OskGrassCell size");

typedef struct OskGrassHeader {
    u32 magic;                 /* OSK_GRASS_MAGIC */
    u16 version;
    u16 flags;
    u32 world_form_id;
    u32 terrain_world_form_id; /* world whose OSKL terrain the cells refer to (parent for use-parent-land worlds) */
    u32 type_count, type_offset; /* OskGrassType[] */
    u32 set_count, set_offset;   /* OskGrassSet[] */
    u32 list_count, list_offset; /* u16 type indices */
    u32 cell_count, cell_offset; /* OskGrassCell[], sorted by (grid_y, grid_x); only cells with grass */
    f32 recommended_spacing;     /* Vita candidate grid spacing (units) */
    f32 recommended_radius;      /* Vita grass radius (units) */
    u32 reserved[6];
} OskGrassHeader;              /* 80 B */
OSK_STATIC_ASSERT(sizeof(OskGrassHeader) == 80, "OskGrassHeader size");

#endif
