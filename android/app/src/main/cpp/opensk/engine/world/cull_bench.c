/* Culling microbenchmark entry point, callable from host tests and a Vita bench app. */
#include <math.h>

#include "asset/asset_shim.h"
#include "world/cull.h"

f32 osk_cull_bench(u32 n_refs, u32 iters, int use_reference, u32 *visible) {
    u32 n4 = OSK_ALIGN_UP(n_refs ? n_refs : 1, 4u);
    f32 *mem = (f32 *)oskshim_alloc(n4 * 4 * sizeof(f32) + n4 * sizeof(u16) + 64);
    if (!mem) return -1.0f;
    f32 *x = mem, *y = x + n4, *z = y + n4, *r = z + n4;
    u16 *out = (u16 *)(r + n4);
    u32 s = 12345u;
    for (u32 i = 0; i < n4; i++) {
        s = s * 1664525u + 1013904223u;
        x[i] = ((f32)(s >> 8) / 16777216.0f - 0.5f) * 16000.0f;
        s = s * 1664525u + 1013904223u;
        y[i] = ((f32)(s >> 8) / 16777216.0f - 0.5f) * 16000.0f;
        s = s * 1664525u + 1013904223u;
        z[i] = ((f32)(s >> 8) / 16777216.0f) * 800.0f;
        s = s * 1664525u + 1013904223u;
        r[i] = i >= n_refs ? OSK_CULL_PAD_RADIUS : (i % 5 == 0 ? 2.0f : 30.0f + (f32)(s >> 8) / 16777216.0f * 300.0f);
    }
    /* camera at (0,0,200) looking along +X (yaw 0.3), GL-style perspective, 65 deg, 960x544 */
    const f32 fov = 1.134f, aspect = 960.0f / 544.0f, zn = 10.0f, zf = 60000.0f, yaw = 0.3f;
    f32 fx = cosf(yaw), fy = sinf(yaw);
    f32 rx = fy, ry = -fx; /* right = f x up */
    f32 t = 1.0f / tanf(fov * 0.5f);
    f32 view[16] = {rx, ry, 0, 0, 0, 0, 1, -200.0f, -fx, -fy, 0, 0, 0, 0, 0, 1};
    f32 proj[16] = {t / aspect, 0, 0, 0, 0, t, 0, 0, 0, 0, (zf + zn) / (zn - zf), 2 * zf * zn / (zn - zf), 0, 0, -1, 0};
    f32 vp[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            f32 acc = 0;
            for (int k = 0; k < 4; k++) acc += proj[i * 4 + k] * view[k * 4 + j];
            vp[i * 4 + j] = acc;
        }
    OskFrustum f;
    osk_frustum_from_matrix(&f, vp);
    OskCullParams cp = {&f, 6, {0, 0, 200.0f}, (1.0f / 427.0f) * (1.0f / 427.0f)};
    u32 vis = 0;
    for (u32 i = 0; i < 16; i++) vis = osk_cull_spheres(x, y, z, r, n4, &cp, out, NULL); /* warm-up */
    u64 t0 = oskshim_time_us();
    for (u32 i = 0; i < iters; i++)
        vis = use_reference ? osk_cull_spheres_ref(x, y, z, r, n4, &cp, out, NULL)
                            : osk_cull_spheres(x, y, z, r, n4, &cp, out, NULL);
    u64 t1 = oskshim_time_us();
    oskshim_free(mem);
    if (visible) *visible = vis;
    return iters ? (f32)((double)(t1 - t0) * 1000.0 / (double)iters * 1000.0 / (double)(n_refs ? n_refs : 1)) : 0.0f;
}
