// asset/fx_clear.h: a cloud bank's triangle is left out only when no point of it could show, wherever its picture has drifted while the
// answer holds; a good part of them is; the others keep their order. Synthetic mesh and picture, no game data.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include <osk/mesh.h>

extern "C" {
#include "asset/fx_trim.h"
}
#include "asset/fx_clear.h"

static int g_failures;
#define CHECK(c) \
    do { \
        if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); g_failures++; } \
    } while (0)

static std::mt19937 rng(5);
static f32 rnd(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)(rng() % 100001) / 100000.f; }
static u16 to_half(f32 f) { // exact for the values here: k / 256
    if (f == 0.f) return 0;
    int e;
    const f32 m = std::frexp(std::fabs(f), &e);
    return (u16)((f < 0.f ? 0x8000 : 0) | (e + 14) << 10 | ((int)(m * 2048.f) & 1023));
}

static const u32 kSide = 21, W = 64, H = 512;
static std::vector<u8> make_mesh(u64 picture, u8 clamp) {
    const u32 nv = kSide * kSide, ni = (kSide - 1) * (kSide - 1) * 6;
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC, h.version = OSK_MESH_VERSION, h.vertex_format = OSK_VF_STATIC, h.vertex_stride = 20;
    h.vertex_count = nv, h.index_count = ni, h.submesh_count = 1, h.material_count = 1;
    h.submesh_offset = sizeof h;
    h.material_offset = (h.submesh_offset + sizeof(OskSubmesh) + 7) & ~7u;
    h.vertex_offset = h.material_offset + sizeof(OskMaterial);
    h.index_offset = h.vertex_offset + nv * 20;
    std::vector<u8> m(h.index_offset + ni * 2);
    std::memcpy(m.data(), &h, sizeof h);
    OskSubmesh s{};
    s.vertex_count = nv, s.index_count = ni;
    std::memcpy(m.data() + h.submesh_offset, &s, sizeof s);
    OskMaterial mt{};
    mt.diffuse_key = picture, mt.env_mask_key = 0x4f7a5e5feca87676ull, mt.clamp_mode = clamp;
    mt.flags = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_PALETTE_ALPHA, mt.blend_src = 6, mt.blend_dst = 7, mt.alpha = 1.f;
    std::memcpy(m.data() + h.material_offset, &mt, sizeof mt);
    for (u32 v = 0; v < nv; v++) {
        u8 *b = m.data() + h.vertex_offset + v * 20;
        const u16 uv[2] = {to_half((f32)((int)(v % kSide) * 9 - 60) / 256.f), to_half((f32)((v / kSide) * 3) / 256.f)};
        std::memcpy(b + 12, uv, 4);
        b[19] = (u8)(v % 7 == 0 ? 0 : rng() % 256);
    }
    u16 *ix = (u16 *)(m.data() + h.index_offset);
    for (u32 y = 0; y + 1 < kSide; y++)
        for (u32 x = 0; x + 1 < kSide; x++) {
            const u16 a = (u16)(y * kSide + x), q[6] = {a, (u16)(a + 1), (u16)(a + kSide), (u16)(a + 1), (u16)(a + kSide + 1), (u16)(a + kSide)};
            std::memcpy(ix, q, sizeof q), ix += 6;
        }
    return m;
}

static void one(u32 clamp);
int main() {
    std::vector<u8> mesh = make_mesh(1, 0);
    OskFxTrim *t = osk_fx_trim_build(mesh.data(), (u32)mesh.size());
    CHECK(!t); // another picture
    for (u32 clamp = 0; clamp < 4; clamp++) one(clamp);
    return g_failures ? 1 : 0;
}

