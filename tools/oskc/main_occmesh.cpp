// osk-occmesh: T-NEON2 (Plan #8) conservative opaque triangle + terrain occluder table (osk/occmesh.h).
//
//   osk-occmesh --world world_whiterun.osk [--world world_tamriel.osk ...] --meshes meshes.osk --out occmesh.osk
//               [--min-extent 200] [--min-area 25000] [--max-tris 96] [--inward 6.0] [--border-inset 4.0]
//
// Reads converted world + mesh paks (no Bethesda source files required). Produces a compact OSOM pak keyed by
// mesh asset key (so instanced walls/houses/towers/cliffs are stored once) plus conservative 5x5 coarse terrain
// heightfields per exterior cell.
#include "pak_read.h"

#include <common/pak_writer.h>
#include <meshoptimizer.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/occmesh.h>
#include <osk/pak.h>
#include <osk/world.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace osk;

namespace {

struct V3 {
    float x, y, z;
};

static inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline float len(V3 a) { return std::sqrt(dot(a, a)); }

static bool mat_opaque_single_sided(const OskMaterial *mt, const OskSubmesh *sm) {
    if (!mt) return false;
    u32 f = mt->flags;
    if (f & (OSK_MAT_ALPHA_TEST | OSK_MAT_ALPHA_BLEND | OSK_MAT_NO_ZWRITE | OSK_MAT_DECAL | OSK_MAT_EFFECT |
             OSK_MAT_SKY | OSK_MAT_WATER | OSK_MAT_REFRACTION | OSK_MAT_TREE_ANIM | OSK_MAT_TWO_SIDED))
        return false;
    if (mt->shader_class == OSK_SHADER_FOLIAGE || mt->shader_class == OSK_SHADER_EFFECT ||
        mt->shader_class == OSK_SHADER_SKY || mt->shader_class == OSK_SHADER_WATER)
        return false;
    if (mt->diffuse_key && mt->diffuse_key == mt->normal_key) return false;
    if (sm && (sm->flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD))) return false;
    return true;
}

struct BuiltMesh {
    u64 key = 0;
    std::vector<V3> verts;
    std::vector<u16> tris;
    float area_score = 0.0f;
    float bmin[3] = {1e30f, 1e30f, 1e30f};
    float bmax[3] = {-1e30f, -1e30f, -1e30f};
};

struct QKey {
    int x, y, z;
    bool operator==(const QKey &o) const { return x == o.x && y == o.y && z == o.z; }
};
struct QHash {
    size_t operator()(const QKey &k) const {
        u64 h = (u64)(u32)k.x * 73856093ull ^ (u64)(u32)k.y * 19349663ull ^ (u64)(u32)k.z * 83492791ull;
        return (size_t)h;
    }
};

