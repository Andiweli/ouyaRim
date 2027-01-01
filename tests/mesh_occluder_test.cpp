// asset/mesh_occluder.h: the simple shape of a mesh hides what the mesh hides and no more: a line of sight it stops, the mesh stops,
// a window stays open (but for 2 units at its rim, seen up to 31 degrees askew at stones 6 deep). Synthetic wall of uneven stones, no game data.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include <osk/mesh.h>

extern "C" {
#include "asset/asset_shim.h"
#include "asset/mesh_occluder.h"
}

static int g_failures;
#define CHECK(c) \
    do { \
        if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); g_failures++; } \
    } while (0)

static std::mt19937 rng(7);
static f32 rnd(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)(rng() % 100001) / 100000.f; }

static const u32 kSide = 41; /* points: 40 x 40 squares of 25 units */
static const f32 kStep = 25.f, kWindow[4] = {500.f, 500.f, 625.f, 675.f};
static f32 to_rim(f32 x, f32 z) { // how far a place is from the window's
    const f32 dx = std::fmax(std::fmax(kWindow[0] - x, x - kWindow[2]), 0.f), dz = std::fmax(std::fmax(kWindow[1] - z, z - kWindow[3]), 0.f);
    if (dx > 0.f || dz > 0.f) return std::hypot(dx, dz);
    return std::fmin(std::fmin(x - kWindow[0], kWindow[2] - x), std::fmin(z - kWindow[1], kWindow[3] - z));
}
static bool window(f32 x, f32 z) { return x > kWindow[0] && x < kWindow[2] && z > kWindow[1] && z < kWindow[3]; }

// seen from -y; every square has vertices of its own, as with hard edges
static std::vector<u8> make_wall(u32 material_flags) {
    static f32 depth[kSide][kSide];
    for (auto &r : depth)
        for (f32 &d : r) d = std::round(rnd(-6.f, 6.f));
    std::vector<s16> v;
    std::vector<u16> ix;
    for (u32 z = 0; z + 1 < kSide; z++)
        for (u32 x = 0; x + 1 < kSide; x++) {
            if (window((x + .5f) * kStep, (z + .5f) * kStep)) continue;
            const u16 a = (u16)(v.size() / 10);
            for (u32 k = 0; k < 4; k++) {
                const u32 px = x + (k & 1), pz = z + (k >> 1);
                const s16 q[10] = {(s16)(px * 25), (s16)depth[pz][px], (s16)(pz * 25)};
                v.insert(v.end(), q, q + 10);
            }
            for (u16 k : {0, 1, 3, 0, 3, 2}) ix.push_back((u16)(a + k));
        }
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC, h.version = OSK_MESH_VERSION, h.vertex_format = OSK_VF_STATIC, h.vertex_stride = 20;
    h.vertex_count = (u32)v.size() / 10, h.index_count = (u32)ix.size(), h.submesh_count = 1, h.material_count = 1;
    h.submesh_offset = sizeof h;
    h.material_offset = (h.submesh_offset + sizeof(OskSubmesh) + 7) & ~7u;
    h.vertex_offset = h.material_offset + sizeof(OskMaterial);
    h.index_offset = h.vertex_offset + (u32)v.size() * 2;
    for (u32 a = 0; a < 3; a++) h.pos_scale[a] = 1.f;
    h.bounds_min[1] = -6.f, h.bounds_max[0] = h.bounds_max[2] = (kSide - 1) * kStep, h.bounds_max[1] = 6.f;
    std::vector<u8> m(h.index_offset + ix.size() * 2);
    std::memcpy(m.data(), &h, sizeof h);
    OskSubmesh s{};
    s.vertex_count = h.vertex_count, s.index_count = h.index_count;
    std::memcpy(m.data() + h.submesh_offset, &s, sizeof s);
    OskMaterial mt{};
    mt.diffuse_key = 1, mt.normal_key = 2, mt.flags = material_flags;
    std::memcpy(m.data() + h.material_offset, &mt, sizeof mt);
    std::memcpy(m.data() + h.vertex_offset, v.data(), v.size() * 2);
    std::memcpy(m.data() + h.index_offset, ix.data(), ix.size() * 2);
    return m;
}

