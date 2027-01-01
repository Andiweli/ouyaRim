/* NEON software triangle + terrain occlusion buffer (T-NEON2, Plan #8, engine/world).
 * Pure CPU module: fixed 128x72 depth buffer (1/w), separable 3x3 morphological min erosion, 8x8 tile Hi-Z,
 * and OBB/AABB occlusion queries. Both NEON (ARMv7 Vita + ARM64 host) and scalar fallback paths are provided. */
#ifndef OSK_WORLD_OCC_NEON_H
#define OSK_WORLD_OCC_NEON_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_OCCN_W 128u
#define OSK_OCCN_H 72u
#define OSK_OCCN_TILE 8u
#define OSK_OCCN_TW (OSK_OCCN_W / OSK_OCCN_TILE) /* 16 */
#define OSK_OCCN_TH (OSK_OCCN_H / OSK_OCCN_TILE) /* 9 */

typedef struct OskOccNeonStats {
    u32 meshes_in;
    u32 tris_in;
    u32 tris_raster;
    u32 terrain_cells;
    u32 pixels_covered;
    u32 tests, hidden, hiz_accepts, near_visible;
} OskOccNeonStats;

/* Starts a frame: clears the raw 128x72 depth buffer. view_proj is row-major acting on column vectors. */
/* Allocates the ~150 KB buffers (heap, main RAM) once; 0 = out of memory. begin() calls it; shutdown frees them. */
int osk_occ_neon_init(void);
void osk_occ_neon_shutdown(void);

void osk_occ_neon_begin(const f32 view_proj[16], const f32 cam[3], f32 near_w);

/* Rasterises front-facing (CCW in NDC) opaque triangles from object space under world (3x4 row-major, NULL = identity).
 * vert_count <= 256 (larger meshes are rejected). Returns triangles rasterised. */
u32 osk_occ_neon_add_mesh(const f32 *world, const f32 *verts, u32 vert_count, const u16 *tris, u32 tri_count);
/* The same for a part of a shape: its triangles name points first_vert .. first_vert + vert_count of the shape's. */
u32 osk_occ_neon_add_part(const f32 *world, const f32 *verts, u32 first_vert, u32 vert_count, const u16 *tris, u32 tri_count);
/* view_proj * world, rows 0, 1 and 3 (2 is not set). */
void osk_occ_neon_compose(f32 m[16], const f32 *world);

/* Rasterises a 5x5 coarse conservative terrain heightfield (32 tris) covering [x0, x0+4096] x [y0, y0+4096]. */
u32 osk_occ_neon_add_terrain(f32 x0, f32 y0, const f32 h5x5[25]);

/* Applies the conservative 3x3 morphological min erosion (raw -> eroded) and builds the 16x9 Hi-Z tile mins. */
void osk_occ_neon_finish(void);

/* 1 = hidden behind occluders, 0 = possibly visible. Object-space OBB under world (NULL = world-space AABB). */
int osk_occ_neon_test_obb(const f32 *world, const f32 mn[3], const f32 mx[3]);

/* The same test with the screen rectangle grown by `pad` buffer pixels. 0 = possibly visible, 1 = hidden and wholly on
 * screen, 2 = hidden as far as the screen shows (the rectangle reaches past its edge). */
int osk_occ_neon_test_obb_pad(const f32 *world, const f32 mn[3], const f32 mx[3], f32 pad);

/* Convenience wrapper for world-space AABB (e.g. actors). */
int osk_occ_neon_test_aabb(const f32 mn[3], const f32 mx[3]);

/* T-CORE3 lock-free snapshot: called on the game thread while async worker is idle to publish the finished Hi-Z
 * buffer, allowing actors to query occlusion safely even while Core 3 rasterizes the next frame. */
void osk_occ_neon_publish(void);
int osk_occ_neon_test_pub_aabb(const f32 mn[3], const f32 mx[3], f32 pad);

/* Test / debug: force scalar path (1) or use NEON when available (0, default). */
void osk_occ_neon_set_scalar_force(int scalar);
int osk_occ_neon_is_neon(void);

const OskOccNeonStats *osk_occ_neon_stats(void);
const f32 *osk_occ_neon_buffer(u32 *w, u32 *h);

#ifdef __cplusplus
}
#endif
#endif