static void one(u32 clamp) {
    std::vector<u8> mesh = make_mesh(0x798b9fe54c20ecd3ull, (u8)clamp);
    OskFxTrim *t = osk_fx_trim_build(mesh.data(), (u32)mesh.size());
    CHECK(t && t->clear && !osk_fx_trim_list(t, 0));
    if (!t) return;
    OskFxClear *c = osk_fx_trim_clear(t);
    CHECK(c->tris == (kSide - 1) * (kSide - 1) * 2 && t->bytes == sizeof *t + osk_fx_clear_bytes(c->tris));

    std::vector<u8> pic(W * H), tmp, most(W * H);
    for (u32 y = 0; y < H; y++)
        for (u32 x = 0; x < W; x++) {
            const f32 f = std::sin((f32)x * .3f) + std::sin((f32)y * .11f + (f32)x * .1f) + rnd(-.3f, .3f);
            pic[y * W + x] = (u8)std::fmin(255.f, std::fmax(0.f, 110.f + f * 80.f));
        }
    tmp = pic;
    osk_fx_clear_map(tmp.data(), most.data(), W, H);
    for (int i = 0; i < 4000; i++) {
        const u32 x = rng() % W, y = rng() % H;
        u8 top = 0;
        for (u32 k = 0; k < 16; k++) top = std::max(top, pic[(y + k / 4) % H * W + (x + k % 4) % W]);
        CHECK(most[y * W + x] == top);
    }
    const u8 *vb = mesh.data() + ((const OskMeshHeader *)mesh.data())->vertex_offset;
    const u16 *ix = (const u16 *)(mesh.data() + ((const OskMeshHeader *)mesh.data())->index_offset);
    std::vector<u16> out(c->tris * 3);
    u32 skipped = 0, seen = 0;
    for (int turn = 0; turn < 40; turn++) {
        const f32 uv[4] = {rnd(.8f, 1.f), rnd(.8f, 1.f), rnd(-1.f, 3.f), rnd(-1.f, 1.f)}, k = rnd(.5f, 1.f);
        CHECK(!osk_fx_clear_holds(c, 100u + (u32)turn, W, H, uv, k));
        osk_fx_clear_update(c, 100u + (u32)turn, most.data(), W, H, uv, k);
        CHECK(osk_fx_clear_holds(c, 100u + (u32)turn, W, H, uv, k) && !osk_fx_clear_holds(c, 1u, W, H, uv, k));
        const u32 n = osk_fx_clear_list(c, out.data());
        CHECK(n == c->left * 3);
        std::vector<u8> on(c->tris);
        for (u32 i = 0, at = 0; i < n; i += 3) { // the same triangles in the same order
            while (at < c->tris && std::memcmp(ix + at * 3, &out[i], 6)) at++;
            CHECK(at < c->tris);
            if (at < c->tris) on[at++] = 1;
        }
        f32 now[4];
        for (int step = 0; step < 6; step++) { // it drifts as far as the answer holds
            for (int tries = 0; tries < 50; tries++) {
                now[0] = uv[0] + rnd(-.001f, .001f), now[1] = uv[1] + rnd(-.004f, .004f), now[2] = uv[2] + rnd(-.014f, .014f), now[3] = uv[3] + rnd(-.0018f, .0018f);
                if (osk_fx_clear_holds(c, 100u + (u32)turn, W, H, now, k)) break;
                std::memcpy(now, uv, sizeof now);
            }
            for (u32 i = 0; i < c->tris; i++) {
                if (on[i]) { seen++; continue; }
                skipped++;
                for (int p = 0; p < 12; p++) {
                    f32 w[3] = {rnd(0, 1), rnd(0, 1), rnd(0, 1)}, s[2] = {0, 0}, v = 0;
                    const f32 sum = w[0] + w[1] + w[2] + 1e-6f;
                    for (int q = 0; q < 3; q++) {
                        const u32 at = ix[i * 3 + (u32)q];
                        s[0] += w[q] / sum * (f32)((int)(at % kSide) * 9 - 60) / 256.f, s[1] += w[q] / sum * (f32)((at / kSide) * 3) / 256.f;
                        v += w[q] / sum * (f32)vb[at * 20 + 19] / 255.f * k;
                    }
                    const f32 x = (s[0] * now[0] + now[2]) * W - .5f, y = (s[1] * now[1] + now[3]) * H - .5f;
                    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
                    const f32 fx = x - (f32)x0, fy = y - (f32)y0;
                    auto in = [](int v, int n, bool held) { return held ? std::min(std::max(v, 0), n - 1) : (v + 64 * n) % n; };
                    auto at = [&](int a, int b) { return (f32)pic[(size_t)in(b, (int)H, clamp & OSK_CLAMP_T) * W + (size_t)in(a, (int)W, clamp & OSK_CLAMP_S)]; };
                    const f32 o = (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
                    CHECK(o <= (f32)osk_fx_clear_most(v) + .01f);
                }
            }
        }
    }
    CHECK(skipped > (skipped + seen) / 10 && seen > skipped / 10);
    const f32 odd[4] = {-1.f, 1.f, 0.f, 0.f}; // mirrored: all of it
    osk_fx_clear_update(c, 9u, most.data(), W, H, odd, 1.f);
    CHECK(c->left == c->tris);
    std::free(t);
    std::printf("clamp %u: left out %.0f %%\n", clamp, 100. * skipped / (skipped + seen));
}
