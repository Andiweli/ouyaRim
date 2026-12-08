/* Residency manager over OskGpuApi (engine/asset, owner D).
 *
 * key -> handle table (open addressing) for meshes, textures and terrain. Each resource has a
 * refcount, a state and a per-frame priority; osk_res_update() issues stream requests in priority
 * order under per-type byte budgets, evicting least-recently-released unreferenced resources (LRU).
 *
 * Handles: OskResHandle = index:20 | generation:12 (0 = invalid). Stale handles are detected.
 *
 * Priority (HIGHER = more important) is a projected-size metric; use osk_res_priority(). A mesh
 * propagates its priority to its textures each time it is touched.
 *
 * Texture dependencies. A mesh payload is read in place into GPU memory; on completion its
 * OskMaterial table is scanned and every referenced texture is acquired (the mesh holds one
 * reference per material slot, so a texture can never be evicted while a mesh that may be bound
 * to it is alive). Two binding modes:
 *  - v1 contract (cfg.ext all NULL): the mesh is created once all its textures are resident or
 *    failed, or after tex_wait_frames (then missing textures are bound as 0 = renderer default and
 *    stay so until the mesh is reloaded). Mip-tail streaming is disabled (handles must stay stable).
 *  - late binding (cfg.ext.mesh_set_textures / terrain_set_textures, proposed OskGpuApi addition):
 *    the mesh is created as soon as its payload is resident with whatever textures are ready
 *    (0 = placeholder); when a texture becomes resident, is upgraded to full resolution, or changes
 *    handle, every resident mesh/terrain using it is rebound in osk_res_update(). Mip-tail-first
 *    loading is enabled: a texture first loads only mips whose size <= tex_tail_max_dim, then
 *    upgrades to the full chain once its priority reaches tex_upgrade_priority.
 *
 * Memory: all tables are allocated in osk_res_init(); per-mesh draw info and dependency lists come
 * from a fixed CPU heap (meta_heap_bytes). No heap traffic from acquire/touch/update. Main thread only.
 */
#ifndef OSK_ASSET_RESOURCE_H
#define OSK_ASSET_RESOURCE_H

#include "common/gpu_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef u32 OskResHandle;
typedef OskResHandle OskResMesh;
typedef OskResHandle OskResTexture;
typedef OskResHandle OskResTerrain;

typedef enum OskResType { OSK_RES_MESH = 0, OSK_RES_TEXTURE = 1, OSK_RES_TERRAIN = 2, OSK_RES_TYPE_COUNT = 3 } OskResType;

typedef enum OskResState {
    OSK_RES_UNLOADED = 0, /* wanted, request not issued yet (waiting for budget/IO slot) */
    OSK_RES_QUEUED = 1,   /* stream request issued */
    OSK_RES_LOADING = 2,  /* payload resident, waiting for texture dependencies before gpu create (v1 mode) */
    OSK_RES_RESIDENT = 3,
    OSK_RES_EVICTING = 4, /* released while its read was in flight; freed when the read completes */
    OSK_RES_FAILED = 5    /* missing key / bad payload / gpu create failed; gpu handle stays 0 */
} OskResState;

/* Proposed OskGpuApi v2 additions (see final report "Interface change requests"). Main thread only.
 * After the call the renderer must use the new handles for every subsequently submitted draw. */
typedef struct OskResGpuExt {
    void (*mesh_set_textures)(void *user, OskGpuMesh mesh, const OskMaterialTextures *textures);
    void (*terrain_set_textures)(void *user, OskGpuMesh terrain, const OskGpuTexture layer_tex[4][5]);
} OskResGpuExt;

