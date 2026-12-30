// asset/fx_trim.h: only triangles without any opacity are left out, the others keep their order, and materials for which a
// vertex value of 0 may still be seen are never touched. Synthetic mesh, no game data.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include <osk/hash.h>

extern "C" {
#include "asset/fx_trim.h"
}

static int g_failures;
#define CHECK(c) \
    do { \
        if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); g_failures++; } \
    } while (0)

static const u32 kGrid = 25;
static std::mt19937 rng(11);
static f32 rnd(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)(rng() % 10001) / 10000.f; }

static std::vector<u8> make_mesh(u32 flags, f32 start, f32 stop, f32 stop_opacity, u8 src, u8 dst) { // a dome
    const u32 nv = kGrid * kGrid, ni = (kGrid - 1) * (kGrid - 1) * 6;
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC, h.version = OSK_MESH_VERSION, h.vertex_format = OSK_VF_STATIC, h.vertex_stride = 20;
    h.vertex_count = nv, h.index_count = ni, h.submesh_count = 2, h.material_count = 2;
    for (int a = 0; a < 3; a++) h.pos_scale[a] = 0.02f, h.pos_bias[a] = 10.f * (f32)a;
    h.submesh_offset = sizeof h;
    h.material_offset = (h.submesh_offset + 2 * sizeof(OskSubmesh) + 7) & ~7u;
    h.vertex_offset = h.material_offset + 2 * sizeof(OskMaterial);
    h.index_offset = h.vertex_offset + nv * 20;
    std::vector<u8> m(h.index_offset + ni * 2);
    std::memcpy(m.data(), &h, sizeof h);
    OskSubmesh sm[2]{};
    for (OskSubmesh &s : sm) s.vertex_count = nv, s.index_count = ni;
    sm[1].material = 1; // an ordinary surface
    std::memcpy(m.data() + h.submesh_offset, sm, sizeof sm);
    OskMaterial mt[2]{};
    mt[0].flags = flags, mt[0].blend_src = src, mt[0].blend_dst = dst, mt[0].alpha = 1.f;
    mt[0].specular[0] = start, mt[0].specular[1] = stop, mt[0].specular[2] = 1.f, mt[0].specular[3] = stop_opacity;
    std::memcpy(m.data() + h.material_offset, mt, sizeof mt);
    for (u32 v = 0; v < nv; v++) {
        const f32 x = (f32)(v % kGrid) / 12.f - 1.f, y = (f32)(v / kGrid) / 12.f - 1.f, z = std::sqrt(std::fmax(0.f, 2.2f - x * x - y * y));
        const s16 p[4] = {(s16)(x * 15000), (s16)(y * 15000), (s16)(z * 15000), 0};
        const s8 n[4] = {(s8)(x * 80), (s8)(y * 80), (s8)(z * 80), 0};
        const u8 c[4] = {200, 200, 200, (u8)(v % 7 ? 180 : 0)};
        u8 *q = m.data() + h.vertex_offset + v * 20;
        std::memcpy(q, p, 8), std::memcpy(q + 8, n, 4), std::memcpy(q + 16, c, 4);
    }
    u16 *ib = (u16 *)(m.data() + h.index_offset);
    for (u32 y = 0; y + 1 < kGrid; y++)
        for (u32 x = 0; x + 1 < kGrid; x++) {
            const u16 a = (u16)(y * kGrid + x), b = (u16)(a + 1), c = (u16)(a + kGrid), d = (u16)(c + 1);
            for (u16 i : {a, b, c, b, d, c}) *ib++ = i;
        }
    return m;
}

static double opacity(const std::vector<u8> &m, u16 v, const f32 eye[3]) { // as effect2_v.cg
    const OskMeshHeader *h = (const OskMeshHeader *)m.data();
    const OskMaterial *mt = (const OskMaterial *)(m.data() + h->material_offset);
    const u8 *q = m.data() + h->vertex_offset + v * 20u;
    s16 p[3];
    s8 n[3];
    std::memcpy(p, q, 6), std::memcpy(n, q + 8, 3);
    double dn = 0, dd = 0, nn = 0;
    for (int a = 0; a < 3; a++) {
        const double d = p[a] * (double)h->pos_scale[a] + h->pos_bias[a] - eye[a];
        dn += d * n[a], dd += d * d, nn += (double)n[a] * n[a];
    }
    const double t = (std::fabs(dn) / std::sqrt(dd * nn) - mt->specular[1]) / (mt->specular[0] - mt->specular[1]);
    const double f = t < 0 ? 0 : t > 1 ? 1 : t;
    return q[19] / 255. * (mt->specular[3] + (mt->specular[2] - mt->specular[3]) * f * f * (3 - 2 * f));
}

