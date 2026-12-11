// osk-sunshade: which placed objects the sun does not reach (osk/sunshade.h), from converted world + mesh paks.
//
//   osk-sunshade --world world_tamriel.osk [--world worlds.osk ...] --meshes meshes.osk [--meshes overlay.osk ...]
//                --out sunshade.osk [--jobs N] [--ref FORM ...]
//
// Mesh paks: the later ones win, as at run time. Exterior cells only. What stands in the way: opaque, still geometry of
// references that are always there (no enable parent, not disabled, no door that may open). --ref prints one's numbers.
#include "pak_read.h"
#include "sun_bake.h"

#include <common/pak_writer.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>
#include <osk/sunshade.h>
#include <osk/world.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>

using namespace osk;

namespace {

/* What lies closer over a surface than this is lying on it (a road's stones on its own dirt, one chunk of road on the
 * next): what is under it is not seen, and what is seen of the surface is in the sun. */
const f32 NEAR_BY = 64.f;

struct Mesh {
    sunb::Bvh blocks;                 // what keeps the sun off others
    std::vector<sunb::Tri3> lit;      // sample triangles (not the ones already out of the sun)
    std::vector<f32> cum;             // running area of lit[]
    struct Sub { u32 sub, first, n; };
    std::vector<Sub> subs;            // lit[] by submesh
};

bool opaque(u32 f, const OskMaterial &m, const OskSubmesh &s) {
    if (f & (OSK_MAT_ALPHA_TEST | OSK_MAT_ALPHA_BLEND | OSK_MAT_NO_ZWRITE | OSK_MAT_DECAL | OSK_MAT_EFFECT | OSK_MAT_SKY |
             OSK_MAT_WATER | OSK_MAT_REFRACTION | OSK_MAT_TREE_ANIM))
        return false;
    return m.shader_class != OSK_SHADER_FOLIAGE && !(s.flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD));
}