typedef struct OskResConfig {
    const OskGpuApi *gpu;
    OskResGpuExt ext;            /* optional; all NULL = v1 contract */
    u32 max_resources;           /* slots (<= 1<<20); default 8192 */
    u32 budget[OSK_RES_TYPE_COUNT]; /* payload bytes per type */
    u32 max_in_flight;           /* outstanding stream requests issued by the residency manager */
    u32 max_issue_per_update;    /* <= 32 */
    u32 max_evict_per_update;
    u32 meta_heap_bytes;         /* CPU memory for per-mesh draw info + dependency lists */
    u32 max_tex_headers;         /* cached OSKT headers for mip-tail streaming */
    u32 tex_tail_max_dim;        /* 0 disables mip-tail loading */
    f32 tex_upgrade_priority;    /* tail -> full when priority >= this */
    u32 tex_wait_frames;         /* v1 mode: max frames a mesh waits for its textures */
    u32 stream_priority_base;    /* added to every stream priority (lets world cells outrank meshes) */
} OskResConfig;

/* Cached per-submesh draw info (CPU side, so visibility never reads GPU memory). */
typedef struct OskResSubmeshInfo {
    u32 material_sort; /* 30-bit grouping id for OskDrawItem sort keys (diffuse texture identity) */
    u16 submesh;
    u8 pass;           /* OskPass derived from material flags */
    u8 shader;         /* OskShaderClass */
} OskResSubmeshInfo;

typedef struct OskResTypeStats {
    u32 resident_count;
    u32 resident_bytes;
    u32 in_flight_bytes;
    u32 budget_bytes;
    u32 evictions;
    u32 loads;
} OskResTypeStats;

typedef struct OskResStats {
    OskResTypeStats type[OSK_RES_TYPE_COUNT];
    u32 slots_used;
    u32 pending;          /* wanted, not yet issued */
    u32 in_flight;        /* stream requests outstanding */
    u32 waiting_deps;     /* meshes/terrain payload-resident, waiting for textures (v1 mode) */
    u32 failures;
    u32 tex_tail_resident;
    u32 tex_upgrades;
    u32 rebinds;          /* set_textures calls */
    u32 budget_stalls;    /* issue attempts blocked by budget or a full renderer heap this update */
    u32 meta_heap_used;
    u32 gpu_alloc_failures; /* total: the renderer's *_alloc returned NULL although the budget allowed it
                               (GPU heap exhausted/fragmented); also counted in budget_stalls */
} OskResStats;

void osk_res_default_config(OskResConfig *cfg);
OskResult osk_res_init(const OskResConfig *cfg);
/* Destroys every GPU resource; waits for outstanding reads (pumps the stream). */
void osk_res_shutdown(void);

OskResMesh osk_res_mesh_acquire(u64 key, f32 priority);
OskResTexture osk_res_texture_acquire(u64 key, f32 priority);
OskResTerrain osk_res_terrain_acquire(u64 key, f32 priority);
void osk_res_release(OskResHandle h);
/* Marks the resource as wanted this frame with `priority` (max over the frame is kept). */
void osk_res_touch(OskResHandle h, f32 priority);

/* 0 unless RESIDENT. */
OskGpuMesh osk_res_mesh_gpu(OskResMesh h);
OskGpuTexture osk_res_texture_gpu(OskResTexture h);
OskGpuMesh osk_res_terrain_gpu(OskResTerrain h);
/* Draw info for a resident mesh: returns the gpu handle (0 if not resident) and its submeshes.
 * sphere (optional) receives the object-space bounding sphere from the mesh header. */
OskGpuMesh osk_res_mesh_draw_info(OskResMesh h, const OskResSubmeshInfo **subs, u32 *count, f32 sphere[4]);
OskResState osk_res_state(OskResHandle h);
u32 osk_res_texture_first_mip(OskResTexture h); /* resident base level (0 = full chain) */

/* Per-frame: rebinding, dependency waits, eviction and request issue. Call after osk_stream_pump. */
void osk_res_update(void);
const OskResStats *osk_res_stats(void);

/* Projected-radius priority: class_weight * radius * proj_scale / max(distance, radius, 1).
 * proj_scale = viewport_height / (2 * tan(fov_y / 2)) (~427 for 544 px and 65 deg). */
static inline f32 osk_res_priority(f32 distance, f32 radius, f32 proj_scale, f32 class_weight) {
    f32 d = distance > radius ? distance : radius;
    if (d < 1.0f) d = 1.0f;
    return class_weight * radius * proj_scale / d;
}

#ifdef __cplusplus
}
#endif
#endif
