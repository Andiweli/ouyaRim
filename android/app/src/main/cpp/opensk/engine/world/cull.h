/* Visibility kernels (engine/world, owner D). Pure functions, no state: usable from job workers.
 *
 * Sphere arrays are SoA (x[], y[], z[], r[]) with the count padded to a multiple of 4; padding
 * lanes must have r = OSK_CULL_PAD_RADIUS so they always fail. The NEON path (ARMv7 NEON subset,
 * also used on arm64 hosts) processes 4 spheres per iteration; the scalar reference exists for tests.
 */
#ifndef OSK_WORLD_CULL_H
#define OSK_WORLD_CULL_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_CULL_PAD_RADIUS (-1.0e30f)

/* Planes (a,b,c,d) with unit normals pointing inside: point p is inside when a*x+b*y+c*z+d >= 0.
 * Order: left, right, bottom, top, near, far. */
typedef struct OskFrustum {
    f32 p[6][4];
} OskFrustum;

/* From a row-major view_proj acting on column vectors (clip = VP * p). Near plane uses z >= -w,
 * which is conservative (never culls visible geometry) for both [-w,w] and [0,w] clip depth. */
void osk_frustum_from_matrix(OskFrustum *f, const f32 view_proj[16]);

enum { OSK_CULL_OUT = 0, OSK_CULL_PARTIAL = 1, OSK_CULL_IN = 2 };
int osk_frustum_aabb(const OskFrustum *f, const f32 mn[3], const f32 mx[3]);
int osk_frustum_sphere(const OskFrustum *f, const f32 c[3], f32 r);

typedef struct OskCullParams {
    const OskFrustum *frustum;
    u32 test_planes;   /* 0 = container fully inside, skip plane tests; else 6 */
    f32 cam[3];
    f32 size_k;        /* cull when r^2 < size_k * dist^2; size_k = (min_px / proj_scale)^2; 0 = off */
} OskCullParams;

/* Writes indices of visible spheres to out (capacity >= n4). Returns the visible count;
 * *size_culled (optional) receives the count that passed the frustum but failed the size test. */
u32 osk_cull_spheres(const f32 *x, const f32 *y, const f32 *z, const f32 *r, u32 n4, const OskCullParams *cp,
                     u16 *out, u32 *size_culled);
u32 osk_cull_spheres_ref(const f32 *x, const f32 *y, const f32 *z, const f32 *r, u32 n4, const OskCullParams *cp,
                         u16 *out, u32 *size_culled);

/* T-NEON2 (cpu_opt.txt / OSK_CPU_OPT): single NEON->ARM lane transfer per 4-sphere group (default OFF). */
void osk_cull_set_single_transfer(int on);
int osk_cull_single_transfer(void);

#ifdef __cplusplus
}
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif
/* Portable microbenchmark (host and Vita): culls n_refs deterministic pseudo-random spheres against a
 * fixed 65-degree frustum `iters` times; returns nanoseconds per 1000 refs (platform clock, us
 * resolution, so use iters large enough for >= 100 ms). *visible receives the visible count. */
f32 osk_cull_bench(u32 n_refs, u32 iters, int use_reference, u32 *visible);
#ifdef __cplusplus
}
#endif
