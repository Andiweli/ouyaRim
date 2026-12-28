#include "mark_shapes.h"

#include "pak_read.h"
#include "util.h"

#include <meshoptimizer.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/world.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <unordered_map>

namespace oska {
namespace {

constexpr f32 kThrow = 1000.f; // how far a mark is thrown (TESV.exe 0x4dd620, 0xd15470)
constexpr f32 kBehind = 16.f;  // what is seen may stand out before what the ray of the original meets
constexpr f32 kFacing = 0.1f;  // a surface along the throw takes no picture

constexpr f32 kSmall = 0.3f;   // of its size: what is smaller stands in it, not under it
constexpr f32 kFlat = 0.5f;     // units its triangles may stray: fewer of them where it is even
constexpr f32 kCovered = 1.f;  // under something else by this much no picture is seen

struct V3 { f32 v[3]; };
f32 dot(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

struct Tri { V3 p[3], n[3]; };
struct Mesh { std::vector<Tri> tri; };
struct Cell { std::vector<u8> cell; std::vector<Tri> land; };

struct Source {
    std::vector<std::unique_ptr<PakReader>> paks;
    std::unordered_map<u64, Mesh> meshes;
    std::map<std::array<s32, 3>, Cell> cells;
    size_t held = 0;

    bool read(u64 key, std::vector<u8> &out) const {
        for (const auto &p : paks) if (p->find(key) && p->read(key, out)) return true;
        out.clear();
        return false;
    }
    const Mesh &mesh(u64 key) {
        const auto it = meshes.find(key);
        if (it != meshes.end()) return it->second;
        Mesh &m = meshes[key];
        std::vector<u8> b;
        if (!read(key, b) || b.size() < sizeof(OskMeshHeader)) return m;
        const OskMeshHeader *h = (const OskMeshHeader *)b.data();
        if (h->magic != OSK_MESH_MAGIC || (h->vertex_format != OSK_VF_STATIC && h->vertex_format != OSK_VF_STATIC_NM) ||
            (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > b.size() || (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > b.size() ||
            (u64)h->index_offset + (u64)h->index_count * 2u > b.size() || (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > b.size()) return m;
        const OskSubmesh *subs = (const OskSubmesh *)(b.data() + h->submesh_offset);
        const OskMaterial *mats = (const OskMaterial *)(b.data() + h->material_offset);
        const u16 *idx = (const u16 *)(b.data() + h->index_offset);
        for (u32 s = 0; s < h->submesh_count; s++) {
            const OskSubmesh &sm = subs[s];
            if (sm.material >= h->material_count || (u64)sm.index_first + sm.index_count > h->index_count) continue;
            const OskMaterial &mt = mats[sm.material];
            if ((mt.flags & (OSK_MAT_ALPHA_BLEND | OSK_MAT_NO_ZWRITE | OSK_MAT_DECAL | OSK_MAT_EFFECT | OSK_MAT_SKY | OSK_MAT_WATER | OSK_MAT_REFRACTION | OSK_MAT_TREE_ANIM)) ||
                mt.shader_class == OSK_SHADER_FOLIAGE || (sm.flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD))) continue;
            for (u32 t = 0; t + 2 < sm.index_count; t += 3) {
                Tri o;
                bool ok = true;
                for (int k = 0; k < 3 && ok; k++) {
                    const u32 vi = sm.vertex_first + idx[sm.index_first + t + k];
                    if (!(ok = vi < h->vertex_count)) break;
                    const u8 *v = b.data() + h->vertex_offset + (size_t)vi * h->vertex_stride;
                    for (int a = 0; a < 3; a++) o.p[k].v[a] = ((const s16 *)v)[a] * h->pos_scale[a] + h->pos_bias[a], o.n[k].v[a] = ((const s8 *)v)[8 + a] / 127.f;
                }
                if (ok) m.tri.push_back(o);
            }
        }
        held += m.tri.size() * sizeof(Tri);
        return m;
    }
    const Cell &cell(u32 world, s32 x, s32 y) { // an interior: world 0, x its form id
        const std::array<s32, 3> at = {(s32)world, x, y};
        const auto it = cells.find(at);
        if (it != cells.end()) return it->second;
        Cell &c = cells[at];
        if (read(osk_synth_key(OSK_ASSET_CELL, world, (u32)x, (u32)y), c.cell)) {
            const OskCellHeader *h = (const OskCellHeader *)c.cell.data();
            if (c.cell.size() < sizeof *h || (u64)h->ref_offset + (u64)h->ref_count * sizeof(OskCellRef) > c.cell.size() || (u64)h->mesh_offset + (u64)h->mesh_count * 8u > c.cell.size()) c.cell.clear();
        }
        std::vector<u8> b;
        if (world && read(osk_synth_key(OSK_ASSET_TERRAIN, world, (u32)x, (u32)y), b) && b.size() >= sizeof(OskTerrainHeader)) {
            const OskTerrainHeader *h = (const OskTerrainHeader *)b.data();
            const u16 *ix = (const u16 *)(b.data() + h->index_offset);
            for (int q = 0; q < 4 && osk_terrain_sound(h, (u32)b.size()); q++)
                for (u32 t = 0; t + 2 < h->index_count; t += 3) {
                    Tri o;
                    bool ok = true;
                    for (int k = 0; k < 3 && ok; k++) {
                        if (!(ok = ix[t + k] < OSK_TERRAIN_QUAD_VERTS * OSK_TERRAIN_QUAD_VERTS)) break;
                        const u8 *v = b.data() + h->quad[q].vertex_offset + ix[t + k] * 16u;
                        for (int a = 0; a < 3; a++) o.p[k].v[a] = ((const s16 *)v)[a] * h->pos_scale[a] + h->pos_bias[a], o.n[k].v[a] = ((const s8 *)v)[8 + a] / 127.f;
                    }
                    if (ok) c.land.push_back(o);
                }
        }
        return c;
    }
};

// How far along `d` the ray from `o` meets it (either side), or a negative number far behind.
f32 meets(const Tri &t, const f32 *o, const f32 *d) {
    f32 e1[3], e2[3], s[3];
    for (int k = 0; k < 3; k++) e1[k] = t.p[1].v[k] - t.p[0].v[k], e2[k] = t.p[2].v[k] - t.p[0].v[k], s[k] = o[k] - t.p[0].v[k];
    const f32 p[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]}, det = dot(e1, p);
    if (std::fabs(det) < 1e-6f) return -1e9f;
    const f32 u = dot(s, p) / det;
    if (u < 0.f || u > 1.f) return -1e9f;
    const f32 q[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]}, v = dot(d, q) / det;
    return v < 0.f || u + v > 1.f ? -1e9f : dot(e2, q) / det;
}

struct Corner { f32 at[3], n[3]; }; // in the picture's axes

} // namespace

void mark_shapes(const std::vector<std::string> &paks, const std::function<bool(u32)> &is_surface, const std::vector<OskMarkType> &types,
                 std::vector<OskMarkRef> &refs, std::vector<OskMarkVert> &vert, std::vector<u16> &index) {
    Source src;
    for (const std::string &p : paks) {
        std::string err;
        auto r = std::make_unique<PakReader>();
        if (r->open(p, &err)) src.paks.push_back(std::move(r));
        else std::fprintf(stderr, "warning: %s: %s\n", p.c_str(), err.c_str());
    }
    u32 laid = 0, most = 0, space = 0;
    for (OskMarkRef &r : refs) {
        if (r.space != space) {
            space = r.space, src.cells.clear();
            if (src.held > (512u << 20)) src.meshes.clear(), src.held = 0;
        }
        f32 w, h, deep;
        const u32 quarter = osk_mark_size(&types[r.type], r.ref, &w, &h, &deep);
        const f32 n[3] = {-r.ahead[0], -r.ahead[1], -r.ahead[2]};
        const f32 u[3] = {r.up[1] * n[2] - r.up[2] * n[1], r.up[2] * n[0] - r.up[0] * n[2], r.up[0] * n[1] - r.up[1] * n[0]}; // u x up = n (osk_gfx_decal_frame)
        const f32 round = std::sqrt(w * w + h * h) * 0.5f + deep;
        // what stands anywhere along its way
        std::vector<Tri> near;
        const auto take = [&](const Tri &t) {
            f32 lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            for (int k = 0; k < 3; k++) {
                f32 q[3];
                for (int a = 0; a < 3; a++) q[a] = t.p[k].v[a] - r.pos[a];
                const f32 c[3] = {dot(q, u), dot(q, r.up), dot(q, r.ahead)};
                for (int a = 0; a < 3; a++) lo[a] = std::min(lo[a], c[a]), hi[a] = std::max(hi[a], c[a]);
            }
            if (lo[0] > w * 0.5f || hi[0] < -w * 0.5f || lo[1] > h * 0.5f || hi[1] < -h * 0.5f || lo[2] > kThrow + deep || hi[2] < -kBehind - deep) return;
            f32 facing = 0.f;
            for (int k = 0; k < 3; k++) facing += dot(t.n[k].v, n);
            if (facing > 3.f * kFacing) near.push_back(t);
        };
        const auto look = [&](const Cell &c) {
            for (const Tri &t : c.land) take(t);
            if (c.cell.empty()) return;
            const OskCellHeader *ch = (const OskCellHeader *)c.cell.data();
            const OskCellRef *cr = (const OskCellRef *)(c.cell.data() + ch->ref_offset);
            const u64 *keys = (const u64 *)(c.cell.data() + ch->mesh_offset);
            for (u32 i = 0; i < ch->ref_count; i++) {
                const OskCellRef &o = cr[i];
                if (o.mesh_index >= ch->mesh_count || (o.flags & (OSK_REFF_MARKER | OSK_REFF_DISABLED)) || !is_surface(o.base_form_id)) continue;
                f32 q[3];
                for (int a = 0; a < 3; a++) q[a] = o.sphere[a] - r.pos[a];
                const f32 along = std::clamp(dot(q, r.ahead), 0.f, kThrow);
                for (int a = 0; a < 3; a++) q[a] -= along * r.ahead[a];
                if (o.sphere[3] < kSmall * std::min(w, h) && !(o.flags & OSK_REFF_SPHERE_ESTIMATED)) continue; // straw, pebbles
                const f32 reach = o.sphere[3] + round + kBehind;
                if (!(o.flags & OSK_REFF_SPHERE_ESTIMATED) && dot(q, q) > reach * reach) continue;
                const f32 *m = o.world, size = 1.f / std::max(std::sqrt(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]), 1e-4f);
                for (const Tri &t : src.mesh(keys[o.mesh_index]).tri) {
                    Tri x;
                    for (int k = 0; k < 3; k++)
                        for (int a = 0; a < 3; a++) x.p[k].v[a] = dot(m + a * 4, t.p[k].v) + m[a * 4 + 3], x.n[k].v[a] = dot(m + a * 4, t.n[k].v) * size;
                    take(x);
                }
            }
        };
        if (!src.cell(0, (s32)r.space, 0).cell.empty()) look(src.cell(0, (s32)r.space, 0));
        else {
            const f32 to[3] = {r.pos[0] + r.ahead[0] * kThrow, r.pos[1] + r.ahead[1] * kThrow, 0.f};
            const auto grid = [](f32 v) { return (s32)std::floor(v / 4096.f); };
            for (s32 y = grid(std::min(r.pos[1], to[1]) - round) - 1; y <= grid(std::max(r.pos[1], to[1]) + round) + 1; y++)
                for (s32 x = grid(std::min(r.pos[0], to[0]) - round) - 1; x <= grid(std::max(r.pos[0], to[0]) + round) + 1; x++) look(src.cell(r.space, x, y));
        }
        f32 first = 1e9f;
        for (const Tri &t : near)
            if (const f32 d = meets(t, r.pos, r.ahead); d >= -kBehind && d <= kThrow) first = std::min(first, d);
        if (first > kThrow) continue;
        for (int k = 0; k < 3; k++) r.center[k] = r.pos[k] + r.ahead[k] * first;
        std::map<std::array<s32, 6>, u16> seen;
        const size_t v0 = vert.size(), i0 = index.size();
        const f32 half[3] = {w * 0.5f, h * 0.5f, deep}, part = quarter ? 0.5f : 1.f, left = quarter ? 0.5f * (f32)((quarter - 1u) & 1u) : 0.f, top = quarter ? 0.5f * (f32)((quarter - 1u) >> 1) : 0.f;
        bool full = false;
        std::vector<Tri> box; // what is in reach of it
        for (const Tri &t : near) {
            bool in = true;
            for (int a = 0; a < 3 && in; a++) {
                const f32 *axis = a == 0 ? u : a == 1 ? r.up : n;
                f32 lo = 1e9f, hi = -1e9f;
                for (int k = 0; k < 3; k++) {
                    f32 q[3];
                    for (int b = 0; b < 3; b++) q[b] = t.p[k].v[b] - r.center[b];
                    lo = std::min(lo, dot(q, axis)), hi = std::max(hi, dot(q, axis));
                }
                in = lo <= half[a] && hi >= -half[a];
            }
            if (in) box.push_back(t);
        }
        const auto covered = [&](const f32 *at) {
            f32 o[3];
            for (int a = 0; a < 3; a++) o[a] = r.center[a] + u[a] * at[0] + r.up[a] * at[1] + n[a] * at[2];
            for (const Tri &x : box) if (meets(x, o, n) > kCovered) return true;
            return false;
        };
        for (const Tri &t : box) {
            std::vector<Corner> poly(3), next;
            for (int k = 0; k < 3; k++) {
                f32 q[3];
                for (int a = 0; a < 3; a++) q[a] = t.p[k].v[a] - r.center[a], poly[k].n[a] = t.n[k].v[a];
                poly[k].at[0] = dot(q, u), poly[k].at[1] = dot(q, r.up), poly[k].at[2] = dot(q, n);
            }
            for (int side = 0; side < 6 && poly.size() >= 3; side++) {
                const int a = side / 2;
                const f32 s = side & 1 ? -1.f : 1.f;
                next.clear();
                for (size_t i = 0; i < poly.size(); i++) {
                    const Corner &p = poly[i], &q = poly[(i + 1) % poly.size()];
                    const f32 dp = half[a] - s * p.at[a], dq = half[a] - s * q.at[a];
                    if (dp >= 0.f) next.push_back(p);
                    if ((dp >= 0.f) != (dq >= 0.f)) {
                        Corner c;
                        const f32 x = dp / (dp - dq);
                        for (int k = 0; k < 3; k++) c.at[k] = p.at[k] + (q.at[k] - p.at[k]) * x, c.n[k] = p.n[k] + (q.n[k] - p.n[k]) * x;
                        next.push_back(c);
                    }
                }
                poly.swap(next);
            }
            if (poly.size() < 3) continue;
            Corner mid{};
            for (const Corner &c : poly) for (int k = 0; k < 3; k++) mid.at[k] += c.at[k] / (f32)poly.size();
            bool hidden = covered(mid.at);
            for (size_t i = 0; i < poly.size() && hidden; i++) {
                f32 at[3];
                for (int k = 0; k < 3; k++) at[k] = poly[i].at[k] + (mid.at[k] - poly[i].at[k]) * 0.1f;
                hidden = covered(at);
            }
            if (hidden) continue;
            std::vector<u16> id;
            for (const Corner &c : poly) {
                std::array<s32, 6> key;
                f32 l = std::max(std::sqrt(dot(c.n, c.n)), 1e-4f);
                for (int k = 0; k < 3; k++) {
                    const f32 x = u[k] * c.at[0] + r.up[k] * c.at[1] + n[k] * c.at[2];
                    key[k] = (s32)std::lround(std::clamp(x / OSK_MARK_VERT_SCALE, -32767.f, 32767.f)), key[3 + k] = (s32)std::lround(c.n[k] / l * 127.f);
                }
                const auto it = seen.find(key);
                if (it != seen.end()) { id.push_back(it->second); continue; }
                OskMarkVert o{};
                for (int k = 0; k < 3; k++) o.pos[k] = (s16)key[k], o.nrm[k] = (s8)key[3 + k];
                o.uv[0] = f32_to_f16(left + part * (c.at[0] / w + 0.5f)), o.uv[1] = f32_to_f16(top + part * (0.5f - c.at[1] / h));
                if (vert.size() - v0 >= 0xffffu) { full = true; break; }
                id.push_back((u16)(vert.size() - v0)), seen[key] = id.back(), vert.push_back(o);
            }
            if (full) break;
            for (size_t i = 1; i + 1 < id.size(); i++)
                if (id[0] != id[i] && id[i] != id[i + 1] && id[0] != id[i + 1]) index.push_back(id[0]), index.push_back(id[i]), index.push_back(id[i + 1]);
        }
        if (!full && index.size() > i0) {
            const size_t nv = vert.size() - v0;
            std::vector<unsigned int> in(index.begin() + (ptrdiff_t)i0, index.end()), out(in.size());
            std::vector<f32> at(nv * 3);
            f32 err = 0.f;
            for (size_t i = 0; i < nv * 3; i++) at[i] = vert[v0 + i / 3].pos[i % 3] * OSK_MARK_VERT_SCALE;
            out.resize(meshopt_simplify(out.data(), in.data(), in.size(), at.data(), nv, 12, 0, kFlat, meshopt_SimplifyErrorAbsolute, &err));
            std::vector<OskMarkVert> was(vert.begin() + (ptrdiff_t)v0, vert.end());
            std::vector<s32> now(nv, -1);
            vert.resize(v0), index.resize(i0);
            for (unsigned int i : out) {
                if (now[i] < 0) now[i] = (s32)(vert.size() - v0), vert.push_back(was[i]);
                index.push_back((u16)now[i]);
            }
            full = vert.size() - v0 > OSK_MARK_MAX_VERTS;
        }
        if (full || index.size() == i0) { // (more than fits, or a sliver: by rays)
            if (full) std::printf("osk-snow: mark %08X lies on more than %u points\n", r.ref, (unsigned)OSK_MARK_MAX_VERTS);
            vert.resize(v0), index.resize(i0);
            continue;
        }
        r.vert_first = (u32)v0, r.index_first = (u32)i0, r.vert_count = (u16)(vert.size() - v0), r.index_count = (u16)(index.size() - i0);
        laid++, most = std::max<u32>(most, r.vert_count);
    }
    std::printf("osk-snow: %u of %zu marks cut out of what they lie on: %zu points, %zu triangles, at most %u points\n", laid, refs.size(), vert.size(), index.size() / 3, most);
}

}  // namespace oska