int main() {
    const u32 fx = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_EFFECT_FALLOFF;
    u32 left_out = 0, could = 0, lit_some = 0, unlit_some = 0;
    for (int kind = 0; kind < 3; kind++) { // seen face on, seen edge on, a wide fade
        const f32 start = kind == 0 ? 0.91f : kind == 1 ? 0.2f : 1.f, stop = kind == 0 ? 0.28f : kind == 1 ? 0.8f : 0.f;
        const std::vector<u8> m = make_mesh(fx, start, stop, 0.f, 6, kind == 1 ? 0 : 7);
        const OskMeshHeader *h = (const OskMeshHeader *)m.data();
        const u16 *ib = (const u16 *)(m.data() + h->index_offset);
        OskFxTrim *t = osk_fx_trim_build(m.data(), (u32)m.size());
        CHECK(t != nullptr);
        if (!t) return 1;
        CHECK(!osk_fx_trim_list(t, 1) && !osk_fx_trim_list(t, 2)); // the ordinary surface, and one that isn't there
        const OskFxTrimList *l = osk_fx_trim_list(t, 0);
        CHECK(l && l->indices == h->index_count);
        if (!l) return 1;
        for (int view = 0; view < 400; view++) {
            const f32 eye[3] = {rnd(-900, 900), rnd(-900, 900), rnd(-300, 900)};
            std::vector<u16> out(l->indices + 3, 0xABCD);
            const u32 n = osk_fx_trim(t, l, eye, out.data());
            CHECK(n <= l->indices && n % 3 == 0 && out[l->indices] == 0xABCD);
            u32 k = 0, wrong = 0;
            for (u32 i = 0; i < h->index_count; i += 3) {
                if (k < n && !std::memcmp(&out[k], &ib[i], 6)) { k += 3; continue; }
                left_out++;
                for (int c = 0; c < 3; c++) wrong += opacity(m, ib[i + c], eye) != 0.;
            }
            for (u32 i = 0; i < h->index_count; i += 3)
                could += opacity(m, ib[i], eye) == 0. && opacity(m, ib[i + 1], eye) == 0. && opacity(m, ib[i + 2], eye) == 0.;
            CHECK(k == n && !wrong);
            // osk_fx_split: each triangle once, in its order; no point of the others within a lamp's reach
            const f32 ball[2][4] = {{rnd(-400, 400), rnd(-400, 400), rnd(-100, 500), rnd(20, 200)}, {rnd(-400, 400), rnd(-400, 400), rnd(-100, 500), rnd(20, 200)}};
            std::vector<u16> two(2 * n + 1, 0xABCD);
            const u32 lit = osk_fx_split(t, l, out.data(), n, ball, 2, two.data());
            CHECK(lit % 3 == 0 && lit <= n && two[2 * n] == 0xABCD);
            u32 a = 0, b = 0, reached = 0;
            for (u32 i = 0; i < n; i += 3) {
                if (a < lit && !std::memcmp(&two[a], &out[i], 6)) { a += 3; continue; }
                CHECK(!std::memcmp(&two[n + b], &out[i], 6));
                b += 3;
                f32 p[3][3];
                for (int c = 0; c < 3; c++) {
                    s16 q[3];
                    std::memcpy(q, m.data() + h->vertex_offset + out[i + c] * 20u, 6);
                    for (int x = 0; x < 3; x++) p[c][x] = q[x] * h->pos_scale[x] + h->pos_bias[x];
                }
                for (int u = 0; u <= 8; u++)
                    for (int w = 0; w <= 8 - u; w++)
                        for (const auto &o : ball) {
                            f32 d2 = 0;
                            for (int x = 0; x < 3; x++) {
                                const f32 v = (p[0][x] * (f32)u + p[1][x] * (f32)w + p[2][x] * (f32)(8 - u - w)) / 8.f - o[x];
                                d2 += v * v;
                            }
                            reached += d2 < o[3] * o[3] * .999f;
                        }
            }
            CHECK(a == lit && b == n - lit && !reached);
            lit_some += lit != 0, unlit_some += b != 0;
        }
        std::free(t);
    }
    CHECK(lit_some > 200 && unlit_some > 1000);
    CHECK(left_out > could * 9 / 10 && left_out <= could); // nearly everything that can be
    for (const std::vector<u8> &m : {make_mesh(fx | OSK_MAT_PALETTE_ALPHA, .9f, .2f, 0.f, 6, 7), make_mesh(fx, .9f, .2f, .1f, 6, 7),
                                     make_mesh(fx, .9f, .2f, 0.f, 0, 0), make_mesh(fx, .9f, .2f, 0.f, 6, 1),
                                     make_mesh(fx & ~OSK_MAT_EFFECT_FALLOFF, .9f, .2f, 0.f, 6, 7)})
        CHECK(!osk_fx_trim_build(m.data(), (u32)m.size()));
    std::vector<u8> m = make_mesh(fx | OSK_MAT_PALETTE_ALPHA, .9f, .2f, 0.f, 6, 7); // with a palette that is clear where the opacity is 0
    ((OskMaterial *)(m.data() + ((const OskMeshHeader *)m.data())->material_offset))->env_mask_key = osk_path_key("textures/effects/gradients/gradfirestream02.dds");
    OskFxTrim *clear = osk_fx_trim_build(m.data(), (u32)m.size());
    CHECK(clear && osk_fx_trim_list(clear, 0));
    std::free(clear);
    m = make_mesh(fx, .9f, .2f, 0.f, 6, 7);
    CHECK(!osk_fx_trim_build(m.data(), 100));
    std::printf("fx_trim_test: %u triangles left out of %u without opacity, %d failures\n", left_out, could, g_failures);
    return g_failures != 0;
}
