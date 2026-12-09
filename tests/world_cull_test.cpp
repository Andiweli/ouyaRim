// Host tests: culling kernel vs brute force; AABB classification. Also prints a HOST microbenchmark
// (the kernel is plain C/NEON and the harness is portable so it can run on Vita later).
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

#include "asset_test_util.h"
#include "world/cull.h"
#include "world_view_util.h"

struct Soa { std::vector<float> x, y, z, r; u32 n = 0, n4 = 0; };
static Soa random_spheres(u32 n, std::mt19937 &rng, float extent) {
    std::uniform_real_distribution<float> pos(-extent, extent), rad(1.f, 400.f), small(0.05f, 3.f);
    Soa s;
    s.n = n; s.n4 = OSK_ALIGN_UP(n, 4u);
    s.x.resize(s.n4); s.y.resize(s.n4); s.z.resize(s.n4); s.r.resize(s.n4);
    for (u32 i = 0; i < s.n4; i++) {
        if (i >= n) { s.x[i] = s.y[i] = s.z[i] = 0; s.r[i] = OSK_CULL_PAD_RADIUS; continue; }
        s.x[i] = pos(rng); s.y[i] = pos(rng); s.z[i] = pos(rng) * 0.1f;
        s.r[i] = (i % 5 == 0) ? small(rng) : rad(rng);
    }
    return s;
}

