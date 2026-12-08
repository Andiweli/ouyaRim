// Static batching post-pass (Agent O1). See batch_build.h and shared/include/osk/world.h (contract v1.4).
#include "batch_build.h"

#include <osk/hash.h>
#include <osk/pak.h>

#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace osk {
namespace batch {

namespace {

constexpr u32 kBatchTag = 0x0B47C000u; // synth-key namespace for batch meshes

// Materials the batch path never merges: anything not drawn in the opaque / alpha-test passes with plain
// depth state, anything animated or view-dependent in a way a world-space merge could change.
constexpr u32 kRejectMat = OSK_MAT_ALPHA_BLEND | OSK_MAT_EFFECT | OSK_MAT_REFRACTION | OSK_MAT_SKY | OSK_MAT_WATER |
                           OSK_MAT_SHADER_ANIM | OSK_MAT_DECAL | OSK_MAT_NO_ZWRITE | OSK_MAT_HAS_SKIN_TINT;
// OSK_REFF_ENABLE_PARENT (XESP): such refs toggle with their parent, never merge them.
constexpr u16 kRejectRef = OSK_REFF_ENABLE_PARENT | OSK_REFF_PERSISTENT | OSK_REFF_DISABLED | OSK_REFF_LIGHT | OSK_REFF_DOOR | OSK_REFF_ACTIVATOR |
                           OSK_REFF_CONTAINER | OSK_REFF_MARKER | OSK_REFF_SPHERE_ESTIMATED;

struct MeshView {
    const u8 *p = nullptr;
    size_t size = 0;
    const OskMeshHeader *h = nullptr;
    const OskSubmesh *subs = nullptr;
    const OskMaterial *mats = nullptr;
};

bool view_mesh(const std::vector<u8> &b, MeshView &v) {
    if (b.size() < sizeof(OskMeshHeader)) return false;
    const OskMeshHeader *h = (const OskMeshHeader *)b.data();
    if (h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION) return false;
    u32 stride = osk_vertex_stride(h->vertex_format);
    if (!stride || stride != h->vertex_stride) return false;
    if ((u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > b.size() ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > b.size() ||
        (u64)h->vertex_offset + (u64)h->vertex_count * stride > b.size() ||
        (u64)h->index_offset + (u64)h->index_count * 2 > b.size())
        return false;
    v.p = b.data();
    v.size = b.size();
    v.h = h;
    v.subs = (const OskSubmesh *)(b.data() + h->submesh_offset);
    v.mats = (const OskMaterial *)(b.data() + h->material_offset);
    for (u32 i = 0; i < h->submesh_count; i++) {
        const OskSubmesh &s = v.subs[i];
        if (s.material >= h->material_count || (u64)s.vertex_first + s.vertex_count > h->vertex_count ||
            (u64)s.index_first + s.index_count > h->index_count || s.index_count % 3)
            return false;
    }
    return true;
}

// Why a mesh cannot be batched: 0 ok, 1 vertex format, 2 submesh flags, 3 material.
int mesh_reject(const MeshView &v) {
    if (v.h->vertex_format != OSK_VF_STATIC && v.h->vertex_format != OSK_VF_STATIC_NM) return 1;
    for (u32 i = 0; i < v.h->submesh_count; i++) {
        if (v.subs[i].flags & (OSK_SUBMESH_BILLBOARD | OSK_SUBMESH_ANIMATED)) return 2;
        if (v.mats[v.subs[i].material].flags & kRejectMat) return 3;
    }
    return 0;
}

// One output vertex before quantisation.
struct BV {
    double p[3];      // world position
    s8 n[4], t[4];    // normal / tangent (world)
    u8 uv[4];         // f16 x2, copied
    u8 col[4];
};

struct Bucket {               // one output submesh
    u32 mat_src;              // index into Group::mats
    std::vector<BV> v;
    std::vector<u32> idx;
};

struct Group {                // one output mesh (sub-square, vertex format)
    int sq = 0;
    u32 fmt = 0;
    std::vector<u32> refs;                  // cell ref indices
    std::vector<OskMaterial> mats;          // distinct materials
    std::map<std::vector<u8>, u32> mat_ix;  // raw bytes -> mats index
    std::vector<Bucket> buckets;            // per material, split at 65535 vertices
    std::map<u32, u32> open_bucket;         // mats index -> current bucket
    int draws_before = 0;
};

s8 pack_snorm(double x) {
    double q = std::round(x * 127.0);
    return (s8)std::max(-127.0, std::min(127.0, q));
}

void xform_dir(const f32 *W, const s8 in[4], s8 out[4]) {
    double x = in[0] / 127.0, y = in[1] / 127.0, z = in[2] / 127.0;
    double rx = W[0] * x + W[1] * y + W[2] * z, ry = W[4] * x + W[5] * y + W[6] * z, rz = W[8] * x + W[9] * y + W[10] * z;
    double l = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (l < 1e-12) { out[0] = out[1] = out[2] = 0; out[3] = in[3]; return; }
    out[0] = pack_snorm(rx / l);
    out[1] = pack_snorm(ry / l);
    out[2] = pack_snorm(rz / l);
    out[3] = in[3]; // tangent w = bitangent sign (uniform positive scale keeps handedness)
}

void add_ref(Group &g, const OskCellRef &r, const MeshView &mv) {
    const OskMeshHeader *h = mv.h;
    u32 stride = h->vertex_stride;
    const u8 *vb = mv.p + h->vertex_offset;
    const u16 *ib = (const u16 *)(mv.p + h->index_offset);
    const f32 *W = r.world;
    for (u32 si = 0; si < h->submesh_count; si++) {
        const OskSubmesh &s = mv.subs[si];
        if (!s.index_count) continue;
        g.draws_before++;
        const OskMaterial &m = mv.mats[s.material];
        std::vector<u8> mk((const u8 *)&m, (const u8 *)&m + sizeof m);
        auto it = g.mat_ix.find(mk);
        u32 mi;
        if (it == g.mat_ix.end()) {
            mi = (u32)g.mats.size();
            g.mats.push_back(m);
            g.mat_ix.emplace(std::move(mk), mi);
        } else {
            mi = it->second;
        }
        auto ob = g.open_bucket.find(mi);
        if (ob == g.open_bucket.end() || g.buckets[ob->second].v.size() + s.vertex_count > 65535) {
            g.buckets.push_back(Bucket{mi, {}, {}});
            g.open_bucket[mi] = (u32)g.buckets.size() - 1;
            ob = g.open_bucket.find(mi);
        }
        Bucket &b = g.buckets[ob->second];
        u32 base = (u32)b.v.size();
        for (u32 vi = 0; vi < s.vertex_count; vi++) {
            const u8 *src = vb + (size_t)(s.vertex_first + vi) * stride;
            s16 q[4];
            std::memcpy(q, src, 8);
            double o[3];
            for (int k = 0; k < 3; k++) o[k] = q[k] * (double)h->pos_scale[k] + h->pos_bias[k];
            BV v{};
            for (int row = 0; row < 3; row++)
                v.p[row] = W[row * 4 + 0] * o[0] + W[row * 4 + 1] * o[1] + W[row * 4 + 2] * o[2] + W[row * 4 + 3];
            xform_dir(W, (const s8 *)(src + 8), v.n);
            std::memcpy(v.uv, src + 12, 4);
            std::memcpy(v.col, src + 16, 4);
            if (h->vertex_format == OSK_VF_STATIC_NM) xform_dir(W, (const s8 *)(src + 20), v.t);
            b.v.push_back(v);
        }
        for (u32 ii = 0; ii < s.index_count; ii++) b.idx.push_back(base + ib[s.index_first + ii]);
    }
}

// Serialises buckets (with their own index lists) into an OSKM payload relative to `centre`.
// Returns the triangle count.
u64 write_mesh(const Group &g, const std::vector<std::vector<u32>> &idx_lists, const double centre[3],
               std::vector<u8> &out, f32 sphere_out[4]) {
    u32 fmt = g.fmt, stride = osk_vertex_stride(fmt);
    double mn[3] = {1e300, 1e300, 1e300}, mx[3] = {-1e300, -1e300, -1e300};
    size_t total_v = 0, total_i = 0;
    for (size_t b = 0; b < g.buckets.size(); b++) {
        total_v += g.buckets[b].v.size();
        total_i += idx_lists[b].size();
        for (const BV &v : g.buckets[b].v)
            for (int k = 0; k < 3; k++) {
                double l = v.p[k] - centre[k];
                mn[k] = std::min(mn[k], l);
                mx[k] = std::max(mx[k], l);
            }
    }
    f32 scale[3], bias[3];
    for (int k = 0; k < 3; k++) {
        bias[k] = (f32)((mn[k] + mx[k]) * 0.5);
        double half = (mx[k] - mn[k]) * 0.5;
        scale[k] = half > 0 ? (f32)(half / 32767.0) : 1.f / 32767.f;
    }
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC;
    h.version = OSK_MESH_VERSION;
    h.vertex_format = (u16)fmt;
    h.vertex_count = (u32)total_v;
    h.index_count = (u32)total_i;
    h.submesh_count = (u16)g.buckets.size();
    h.material_count = (u16)g.mats.size();
    h.vertex_stride = (u16)stride;
    h.submesh_offset = OSK_ALIGN_UP((u32)sizeof(OskMeshHeader), 16u);
    h.material_offset = OSK_ALIGN_UP(h.submesh_offset + (u32)(sizeof(OskSubmesh) * g.buckets.size()), 16u);
    h.vertex_offset = OSK_ALIGN_UP(h.material_offset + (u32)(sizeof(OskMaterial) * g.mats.size()), 16u);
    h.index_offset = OSK_ALIGN_UP(h.vertex_offset + (u32)(stride * total_v), 16u);
    u32 total = OSK_ALIGN_UP(h.index_offset + (u32)(2 * total_i), 16u);
    for (int k = 0; k < 3; k++) {
        h.pos_scale[k] = scale[k];
        h.pos_bias[k] = bias[k];
        h.bounds_min[k] = (f32)mn[k];
        h.bounds_max[k] = (f32)mx[k];
    }
    double c[3] = {(mn[0] + mx[0]) * 0.5, (mn[1] + mx[1]) * 0.5, (mn[2] + mx[2]) * 0.5}, r2 = 0;
    out.assign(total, 0);
    u8 *P = out.data();
    u32 vfirst = 0, ifirst = 0;
    u64 tris = 0;
    for (size_t b = 0; b < g.buckets.size(); b++) {
        const Bucket &bk = g.buckets[b];
        const std::vector<u32> &il = idx_lists[b];
        OskSubmesh sm{};
        sm.vertex_first = vfirst;
        sm.vertex_count = (u32)bk.v.size();
        sm.index_first = ifirst;
        sm.index_count = (u32)il.size();
        sm.material = (u16)bk.mat_src;
        sm.flags = 0;
        double smn[3] = {1e300, 1e300, 1e300}, smx[3] = {-1e300, -1e300, -1e300};
        for (size_t i = 0; i < bk.v.size(); i++) {
            const BV &v = bk.v[i];
            u8 *dst = P + h.vertex_offset + (size_t)(vfirst + i) * stride;
            s16 q[4] = {0, 0, 0, 0};
            for (int k = 0; k < 3; k++) {
                double l = v.p[k] - centre[k];
                double qq = std::round((l - bias[k]) / scale[k]);
                q[k] = (s16)std::max(-32767.0, std::min(32767.0, qq));
                smn[k] = std::min(smn[k], l);
                smx[k] = std::max(smx[k], l);
            }
            double dx = v.p[0] - centre[0] - c[0], dy = v.p[1] - centre[1] - c[1], dz = v.p[2] - centre[2] - c[2];
            r2 = std::max(r2, dx * dx + dy * dy + dz * dz);
            std::memcpy(dst, q, 8);
            std::memcpy(dst + 8, v.n, 4);
            std::memcpy(dst + 12, v.uv, 4);
            std::memcpy(dst + 16, v.col, 4);
            if (fmt == OSK_VF_STATIC_NM) std::memcpy(dst + 20, v.t, 4);
        }
        double sc[3] = {(smn[0] + smx[0]) * 0.5, (smn[1] + smx[1]) * 0.5, (smn[2] + smx[2]) * 0.5}, sr2 = 0;
        for (const BV &v : bk.v) {
            double dx = v.p[0] - centre[0] - sc[0], dy = v.p[1] - centre[1] - sc[1], dz = v.p[2] - centre[2] - sc[2];
            sr2 = std::max(sr2, dx * dx + dy * dy + dz * dz);
        }
        for (int k = 0; k < 3; k++) sm.sphere[k] = (f32)sc[k];
        sm.sphere[3] = (f32)std::sqrt(sr2);
        std::memcpy(P + h.submesh_offset + b * sizeof(OskSubmesh), &sm, sizeof sm);
        u16 *ib = (u16 *)(P + h.index_offset) + ifirst;
        for (size_t i = 0; i < il.size(); i++) ib[i] = (u16)il[i];
        vfirst += sm.vertex_count;
        ifirst += sm.index_count;
        tris += il.size() / 3;
    }
    for (int k = 0; k < 3; k++) h.sphere[k] = (f32)c[k];
    h.sphere[3] = (f32)std::sqrt(r2);
    std::memcpy(P, &h, sizeof h);
    for (size_t m = 0; m < g.mats.size(); m++) std::memcpy(P + h.material_offset + m * sizeof(OskMaterial), &g.mats[m], sizeof(OskMaterial));
    sphere_out[0] = (f32)(c[0] + centre[0]);
    sphere_out[1] = (f32)(c[1] + centre[1]);
    sphere_out[2] = (f32)(c[2] + centre[2]);
    sphere_out[3] = (f32)std::sqrt(r2);
    return tris;
}


u32 &table_word(OskCellHeader &h) { return h.reserved; } // word OSK_CELL_BATCH_WORD (asserted in world.h)

} // namespace

u64 batch_mesh_key(u32 cell_form_id, u32 index, u32 lod) {
    return osk_synth_key(OSK_ASSET_MESH, kBatchTag | (lod & 0xFu), cell_form_id, index);
}

bool strip_cell(std::vector<u8> &cell) {
    if (cell.size() < sizeof(OskCellHeader)) return false;
    OskCellHeader h;
    std::memcpy(&h, cell.data(), sizeof h);
    u32 off = table_word(h);
    if (h.magic != OSK_CELL_MAGIC || !off) return false;
    if (off <= cell.size()) cell.resize(off);
    if ((u64)h.ref_offset + (u64)h.ref_count * sizeof(OskCellRef) <= cell.size())
        for (u32 i = 0; i < h.ref_count; i++) {
            OskCellRef *r = (OskCellRef *)(cell.data() + h.ref_offset) + i;
            u16 f;
            std::memcpy(&f, &r->flags, 2);
            f &= (u16)~OSK_REFF_BATCHED;
            std::memcpy(&r->flags, &f, 2);
        }
    table_word(h) = 0;
    std::memcpy(cell.data(), &h, sizeof h);
    return true;
}

bool batch_cell(std::vector<u8> &cell, const MeshLookup &lookup, const RefFilter &filter, const Options &opt,
                std::vector<MeshOut> &meshes, Stats &st, std::string *err) {
    if (cell.size() < sizeof(OskCellHeader)) { if (err) *err = "short cell"; return false; }
    OskCellHeader h;
    std::memcpy(&h, cell.data(), sizeof h);
    if (h.magic != OSK_CELL_MAGIC || (u64)h.ref_offset + (u64)h.ref_count * sizeof(OskCellRef) > cell.size() ||
        (u64)h.mesh_offset + (u64)h.mesh_count * 8 > cell.size()) {
        if (err) *err = "bad cell payload";
        return false;
    }
    st.cells++;
    if (!(h.flags & OSK_CELLF_EXTERIOR) || table_word(h)) return true;
    std::vector<OskCellRef> refs(h.ref_count);
    if (h.ref_count) std::memcpy(refs.data(), cell.data() + h.ref_offset, refs.size() * sizeof(OskCellRef));
    std::vector<u64> mkeys(h.mesh_count);
    if (h.mesh_count) std::memcpy(mkeys.data(), cell.data() + h.mesh_offset, mkeys.size() * 8);

    const int split = std::max(1, std::min(8, opt.split));
    const f32 x0 = (f32)h.grid_x * 4096.f, y0 = (f32)h.grid_y * 4096.f, sq_size = 4096.f / (f32)split;
    std::map<std::pair<int, u32>, Group> groups;
    std::map<u64, MeshView> views;
    for (u32 i = 0; i < h.ref_count; i++) {
        const OskCellRef &r = refs[i];
        if (r.mesh_index >= h.mesh_count || !mkeys[r.mesh_index] || r.sphere[3] <= 0) continue;
        st.refs++;
        if (r.flags & kRejectRef) { st.rejected_flags++; continue; }
        if (r.sphere[3] > opt.max_radius) { st.rejected_radius++; continue; }
        if (filter && !filter(r)) { st.rejected_filter++; continue; }
        u64 mk = mkeys[r.mesh_index];
        auto vit = views.find(mk);
        if (vit == views.end()) {
            MeshView mv;
            const std::vector<u8> *b = lookup(mk);
            if (!b || !view_mesh(*b, mv)) mv.h = nullptr;
            vit = views.emplace(mk, mv).first;
        }
        const MeshView &mv = vit->second;
        if (!mv.h) { st.rejected_mesh++; continue; }
        int why = mesh_reject(mv);
        if (why == 3) { st.rejected_material++; continue; }
        if (why) { st.rejected_mesh++; continue; }
        if (mv.h->index_count / 3 > opt.max_tris_per_ref) { st.rejected_tris++; continue; }
        st.refs_eligible++;
        int sx = (int)std::floor((r.sphere[0] - x0) / sq_size), sy = (int)std::floor((r.sphere[1] - y0) / sq_size);
        sx = std::max(0, std::min(split - 1, sx));
        sy = std::max(0, std::min(split - 1, sy));
        Group &g = groups[{sy * split + sx, (u32)mv.h->vertex_format}];
        g.sq = sy * split + sx;
        g.fmt = mv.h->vertex_format;
        g.refs.push_back(i);
    }

    struct Built { OskCellBatch b; std::vector<u32> refs; };
    std::vector<Built> built;
    for (auto &kv : groups) {
        Group &g = kv.second;
        if ((int)g.refs.size() < std::max(1, opt.min_refs)) { st.rejected_group += (int)g.refs.size(); continue; }
        for (u32 ri : g.refs) add_ref(g, refs[ri], views[mkeys[refs[ri].mesh_index]]);
        double mn[3] = {1e300, 1e300, 1e300}, mx[3] = {-1e300, -1e300, -1e300};
        for (const Bucket &b : g.buckets)
            for (const BV &v : b.v)
                for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], v.p[k]); mx[k] = std::max(mx[k], v.p[k]); }
        double centre[3] = {std::round((mn[0] + mx[0]) * 0.5), std::round((mn[1] + mx[1]) * 0.5), std::round((mn[2] + mx[2]) * 0.5)};
        u32 index = (u32)built.size();
        Built B{};
        std::memset(&B.b, 0, sizeof B.b);
        B.refs = g.refs;
        std::vector<std::vector<u32>> il(g.buckets.size());
        for (size_t b = 0; b < g.buckets.size(); b++) il[b] = g.buckets[b].idx;
        MeshOut mo;
        mo.key = batch_mesh_key(h.form_id, index, 0);
        char name[96];
        std::snprintf(name, sizeof name, "batch/%08x_%u.oskm", h.form_id, index);
        mo.name = name;
        u64 tris = write_mesh(g, il, centre, mo.bytes, B.b.sphere);
        st.tris += tris;
        st.batch_bytes += mo.bytes.size();
        B.b.mesh_key = mo.key;
        B.b.tri_count = (u32)tris;
        B.b.world[0] = B.b.world[5] = B.b.world[10] = 1.f;
        B.b.world[3] = (f32)centre[0];
        B.b.world[7] = (f32)centre[1];
        B.b.world[11] = (f32)centre[2];
        B.b.lod_distance = opt.lod_distance;
        B.b.ref_count = (u16)g.refs.size();
        meshes.push_back(std::move(mo));
        if (opt.lod) {
            std::vector<std::vector<u32>> lil(g.buckets.size());
            u64 lt = 0;
            for (size_t b = 0; b < g.buckets.size(); b++) {
                const Bucket &bk = g.buckets[b];
                std::vector<float> pos(bk.v.size() * 3);
                for (size_t v = 0; v < bk.v.size(); v++)
                    for (int k = 0; k < 3; k++) pos[v * 3 + k] = (float)(bk.v[v].p[k] - centre[k]);
                size_t target = (size_t)(bk.idx.size() * opt.lod_ratio) / 3 * 3;
                lil[b].resize(bk.idx.size());
                float e = 0;
                size_t n = meshopt_simplify(lil[b].data(), bk.idx.data(), bk.idx.size(), pos.data(), bk.v.size(),
                                            12, std::max<size_t>(target, 3), opt.lod_error, 0, &e);
                if (n == 0) lil[b] = bk.idx; // everything collapsed: keep the full-detail list
                else lil[b].resize(n);
                lt += lil[b].size() / 3;
            }
            // only worth a separate payload if it removes a meaningful share of the triangles
            if (lt > 0 && lt < tris * 0.8) {
                MeshOut lo;
                lo.key = batch_mesh_key(h.form_id, index, 1);
                std::snprintf(name, sizeof name, "batch/%08x_%u_lod1.oskm", h.form_id, index);
                lo.name = name;
                f32 sph[4];
                // compact: keep only the vertices the simplified index lists still reference
                Group lg;
                lg.fmt = g.fmt;
                lg.mats = g.mats;
                lg.buckets.resize(g.buckets.size());
                for (size_t b = 0; b < g.buckets.size(); b++) {
                    std::vector<u32> remap(g.buckets[b].v.size(), ~0u);
                    lg.buckets[b].mat_src = g.buckets[b].mat_src;
                    for (u32 &ix : lil[b]) {
                        if (remap[ix] == ~0u) {
                            remap[ix] = (u32)lg.buckets[b].v.size();
                            lg.buckets[b].v.push_back(g.buckets[b].v[ix]);
                        }
                        ix = remap[ix];
                    }
                }
                st.lod_tris += write_mesh(lg, lil, centre, lo.bytes, sph);
                st.lod_bytes += lo.bytes.size();
                B.b.lod_key = lo.key;
                meshes.push_back(std::move(lo));
            }
        }
        st.ref_draws_before += g.draws_before;
        st.ref_draws_after += (int)g.buckets.size();
        st.refs_batched += (int)g.refs.size();
        st.batches++;
        st.submeshes += (int)g.buckets.size();
        built.push_back(std::move(B));
    }
    if (built.empty()) return true;

    // append: OskCellBatchTable + OskCellBatch[] (16-aligned) then the u16 ref list, at the very end of the payload
    size_t toff = OSK_ALIGN_UP(cell.size(), (size_t)16);
    size_t boff = toff + sizeof(OskCellBatchTable);
    size_t roff = boff + built.size() * sizeof(OskCellBatch);
    u32 nref = 0;
    for (auto &b : built) { b.b.ref_first = nref; nref += b.b.ref_count; }
    cell.resize(OSK_ALIGN_UP(roff + (size_t)nref * 2, (size_t)16), 0);
    OskCellBatchTable t{OSK_CELL_BATCH_MAGIC, (u32)built.size(), (u32)roff, nref};
    std::memcpy(cell.data() + toff, &t, sizeof t);
    u32 k = 0;
    for (size_t i = 0; i < built.size(); i++) {
        std::memcpy(cell.data() + boff + i * sizeof(OskCellBatch), &built[i].b, sizeof(OskCellBatch));
        for (u32 ri : built[i].refs) {
            u16 v = (u16)ri;
            std::memcpy(cell.data() + roff + (size_t)k++ * 2, &v, 2);
            OskCellRef *r = (OskCellRef *)(cell.data() + h.ref_offset) + ri;
            u16 f;
            std::memcpy(&f, &r->flags, 2);
            f |= OSK_REFF_BATCHED;
            std::memcpy(&r->flags, &f, 2);
        }
    }
    table_word(h) = (u32)toff;
    std::memcpy(cell.data(), &h, sizeof h);
    st.cells_batched++;
    return true;
}