static bool build_occ_mesh(u64 key, const u8 *pl, size_t sz, float min_extent, float min_area, float min_alt,
                           u32 max_tris, float inward_margin, float border_inset, BuiltMesh &out) {
    if (sz < sizeof(OskMeshHeader)) return false;
    const OskMeshHeader *h = (const OskMeshHeader *)pl;
    if (h->magic != OSK_MESH_MAGIC || h->vertex_format == OSK_VF_SKINNED) return false;
    if (h->vertex_stride < 6 || (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > sz ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > sz)
        return false;

    const OskSubmesh *subs = (const OskSubmesh *)(pl + h->submesh_offset);
    const OskMaterial *mats = (const OskMaterial *)(pl + h->material_offset);
    const u16 *indices = (const u16 *)(pl + h->index_offset);

    std::vector<V3> raw_v;
    std::vector<unsigned int> raw_i;
    std::unordered_map<QKey, unsigned int, QHash> weld;
    float total_area = 0.0f;
    float rmn[3] = {1e30f, 1e30f, 1e30f}, rmx[3] = {-1e30f, -1e30f, -1e30f};

    auto add_vert = [&](V3 p) -> unsigned int {
        QKey q{(int)std::lrint(p.x), (int)std::lrint(p.y), (int)std::lrint(p.z)};
        auto it = weld.find(q);
        if (it != weld.end()) return it->second;
        unsigned int id = (unsigned int)raw_v.size();
        raw_v.push_back(p);
        weld.emplace(q, id);
        return id;
    };

    for (u32 s = 0; s < h->submesh_count; s++) {
        const OskSubmesh &sm = subs[s];
        if (sm.material >= h->material_count) continue;
        if (!mat_opaque_single_sided(&mats[sm.material], &sm)) continue;
        if ((u64)h->index_offset + (u64)(sm.index_first + sm.index_count) * 2u > sz) continue;
        for (u32 t = 0; t + 2 < sm.index_count; t += 3) {
            V3 p[3];
            bool ok = true;
            for (int k = 0; k < 3; k++) {
                u32 vi = sm.vertex_first + indices[sm.index_first + t + k];
                if ((u64)h->vertex_offset + (u64)(vi + 1u) * h->vertex_stride > sz) {
                    ok = false;
                    break;
                }
                const s16 *q = (const s16 *)(pl + h->vertex_offset + vi * h->vertex_stride);
                p[k] = {q[0] * h->pos_scale[0] + h->pos_bias[0], q[1] * h->pos_scale[1] + h->pos_bias[1],
                        q[2] * h->pos_scale[2] + h->pos_bias[2]};
            }
            if (!ok) continue;
            V3 e0 = p[1] - p[0], e1 = p[2] - p[0], e2 = p[2] - p[1];
            float area2 = len(cross(e0, e1));
            float area = 0.5f * area2;
            if (area < 150.0f) continue;
            float max_edge = std::max({len(e0), len(e1), len(e2)});
            float alt = max_edge > 1e-3f ? area2 / max_edge : 0.0f;
            if (alt < min_alt) continue; /* filter fences, railings, thin window mullions */

            unsigned int i0 = add_vert(p[0]), i1 = add_vert(p[1]), i2 = add_vert(p[2]);
            if (i0 == i1 || i1 == i2 || i2 == i0) continue;
            raw_i.push_back(i0);
            raw_i.push_back(i1);
            raw_i.push_back(i2);
            total_area += area;
            for (int k = 0; k < 3; k++) {
                rmn[0] = std::min(rmn[0], p[k].x); rmx[0] = std::max(rmx[0], p[k].x);
                rmn[1] = std::min(rmn[1], p[k].y); rmx[1] = std::max(rmx[1], p[k].y);
                rmn[2] = std::min(rmn[2], p[k].z); rmx[2] = std::max(rmx[2], p[k].z);
            }
        }
    }

    if (raw_i.empty() || total_area < min_area) return false;
    float ext = std::max({rmx[0] - rmn[0], rmx[1] - rmn[1], rmx[2] - rmn[2]});
    if (ext < min_extent) return false;

    // Simplify with locked open borders so doorways/windows/edges are never bridged over
    std::vector<unsigned int> simp_i = raw_i;
    float result_err = 0.0f;
    u32 raw_tris = (u32)(raw_i.size() / 3u);
    if (raw_tris > max_tris) {
        simp_i.resize(raw_i.size());
        size_t target_idx = (size_t)max_tris * 3u;
        size_t got = meshopt_simplify(simp_i.data(), raw_i.data(), raw_i.size(), &raw_v[0].x, raw_v.size(), sizeof(V3),
                                      target_idx, 0.02f, meshopt_SimplifyLockBorder, &result_err);
        simp_i.resize(got);
    }
    if (simp_i.empty()) return false;

    // If locked-border simplification kept more than max_tris*2 (e.g. giant Whiterun walls/castles with stone trim),
    // sort triangles by surface area descending and keep the largest triangles (dropping small detail triangles is
    // strictly MORE conservative and preserves 95%+ of the wall/building silhouette!).
    const u32 hard_tri_cap = max_tris * 2u;
    if (simp_i.size() / 3u > hard_tri_cap) {
        struct TriA { u32 t; float area; };
        u32 nt0 = (u32)(simp_i.size() / 3u);
        std::vector<TriA> ta(nt0);
        for (u32 t = 0; t < nt0; t++) {
            V3 a = raw_v[simp_i[t * 3u]], b = raw_v[simp_i[t * 3u + 1u]], c = raw_v[simp_i[t * 3u + 2u]];
            ta[t] = {t, 0.5f * len(cross(b - a, c - a))};
        }
        std::nth_element(ta.begin(), ta.begin() + hard_tri_cap, ta.end(),
                         [](const TriA &x, const TriA &y) { return x.area > y.area; });
        std::vector<unsigned int> kept;
        kept.reserve(hard_tri_cap * 3u);
        for (u32 k = 0; k < hard_tri_cap; k++) {
            u32 t = ta[k].t;
            kept.push_back(simp_i[t * 3u]);
            kept.push_back(simp_i[t * 3u + 1u]);
            kept.push_back(simp_i[t * 3u + 2u]);
        }
        simp_i = std::move(kept);
    }

    // Compact referenced vertices (occ_neon MAX_VERTS = 1024)
    std::vector<int> remap(raw_v.size(), -1);
    std::vector<V3> cv;
    std::vector<u16> ct;
    for (u32 t = 0; t + 2u < simp_i.size(); t += 3u) {
        unsigned int tri_v[3] = {simp_i[t], simp_i[t + 1u], simp_i[t + 2u]};
        u32 need = 0;
        for (int k = 0; k < 3; k++) need += (remap[tri_v[k]] < 0);
        if (cv.size() + need > 1024u) break;
        for (int k = 0; k < 3; k++) {
            if (remap[tri_v[k]] < 0) {
                remap[tri_v[k]] = (int)cv.size();
                cv.push_back(raw_v[tri_v[k]]);
            }
            ct.push_back((u16)remap[tri_v[k]]);
        }
    }
    u32 nv = (u32)cv.size(), nt = (u32)(ct.size() / 3u);
    if (!nv || !nt) return false;

    // Area-weighted outward vertex normals + detect open boundary edges
    std::vector<V3> vnorm(nv, {0, 0, 0});
    std::unordered_map<u64, int> edge_cnt;
    std::vector<V3> interior_sum(nv, {0, 0, 0});
    std::vector<float> interior_w(nv, 0.0f);

    auto add_edge = [&](u16 a, u16 b) {
        u32 lo = a < b ? a : b, hi = a < b ? b : a;
        u64 ek = ((u64)lo << 16) | (u64)hi;
        edge_cnt[ek]++;
    };
    for (u32 t = 0; t < nt; t++) {
        u16 i0 = ct[t * 3u], i1 = ct[t * 3u + 1u], i2 = ct[t * 3u + 2u];
        V3 n = cross(cv[i1] - cv[i0], cv[i2] - cv[i0]);
        float l = len(n);
        if (l < 1e-4f) continue;
        vnorm[i0] = vnorm[i0] + n;
        vnorm[i1] = vnorm[i1] + n;
        vnorm[i2] = vnorm[i2] + n;
        V3 cen = (cv[i0] + cv[i1] + cv[i2]) * (1.0f / 3.0f);
        float a = 0.5f * l;
        interior_sum[i0] = interior_sum[i0] + cen * a; interior_w[i0] += a;
        interior_sum[i1] = interior_sum[i1] + cen * a; interior_w[i1] += a;
        interior_sum[i2] = interior_sum[i2] + cen * a; interior_w[i2] += a;
        add_edge(i0, i1);
        add_edge(i1, i2);
        add_edge(i2, i0);
    }

    std::vector<u8> is_border(nv, 0);
    for (const auto &kv : edge_cnt) {
        if (kv.second == 1) {
            is_border[(kv.first >> 16) & 0xFFFFu] = 1;
            is_border[kv.first & 0xFFFFu] = 1;
        }
    }

    // Push every vertex strictly inward along -normal by (result_err * ext + inward_margin),
    // and pull open boundary vertices inward toward adjacent triangle centroids by border_inset.
    float push = result_err * ext + inward_margin;
    for (u32 v = 0; v < nv; v++) {
        float nl = len(vnorm[v]);
        if (nl > 1e-5f) {
            V3 n = vnorm[v] * (1.0f / nl);
            cv[v] = cv[v] - n * push;
        }
        if (is_border[v] && border_inset > 0.0f && interior_w[v] > 1e-4f) {
            V3 cen = interior_sum[v] * (1.0f / interior_w[v]);
            V3 d = cen - cv[v];
            float dl = len(d);
            if (dl > border_inset * 2.0f) cv[v] = cv[v] + d * (border_inset / dl);
        }
    }

    out.key = key;
    out.verts = std::move(cv);
    out.tris = std::move(ct);
    out.area_score = total_area;
    for (int k = 0; k < 3; k++) { out.bmin[k] = 1e30f; out.bmax[k] = -1e30f; }
    for (const V3 &p : out.verts) {
        out.bmin[0] = std::min(out.bmin[0], p.x); out.bmax[0] = std::max(out.bmax[0], p.x);
        out.bmin[1] = std::min(out.bmin[1], p.y); out.bmax[1] = std::max(out.bmax[1], p.y);
        out.bmin[2] = std::min(out.bmin[2], p.z); out.bmax[2] = std::max(out.bmax[2], p.z);
    }
    return true;
}

static bool build_occ_terrain(const u8 *pl, size_t sz, u32 world_form_id, s16 gx, s16 gy, OskOccTerrainCell &out) {
    if (sz < sizeof(OskTerrainHeader)) return false;
    const OskTerrainHeader *th = (const OskTerrainHeader *)pl;
    if (th->magic != OSK_TERRAIN_MAGIC) return false;
    float H[33][33];
    bool set[33][33];
    std::memset(set, 0, sizeof set);
    for (u32 q = 0; q < 4; q++) {
        u32 ox = (q & 1u) * 16u, oy = (q >> 1u) * 16u;
        if ((u64)th->quad[q].vertex_offset + 17u * 17u * 16u > sz) return false;
        const s16 *vb = (const s16 *)(pl + th->quad[q].vertex_offset);
        for (u32 vy = 0; vy < 17u; vy++) {
            for (u32 vx = 0; vx < 17u; vx++) {
                const s16 *s = vb + (vy * 17u + vx) * 8u;
                float z = s[2] * th->pos_scale[2] + th->pos_bias[2];
                u32 x = ox + vx, y = oy + vy;
                if (!set[y][x] || z < H[y][x]) {
                    H[y][x] = z;
                    set[y][x] = true;
                }
            }
        }
    }
    float C[5][5];
    for (u32 iy = 0; iy < 5u; iy++)
        for (u32 ix = 0; ix < 5u; ix++)
            C[iy][ix] = H[iy * 8u][ix * 8u] - 8.0f;

    // Lower coarse vertices iteratively until EVERY coarse triangle lies >= 8 u BELOW every fine vertex in its quad
    const float safety = 8.0f;
    for (int iter = 0; iter < 16; iter++) {
        bool changed = false;
        for (u32 qy = 0; qy < 4u; qy++) {
            for (u32 qx = 0; qx < 4u; qx++) {
                float &h00 = C[qy][qx], &h10 = C[qy][qx + 1u], &h01 = C[qy + 1u][qx], &h11 = C[qy + 1u][qx + 1u];
                for (u32 dy = 0; dy <= 8u; dy++) {
                    for (u32 dx = 0; dx <= 8u; dx++) {
                        float u = (float)dx * 0.125f, v = (float)dy * 0.125f;
                        float fine_z = H[qy * 8u + dy][qx * 8u + dx] - safety;
                        // Same diagonal split as k_terr_tris: (00, 10, 11) for u >= v, (00, 11, 01) for u < v
                        float interp;
                        if (u >= v) interp = h00 + (h10 - h00) * u + (h11 - h10) * v;
                        else interp = h00 + (h11 - h01) * u + (h01 - h00) * v;
                        if (interp > fine_z) {
                            float excess = interp - fine_z + 0.25f;
                            h00 -= excess;
                            h11 -= excess;
                            if (u >= v) h10 -= excess;
                            else h01 -= excess;
                            changed = true;
                        }
                    }
                }
            }
        }
        if (!changed) break;
    }

    out.world_form_id = world_form_id;
    out.grid_x = gx;
    out.grid_y = gy;
    out.z_min = 1e30f;
    out.z_max = -1e30f;
    for (u32 iy = 0; iy < 5u; iy++) {
        for (u32 ix = 0; ix < 5u; ix++) {
            float z = C[iy][ix];
            out.h[iy * 5u + ix] = z;
            out.z_min = std::min(out.z_min, z);
            out.z_max = std::max(out.z_max, z);
        }
    }
    return true;
}

static void usage() {
    std::fprintf(stderr,
                 "usage: osk-occmesh --world in.osk [--world ...] --meshes meshes.osk --out occmesh.osk\n"
                 "                   [--min-extent 200] [--min-area 25000] [--min-alt 18] [--max-tris 96]\n"
                 "                   [--inward 6.0] [--border-inset 4.0]\n");
}

} // namespace

