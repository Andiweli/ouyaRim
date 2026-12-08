/* osk-sim: replays a frame's draw list the way engine/gfx/vita/gfx_submit.c does (sort by key, redundant state
 * filtering) against the mock GPU's payloads, to estimate draws / texture binds / program changes / material
 * uniform-buffer binds / triangles on the HOST. Approximation (O1): the program id is derived from
 * (shader class, vertex format, alpha test, blend) instead of gfx's real program table, the normal-map unit is
 * bound for NORMAL_MAP / LIT_NM materials, terrain binds its 5 layer textures. Labelled HOST, not hardware. */
#ifndef OSK_APP_MOCK_SUBMIT_H
#define OSK_APP_MOCK_SUBMIT_H

#include "common/draw.h"
#include "common/gpu_api.h"

typedef struct MockSubmitStats {
    u32 draws, triangles, texture_binds, program_changes, material_binds, state_changes;
    u32 terrain_draws, terrain_binds, lod_draws, lod_tris, ref_draws, ref_tris;
} MockSubmitStats;

/* Mock GPU hooks: remember a mesh/terrain payload and its texture handles. */
void mock_submit_mesh(u32 handle, const void *payload, const OskMaterialTextures *tex);
void mock_submit_mesh_textures(u32 handle, const OskMaterialTextures *tex);
void mock_submit_terrain(u32 handle, const void *payload, const OskGpuTexture lt[4][5]);
void mock_submit_forget(u32 handle);
/* Replays `list` (not modified). */
void mock_submit_frame(const OskDrawList *list, MockSubmitStats *out);

#endif