int main() {
    std::mt19937 rng(42);
    int boundary_diffs = 0, real_diffs = 0;
    for (int trial = 0; trial < 200; trial++) {
        std::uniform_real_distribution<float> a(-3.14159f, 3.14159f), pz(0.f, 2000.f), pitch(-0.6f, 0.6f);
        OskFrameView v = make_view(0, 0, pz(rng), a(rng), pitch(rng));
        OskFrustum f;
        osk_frustum_from_matrix(&f, v.view_proj);
        Soa s = random_spheres(1000 + (u32)(trial % 7), rng, 20000.f);
        OskCullParams cp{&f, 6, {v.cam_pos[0], v.cam_pos[1], v.cam_pos[2]}, 0};
        float kpx = (trial & 1) ? 2.0f / 427.f : 0.f;
        cp.size_k = kpx * kpx;
        std::vector<u16> out(s.n4), out1(s.n4), ref(s.n4);
        u32 sc = 0, sc1 = 0, sc_ref = 0;
        osk_cull_set_single_transfer(0);
        u32 n = osk_cull_spheres(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out.data(), &sc);
        osk_cull_set_single_transfer(1);
        u32 n1 = osk_cull_spheres(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out1.data(), &sc1);
        osk_cull_set_single_transfer(0);
        CHECK_EQ(n1, n);
        CHECK_EQ(sc1, sc);
        for (u32 i = 0; i < n; i++) CHECK_EQ(out1[i], out[i]);
        u32 nr = osk_cull_spheres_ref(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, ref.data(), &sc_ref);
        // independent brute force (double precision)
        std::vector<char> vis(s.n4, 0), got(s.n4, 0);
        for (u32 i = 0; i < n; i++) got[out[i]] = 1;
        for (u32 i = 0; i < s.n; i++) {
            float c[3] = {s.x[i], s.y[i], s.z[i]};
            double m = sphere_margin(v.view_proj, c, s.r[i]);
            double dx = c[0] - v.cam_pos[0], dy = c[1] - v.cam_pos[1], dz = c[2] - v.cam_pos[2];
            double d2 = dx * dx + dy * dy + dz * dz;
            double sm = (double)s.r[i] * s.r[i] - (double)cp.size_k * d2;
            bool bf = m >= 0 && sm >= 0;
            if (bf != (bool)got[i]) {
                if (std::fabs(m) < 0.05 || std::fabs(sm) < 1e-3 * (d2 * cp.size_k + 1)) boundary_diffs++;
                else { real_diffs++; if (real_diffs < 5) std::fprintf(stderr, "mismatch i=%u m=%f sm=%f\n", i, m, sm); }
            }
        }
        for (u32 i = s.n; i < s.n4; i++) CHECK(!got[i]);  // padding never visible
        // NEON/4-wide path and scalar reference agree except exact-boundary float contraction cases
        int diff = std::abs((int)n - (int)nr);
        CHECK(diff <= 1);
        (void)sc_ref;
    }
    CHECK_EQ(real_diffs, 0);
    std::printf("cull kernel vs brute force: 200 trials, %d boundary-epsilon differences, %d real\n", boundary_diffs, real_diffs);

    // AABB classification
    {
        OskFrameView v = make_view(0, 0, 100, 0, 0);  // looking along +X
        OskFrustum f;
        osk_frustum_from_matrix(&f, v.view_proj);
        float in_mn[3] = {1000, -10, 90}, in_mx[3] = {1100, 10, 110};
        float out_mn[3] = {-2000, -10, 90}, out_mx[3] = {-1000, 10, 110};
        float part_mn[3] = {1000, -5000, 90}, part_mx[3] = {1100, 5000, 110};
        CHECK_EQ(osk_frustum_aabb(&f, in_mn, in_mx), OSK_CULL_IN);
        CHECK_EQ(osk_frustum_aabb(&f, out_mn, out_mx), OSK_CULL_OUT);
        CHECK_EQ(osk_frustum_aabb(&f, part_mn, part_mx), OSK_CULL_PARTIAL);
        float c[3] = {500, 0, 100};
        CHECK(osk_frustum_sphere(&f, c, 1));
        float b[3] = {-500, 0, 100};
        CHECK(!osk_frustum_sphere(&f, b, 100));
    }

    // Microbenchmark (HOST). ~50% visible, all 6 planes tested, size test on.
    {
        OskFrameView v = make_view(0, 0, 200, 0.3f, 0);
        OskFrustum f;
        osk_frustum_from_matrix(&f, v.view_proj);
        Soa s = random_spheres(1000, rng, 8000.f);
        OskCullParams cp{&f, 6, {0, 0, 200}, (1.0f / 427.f) * (1.0f / 427.f)};
        std::vector<u16> out(s.n4);
        u32 sink = 0;
        const int iters = 20000;
        osk_cull_set_single_transfer(0);
        for (int i = 0; i < 1000; i++) sink += osk_cull_spheres(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out.data(), nullptr);
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < iters; i++) sink += osk_cull_spheres(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out.data(), nullptr);
        auto t1 = std::chrono::steady_clock::now();
        osk_cull_set_single_transfer(1);
        for (int i = 0; i < 1000; i++) sink += osk_cull_spheres(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out.data(), nullptr);
        auto t1b = std::chrono::steady_clock::now();
        for (int i = 0; i < iters; i++) sink += osk_cull_spheres(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out.data(), nullptr);
        auto t1c = std::chrono::steady_clock::now();
        osk_cull_set_single_transfer(0);
        for (int i = 0; i < iters / 4; i++) sink += osk_cull_spheres_ref(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out.data(), nullptr);
        auto t2 = std::chrono::steady_clock::now();
        double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
        double ns1 = std::chrono::duration<double, std::nano>(t1c - t1b).count() / iters;
        double ns_ref = std::chrono::duration<double, std::nano>(t2 - t1c).count() / (iters / 4);
        u32 vis = osk_cull_spheres(s.x.data(), s.y.data(), s.z.data(), s.r.data(), s.n4, &cp, out.data(), nullptr);
        std::printf("BENCH HOST cull_spheres: 2xfer %.0f ns, 1xfer %.0f ns per 1000 refs (%u visible), scalar ref %.0f ns  [%s, sink %u]\n",
                    ns, ns1, vis, ns_ref,
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
                    "NEON path",
#else
                    "portable path",
#endif
                    sink & 1);
    }
    {
        u32 v1 = 0, v2 = 0;
        float a = osk_cull_bench(1000, 20000, 0, &v1), b = osk_cull_bench(1000, 20000, 1, &v2);
        CHECK(v1 > 0 && v1 == v2);
        std::printf("BENCH HOST osk_cull_bench(1000 refs): kernel %.0f ns/1000 refs, scalar ref %.0f ns/1000 refs, %u visible\n", a, b, v1);
    }
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("world_cull_test OK\n");
    return 0;
}