std::unique_ptr<Mesh> load_mesh(const std::vector<u8> &b) {
    const u8 *p = b.data();
    const OskMeshHeader *h = (const OskMeshHeader *)p;
    if (b.size() < sizeof *h || h->magic != OSK_MESH_MAGIC || h->vertex_format == OSK_VF_SKINNED || h->vertex_format == OSK_VF_TERRAIN) return nullptr;
    if ((u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > b.size() ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > b.size() ||
        (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > b.size() || (u64)h->index_offset + (u64)h->index_count * 2 > b.size())
        return nullptr;
    const OskSubmesh *subs = (const OskSubmesh *)(p + h->submesh_offset);
    const OskMaterial *mats = (const OskMaterial *)(p + h->material_offset);
    const u16 *ix = (const u16 *)(p + h->index_offset);
    auto m = std::make_unique<Mesh>();
    std::vector<sunb::Tri3> occ;
    f32 area = 0;
    for (u32 s = 0; s < h->submesh_count; s++) {
        const OskSubmesh &sm = subs[s];
        if (sm.material >= h->material_count || (u64)sm.index_first + sm.index_count > h->index_count) continue;
        const OskMaterial &mt = mats[sm.material];
        const bool blk = opaque(mt.flags, mt, sm);
        const bool smp = !(mt.flags & (OSK_MAT_EFFECT | OSK_MAT_SKY | OSK_MAT_WATER | OSK_MAT_REFRACTION)) && !(sm.flags & OSK_SUBMESH_NO_SUN);
        const u32 first = (u32)m->lit.size();
        for (u32 t = 0; t + 2 < sm.index_count; t += 3) {
            sunb::Tri3 tr;
            bool ok = true;
            for (int k = 0; k < 3; k++) {
                const u32 v = sm.vertex_first + ix[sm.index_first + t + k];
                if (v >= h->vertex_count) { ok = false; break; }
                const s16 *q = (const s16 *)(p + h->vertex_offset + (size_t)v * h->vertex_stride);
                for (int c = 0; c < 3; c++) tr.p[k].v[c] = q[c] * h->pos_scale[c] + h->pos_bias[c];
            }
            f32 n[3], a;
            if (!ok || (a = sunb::face(tr, n)) <= 0.f) continue;
            if (blk) occ.push_back(tr);
            if (smp) m->lit.push_back(tr), m->cum.push_back(area += a);
        }
        if (m->lit.size() > first) m->subs.push_back({s, first, (u32)m->lit.size() - first});
    }
    m->blocks.build(std::move(occ));
    return m;
}

struct Inst { const Mesh *m; f32 w[12], inv[12], lo[3], hi[3]; };

struct Cell {
    std::vector<u8> payload;
    const OskCellHeader *h;
    u64 world;
    std::vector<Inst> in; // what blocks
};

bool inverse34(const f32 *m, f32 *o) {
    const f32 a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const f32 A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g, det = a * A + b * B + c * C;
    if (std::fabs(det) < 1e-12f) return false;
    const f32 id = 1.f / det;
    const f32 r[9] = {A * id, -(b * i - c * h) * id, (b * f - c * e) * id, B * id, (a * i - c * g) * id, -(a * f - c * d) * id,
                      C * id, -(a * h - b * g) * id, (a * e - b * d) * id};
    for (int k = 0; k < 3; k++) {
        o[k * 4] = r[k * 3], o[k * 4 + 1] = r[k * 3 + 1], o[k * 4 + 2] = r[k * 3 + 2];
        o[k * 4 + 3] = -(r[k * 3] * m[3] + r[k * 3 + 1] * m[7] + r[k * 3 + 2] * m[11]);
    }
    return true;
}
void point(const f32 *m, const f32 *p, f32 w, f32 *o) {
    for (int r = 0; r < 3; r++) o[r] = m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + w * m[r * 4 + 3];
}

} // namespace

int main(int argc, char **argv) {
    std::vector<std::string> worlds, mesh_paths;
    std::string out;
    std::vector<u32> tell;
    u32 jobs = std::max(1u, std::thread::hardware_concurrency());
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i], v = argv[i + 1];
        if (a == "--world") worlds.push_back(v);
        else if (a == "--meshes") mesh_paths.push_back(v);
        else if (a == "--out") out = v;
        else if (a == "--jobs") jobs = (u32)std::max(1, std::atoi(v.c_str()));
        else if (a == "--ref") tell.push_back((u32)std::strtoul(v.c_str(), nullptr, 16));
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    if (worlds.empty() || mesh_paths.empty() || out.empty()) { std::fprintf(stderr, "usage: osk-sunshade --world PAK... --meshes PAK... --out PAK\n"); return 2; }
    std::string err;
    std::vector<oska::PakReader> mp(mesh_paths.size());
    for (size_t i = 0; i < mp.size(); i++)
        if (!mp[i].open(mesh_paths[i], &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::unordered_map<u64, std::unique_ptr<Mesh>> meshes;
    auto mesh = [&](u64 key) -> const Mesh * {
        auto it = meshes.find(key);
        if (it == meshes.end()) {
            std::vector<u8> b;
            std::unique_ptr<Mesh> m;
            for (size_t i = mp.size(); i-- > 0;)
                if (mp[i].find(key)) { if (mp[i].read(key, b)) m = load_mesh(b); break; }
            it = meshes.emplace(key, std::move(m)).first;
        }
        return it->second.get();
    };
    std::vector<Cell> cells;
    std::map<std::tuple<u64, int, int>, u32> grid;
    const u16 not_there = OSK_REFF_MARKER | OSK_REFF_FLORA | OSK_REFF_LIGHT | OSK_REFF_ACTIVATOR | OSK_REFF_DISABLED | OSK_REFF_ENABLE_PARENT | OSK_REFF_DOOR;
    for (const auto &wp : worlds) {
        oska::PakReader w;
        if (!w.open(wp, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        for (const auto &e : w.entries()) {
            if (e.type != OSK_ASSET_CELL) continue;
            Cell c;
            if (!w.read(e.key, c.payload, &err) || c.payload.size() < sizeof(OskCellHeader)) continue;
            c.h = (const OskCellHeader *)c.payload.data();
            if (c.h->magic != OSK_CELL_MAGIC || !(c.h->flags & OSK_CELLF_EXTERIOR) ||
                (u64)c.h->ref_offset + (u64)c.h->ref_count * sizeof(OskCellRef) > c.payload.size() ||
                (u64)c.h->mesh_offset + (u64)c.h->mesh_count * 8 > c.payload.size()) continue;
            c.world = c.h->world_form_id;
            const OskCellRef *refs = (const OskCellRef *)(c.payload.data() + c.h->ref_offset);
            const u64 *keys = (const u64 *)(c.payload.data() + c.h->mesh_offset);
            for (u32 r = 0; r < c.h->ref_count; r++) {
                if (refs[r].mesh_index >= c.h->mesh_count) continue;
                const Mesh *m = mesh(keys[refs[r].mesh_index]);
                if (!m || m->blocks.empty() || refs[r].flags & not_there) continue;
                Inst n;
                n.m = m;
                std::memcpy(n.w, refs[r].world, sizeof n.w);
                if (!inverse34(n.w, n.inv)) continue;
                for (int k = 0; k < 3; k++) n.lo[k] = 1e30f, n.hi[k] = -1e30f;
                for (int q = 0; q < 8; q++) {
                    const f32 v[3] = {q & 1 ? m->blocks.hi()[0] : m->blocks.lo()[0], q & 2 ? m->blocks.hi()[1] : m->blocks.lo()[1], q & 4 ? m->blocks.hi()[2] : m->blocks.lo()[2]};
                    f32 o[3];
                    point(n.w, v, 1.f, o);
                    for (int k = 0; k < 3; k++) n.lo[k] = std::min(n.lo[k], o[k]), n.hi[k] = std::max(n.hi[k], o[k]);
                }
                c.in.push_back(n);
            }
            grid[{c.world, c.h->grid_x, c.h->grid_y}] = (u32)cells.size();
            cells.push_back(std::move(c));
        }
    }
    std::printf("%zu exterior cells, %zu models\n", cells.size(), meshes.size());
    /* Skyrim's own light (docs/env): (x, 20, 150) normalised, x from 200 in the morning to -200 in the evening */
    static const f32 xs[7] = {200.f, 133.f, 66.f, 0.f, -66.f, -133.f, -200.f};
    f32 dirs[7][3];
    for (int i = 0; i < 7; i++) {
        const f32 l = std::sqrt(xs[i] * xs[i] + 400.f + 22500.f);
        dirs[i][0] = xs[i] / l, dirs[i][1] = 20.f / l, dirs[i][2] = 150.f / l;
    }
    std::vector<std::vector<std::pair<u32, u32>>> found(cells.size());
    std::atomic<u32> next{0};
    std::vector<std::thread> th;
    for (u32 t = 0; t < jobs; t++)
        th.emplace_back([&]() {
            std::vector<const Inst *> near, over;
            for (u32 ci; (ci = next.fetch_add(1)) < cells.size();) {
                const Cell &c = cells[ci];
                near.clear();
                for (int y = -1; y <= 1; y++)
                    for (int x = -1; x <= 1; x++) {
                        auto g = grid.find({c.world, c.h->grid_x + x, c.h->grid_y + y});
                        if (g == grid.end()) continue;
                        for (const Inst &n : cells[g->second].in) near.push_back(&n);
                    }
                const OskCellRef *refs = (const OskCellRef *)(c.payload.data() + c.h->ref_offset);
                const u64 *keys = (const u64 *)(c.payload.data() + c.h->mesh_offset);
                for (u32 r = 0; r < c.h->ref_count; r++) {
                    if (refs[r].mesh_index >= c.h->mesh_count || refs[r].flags & OSK_REFF_MARKER) continue;
                    const auto mi = meshes.find(keys[refs[r].mesh_index]);
                    if (mi == meshes.end() || !mi->second || mi->second->lit.empty()) continue;
                    const Mesh &m = *mi->second;
                    /* what the light's fan over this object passes through */
                    const f32 *sp = refs[r].sphere;
                    over.clear();
                    for (const Inst *n : near) {
                        if (n->hi[2] < sp[2] - sp[3] || n->lo[1] > sp[1] + sp[3] + 600.f || n->hi[1] < sp[1] - sp[3]) continue;
                        const f32 reach = sp[3] + std::max(0.f, n->hi[2] - sp[2] + sp[3]) * 1.34f;
                        if (n->lo[0] > sp[0] + reach || n->hi[0] < sp[0] - reach) continue;
                        over.push_back(n);
                    }
                    if (over.empty()) continue;
                    const f32 det = refs[r].world[0] * (refs[r].world[5] * refs[r].world[10] - refs[r].world[6] * refs[r].world[9]) -
                                    refs[r].world[1] * (refs[r].world[4] * refs[r].world[10] - refs[r].world[6] * refs[r].world[8]) +
                                    refs[r].world[2] * (refs[r].world[4] * refs[r].world[9] - refs[r].world[5] * refs[r].world[8]);
                    u32 seen = 0, open = 0;
                    const u32 N = 64;
                    /* the share of lit[first..first + n) that is in the sun over the day, -1 = faces away from it */
                    auto sunny = [&](u32 first, u32 n_, bool others_only) -> f32 {
                    seen = open = 0;
                    const f32 from = first ? m.cum[first - 1] : 0.f, to = m.cum[first + n_ - 1];
                    for (u32 s = 0; s < N; s++) {
                        const f32 want = from + ((f32)s + 0.5f) / (f32)N * (to - from);
                        const size_t ti = (size_t)(std::lower_bound(m.cum.begin() + first, m.cum.begin() + first + n_, want) - m.cum.begin());
                        const sunb::Tri3 &q = m.lit[std::min(ti, (size_t)first + n_ - 1)];
                        sunb::Tri3 wt;
                        for (int k = 0; k < 3; k++) point(refs[r].world, q.p[k].v, 1.f, wt.p[k].v);
                        f32 n[3], a = (f32)((s * 7) % 16 + 0.5f) / 16.f, b = (f32)((s * 5) % 16 + 0.5f) / 16.f, o[3];
                        if (a + b > 1.f) a = 1.f - a, b = 1.f - b;
                        if (sunb::face(wt, n) <= 0.f) continue;
                        if (det < 0.f) for (f32 &k : n) k = -k;
                        for (int k = 0; k < 3; k++) o[k] = wt.p[0].v[k] + a * (wt.p[1].v[k] - wt.p[0].v[k]) + b * (wt.p[2].v[k] - wt.p[0].v[k]) + n[k] * 4.f;
                        for (int d = 0; d < 7; d++) {
                            if (sunb::Bvh::dot(n, dirs[d]) < 0.08f) continue;
                            seen++;
                            bool hit = false;
                            for (const Inst *in : over) {
                                if (others_only && in->m == &m && !std::memcmp(in->w, refs[r].world, sizeof in->w)) continue;
                                f32 lo = 0.f, hi = 8192.f; /* the box first */
                                for (int k = 0; k < 3 && lo <= hi; k++) {
                                    const f32 iv = 1.f / (std::fabs(dirs[d][k]) > 1e-6f ? dirs[d][k] : 1e-6f);
                                    f32 p0 = (in->lo[k] - o[k]) * iv, p1 = (in->hi[k] - o[k]) * iv;
                                    if (p0 > p1) std::swap(p0, p1);
                                    lo = std::max(lo, p0), hi = std::min(hi, p1);
                                }
                                if (lo > hi) continue;
                                f32 oo[3], od[3];
                                point(in->inv, o, 1.f, oo);
                                point(in->inv, dirs[d], 0.f, od);
                                if ((hit = in->m->blocks.hit(oo, od, 8192.f, NEAR_BY))) break;
                            }
                            open += !hit;
                        }
                    }
                    return seen ? (f32)open / (f32)seen : -1.f;
                    };
                    const f32 vis = sunny(0, (u32)m.lit.size(), false);
                    if (vis < 0.f) continue;
                    for (u32 f : tell)
                        if (f == refs[r].form_id) std::printf("ref %08X: %u of %u open, %zu things over it\n", f, open, seen, over.size());
                    /* under a third of it in the sun: so much less of it; hardly any: none */
                    const f32 k = (0.35f - vis) / 0.25f;
                    const int q = (int)std::lround(std::max(0.f, std::min(1.f, k)) * 3.f); /* few steps: each is a copy of the frame's constants */
                    u32 mask = 0;
                    if (q < 3 && sp[3] > 200.f && m.subs.size() > 1)
                        for (const Mesh::Sub &su : m.subs)
                            if (su.sub < OSK_SUNSHADE_SUBS && sunny(su.first, su.n, true) >= 0.f && (f32)open < 0.15f * (f32)seen) mask |= 4u << su.sub;
                    if (q || mask) found[ci].push_back({refs[r].form_id, (u32)q | mask});
                }
            }
        });
    for (auto &t : th) t.join();
    std::map<u32, u32> all;
    for (const auto &f : found)
        for (const auto &p : f) all[p.first] = p.second;
    OskSunShadeHeader h{OSK_SUNSHADE_MAGIC, OSK_SUNSHADE_VERSION, (u32)all.size(), 0};
    std::vector<u8> pl((const u8 *)&h, (const u8 *)&h + sizeof h);
    u32 full = 0;
    for (const auto &p : all) pl.insert(pl.end(), (const u8 *)&p.first, (const u8 *)&p.first + 4);
    u32 parts = 0;
    for (const auto &p : all) pl.insert(pl.end(), (const u8 *)&p.second, (const u8 *)&p.second + 4), full += (p.second & 3u) == 3u, parts += p.second > 3u;
    PakWriter pw;
    if (!pw.open(out) || !pw.add(osk_path_key(OSK_SUNSHADE_KEY_PATH), OSK_ASSET_RAW, pl.data(), pl.size(), OSK_SUNSHADE_KEY_PATH) || !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu references in the shade (%u all of it, %u parts of it), %zu B\n", out.c_str(), all.size(), full, parts, pl.size());
    return 0;
}