static bool stops(const f32 *a, const f32 *b, const f32 *c, const f32 *o, const f32 *d) {
    const double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const double p[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
    const double det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
    if (std::fabs(det) < 1e-9) return false;
    const double t[3] = {o[0] - a[0], o[1] - a[1], o[2] - a[2]};
    const double u = (t[0] * p[0] + t[1] * p[1] + t[2] * p[2]) / det;
    const double q[3] = {t[1] * e1[2] - t[2] * e1[1], t[2] * e1[0] - t[0] * e1[2], t[0] * e1[1] - t[1] * e1[0]};
    const double v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det;
    return u >= -1e-6 && v >= -1e-6 && u + v <= 1 + 1e-6;
}

int main() {
    auto *r = (OskMeshOccluderReader *)std::calloc(1, osk_mesh_occluder_reader_size());
    auto *w = (OskMeshOccluderWork *)std::calloc(1, osk_mesh_occluder_work_size());

    std::vector<u8> m = make_wall(0);
    OskMeshOccluderInput *in = osk_mesh_occluder_read(r, m.data(), (u32)m.size(), 0.f);
    CHECK(in);
    if (!in) return 1;
    CHECK(in->point_count == kSide * kSide - 4 * 6); // joined, without those in the window
    OskMeshOccluder *o = osk_mesh_occluder_build(w, in);
    CHECK(o);
    if (!o) return 1;
    CHECK(o->tri_count >= 2 && o->tri_count <= 1600);
    std::printf("%u triangles of %u\n", o->tri_count, in->tri_count);
    { // its parts are all of it, each with its own points, in its ball
        const OskMeshOccluderPart *p = osk_mesh_occluder_parts(o);
        u32 nt = 0, nv = 0;
        f32 area = 0.f;
        for (u32 k = 0; k < o->part_count; nt += p[k].tri_count, nv += p[k].vert_count, area += p[k].area, k++) {
            CHECK(p[k].tri_first == nt && p[k].vert_first == nv && p[k].tri_count >= 1 && p[k].tri_count <= OSK_MESH_OCCLUDER_PART);
            for (u32 i = 0; i < p[k].tri_count * 3u; i++) {
                const u32 v = osk_mesh_occluder_tris(o)[p[k].tri_first * 3u + i];
                CHECK(v >= p[k].vert_first && v < (u32)p[k].vert_first + p[k].vert_count);
            }
            for (u32 v = p[k].vert_first; v < (u32)p[k].vert_first + p[k].vert_count; v++) {
                const f32 *q = osk_mesh_occluder_verts(o) + v * 3u;
                const f32 d = std::sqrt((q[0] - p[k].mid[0]) * (q[0] - p[k].mid[0]) + (q[1] - p[k].mid[1]) * (q[1] - p[k].mid[1]) + (q[2] - p[k].mid[2]) * (q[2] - p[k].mid[2]));
                CHECK(d <= p[k].radius + 0.01f);
            }
        }
        CHECK(nt == o->tri_count && nv == o->vert_count && std::fabs(area - o->area_score) < 0.01f * area);
    }

    OskMeshHeader h;
    std::memcpy(&h, m.data(), sizeof h);
    std::vector<f32> v(h.vertex_count * 3);
    for (u32 i = 0; i < h.vertex_count; i++) {
        s16 q[3];
        std::memcpy(q, m.data() + h.vertex_offset + i * 20, 6);
        for (u32 a = 0; a < 3; a++) v[i * 3 + a] = q[a];
    }
    const u16 *ix = (const u16 *)(m.data() + h.index_offset);
    const f32 *ov = osk_mesh_occluder_verts(o);
    const u16 *ot = osk_mesh_occluder_tris(o);
    u32 both = 0, mesh_only = 0, occluder_only = 0, in_window = 0;
    for (u32 n = 0; n < 4000; n++) {
        // (every fourth line of sight goes through the window or by its rim)
        const f32 at[3] = {n % 4 ? rnd(-20.f, 1020.f) : rnd(490.f, 635.f), 0.f, n % 4 ? rnd(-20.f, 1020.f) : rnd(490.f, 685.f)};
        const f32 d[3] = {rnd(-.6f, .6f), 1.f, rnd(-.6f, .6f)};
        const f32 from[3] = {at[0] - d[0] * 100.f, -100.f, at[2] - d[2] * 100.f};
        bool a = false, b = false;
        for (u32 t = 0; t < h.index_count && !a; t += 3) a = stops(&v[ix[t] * 3], &v[ix[t + 1] * 3], &v[ix[t + 2] * 3], from, d);
        for (u32 t = 0; t < o->tri_count && !b; t++) b = stops(ov + ot[t * 3] * 3, ov + ot[t * 3 + 1] * 3, ov + ot[t * 3 + 2] * 3, from, d);
        both += a && b, mesh_only += a && !b, occluder_only += b && !a && to_rim(at[0], at[2]) > 8.f, in_window += !a && window(at[0], at[2]);
    }
    std::printf("stopped by both %u, by the mesh %u, by the shape alone %u; through the window %u\n", both, mesh_only, occluder_only, in_window);
    CHECK(in_window > 300);
    CHECK(occluder_only == 0);
    CHECK(both > 20 * mesh_only);
    oskshim_free(o);
    oskshim_free(in);

    for (u32 f : {(u32)OSK_MAT_ALPHA_TEST, (u32)OSK_MAT_ALPHA_BLEND, (u32)OSK_MAT_TWO_SIDED, (u32)OSK_MAT_DECAL}) {
        m = make_wall(f);
        CHECK(!osk_mesh_occluder_read(r, m.data(), (u32)m.size(), 0.f)); // one sees through these
    }
    m = make_wall(0);
    for (u32 n = 0; n < 3000; n++) { // damaged: no crash
        std::vector<u8> bad(m.begin(), m.begin() + (n % 3 ? m.size() : rng() % m.size()));
        for (u32 k = 0; k < 4 && !bad.empty(); k++) bad[rng() % (n % 2 && bad.size() > 400 ? 400 : bad.size())] = (u8)rng();
        if ((in = osk_mesh_occluder_read(r, bad.data(), (u32)bad.size(), 0.f))) {
            if (n % 16 == 0) oskshim_free(osk_mesh_occluder_build(w, in));
            oskshim_free(in);
        }
    }
    std::free(r);
    std::free(w);
    if (!g_failures) std::puts("ok");
    return g_failures != 0;
}
