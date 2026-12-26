/* osk-sim HOST analysis (T-E6): post-transform vertex-cache, vertex-program and distance statistics of every draw the
 * mock submit replays. Enabled with OSK_VCACHE_STATS=out.json (osk-sim only; nothing here runs on the Vita).
 *
 * Per drawn submesh it simulates FIFO 16/24/32 and LRU 16/32 post-transform caches on the index order as stored, and
 * on re-optimised orders (meshoptimizer vertex-cache, vertex-cache FIFO-16; terrain: the runtime 17x17 topology vs
 * optimised orders), and records triangles by category / approximate vertex program / distance band / projected
 * screen size, and whether the frame's point lights reach the draw (pl variant needed or not). Label: HOST. */
#ifndef OSK_APP_VCACHE_STATS_H
#define OSK_APP_VCACHE_STATS_H

#include "common/draw.h"

#ifdef __cplusplus
extern "C" {
#endif

int vcs_enabled(void);
void vcs_forget(u32 handle);
void vcs_frame(const OskFrameView *view);
/* kind: 1 mesh, 2 terrain. payload = the mesh/terrain payload given to the mock GPU. mesh_lod = the per-mesh LOD
 * level the mock submit selected (osk/mesh.h v1.5, 0 = full detail); its index range is simulated (T-V3). */
void vcs_draw(u32 handle, u32 kind, const void *payload, const OskDrawItem *it, u32 mesh_lod);
void vcs_write(void);

#ifdef __cplusplus
}
#endif

#endif
