/* Software occlusion buffer (T-O1, engine/world). Pure CPU module: no world state, no allocation, usable from
 * tests and tools. Deterministic (plain IEEE arithmetic, fixed traversal order).
 *
 * Per frame: osk_occ_begin() -> osk_occ_add_box() for each occluder -> osk_occ_finish() -> osk_occ_test_*().
 *
 * Depth buffer: one f32 per pixel holding 1/w (w = clip w = view depth for a perspective projection) of a point
 * that is guaranteed to be at or BEHIND the nearest occluder surface over the WHOLE pixel square; 0 = nothing.
 *
 * Exactness (never report a box hidden when any point of it is visible):
 *  - Occluders are convex boxes that the caller guarantees to lie behind drawn opaque geometry from the current
 *    camera (osk/occluder.h). A box is rasterised only when all 8 corners are in front of the near plane.
 *  - Inner-conservative coverage: a pixel is written only when its whole square lies inside the box's projected
 *    silhouette (the convex hull of the 8 projected corners). There is no point sampling, so no sub-pixel gap
 *    between occluders can leak.
 *  - Depth: along a ray, the entry depth into a convex box is the largest of the front-face plane depths, i.e. the
 *    smallest 1/w. 1/w of a plane is affine in screen space, so its minimum over a pixel square is at a corner.
 *    The pixel value is the minimum over the front faces and the 4 corners: farther than (or equal to) the box
 *    surface everywhere in the pixel.
 *  - Query: every pixel whose square touches the projected query box must hold a value strictly nearer than the
 *    box's nearest corner. Any visible point q of the box lies in such a pixel, and the occluder surface there is
 *    nearer than the box, so q cannot be visible.
 * Resolution only changes how much is culled, not correctness.
 */
#ifndef OSK_WORLD_OCCLUSION_H
#define OSK_WORLD_OCCLUSION_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_OCC_MAX_W 320
#define OSK_OCC_MAX_H 192

typedef struct OskOccStats {
    u32 boxes_in;        /* osk_occ_add_box calls */
    u32 boxes_near;      /* rejected: a corner behind the near plane */
    u32 boxes_inside;    /* rejected: camera inside the box */
    u32 boxes_raster;    /* rasterised */
    u32 pixels_written;  /* covered pixels (incl. overdraw) */
    u32 tests, hidden, near_visible, hiz_accepts;
} OskOccStats;

/* Viewport resolution of the buffer (clamped to 8..OSK_OCC_MAX_*). Default 128 x 72. */
void osk_occ_set_resolution(u32 w, u32 h);
void osk_occ_get_resolution(u32 *w, u32 *h);

/* Starts a frame: clears the buffer. view_proj is row-major acting on column vectors (common/draw.h); cam = world
 * camera position (for the front-face test); near_w = smallest clip w accepted (camera near plane distance). */
void osk_occ_begin(const f32 view_proj[16], const f32 cam[3], f32 near_w);

/* Occluder box mn..mx in object space under world (3x4 row-major object->world, NULL = identity; rotation +
 * uniform or non-uniform scale, no mirroring). Returns 1 when it was rasterised. */
int osk_occ_add_box(const f32 *world, const f32 mn[3], const f32 mx[3]);

/* Builds the tile level used by the queries. */
void osk_occ_finish(void);

/* 1 = hidden behind the occluders, 0 = (possibly) visible. Object-space box under world (NULL = world-space AABB). */
int osk_occ_test_obb(const f32 *world, const f32 mn[3], const f32 mx[3]);

const OskOccStats *osk_occ_stats(void);

/* Debug: the buffer (w x h), 1/w values. */
const f32 *osk_occ_buffer(u32 *w, u32 *h);

#ifdef __cplusplus
}
#endif
#endif
