/* Runtime contract between asset streaming (engine/asset, engine/world) and the renderer
 * (engine/gfx). Owner: lead. The asset layer never includes SceGxm headers; it talks to the GPU
 * through this function table, which gfx implements on Vita and tests implement with mocks.
 *
 * Zero-copy streaming path:
 *   1. main thread: dst = api->mesh_alloc(api->user, payload_size, &cookie)   (GPU-visible memory)
 *   2. IO thread  : reads the whole pak payload directly into dst
 *   3. main thread: h = api->mesh_create(api->user, cookie, textures)          (no copy, no parse)
 * Payload pointers stay owned by gfx until *_destroy, which defers the real free until the GPU has
 * finished every frame that could reference the resource.
 * All functions are MAIN-THREAD ONLY. Handles are non-zero on success; 0 = failure/none.
 */
#ifndef OSK_COMMON_GPU_API_H
#define OSK_COMMON_GPU_API_H

#include <osk/mesh.h>
#include <osk/texture.h>

typedef u32 OskGpuMesh;
typedef u32 OskGpuTexture;

/* Per-material texture bindings resolved by the asset layer (0 = use renderer default). */
typedef struct OskMaterialTextures {
    OskGpuTexture diffuse;
    OskGpuTexture normal;
    OskGpuTexture glow;
    OskGpuTexture env;
    OskGpuTexture extra; /* T-CHARS2 [v1.8]: env_mask_key of SKIN / FACEGEN materials with OSK_MAT_SUBSURFACE (derived
                            subsurface + specular texture) and of EYE materials (env mask); 0 otherwise */
} OskMaterialTextures;

typedef struct OskGpuApi {
    void *user;
    /* Returns GPU-visible, CPU-writable memory of `size` bytes (16-byte aligned) or NULL when the
     * relevant budget is exhausted (caller retries later / evicts). */
    void *(*mesh_alloc)(void *user, u32 size, void **cookie);
    void (*mesh_alloc_cancel)(void *user, void *cookie);
    /* `textures` has header->material_count entries. */
    OskGpuMesh (*mesh_create)(void *user, void *cookie, const OskMaterialTextures *textures);
    void (*mesh_destroy)(void *user, OskGpuMesh mesh);

    /* Texture payload memory: the full OSKT payload (header included) is read here; the GPU data
     * lives at payload + header.data_offset (128-aligned). For mip-tail loads, `size` covers only
     * the header + the requested tail and `first_mip` says which level is the new base. */
    void *(*texture_alloc)(void *user, u32 size, void **cookie);
    void (*texture_alloc_cancel)(void *user, void *cookie);
    OskGpuTexture (*texture_create)(void *user, void *cookie, u32 first_mip);
    void (*texture_destroy)(void *user, OskGpuTexture tex);

    /* Terrain: OSKL payload, same pattern. */
    void *(*terrain_alloc)(void *user, u32 size, void **cookie);
    void (*terrain_alloc_cancel)(void *user, void *cookie);
    OskGpuMesh (*terrain_create)(void *user, void *cookie, const OskGpuTexture layer_tex[4][5]);
    void (*terrain_destroy)(void *user, OskGpuMesh terrain);

    /* v2 (late texture binding, D's request): re-point an existing mesh/terrain at new texture
     * handles; every later draw uses them. Optional (NULL = renderer only supports create-time
     * binding; the residency manager then waits for textures before creating meshes and disables
     * mip-tail upgrades). Old handles may be destroyed right after; gfx defers real frees by fences. */
    void (*mesh_set_textures)(void *user, OskGpuMesh mesh, const OskMaterialTextures *textures);
    void (*terrain_set_textures)(void *user, OskGpuMesh terrain, const OskGpuTexture layer_tex[4][5]);
} OskGpuApi;

#endif