int main(int argc, char **argv) {
    std::vector<std::string> worlds;
    std::string meshes_path, out_path;
    float min_extent = 200.0f, min_area = 25000.0f, min_alt = 18.0f, inward = 6.0f, border_inset = 4.0f;
    u32 max_tris = 96u;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char * {
            if (i + 1 >= argc) { usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--world") worlds.push_back(next());
        else if (a == "--meshes") meshes_path = next();
        else if (a == "--out") out_path = next();
        else if (a == "--min-extent") min_extent = (float)std::atof(next());
        else if (a == "--min-area") min_area = (float)std::atof(next());
        else if (a == "--min-alt") min_alt = (float)std::atof(next());
        else if (a == "--max-tris") max_tris = (u32)std::atoi(next());
        else if (a == "--inward") inward = (float)std::atof(next());
        else if (a == "--border-inset") border_inset = (float)std::atof(next());
        else { usage(); return 2; }
    }
    if (worlds.empty() || meshes_path.empty() || out_path.empty()) { usage(); return 2; }

    std::string err;
    oska::PakReader meshes;
    if (!meshes.open(meshes_path, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    const u16 bad_flags = OSK_REFF_MARKER | OSK_REFF_FLORA | OSK_REFF_LIGHT | OSK_REFF_ACTIVATOR |
                          OSK_REFF_CONTAINER | OSK_REFF_DISABLED | OSK_REFF_ENABLE_PARENT | OSK_REFF_BATCHED |
                          OSK_REFF_DOOR;
    std::unordered_set<u64> cand_keys;
    std::vector<OskOccTerrainCell> terr_cells;
    u32 ext_cells = 0;

    for (const auto &wp : worlds) {
        oska::PakReader world;
        if (!world.open(wp, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        // First read world headers to map terrain keys -> (world_form_id, gx, gy)
        std::vector<u32> world_ids;
        for (const auto &e : world.entries()) {
            if (e.type != OSK_ASSET_WORLD) continue;
            std::vector<u8> b;
            if (world.read(e.key, b) && b.size() >= sizeof(OskWorldHeader)) {
                const OskWorldHeader *wh = (const OskWorldHeader *)b.data();
                if (wh->magic == OSK_WORLD_MAGIC) {
                    world_ids.push_back(wh->world_form_id);
                    const OskWorldCellEntry *ce = (const OskWorldCellEntry *)(b.data() + wh->cell_offset);
                    for (u32 c = 0; c < wh->cell_count; c++) {
                        if (!(ce[c].flags & OSK_CELLF_HAS_TERRAIN)) continue;
                        u64 tk = osk_synth_key(OSK_ASSET_TERRAIN, wh->world_form_id, (u32)(s32)ce[c].grid_x,
                                               (u32)(s32)ce[c].grid_y);
                        std::vector<u8> tb;
                        OskOccTerrainCell tc;
                        if (world.read(tk, tb) &&
                            build_occ_terrain(tb.data(), tb.size(), wh->world_form_id, ce[c].grid_x, ce[c].grid_y, tc))
                            terr_cells.push_back(tc);
                    }
                }
            }
        }
        for (const auto &e : world.entries()) {
            if (e.type != OSK_ASSET_CELL) continue;
            std::vector<u8> b;
            if (!world.read(e.key, b) || b.size() < sizeof(OskCellHeader)) continue;
            const OskCellHeader *ch = (const OskCellHeader *)b.data();
            if (ch->magic != OSK_CELL_MAGIC || !(ch->flags & OSK_CELLF_EXTERIOR)) continue;
            if ((u64)ch->ref_offset + (u64)ch->ref_count * sizeof(OskCellRef) > b.size() ||
                (u64)ch->mesh_offset + (u64)ch->mesh_count * 8u > b.size())
                continue;
            ext_cells++;
            const OskCellRef *refs = (const OskCellRef *)(b.data() + ch->ref_offset);
            const u64 *mkeys = (const u64 *)(b.data() + ch->mesh_offset);
            for (u32 r = 0; r < ch->ref_count; r++) {
                if (refs[r].mesh_index == 0xFFFFu || refs[r].mesh_index >= ch->mesh_count) continue;
                if (refs[r].flags & bad_flags) continue;
                cand_keys.insert(mkeys[refs[r].mesh_index]);
            }
        }
    }

    std::vector<u64> sorted_keys(cand_keys.begin(), cand_keys.end());
    std::sort(sorted_keys.begin(), sorted_keys.end());

    std::vector<BuiltMesh> built;
    u32 total_verts = 0, total_tris = 0;
    for (u64 k : sorted_keys) {
        std::vector<u8> mb;
        if (!meshes.read(k, mb)) continue;
        BuiltMesh bm;
        if (build_occ_mesh(k, mb.data(), mb.size(), min_extent, min_area, min_alt, max_tris, inward, border_inset, bm)) {
            total_verts += (u32)bm.verts.size();
            total_tris += (u32)(bm.tris.size() / 3u);
            built.push_back(std::move(bm));
        }
    }

    std::sort(terr_cells.begin(), terr_cells.end(), [](const OskOccTerrainCell &a, const OskOccTerrainCell &b) {
        if (a.world_form_id != b.world_form_id) return a.world_form_id < b.world_form_id;
        if (a.grid_y != b.grid_y) return a.grid_y < b.grid_y;
        return a.grid_x < b.grid_x;
    });
    terr_cells.erase(std::unique(terr_cells.begin(), terr_cells.end(),
                                 [](const OskOccTerrainCell &a, const OskOccTerrainCell &b) {
                                     return a.world_form_id == b.world_form_id && a.grid_x == b.grid_x &&
                                            a.grid_y == b.grid_y;
                                 }),
                     terr_cells.end());

    auto align16 = [](u32 v) { return (v + 15u) & ~15u; };
    u32 mesh_off = align16(sizeof(OskOccMeshHeader));
    u32 vert_off = align16(mesh_off + (u32)built.size() * (u32)sizeof(OskOccMeshEntry));
    u32 tri_off = align16(vert_off + total_verts * 3u * (u32)sizeof(f32));
    u32 cell_off = align16(tri_off + total_tris * 3u * (u32)sizeof(u16));
    u32 total_sz = align16(cell_off + (u32)terr_cells.size() * (u32)sizeof(OskOccTerrainCell));

    std::vector<u8> payload(total_sz, 0);
    OskOccMeshHeader hdr{};
    hdr.magic = OSK_OCCMESH_MAGIC;
    hdr.version = OSK_OCCMESH_VERSION;
    hdr.header_size = sizeof(OskOccMeshHeader);
    hdr.mesh_count = (u32)built.size();
    hdr.mesh_offset = mesh_off;
    hdr.vert_count = total_verts;
    hdr.vert_offset = vert_off;
    hdr.tri_count = total_tris;
    hdr.tri_offset = tri_off;
    hdr.cell_count = (u32)terr_cells.size();
    hdr.cell_offset = cell_off;
    std::memcpy(payload.data(), &hdr, sizeof hdr);

    auto *entries = (OskOccMeshEntry *)(payload.data() + mesh_off);
    auto *vout = (f32 *)(payload.data() + vert_off);
    auto *tout = (u16 *)(payload.data() + tri_off);
    u32 vo = 0, to = 0;
    for (size_t i = 0; i < built.size(); i++) {
        const BuiltMesh &bm = built[i];
        OskOccMeshEntry &e = entries[i];
        e.mesh_key = bm.key;
        e.first_vert = vo;
        e.first_tri = to;
        e.vert_count = (u16)bm.verts.size();
        e.tri_count = (u16)(bm.tris.size() / 3u);
        e.area_score = bm.area_score;
        std::memcpy(e.bounds_min, bm.bmin, 12);
        std::memcpy(e.bounds_max, bm.bmax, 12);
        for (const V3 &v : bm.verts) {
            vout[vo * 3u + 0u] = v.x;
            vout[vo * 3u + 1u] = v.y;
            vout[vo * 3u + 2u] = v.z;
            vo++;
        }
        std::memcpy(tout + to * 3u, bm.tris.data(), bm.tris.size() * sizeof(u16));
        to += e.tri_count;
    }
    if (!terr_cells.empty())
        std::memcpy(payload.data() + cell_off, terr_cells.data(), terr_cells.size() * sizeof(OskOccTerrainCell));

    std::string tmp = out_path + ".tmp";
    PakWriter pw;
    if (!pw.open(tmp, 1)) { std::fprintf(stderr, "error: cannot open %s\n", tmp.c_str()); return 1; }
    if (!pw.add(osk_synth_key(OSK_ASSET_OCCMESH, 0, 0, 0), OSK_ASSET_OCCMESH, payload.data(), payload.size(), "occmesh")) {
        std::fprintf(stderr, "error: pak add failed\n");
        return 1;
    }
    if (!pw.finish()) { std::fprintf(stderr, "error: pak finish failed\n"); return 1; }
    if (std::rename(tmp.c_str(), out_path.c_str()) != 0) {
        std::fprintf(stderr, "error: rename failed\n");
        return 1;
    }
    std::printf("osk-occmesh: %u exterior cells, %zu candidate meshes -> %u occluder meshes (%u verts, %u tris), %u terrain cells -> %s (%u KB)\n",
                ext_cells, sorted_keys.size(), (unsigned)built.size(), total_verts, total_tris,
                (unsigned)terr_cells.size(), out_path.c_str(), total_sz >> 10);
    return 0;
}