bool validate_cell(const std::vector<u8> &cell, std::string *err) {
    auto fail = [&](const char *m) { if (err) *err = m; return false; };
    if (cell.size() < sizeof(OskCellHeader)) return fail("short");
    OskCellHeader h;
    std::memcpy(&h, cell.data(), sizeof h);
    u32 toff = table_word(h);
    std::vector<int> seen(h.ref_count, 0);
    if (toff) {
        OskCellBatchTable t;
        if ((toff & 15u) || (u64)toff + sizeof t > cell.size()) return fail("batch table out of range");
        std::memcpy(&t, cell.data() + toff, sizeof t);
        u32 n = t.batch_count;
        if (t.magic != OSK_CELL_BATCH_MAGIC || !n || (u64)toff + sizeof t + (u64)n * sizeof(OskCellBatch) > cell.size() ||
            (u64)t.ref_offset + (u64)t.ref_count * 2 > cell.size() || t.ref_offset < toff + sizeof t + n * sizeof(OskCellBatch))
            return fail("bad batch table");
        for (u32 i = 0; i < n; i++) {
            OskCellBatch b;
            std::memcpy(&b, cell.data() + toff + sizeof t + i * sizeof b, sizeof b);
            if (!b.mesh_key || !b.ref_count || !(b.sphere[3] > 0)) return fail("empty batch");
            if ((u64)b.ref_first + b.ref_count > t.ref_count) return fail("ref list out of range");
            for (u32 j = 0; j < b.ref_count; j++) {
                u16 ri;
                std::memcpy(&ri, cell.data() + t.ref_offset + (size_t)(b.ref_first + j) * 2, 2);
                if (ri >= h.ref_count) return fail("ref index out of range");
                if (seen[ri]++) return fail("ref in two batches");
                const OskCellRef *r = (const OskCellRef *)(cell.data() + h.ref_offset) + ri;
                u16 f;
                std::memcpy(&f, &r->flags, 2);
                if (!(f & OSK_REFF_BATCHED)) return fail("batched ref without flag");
            }
        }
    }
    for (u32 i = 0; i < h.ref_count; i++) {
        const OskCellRef *r = (const OskCellRef *)(cell.data() + h.ref_offset) + i;
        u16 f;
        std::memcpy(&f, &r->flags, 2);
        if ((f & OSK_REFF_BATCHED) && !seen[i]) return fail("flagged ref in no batch");
    }
    return true;
}

}  // namespace batch
}  // namespace osk
