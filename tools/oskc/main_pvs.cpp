// Precomputed visibility table (PVS) for exterior worldspaces -> pvs.osk (OSPV v3).
//
// Backends:
//  - Vulkan GPU (default when a Vulkan 1.0/1.1 GPU is available; dynamically loaded with zero build-time SDK deps):
//    exact 2-level CPU BVH reachability + position-welded normal-cone meshlets + spatial per-cell culling +
//    2-stage solid-angle front-to-back Hi-Z occluders + triangles culled one by one + textureGather Hi-Z + depth-tested
//    atomicOr visibility.
//  - Fast portable CPU fallback (--cpu, or automatic when no Vulkan ICD is present):
//    exact 2-level BVH reachability + welded normal-cone meshlets + 2-stage software Hi-Z + NEON/SSE2 SIMD rasterizer.
//
// Usage:
//   osk-pvs --data DIR --world 0x1A26F [--world ...] --out pvs.osk
//           [--view 256] [--view-z 128] [--res 320] [--samples 2] [--threads N] [--cpu] [--only X Y Z]
//   osk-pvs --data DIR --world ... --parts DIR2 [--read FILE] --out pvs.osk
//     the worlds side by side, as many at a time on the GPU as its memory takes; each is kept in DIR2 when it is done, and not
//     made again if it is there. FILE appears once the paks of DIR are read and closed.
//   osk-pvs --merge A.osk [--merge B.osk ...] --out pvs.osk
#include "util.h"
#include "pak_read.h"
#include "pvs_vk_abi.h"
#include "pvs_vk_spv.h"
#include <common/pak_writer.h>
#include <meshoptimizer.h>
#include <osk/hash.h>
#include <osk/landhide.h>
#include <osk/mesh.h>
#include <osk/navmesh.h>
#include <osk/pak.h>
#include <osk/pvs.h>
#include <osk/world.h>

#if !defined(_WIN32)
#include <sys/resource.h>
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>

#if defined(__aarch64__) || defined(_M_ARM64)
#  include <arm_neon.h>
#  define OSK_PVS_NEON 1
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
#  include <emmintrin.h>
#  define OSK_PVS_SSE2 1
#endif

using namespace osk;

namespace {

struct V3 { float x, y, z; };
struct alignas(16) V4 { float x, y, z, w; };
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 vmin(V3 a, V3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline V3 vmax(V3 a, V3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

inline s32 fdiv(float v, float s) { return (s32)std::floor(v / s); }

// A wall only counts when every camera at the sample's place has its cell loaded: detail radius 1, the loaded square's
// centre may lag the camera by up to 0.75 cell from its middle (T-GRIDHYST).
inline bool surely_loaded(float cam, int cell) {
    const float f = cam / 4096.f;
    const int c = (int)std::floor(f);
    const float fr = f - c;
    const int d = cell - c;
    if (d == 0) return true;
    if (d == 1) return fr >= 0.25f;
    if (d == -1) return fr <= 0.75f;
    return false;
}

static inline V3 to_face(int f, V3 d) {
    switch (f) {
    case 0: return {d.y, d.z, d.x};
    case 1: return {-d.y, d.z, -d.x};
    case 2: return {-d.x, d.z, d.y};
    case 3: return {d.x, d.z, -d.y};
    case 4: return {d.x, d.y, d.z};
    default: return {d.x, -d.y, -d.z};
    }
}
static inline V3 from_face(int f, V3 q) {
    switch (f) {
    case 0: return {q.z, q.x, q.y};
    case 1: return {-q.z, -q.x, q.y};
    case 2: return {-q.x, q.z, q.y};
    case 3: return {q.x, -q.z, q.y};
    case 4: return {q.x, q.y, q.z};
    default: return {q.x, -q.y, -q.z};
    }
}

struct Params {
    float view_xy = 256.f, view_z = 128.f;
    int res = 320;
    int samples = 2;
    unsigned threads = 0;
    bool only = false;
    float ox = 0, oy = 0, oz = 0;
    bool force_cpu = false;
    u32 gpu_batch = 16;
};

// Material/submesh occluder predicate (must match engine opaque solid rules).
bool mat_occluder(const OskMaterial *mt, const OskSubmesh *sm) {
    if (!mt) return false;
    const u32 f = mt->flags;
    if (f & (OSK_MAT_ALPHA_TEST | OSK_MAT_ALPHA_BLEND | OSK_MAT_NO_ZWRITE | OSK_MAT_DECAL | OSK_MAT_EFFECT | OSK_MAT_SKY |
             OSK_MAT_WATER | OSK_MAT_REFRACTION | OSK_MAT_TREE_ANIM))
        return false;
    if (mt->shader_class == OSK_SHADER_FOLIAGE || mt->shader_class == OSK_SHADER_EFFECT ||
        mt->shader_class == OSK_SHADER_SKY || mt->shader_class == OSK_SHADER_WATER)
        return false;
    if (mt->diffuse_key && mt->diffuse_key == mt->normal_key) return false;
    return !(sm->flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD));
}

struct Data {
    std::vector<std::unique_ptr<oska::PakReader>> worlds, meshes;
    oska::PakReader nav, hide;
    bool has_nav = false, has_hide = false;
    std::unordered_map<u64, std::vector<u8>> mesh_cache;

    bool read_any(const std::vector<std::unique_ptr<oska::PakReader>> &v, u64 key, std::vector<u8> &out) const {
        for (const auto &p : v)
            if (p->find(key) && p->read(key, out)) return true;
        return false;
    }
    const std::vector<u8> *mesh(u64 key) {
        auto it = mesh_cache.find(key);
        if (it == mesh_cache.end()) {
            std::vector<u8> b;
            if (!read_any(meshes, key, b)) read_any(worlds, key, b);
            if (b.size() < sizeof(OskMeshHeader) || ((const OskMeshHeader *)b.data())->magic != OSK_MESH_MAGIC) b.clear();
            it = mesh_cache.emplace(key, std::move(b)).first;
        }
        return it->second.empty() ? nullptr : &it->second;
    }
};

struct alignas(16) GpuCluster {
    float bmin[3]; u32 idx_first;
    float bmax[3]; u32 idx_count;
    float center[3]; float radius;
    float cone_apex[3]; float cone_cutoff;
    float cone_axis[3]; u32 obj_idx;
    u32 kind; // 0 = occ (single-sided; two-sided duplicated with reversed winding), 2 = rest
    u32 pad0, pad1, pad2;
};

struct alignas(16) GpuObj {
    float bmin[3]; float radius;
    float bmax[3]; float fade;
    float center[3]; s32 bit;
    s32 cx, cy;
    u32 flags; // bit 0: occluder, bit 1: lod
    u32 cl_first;
    u32 cl_count;
    u32 pad0, pad1, pad2;
};

// Per-cluster local vertex/triangle slice for fast CPU meshlet rasterization
struct CpuClusterRef {
    u32 v_first, v_count;
    u32 t_first, t_count;
};

struct BvhNode { V3 bmin, bmax; u32 left, count; };
struct TriIdx { u32 i0, i1, i2; };
struct ObjBvh { std::vector<BvhNode> nodes; std::vector<TriIdx> tris; };

struct Obj {
    V3 c{0, 0, 0}, bmin{1e30f, 1e30f, 1e30f}, bmax{-1e30f, -1e30f, -1e30f};
    float r = 0;
    int bit = -1;
    int cx = 0, cy = 0;
    bool occluder = false, lod = false;
    float fade = 1e30f;
    u32 cl_first = 0, cl_count = 0;
    ObjBvh occ_bvh;
};

struct World {
    u32 id = 0;
    std::vector<u8> index;
    const OskWorldHeader *hdr = nullptr;
    const OskWorldLodEntry *lods = nullptr;
    std::vector<OskPvsCell> cells;
    std::vector<Obj> objs;
    std::vector<V3> verts;
    std::vector<u32> indices;        // flat global vertex indices (for GPU)
    std::vector<u32> mlet_verts;     // per-meshlet local -> global vert table (for CPU)
    std::vector<u8> mlet_tris;       // per-meshlet 8-bit local tri indices (for CPU)
    std::vector<GpuCluster> clusters;
    std::vector<CpuClusterRef> cpu_clusters;
    std::vector<u32> occ_cluster_ids;
    std::vector<GpuObj> gpu_objs;
    u32 bits = 0, lod_first = 0;
    std::vector<V3> nav;
    std::vector<BvhNode> tlas;
    std::vector<u32> tlas_objs;
};

static void build_tri_bvh(ObjBvh &bvh, const std::vector<V3> &verts) {
    if (bvh.tris.empty()) return;
    bvh.nodes.clear();
    bvh.nodes.push_back({});
    auto build_into = [&](auto &&self, u32 idx, u32 f, u32 cnt) -> void {
        V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
        V3 cmn{1e30f, 1e30f, 1e30f}, cmx{-1e30f, -1e30f, -1e30f};
        for (u32 i = f; i < f + cnt; i++) {
            const TriIdx &t = bvh.tris[i];
            const V3 &a = verts[t.i0], &b = verts[t.i1], &c = verts[t.i2];
            mn = vmin(mn, vmin(a, vmin(b, c)));
            mx = vmax(mx, vmax(a, vmax(b, c)));
            V3 ct = (a + b + c) * (1.f / 3.f);
            cmn = vmin(cmn, ct);
            cmx = vmax(cmx, ct);
        }
        bvh.nodes[idx].bmin = mn;
        bvh.nodes[idx].bmax = mx;
        if (cnt <= 4) {
            bvh.nodes[idx].left = f;
            bvh.nodes[idx].count = cnt;
            return;
        }
        V3 ex = cmx - cmn;
        int ax = (ex.y > ex.x) ? ((ex.z > ex.y) ? 2 : 1) : ((ex.z > ex.x) ? 2 : 0);
        float mid = (ax == 0 ? (cmn.x + cmx.x) : ax == 1 ? (cmn.y + cmx.y) : (cmn.z + cmx.z)) * 0.5f;
        auto it = std::partition(bvh.tris.begin() + f, bvh.tris.begin() + f + cnt, [&](const TriIdx &t) {
            const V3 &a = verts[t.i0], &b = verts[t.i1], &c = verts[t.i2];
            return ((ax == 0 ? (a.x + b.x + c.x) : ax == 1 ? (a.y + b.y + c.y) : (a.z + b.z + c.z)) * (1.f / 3.f)) < mid;
        });
        u32 lc = (u32)(it - (bvh.tris.begin() + f));
        if (lc == 0 || lc == cnt) lc = cnt / 2;
        u32 ch = (u32)bvh.nodes.size();
        bvh.nodes[idx].left = ch;
        bvh.nodes[idx].count = 0;
        bvh.nodes.push_back({});
        bvh.nodes.push_back({});
        self(self, ch, f, lc);
        self(self, ch + 1, f + lc, cnt - lc);
    };
    build_into(build_into, 0, 0, (u32)bvh.tris.size());
}

static void build_tlas(World &w) {
    w.tlas_objs.clear();
    for (u32 i = 0; i < w.objs.size(); i++)
        if (w.objs[i].occluder && !w.objs[i].occ_bvh.tris.empty()) w.tlas_objs.push_back(i);
    if (w.tlas_objs.empty()) return;
    w.tlas.clear();
    w.tlas.push_back({});
    auto build_into = [&](auto &&self, u32 idx, u32 f, u32 cnt) -> void {
        V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
        V3 cmn{1e30f, 1e30f, 1e30f}, cmx{-1e30f, -1e30f, -1e30f};
        for (u32 i = f; i < f + cnt; i++) {
            const Obj &o = w.objs[w.tlas_objs[i]];
            mn = vmin(mn, o.bmin);
            mx = vmax(mx, o.bmax);
            cmn = vmin(cmn, o.c);
            cmx = vmax(cmx, o.c);
        }
        w.tlas[idx].bmin = mn;
        w.tlas[idx].bmax = mx;
        if (cnt <= 4) {
            w.tlas[idx].left = f;
            w.tlas[idx].count = cnt;
            return;
        }
        V3 ex = cmx - cmn;
        int ax = (ex.y > ex.x) ? ((ex.z > ex.y) ? 2 : 1) : ((ex.z > ex.x) ? 2 : 0);
        float mid = (ax == 0 ? (cmn.x + cmx.x) : ax == 1 ? (cmn.y + cmx.y) : (cmn.z + cmx.z)) * 0.5f;
        auto it = std::partition(w.tlas_objs.begin() + f, w.tlas_objs.begin() + f + cnt, [&](u32 oi) {
            const V3 &c = w.objs[oi].c;
            return (ax == 0 ? c.x : ax == 1 ? c.y : c.z) < mid;
        });
        u32 lc = (u32)(it - (w.tlas_objs.begin() + f));
        if (lc == 0 || lc == cnt) lc = cnt / 2;
        u32 ch = (u32)w.tlas.size();
        w.tlas[idx].left = ch;
        w.tlas[idx].count = 0;
        w.tlas.push_back({});
        w.tlas.push_back({});
        self(self, ch, f, lc);
        self(self, ch + 1, f + lc, cnt - lc);
    };
    build_into(build_into, 0, 0, (u32)w.tlas_objs.size());
}

static inline bool ray_aabb(V3 orig, V3 invdir, float tmin, float tmax, V3 bmin, V3 bmax) {
    float tx1 = (bmin.x - orig.x) * invdir.x, tx2 = (bmax.x - orig.x) * invdir.x;
    float t0 = std::min(tx1, tx2), t1 = std::max(tx1, tx2);
    float ty1 = (bmin.y - orig.y) * invdir.y, ty2 = (bmax.y - orig.y) * invdir.y;
    t0 = std::max(t0, std::min(ty1, ty2));
    t1 = std::min(t1, std::max(ty1, ty2));
    float tz1 = (bmin.z - orig.z) * invdir.z, tz2 = (bmax.z - orig.z) * invdir.z;
    t0 = std::max(t0, std::min(tz1, tz2));
    t1 = std::min(t1, std::max(tz1, tz2));
    return t1 >= std::max(t0, tmin) && t0 <= tmax;
}

static inline bool ray_tri_hit(V3 orig, V3 dir, float tmin, float tmax, V3 p0, V3 p1, V3 p2) {
    V3 e1 = p1 - p0, e2 = p2 - p0;
    V3 pvec = cross(dir, e2);
    float det = dot(e1, pvec);
    if (std::fabs(det) < 1e-12f) return false;
    float inv = 1.f / det;
    V3 tvec = orig - p0;
    float u = dot(tvec, pvec) * inv;
    if (u < -1e-6f || u > 1.f + 1e-6f) return false;
    V3 qvec = cross(tvec, e1);
    float v = dot(dir, qvec) * inv;
    if (v < -1e-6f || u + v > 1.f + 1e-6f) return false;
    float t = dot(e2, qvec) * inv;
    return t >= tmin && t < tmax;
}

static bool bvh_any_hit_obj(const ObjBvh &bvh, const std::vector<V3> &verts, V3 orig, V3 dir, V3 invdir, float tmin, float tmax) {
    u32 stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const BvhNode &n = bvh.nodes[stack[--sp]];
        if (!ray_aabb(orig, invdir, tmin, tmax, n.bmin, n.bmax)) continue;
        if (n.count) {
            for (u32 i = n.left; i < n.left + n.count; i++) {
                const TriIdx &t = bvh.tris[i];
                if (ray_tri_hit(orig, dir, tmin, tmax, verts[t.i0], verts[t.i1], verts[t.i2])) return true;
            }
        } else {
            stack[sp++] = n.left;
            stack[sp++] = n.left + 1;
        }
    }
    return false;
}

// Exact pixel-center raycast equivalent of Raster::point_visible (tests front and back faces of all surely-loaded occluders).
static bool point_visible_bvh(const World &w, V3 eye, V3 p, int res) {
    V3 d = p - eye;
    for (int f = 0; f < 6; f++) {
        V3 q = to_face(f, d);
        if (q.z < std::fabs(q.x) || q.z < std::fabs(q.y)) continue;
        if (q.z < 8.f) return true;
        const float hn = res * 0.5f;
        int x = std::min(res - 1, std::max(0, (int)((q.x / q.z + 1.f) * hn)));
        int y = std::min(res - 1, std::max(0, (int)((q.y / q.z + 1.f) * hn)));
        V3 dir = from_face(f, {(x + 0.5f) / hn - 1.f, (y + 0.5f) / hn - 1.f, 1.f});
        V3 invdir{std::fabs(dir.x) > 1e-12f ? 1.f / dir.x : 1e30f,
                  std::fabs(dir.y) > 1e-12f ? 1.f / dir.y : 1e30f,
                  std::fabs(dir.z) > 1e-12f ? 1.f / dir.z : 1e30f};
        const float tmin = 4.f - 1e-3f, tmax = q.z;
        if (w.tlas.empty()) return true;
        u32 stack[64];
        int sp = 0;
        stack[sp++] = 0;
        while (sp > 0) {
            const BvhNode &n = w.tlas[stack[--sp]];
            if (!ray_aabb(eye, invdir, tmin, tmax, n.bmin, n.bmax)) continue;
            if (n.count) {
                for (u32 i = n.left; i < n.left + n.count; i++) {
                    const Obj &o = w.objs[w.tlas_objs[i]];
                    if (!surely_loaded(eye.x, o.cx) || !surely_loaded(eye.y, o.cy)) continue;
                    if (o.bit >= 0 && len(o.c - eye) > o.fade) continue;
                    if (ray_aabb(eye, invdir, tmin, tmax, o.bmin, o.bmax) &&
                        bvh_any_hit_obj(o.occ_bvh, w.verts, eye, dir, invdir, tmin, tmax))
                        return false;
                }
            } else {
                stack[sp++] = n.left;
                stack[sp++] = n.left + 1;
            }
        }
        return true;
    }
    return len(d) < 8.f;
}

static void emit_meshlets(World &w, u32 obj_idx, u32 vbase, u32 vcount, const std::vector<TriIdx> &tris, u32 kind) {
    if (tris.empty()) return;
    std::vector<u32> loc_idx;
    loc_idx.reserve(tris.size() * 3);
    for (const TriIdx &t : tris) {
        loc_idx.push_back(t.i0 - vbase);
        loc_idx.push_back(t.i1 - vbase);
        loc_idx.push_back(t.i2 - vbase);
    }
    const size_t max_v = 64, max_t = 124; // multiple of 4 as required by meshopt_buildMeshlets
    size_t max_m = meshopt_buildMeshletsBound(loc_idx.size(), max_v, max_t);
    std::vector<meshopt_Meshlet> mlets(max_m);
    std::vector<u32> mverts(max_m * max_v);
    std::vector<u8> mtris(max_m * max_t * 3);
    const float cone_w = (kind == 0) ? 0.75f : 0.0f;
    size_t nm = meshopt_buildMeshlets(mlets.data(), mverts.data(), mtris.data(),
                                      loc_idx.data(), loc_idx.size(),
                                      &w.verts[vbase].x, vcount, sizeof(V3), max_v, max_t, cone_w);
    for (size_t mi = 0; mi < nm; mi++) {
        meshopt_Meshlet &m = mlets[mi];
        meshopt_optimizeMeshlet(&mverts[m.vertex_offset], &mtris[m.triangle_offset], m.triangle_count, m.vertex_count);
        const u32 idx_first = (u32)w.indices.size();
        const u32 vf = (u32)w.mlet_verts.size();
        V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
        for (u32 vi = 0; vi < m.vertex_count; vi++) {
            const u32 gv = vbase + mverts[m.vertex_offset + vi];
            w.mlet_verts.push_back(gv);
            mn = vmin(mn, w.verts[gv]);
            mx = vmax(mx, w.verts[gv]);
        }
        const u32 tf = (u32)w.mlet_tris.size();
        w.mlet_tris.insert(w.mlet_tris.end(), &mtris[m.triangle_offset], &mtris[m.triangle_offset + m.triangle_count * 3]);
        for (u32 ti = 0; ti < m.triangle_count * 3; ti++)
            w.indices.push_back(vbase + mverts[m.vertex_offset + mtris[m.triangle_offset + ti]]);

        V3 c = (mn + mx) * 0.5f;
        float r = len(mx - mn) * 0.5f + 0.01f;
        GpuCluster cl{};
        cl.bmin[0] = mn.x; cl.bmin[1] = mn.y; cl.bmin[2] = mn.z; cl.idx_first = idx_first;
        cl.bmax[0] = mx.x; cl.bmax[1] = mx.y; cl.bmax[2] = mx.z; cl.idx_count = m.triangle_count * 3;
        cl.center[0] = c.x; cl.center[1] = c.y; cl.center[2] = c.z; cl.radius = r;
        cl.obj_idx = obj_idx; cl.kind = kind;
        cl.cone_cutoff = 1.5f;
        if (kind == 0) {
            meshopt_Bounds bd = meshopt_computeMeshletBounds(&mverts[m.vertex_offset], &mtris[m.triangle_offset],
                                                             m.triangle_count, &w.verts[vbase].x, vcount, sizeof(V3));
            cl.cone_apex[0] = bd.cone_apex[0]; cl.cone_apex[1] = bd.cone_apex[1]; cl.cone_apex[2] = bd.cone_apex[2];
            cl.cone_axis[0] = bd.cone_axis[0]; cl.cone_axis[1] = bd.cone_axis[1]; cl.cone_axis[2] = bd.cone_axis[2];
            cl.cone_cutoff = bd.cone_cutoff < 1.f ? (bd.cone_cutoff + 1e-3f) : 1.5f;
        }
        const u32 cid = (u32)w.clusters.size();
        w.clusters.push_back(cl);
        w.cpu_clusters.push_back({vf, m.vertex_count, tf, m.triangle_count});
        if (kind == 0) w.occ_cluster_ids.push_back(cid);
    }
}

// Decodes a mesh into position-welded world-space vertices + triangle lists (0.0mm geometric change).
bool add_mesh_indexed(World &world, Obj &o, const std::vector<u8> &b, const float *wm, bool may_occlude,
                      u32 &out_vbase, u32 &out_vcount,
                      std::vector<TriIdx> &occ_t, std::vector<TriIdx> &occ2_t, std::vector<TriIdx> &rest_t) {
    const u8 *pl = b.data();
    const OskMeshHeader *h = (const OskMeshHeader *)pl;
    if (h->vertex_format == OSK_VF_SKINNED || (h->flags & 0x0001u)) return false;
    if ((u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > b.size() ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > b.size() ||
        (u64)h->index_offset + (u64)h->index_count * 2u > b.size() ||
        (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > b.size())
        return false;
    const OskSubmesh *subs = (const OskSubmesh *)(pl + h->submesh_offset);
    const OskMaterial *mats = (const OskMaterial *)(pl + h->material_offset);
    const u16 *idx = (const u16 *)(pl + h->index_offset);
    for (u32 s = 0; s < h->submesh_count; s++) {
        const OskSubmesh &sm = subs[s];
        if (sm.flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD)) return false;
        if ((u64)sm.index_first + sm.index_count > h->index_count) return false;
        for (u32 t = 0; t + 2 < sm.index_count; t += 3)
            for (int k = 0; k < 3; k++)
                if (sm.vertex_first + idx[sm.index_first + t + k] >= h->vertex_count) return false;
    }

    std::vector<V3> raw_v;
    raw_v.reserve(h->vertex_count);
    std::vector<u32> vmap(h->vertex_count, 0xFFFFFFFFu);
    std::vector<TriIdx> raw_occ, raw_occ2, raw_rest;
    V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
    for (u32 s = 0; s < h->submesh_count; s++) {
        const OskSubmesh &sm = subs[s];
        const OskMaterial *mt = sm.material < h->material_count ? &mats[sm.material] : nullptr;
        const bool occ = may_occlude && mat_occluder(mt, &sm);
        const bool two = mt && (mt->flags & OSK_MAT_TWO_SIDED);
        auto &dst = occ ? (two ? raw_occ2 : raw_occ) : raw_rest;
        for (u32 t = 0; t + 2 < sm.index_count; t += 3) {
            u32 ti[3];
            for (int k = 0; k < 3; k++) {
                const u32 vi = sm.vertex_first + idx[sm.index_first + t + k];
                if (vmap[vi] == 0xFFFFFFFFu) {
                    const s16 *q = (const s16 *)(pl + h->vertex_offset + (size_t)vi * h->vertex_stride);
                    float p[3];
                    for (int a = 0; a < 3; a++) p[a] = q[a] * h->pos_scale[a] + h->pos_bias[a];
                    V3 v{wm[0] * p[0] + wm[1] * p[1] + wm[2] * p[2] + wm[3],
                         wm[4] * p[0] + wm[5] * p[1] + wm[6] * p[2] + wm[7],
                         wm[8] * p[0] + wm[9] * p[1] + wm[10] * p[2] + wm[11]};
                    vmap[vi] = (u32)raw_v.size();
                    raw_v.push_back(v);
                    mn = vmin(mn, v);
                    mx = vmax(mx, v);
                }
                ti[k] = vmap[vi];
            }
            dst.push_back({ti[0], ti[1], ti[2]});
        }
    }
    if (mn.x > mx.x || raw_v.empty()) return false;

    std::vector<u32> remap(raw_v.size());
    size_t uv = meshopt_generateVertexRemap(remap.data(), nullptr, raw_v.size(), raw_v.data(), raw_v.size(), sizeof(V3));
    const u32 vbase = (u32)world.verts.size();
    world.verts.resize(vbase + uv);
    meshopt_remapVertexBuffer(&world.verts[vbase], raw_v.data(), raw_v.size(), sizeof(V3), remap.data());

    auto emit_remapped = [&](const std::vector<TriIdx> &src, std::vector<TriIdx> &dst) {
        dst.reserve(dst.size() + src.size());
        for (const TriIdx &t : src) {
            u32 a = vbase + remap[t.i0], b = vbase + remap[t.i1], c = vbase + remap[t.i2];
            if (a == b || b == c || c == a) continue;
            dst.push_back({a, b, c});
        }
    };
    emit_remapped(raw_occ, occ_t);
    emit_remapped(raw_occ2, occ2_t);
    emit_remapped(raw_rest, rest_t);

    out_vbase = vbase;
    out_vcount = (u32)uv;
    o.bmin = mn;
    o.bmax = mx;
    o.c = (mn + mx) * 0.5f;
    o.r = len(mx - mn) * 0.5f;
    return true;
}

bool load_world(Data &d, u32 id, World &w) {
    w.id = id;
    if (!d.read_any(d.worlds, osk_synth_key(OSK_ASSET_WORLD, id, 0, 0), w.index) || w.index.size() < sizeof(OskWorldHeader))
        return false;
    w.hdr = (const OskWorldHeader *)w.index.data();
    if (w.hdr->magic != OSK_WORLD_MAGIC) return false;
    w.lods = (const OskWorldLodEntry *)(w.index.data() + w.hdr->lod_offset);
    const OskWorldCellEntry *ce = (const OskWorldCellEntry *)(w.index.data() + w.hdr->cell_offset);
    std::map<std::pair<int, int>, u32> hidden;
    std::vector<u8> hb;
    if (d.has_hide && d.hide.read(osk_synth_key(OSK_ASSET_RAW, OSK_LANDHIDE_MAGIC, 0, 0), hb)) {
        const OskLandHideHeader *lh = (const OskLandHideHeader *)hb.data();
        const OskLandHideEntry *le = (const OskLandHideEntry *)(lh + 1);
        for (u32 i = 0; i < lh->count; i++)
            if (le[i].world_form_id == id) hidden[{le[i].grid_x, le[i].grid_y}] = le[i].quads;
    }
    const u16 not_wall = OSK_REFF_MARKER | OSK_REFF_FLORA | OSK_REFF_LIGHT | OSK_REFF_ACTIVATOR | OSK_REFF_CONTAINER |
                         OSK_REFF_DISABLED | OSK_REFF_ENABLE_PARENT | OSK_REFF_BATCHED | OSK_REFF_DOOR | OSK_REFF_PERSISTENT;
    u32 refs_total = 0, untestable = 0;
    size_t tris = 0;
    std::vector<TriIdx> occ_t, occ2_t, rest_t, occ_all;
    for (u32 c = 0; c < w.hdr->cell_count; c++) {
        const int gx = ce[c].grid_x, gy = ce[c].grid_y;
        std::vector<u8> cb;
        if (d.read_any(d.worlds, osk_synth_key(OSK_ASSET_CELL, id, (u32)(s32)gx, (u32)(s32)gy), cb) && cb.size() >= sizeof(OskCellHeader)) {
            const OskCellHeader *ch = (const OskCellHeader *)cb.data();
            const OskCellRef *refs = (const OskCellRef *)(cb.data() + ch->ref_offset);
            const u64 *keys = (const u64 *)(cb.data() + ch->mesh_offset);
            OskPvsCell pc{};
            pc.grid_x = (s16)gx;
            pc.grid_y = (s16)gy;
            pc.ref_count = ch->ref_count;
            pc.first_bit = w.bits;
            pc.hash = osk_pvs_refs_hash(refs, ch->ref_count);
            w.cells.push_back(pc);
            for (u32 r = 0; r < ch->ref_count; r++) {
                const OskCellRef &rf = refs[r];
                if (rf.mesh_index >= ch->mesh_count || (rf.flags & OSK_REFF_MARKER)) continue;
                refs_total++;
                const std::vector<u8> *mb = d.mesh(keys[rf.mesh_index]);
                Obj o;
                o.bit = (int)(w.bits + r);
                o.cx = gx;
                o.cy = gy;
                o.occluder = !(rf.flags & not_wall);
                occ_t.clear(); occ2_t.clear(); rest_t.clear();
                u32 vbase = 0, vcnt = 0;
                if (!mb || !add_mesh_indexed(w, o, *mb, rf.world, o.occluder, vbase, vcnt, occ_t, occ2_t, rest_t)) {
                    untestable++;
                    continue;
                }
                float far = std::min(10.f * rf.sphere[3], 4096.f - rf.sphere[3]);
                o.fade = 5.f * std::max(far, 1000.f) * 0.9f;
                if (rf.sphere[3] < 8.f) o.occluder = false;
                if (!o.occluder) {
                    rest_t.insert(rest_t.end(), occ_t.begin(), occ_t.end());
                    rest_t.insert(rest_t.end(), occ2_t.begin(), occ2_t.end());
                    occ_t.clear(); occ2_t.clear();
                }
                // Duplicate two-sided occluders with reversed winding so Pass 1 needs only 1 single-sided pipeline.
                occ_all = occ_t;
                for (const TriIdx &t : occ2_t) {
                    occ_all.push_back(t);
                    occ_all.push_back({t.i0, t.i2, t.i1});
                }
                const u32 oi = (u32)w.objs.size();
                o.cl_first = (u32)w.clusters.size();
                emit_meshlets(w, oi, vbase, vcnt, rest_t, 2);
                emit_meshlets(w, oi, vbase, vcnt, occ_all, 0);
                o.cl_count = (u32)w.clusters.size() - o.cl_first;
                if (o.occluder && (!occ_t.empty() || !occ2_t.empty())) {
                    o.occ_bvh.tris.reserve(occ_t.size() + occ2_t.size());
                    o.occ_bvh.tris.insert(o.occ_bvh.tris.end(), occ_t.begin(), occ_t.end());
                    o.occ_bvh.tris.insert(o.occ_bvh.tris.end(), occ2_t.begin(), occ2_t.end());
                    build_tri_bvh(o.occ_bvh, w.verts);
                }
                tris += occ_t.size() + occ2_t.size() + rest_t.size();
                w.objs.push_back(std::move(o));
            }
            w.bits += ch->ref_count;
        }
        std::vector<u8> tb;
        if (d.read_any(d.worlds, osk_synth_key(OSK_ASSET_TERRAIN, id, (u32)(s32)gx, (u32)(s32)gy), tb) && tb.size() >= sizeof(OskTerrainHeader)) {
            const OskTerrainHeader *th = (const OskTerrainHeader *)tb.data();
            const u16 *ix = (const u16 *)(tb.data() + th->index_offset);
            const u32 hide = hidden.count({gx, gy}) ? hidden[{gx, gy}] : 0;
            for (u32 q = 0; q < 4; q++) {
                if (hide & (1u << q)) continue;
                Obj o;
                o.cx = gx;
                o.cy = gy;
                o.occluder = true;
                const s16 *vb = (const s16 *)(tb.data() + th->quad[q].vertex_offset);
                const u32 vbase = (u32)w.verts.size();
                u32 max_v = 0;
                for (u32 t = 0; t < th->index_count; t++) max_v = std::max<u32>(max_v, ix[t]);
                V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
                for (u32 vi = 0; vi <= max_v; vi++) {
                    const s16 *s = vb + vi * 8;
                    V3 v{s[0] * th->pos_scale[0] + th->pos_bias[0], s[1] * th->pos_scale[1] + th->pos_bias[1], s[2] * th->pos_scale[2] + th->pos_bias[2]};
                    w.verts.push_back(v);
                    mn = vmin(mn, v);
                    mx = vmax(mx, v);
                }
                occ_t.clear();
                for (u32 t = 0; t + 2 < th->index_count; t += 3) occ_t.push_back({vbase + ix[t], vbase + ix[t + 1], vbase + ix[t + 2]});
                o.bmin = mn;
                o.bmax = mx;
                o.c = (mn + mx) * 0.5f;
                o.r = len(mx - mn) * 0.5f;
                const u32 oi = (u32)w.objs.size();
                o.cl_first = (u32)w.clusters.size();
                emit_meshlets(w, oi, vbase, max_v + 1, occ_t, 0);
                o.cl_count = (u32)w.clusters.size() - o.cl_first;
                o.occ_bvh.tris = occ_t;
                build_tri_bvh(o.occ_bvh, w.verts);
                tris += occ_t.size();
                w.objs.push_back(std::move(o));
            }
        }
        std::vector<u8> nb;
        const u32 gk = ((u32)(u16)(s16)gx << 16) | (u32)(u16)(s16)gy;
        if (d.has_nav && d.nav.read(osk_nav_cell_key(id, gk), nb) && nb.size() >= sizeof(OskNavHeader)) {
            const OskNavHeader *nh = (const OskNavHeader *)nb.data();
            const float *nv = (const float *)(nb.data() + nh->verts_offset);
            const OskNavTri *nt = (const OskNavTri *)(nb.data() + nh->tris_offset);
            for (u32 t = 0; t < nh->tri_count; t++) {
                V3 p[3];
                for (int k = 0; k < 3; k++) p[k] = {nv[nt[t].v[k] * 3], nv[nt[t].v[k] * 3 + 1], nv[nt[t].v[k] * 3 + 2]};
                float e = std::max({len(p[1] - p[0]), len(p[2] - p[0]), len(p[2] - p[1])});
                int n = std::max(1, (int)std::ceil(e / 64.f));
                for (int i = 0; i <= n; i++)
                    for (int j = 0; i + j <= n; j++) {
                        float u = (float)i / n, v = (float)j / n;
                        w.nav.push_back(p[0] + (p[1] - p[0]) * u + (p[2] - p[0]) * v);
                    }
            }
        }
    }
    w.lod_first = w.bits;
    u32 nlod = 0;
    float cx0 = 1e9f, cy0 = 1e9f, cx1 = -1e9f, cy1 = -1e9f;
    for (const V3 &p : w.nav) cx0 = std::min(cx0, p.x), cx1 = std::max(cx1, p.x), cy0 = std::min(cy0, p.y), cy1 = std::max(cy1, p.y);
    for (u32 i = 0; i < w.hdr->lod_count; i++) {
        const OskWorldLodEntry &e = w.lods[i];
        if (e.kind > 1) continue;
        const float x0 = e.grid_x * 4096.f, y0 = e.grid_y * 4096.f, s = e.level * 4096.f;
        const float dx = std::max({0.f, x0 - cx1, cx0 - (x0 + s)}), dy = std::max({0.f, y0 - cy1, cy0 - (y0 + s)});
        const float lim = e.level == 4 ? 6.f : e.level == 8 ? 10.f : e.level == 16 ? 34.f : 48.f;
        if (std::max(dx, dy) > lim * 4096.f) continue;
        const std::vector<u8> *mb = d.mesh(e.mesh_key);
        if (!mb) continue;
        float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        if (e.kind == 0) m[3] = x0, m[7] = y0;
        Obj o;
        o.bit = (int)(w.lod_first + i);
        o.lod = true;
        occ_t.clear(); occ2_t.clear(); rest_t.clear();
        u32 vbase = 0, vcnt = 0;
        if (!add_mesh_indexed(w, o, *mb, m, false, vbase, vcnt, occ_t, occ2_t, rest_t)) continue;
        const u32 oi = (u32)w.objs.size();
        o.cl_first = (u32)w.clusters.size();
        emit_meshlets(w, oi, vbase, vcnt, rest_t, 2);
        o.cl_count = (u32)w.clusters.size() - o.cl_first;
        tris += rest_t.size();
        nlod++;
        w.objs.push_back(std::move(o));
    }
    w.bits += w.hdr->lod_count;
    build_tlas(w);

    w.gpu_objs.resize(w.objs.size());
    for (size_t i = 0; i < w.objs.size(); i++) {
        const Obj &o = w.objs[i];
        GpuObj &g = w.gpu_objs[i];
        g.bmin[0] = o.bmin.x; g.bmin[1] = o.bmin.y; g.bmin[2] = o.bmin.z; g.radius = o.r;
        g.bmax[0] = o.bmax.x; g.bmax[1] = o.bmax.y; g.bmax[2] = o.bmax.z; g.fade = o.fade;
        g.center[0] = o.c.x; g.center[1] = o.c.y; g.center[2] = o.c.z; g.bit = o.bit;
        g.cx = o.cx; g.cy = o.cy; g.flags = (o.occluder ? 1u : 0u) | (o.lod ? 2u : 0u);
        g.cl_first = o.cl_first; g.cl_count = o.cl_count;
    }
    std::printf("osk-pvs: world %08x %.32s: %zu cells, %u refs (%u never culled: skinned / moving / missing mesh), "
                "%u of %u LOD blocks, %zu k tris, %zu nav points, %u bits\n",
                id, w.hdr->editor_id, w.cells.size(), refs_total, untestable, nlod, w.hdr->lod_count,
                tris / 1000, w.nav.size(), w.bits);
    return !w.nav.empty() && !w.cells.empty();
}

struct ViewKey {
    s16 z, y, x;
    bool operator<(const ViewKey &o) const { return z != o.z ? z < o.z : y != o.y ? y < o.y : x < o.x; }
};
struct SamplePt { float x, y, z; u32 view_idx; };
struct ViewJob {
    ViewKey k;
    u64 want = 0, covered = 0;
    std::vector<SamplePt> valid_samples;
    std::vector<u8> bits;
    u32 samples = 0, tested = 0, hidden = 0;
};

class NavGrid {
public:
    explicit NavGrid(const std::vector<V3> &n) : nav_(n) {
        for (u32 i = 0; i < n.size(); i++) g_[key(fdiv(n[i].x, 256.f), fdiv(n[i].y, 256.f))].push_back(i);
    }
    template <class F> void near(V3 p, int r, F f) const {
        const int x = fdiv(p.x, 256.f), y = fdiv(p.y, 256.f);
        for (int yy = y - r; yy <= y + r; yy++)
            for (int xx = x - r; xx <= x + r; xx++) {
                auto it = g_.find(key(xx, yy));
                if (it == g_.end()) continue;
                for (u32 i : it->second) if (!f(nav_[i])) return;
            }
    }
private:
    static u64 key(int x, int y) { return ((u64)(u32)x << 32) | (u32)y; }
    const std::vector<V3> &nav_;
    std::unordered_map<u64, std::vector<u32>> g_;
};

// ---------------- Fast Portable SIMD + Software Hi-Z CPU Backend ----------------

struct FastRaster {
    int N, h4N, h16N;
    float hn;
    std::vector<float> z, hiz4, hiz16;
    V3 eye{0, 0, 0};

    explicit FastRaster(int n) : N(n), h4N((n + 3) / 4), h16N((n + 15) / 16), hn(n * 0.5f),
        z((size_t)n * n * 6), hiz4((size_t)h4N * h4N * 6), hiz16((size_t)h16N * h16N * 6) {}

    void begin(V3 e) {
        eye = e;
        std::memset(z.data(), 0, z.size() * sizeof(float));
    }

    inline unsigned faces(V3 c, float r) const {
        V3 d = c - eye;
        unsigned m = 0;
        const float k = 1.41421357f * r;
        for (int f = 0; f < 6; f++) {
            V3 q = to_face(f, d);
            if (q.z > -r && q.z + k >= std::fabs(q.x) && q.z + k >= std::fabs(q.y)) m |= 1u << f;
        }
        return m;
    }

    void build_hiz_face(int f) {
        const float *zf = z.data() + (size_t)f * N * N;
        float *h4 = hiz4.data() + (size_t)f * h4N * h4N;
        float *h16 = hiz16.data() + (size_t)f * h16N * h16N;
        for (int hy = 0; hy < h4N; hy++) {
            int y0 = hy * 4, y1 = std::min(N, y0 + 4);
            float *h4r = h4 + (size_t)hy * h4N;
            for (int hx = 0; hx < h4N; hx++) {
                int x0 = hx * 4;
                float m = 1e30f;
                if (x0 + 4 <= N && y0 + 4 <= N) {
#if defined(OSK_PVS_NEON)
                    float32x4_t v0 = vld1q_f32(zf + (size_t)(y0 + 0) * N + x0);
                    float32x4_t v1 = vld1q_f32(zf + (size_t)(y0 + 1) * N + x0);
                    float32x4_t v2 = vld1q_f32(zf + (size_t)(y0 + 2) * N + x0);
                    float32x4_t v3 = vld1q_f32(zf + (size_t)(y0 + 3) * N + x0);
                    m = vminvq_f32(vminq_f32(vminq_f32(v0, v1), vminq_f32(v2, v3)));
#elif defined(OSK_PVS_SSE2)
                    __m128 v0 = _mm_loadu_ps(zf + (size_t)(y0 + 0) * N + x0);
                    __m128 v1 = _mm_loadu_ps(zf + (size_t)(y0 + 1) * N + x0);
                    __m128 v2 = _mm_loadu_ps(zf + (size_t)(y0 + 2) * N + x0);
                    __m128 v3 = _mm_loadu_ps(zf + (size_t)(y0 + 3) * N + x0);
                    __m128 vm = _mm_min_ps(_mm_min_ps(v0, v1), _mm_min_ps(v2, v3));
                    vm = _mm_min_ps(vm, _mm_shuffle_ps(vm, vm, _MM_SHUFFLE(2, 3, 0, 1)));
                    vm = _mm_min_ps(vm, _mm_shuffle_ps(vm, vm, _MM_SHUFFLE(1, 0, 3, 2)));
                    m = _mm_cvtss_f32(vm);
#else
                    for (int y = y0; y < y0 + 4; y++)
                        for (int x = x0; x < x0 + 4; x++) m = std::min(m, zf[(size_t)y * N + x]);
#endif
                } else {
                    int x1 = std::min(N, x0 + 4);
                    for (int y = y0; y < y1; y++)
                        for (int x = x0; x < x1; x++) m = std::min(m, zf[(size_t)y * N + x]);
                }
                h4r[hx] = m;
            }
        }
        for (int hy = 0; hy < h16N; hy++) {
            int y0 = hy * 4, y1 = std::min(h4N, y0 + 4);
            float *h16r = h16 + (size_t)hy * h16N;
            for (int hx = 0; hx < h16N; hx++) {
                int x0 = hx * 4, x1 = std::min(h4N, x0 + 4);
                float m = 1e30f;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++) m = std::min(m, h4[(size_t)y * h4N + x]);
                h16r[hx] = m;
            }
        }
    }
    void build_hiz_all() { for (int f = 0; f < 6; f++) build_hiz_face(f); }

    bool aabb_visible_face(V3 bmin, V3 bmax, int f, float inv_scale) const {
        float min_z = 1e30f, max_z = -1e30f;
        float min_nx = 1e30f, max_nx = -1e30f, min_ny = 1e30f, max_ny = -1e30f;
        bool any_near = false;
        for (int i = 0; i < 8; i++) {
            V3 p{(i & 1) ? bmax.x : bmin.x, (i & 2) ? bmax.y : bmin.y, (i & 4) ? bmax.z : bmin.z};
            V3 q = to_face(f, p - eye);
            min_z = std::min(min_z, q.z); max_z = std::max(max_z, q.z);
            if (q.z > 4.f) {
                float iw = 1.f / q.z;
                min_nx = std::min(min_nx, q.x * iw); max_nx = std::max(max_nx, q.x * iw);
                min_ny = std::min(min_ny, q.y * iw); max_ny = std::max(max_ny, q.y * iw);
            } else any_near = true;
        }
        if (max_z <= 4.f) return false;
        if (any_near) return true;
        if (max_nx < -1.f || min_nx > 1.f || max_ny < -1.f || min_ny > 1.f) return false;

        const float test_iw = inv_scale / min_z;
        const int x0 = std::max(0, (int)std::floor((min_nx + 1.f) * hn) - 1);
        const int x1 = std::min(N - 1, (int)std::ceil((max_nx + 1.f) * hn) + 1);
        const int y0 = std::max(0, (int)std::floor((min_ny + 1.f) * hn) - 1);
        const int y1 = std::min(N - 1, (int)std::ceil((max_ny + 1.f) * hn) + 1);
        if (x0 > x1 || y0 > y1) return false;

        const int w = x1 - x0 + 1, h = y1 - y0 + 1;
        if (w > 12 || h > 12) {
            const float *h16 = hiz16.data() + (size_t)f * h16N * h16N;
            for (int hy = y0 >> 4; hy <= (y1 >> 4); hy++)
                for (int hx = x0 >> 4; hx <= (x1 >> 4); hx++)
                    if (test_iw >= h16[(size_t)hy * h16N + hx]) return true;
            return false;
        } else if (w > 3 || h > 3) {
            const float *h4 = hiz4.data() + (size_t)f * h4N * h4N;
            for (int hy = y0 >> 2; hy <= (y1 >> 2); hy++)
                for (int hx = x0 >> 2; hx <= (x1 >> 2); hx++)
                    if (test_iw >= h4[(size_t)hy * h4N + hx]) return true;
            return false;
        } else {
            const float *zf = z.data() + (size_t)f * N * N;
            for (int py = y0; py <= y1; py++)
                for (int px = x0; px <= x1; px++)
                    if (test_iw >= zf[(size_t)py * N + px]) return true;
            return false;
        }
    }

    bool sphere_visible(V3 c, float r) const {
        const V3 d = c - eye;
        if (len(d) <= r * 1.5f + 8.f) return true;
        const unsigned m = faces(c, r);
        for (int f = 0; f < 6; f++) {
            if (!(m >> f & 1)) continue;
            const V3 q = to_face(f, d);
            const float wn = q.z - r, wf = q.z + r;
            if (wn < 8.f) return true;
            const float iw = 1.f / wn;
            auto lo = [&](float v) { return v - r < 0 ? (v - r) / wn : (v - r) / wf; };
            auto hi = [&](float v) { return v + r > 0 ? (v + r) / wn : (v + r) / wf; };
            const int x0 = (int)std::max(0.f, (lo(q.x) + 1.f) * hn - 1.f);
            const int x1 = (int)std::min((float)N - 1.f, (hi(q.x) + 1.f) * hn + 1.f);
            const int y0 = (int)std::max(0.f, (lo(q.y) + 1.f) * hn - 1.f);
            const int y1 = (int)std::min((float)N - 1.f, (hi(q.y) + 1.f) * hn + 1.f);
            const float *h4 = hiz4.data() + (size_t)f * h4N * h4N;
            bool pass4 = false;
            for (int hy = y0 >> 2; hy <= (y1 >> 2) && !pass4; hy++)
                for (int hx = x0 >> 2; hx <= (x1 >> 2); hx++)
                    if (iw >= h4[(size_t)hy * h4N + hx]) { pass4 = true; break; }
            if (!pass4) continue;
            const float *zf = z.data() + (size_t)f * N * N;
            for (int py = y0; py <= y1; py++)
                for (int px = x0; px <= x1; px++)
                    if (iw >= zf[(size_t)py * N + px]) return true;
        }
        return false;
    }

    static inline int clip(const V3 *in, int n, V3 *out, float a, float b, float c, float d) {
        int m = 0;
        for (int i = 0; i < n; i++) {
            const V3 &p = in[i], &q = in[(i + 1) % n];
            float dp = a * p.x + b * p.y + c * p.z + d, dq = a * q.x + b * q.y + c * q.z + d;
            if (dp >= 0) out[m++] = p;
            if ((dp >= 0) != (dq >= 0)) {
                float t = dp / (dp - dq);
                out[m++] = p + (q - p) * t;
            }
        }
        return m;
    }

    template <bool TEST_ONLY>
    inline bool rast_tri_2d(float *zf, float x0, float y0, float i0, float x1, float y1, float i1, float x2, float y2, float i2) {
        float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (std::fabs(area) < 1e-9f) return false;
        if (area < 0) {
            std::swap(x1, x2); std::swap(y1, y2); std::swap(i1, i2);
            area = -area;
        }
        const int by0 = std::max(0, (int)std::ceil(std::min({y0, y1, y2}) - 0.5f));
        const int by1 = std::min(N - 1, (int)std::floor(std::max({y0, y1, y2}) - 0.5f));
        if (by0 > by1) return false;
        const float inv = 1.f / area;
        const float dx = ((y1 - y2) * i0 + (y2 - y0) * i1 + (y0 - y1) * i2) * inv;
        const float dy = ((x2 - x1) * i0 + (x0 - x2) * i1 + (x1 - x0) * i2) * inv;
        const float ex[3] = {x0, x1, x2}, ey[3] = {y0, y1, y2};
        for (int py = by0; py <= by1; py++) {
            const float cy = py + 0.5f;
            float lo = -1.f, hi = (float)N + 1.f;
            for (int e = 0; e < 3; e++) {
                const float xa = ex[e], ya = ey[e], xb = ex[(e + 1) % 3], yb = ey[(e + 1) % 3];
                const float ddy = yb - ya, k0 = (xb - xa) * (cy - ya);
                if (ddy > 0) hi = std::min(hi, xa + k0 / ddy);
                else if (ddy < 0) lo = std::max(lo, xa + k0 / ddy);
                else if (k0 < 0) hi = -2.f;
            }
            const int px0 = std::max(0, (int)std::ceil(lo - 0.5f)), px1 = std::min(N - 1, (int)std::floor(hi - 0.5f));
            if (px0 > px1) continue;
            const float base = i0 + dy * (cy - y0) - dx * x0;
            float *r = zf + (size_t)py * N;
            int x = px0;
            if constexpr (!TEST_ONLY) {
#if defined(OSK_PVS_NEON)
                const float32x4_t vdx4 = vdupq_n_f32(dx * 4.f);
                static const float off4[4] = {0.5f, 1.5f, 2.5f, 3.5f};
                float32x4_t viw = vmlaq_n_f32(vdupq_n_f32(base + dx * x), vld1q_f32(off4), dx);
                for (; x + 3 <= px1; x += 4) {
                    vst1q_f32(r + x, vmaxq_f32(vld1q_f32(r + x), viw));
                    viw = vaddq_f32(viw, vdx4);
                }
#elif defined(OSK_PVS_SSE2)
                const __m128 vdx4 = _mm_set1_ps(dx * 4.f);
                __m128 viw = _mm_add_ps(_mm_set1_ps(base + dx * x), _mm_mul_ps(_mm_set_ps(3.5f, 2.5f, 1.5f, 0.5f), _mm_set1_ps(dx)));
                for (; x + 3 <= px1; x += 4) {
                    _mm_storeu_ps(r + x, _mm_max_ps(_mm_loadu_ps(r + x), viw));
                    viw = _mm_add_ps(viw, vdx4);
                }
#endif
                for (; x <= px1; x++) {
                    const float iw = base + dx * (x + 0.5f);
                    if (iw > r[x]) r[x] = iw;
                }
            } else {
#if defined(OSK_PVS_NEON)
                const float32x4_t vdx4 = vdupq_n_f32(dx * 4.f);
                const float32x4_t vbias = vdupq_n_f32(0.997f);
                static const float off4[4] = {0.5f, 1.5f, 2.5f, 3.5f};
                float32x4_t viw = vmlaq_n_f32(vdupq_n_f32(base + dx * x), vld1q_f32(off4), dx);
                for (; x + 3 <= px1; x += 4) {
                    if (vmaxvq_u32(vcgeq_f32(viw, vmulq_f32(vld1q_f32(r + x), vbias)))) return true;
                    viw = vaddq_f32(viw, vdx4);
                }
#elif defined(OSK_PVS_SSE2)
                const __m128 vdx4 = _mm_set1_ps(dx * 4.f);
                const __m128 vbias = _mm_set1_ps(0.997f);
                __m128 viw = _mm_add_ps(_mm_set1_ps(base + dx * x), _mm_mul_ps(_mm_set_ps(3.5f, 2.5f, 1.5f, 0.5f), _mm_set1_ps(dx)));
                for (; x + 3 <= px1; x += 4) {
                    if (_mm_movemask_ps(_mm_cmpge_ps(viw, _mm_mul_ps(_mm_loadu_ps(r + x), vbias)))) return true;
                    viw = _mm_add_ps(viw, vdx4);
                }
#endif
                for (; x <= px1; x++)
                    if ((base + dx * (x + 0.5f)) >= r[x] * 0.997f) return true;
            }
        }
        return false;
    }

    template <bool TEST_ONLY>
    bool rast_cluster_face(const World &w, u32 cid, int f) {
        const CpuClusterRef &cr = w.cpu_clusters[cid];
        V3 fq[64];
        float sx[64], sy[64], siw[64];
        u8 vcode[64];
        const u32 *mv = w.mlet_verts.data() + cr.v_first;
        for (u32 i = 0; i < cr.v_count; i++) {
            V3 q = to_face(f, w.verts[mv[i]] - eye);
            fq[i] = q;
            u8 c = 0;
            if (q.z < 4.f) c |= 1;
            if (q.x > q.z) c |= 2;
            if (-q.x > q.z) c |= 4;
            if (q.y > q.z) c |= 8;
            if (-q.y > q.z) c |= 16;
            vcode[i] = c;
            if (c == 0) {
                float iw = 1.f / q.z;
                sx[i] = (q.x * iw + 1.f) * hn;
                sy[i] = (q.y * iw + 1.f) * hn;
                siw[i] = iw;
            }
        }
        float *zf = z.data() + (size_t)f * N * N;
        const u8 *mt = w.mlet_tris.data() + cr.t_first;
        for (u32 t = 0; t < cr.t_count; t++) {
            const u8 i0 = mt[t * 3 + 0], i1 = mt[t * 3 + 1], i2 = mt[t * 3 + 2];
            if ((vcode[i0] & vcode[i1] & vcode[i2]) != 0) continue;
            const V3 &q0 = fq[i0], &q1 = fq[i1], &q2 = fq[i2];
            if constexpr (!TEST_ONLY) {
                if (dot(cross(q1 - q0, q2 - q0), q0) >= 0.f) continue;
            }
            if ((vcode[i0] | vcode[i1] | vcode[i2]) == 0) {
                if (rast_tri_2d<TEST_ONLY>(zf, sx[i0], sy[i0], siw[i0], sx[i1], sy[i1], siw[i1], sx[i2], sy[i2], siw[i2]))
                    if constexpr (TEST_ONLY) return true;
            } else {
                V3 a[12] = {q0, q1, q2}, b[12];
                int n = 3;
                n = clip(a, n, b, 0, 0, 1, -4.f); if (n < 3) continue;
                n = clip(b, n, a, -1, 0, 1, 0); if (n < 3) continue;
                n = clip(a, n, b, 1, 0, 1, 0); if (n < 3) continue;
                n = clip(b, n, a, 0, -1, 1, 0); if (n < 3) continue;
                n = clip(a, n, b, 0, 1, 1, 0); if (n < 3) continue;
                float X[12], Y[12], I[12];
                for (int k = 0; k < n; k++) {
                    float iw = 1.f / b[k].z;
                    X[k] = (b[k].x * iw + 1.f) * hn;
                    Y[k] = (b[k].y * iw + 1.f) * hn;
                    I[k] = iw;
                }
                for (int k = 1; k + 1 < n; k++)
                    if (rast_tri_2d<TEST_ONLY>(zf, X[0], Y[0], I[0], X[k], Y[k], I[k], X[k + 1], Y[k + 1], I[k + 1]))
                        if constexpr (TEST_ONLY) return true;
            }
        }
        return false;
    }
};

static void solve_cpu(const World &w, const Params &pa, std::vector<ViewJob> &jobs,
                      const std::map<std::pair<int, int>, std::vector<u32>> &occ_by_cell,
                      const std::map<std::pair<int, int>, std::vector<u32>> &vis_by_cell,
                      const std::vector<u32> &lod_objs,
                      unsigned nt) {
    using clk = std::chrono::steady_clock;
    auto T0 = clk::now();
    std::vector<u32> active;
    for (u32 ji = 0; ji < jobs.size(); ji++) if (!jobs[ji].valid_samples.empty()) active.push_back(ji);
    std::atomic<size_t> next{0}, done{0};
    std::vector<std::thread> th;
    for (unsigned t = 0; t < nt; t++) {
        th.emplace_back([&] {
            FastRaster rs(pa.res);
            std::vector<u8> state;
            std::vector<std::pair<u32, unsigned>> far_cands;
            std::vector<u32> cell_occ, cell_vis;
            int cached_cx = 0x7fffffff, cached_cy = 0x7fffffff;
            for (size_t idx; (idx = next++) < active.size();) {
                ViewJob &j = jobs[active[idx]];
                state.assign(w.objs.size(), 0);
                for (const SamplePt &sp : j.valid_samples) {
                    V3 e{sp.x, sp.y, sp.z};
                    int ecx = fdiv(e.x, 4096.f), ecy = fdiv(e.y, 4096.f);
                    if (ecx != cached_cx || ecy != cached_cy) {
                        cached_cx = ecx; cached_cy = ecy;
                        cell_occ.clear(); cell_vis.clear();
                        for (int dy = -1; dy <= 1; dy++)
                            for (int dx = -1; dx <= 1; dx++) {
                                auto it = occ_by_cell.find({ecx + dx, ecy + dy});
                                if (it != occ_by_cell.end()) cell_occ.insert(cell_occ.end(), it->second.begin(), it->second.end());
                            }
                        for (int dy = -2; dy <= 2; dy++)
                            for (int dx = -2; dx <= 2; dx++) {
                                auto it = vis_by_cell.find({ecx + dx, ecy + dy});
                                if (it != vis_by_cell.end()) cell_vis.insert(cell_vis.end(), it->second.begin(), it->second.end());
                            }
                        cell_vis.insert(cell_vis.end(), lod_objs.begin(), lod_objs.end());
                    }
                    rs.begin(e);
                    far_cands.clear();
                    for (u32 cid : cell_occ) {
                        const GpuCluster &cl = w.clusters[cid];
                        const Obj &o = w.objs[cl.obj_idx];
                        if (!surely_loaded(e.x, o.cx) || !surely_loaded(e.y, o.cy)) continue;
                        if (o.bit >= 0 && len(o.c - e) > o.fade) continue;
                        if (cl.cone_cutoff < 1.f) {
                            V3 v{cl.cone_apex[0] - e.x, cl.cone_apex[1] - e.y, cl.cone_apex[2] - e.z};
                            float vl = len(v);
                            if (vl > 1e-4f && (v.x * cl.cone_axis[0] + v.y * cl.cone_axis[1] + v.z * cl.cone_axis[2]) >= cl.cone_cutoff * vl) continue;
                        }
                        V3 cc{cl.center[0], cl.center[1], cl.center[2]};
                        unsigned fm = rs.faces(cc, cl.radius);
                        if (!fm) continue;
                        float cd = len(cc - e);
                        if (cl.radius >= 0.10f * std::max(1.f, cd)) {
                            for (int f = 0; f < 6; f++) if (fm >> f & 1) rs.rast_cluster_face<false>(w, cid, f);
                        } else {
                            far_cands.push_back({cid, fm});
                        }
                    }
                    rs.build_hiz_all();
                    u8 dirty_face = 0;
                    for (auto [cid, fm] : far_cands) {
                        const GpuCluster &cl = w.clusters[cid];
                        V3 bmn{cl.bmin[0], cl.bmin[1], cl.bmin[2]}, bmx{cl.bmax[0], cl.bmax[1], cl.bmax[2]};
                        for (int f = 0; f < 6; f++) {
                            if (!(fm >> f & 1)) continue;
                            if (!rs.aabb_visible_face(bmn, bmx, f, 1.f / 0.999f)) continue;
                            rs.rast_cluster_face<false>(w, cid, f);
                            dirty_face |= (u8)(1u << f);
                        }
                    }
                    for (int f = 0; f < 6; f++) if (dirty_face >> f & 1) rs.build_hiz_face(f);

                    for (u32 oi : cell_vis) {
                        if (state[oi] & 2) continue;
                        const Obj &o = w.objs[oi];
                        state[oi] |= 1;
                        float dist = len(o.c - e);
                        if (!o.lod && dist <= o.r + 64.f) { state[oi] |= 2; continue; }
                        if (!o.lod && (o.r / std::max(1.f, dist)) * rs.hn < 8.f) {
                            if (rs.sphere_visible(o.c, o.r)) { state[oi] |= 2; continue; }
                        }
                        unsigned ofm = rs.faces(o.c, o.r);
                        unsigned ovis = 0;
                        for (int f = 0; f < 6; f++)
                            if ((ofm >> f & 1) && rs.aabb_visible_face(o.bmin, o.bmax, f, 1.f / 0.997f)) ovis |= 1u << f;
                        if (!ovis) continue;
                        bool vis = false;
                        for (u32 k = 0; k < o.cl_count && !vis; k++) {
                            u32 cid = o.cl_first + k;
                            const GpuCluster &cl = w.clusters[cid];
                            V3 cc{cl.center[0], cl.center[1], cl.center[2]};
                            unsigned fm = (o.cl_count == 1) ? ovis : (rs.faces(cc, cl.radius) & ovis);
                            if (!fm) continue;
                            V3 bmn{cl.bmin[0], cl.bmin[1], cl.bmin[2]}, bmx{cl.bmax[0], cl.bmax[1], cl.bmax[2]};
                            for (int f = 0; f < 6 && !vis; f++) {
                                if (!(fm >> f & 1)) continue;
                                if (o.cl_count > 1 && !rs.aabb_visible_face(bmn, bmx, f, 1.f / 0.997f)) continue;
                                if (rs.rast_cluster_face<true>(w, cid, f)) vis = true;
                            }
                        }
                        if (vis) state[oi] |= 2;
                    }
                }
                j.bits.assign((w.bits + 7) / 8, 0xFF);
                for (u32 oi = 0; oi < w.objs.size(); oi++) {
                    const Obj &o = w.objs[oi];
                    if (o.bit < 0) continue;
                    if (state[oi] & 1) j.tested++;
                    if ((state[oi] & 1) && !(state[oi] & 2)) {
                        j.hidden++;
                        j.bits[o.bit >> 3] &= (u8)~(1u << (o.bit & 7));
                    }
                }
                size_t d = ++done;
                if (d % 500 == 0 || d == active.size()) {
                    double sec = std::chrono::duration<double>(clk::now() - T0).count();
                    std::printf("osk-pvs: %zu/%zu view cells (CPU, %.1fs)\n", d, active.size(), sec);
                    std::fflush(stdout);
                }
            }
        });
    }
    for (auto &t : th) t.join();
}

// ---------------- Cross-Platform Vulkan 1.1 GPU Backend ----------------

// A world's view cells in several parts, for several threads with a queue each; what they saw is put together here.
struct Share {
    std::mutex mutex;
    std::vector<u32> vis, tested;  // a bit per view cell and object
};

static bool solve_vulkan(pvs_vk::Context &vk, const World &w, const Params &pa, const std::vector<ViewJob> &jobs,
                         const std::map<std::pair<int, int>, std::vector<u32>> &occ_by_cell,
                         const std::map<std::pair<int, int>, std::vector<u32>> &vis_by_cell,
                         const std::vector<u32> &lod_objs,
                         u32 batch_try, u32 part, u32 parts, Share &share) {
    using namespace pvs_vk;
    using clk = std::chrono::steady_clock;

    u32 max_b_dim = std::max<u32>(1u, vk.props.limits.maxImageDimension2D / (u32)pa.res);
    u32 BATCH = std::min(batch_try, max_b_dim);
    if (vk.deviceLocalBytes > 0 && vk.deviceLocalBytes < (1500ull << 20)) BATCH = std::min<u32>(BATCH, 8u);
    if (BATCH == 0) BATCH = 1;

    std::vector<u32> active_views;
    for (u32 ji = 0; ji < jobs.size(); ji++) if (!jobs[ji].valid_samples.empty()) active_views.push_back(ji);
    if (active_views.empty()) return true;

    auto vcell_of = [&](u32 ji) -> std::pair<int, int> {
        const ViewJob &j = jobs[ji];
        return {fdiv((j.k.x + 0.5f) * pa.view_xy, 4096.f), fdiv((j.k.y + 0.5f) * pa.view_xy, 4096.f)};
    };
    std::sort(active_views.begin(), active_views.end(), [&](u32 a, u32 b) {
        auto ca = vcell_of(a), cb = vcell_of(b);
        if (ca != cb) return ca < cb;
        return jobs[a].valid_samples.size() > jobs[b].valid_samples.size();
    });

    std::vector<u32> group_occ_cids, group_vis_objs;
    std::map<std::vector<std::pair<int, int>>, std::pair<u32, u32>> occ_cache, vis_cache;
    auto get_occ_range = [&](const std::vector<std::pair<int, int>> &cells) -> std::pair<u32, u32> {
        auto it = occ_cache.find(cells);
        if (it != occ_cache.end()) return it->second;
        std::set<std::pair<int, int>> nbr;
        for (auto [cx, cy] : cells)
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) nbr.insert({cx + dx, cy + dy});
        u32 first = (u32)group_occ_cids.size();
        for (auto c : nbr) {
            auto jt = occ_by_cell.find(c);
            if (jt != occ_by_cell.end()) group_occ_cids.insert(group_occ_cids.end(), jt->second.begin(), jt->second.end());
        }
        std::pair<u32, u32> res{first, (u32)group_occ_cids.size() - first};
        occ_cache.emplace(cells, res);
        return res;
    };
    auto get_vis_range = [&](const std::vector<std::pair<int, int>> &cells) -> std::pair<u32, u32> {
        auto it = vis_cache.find(cells);
        if (it != vis_cache.end()) return it->second;
        std::set<std::pair<int, int>> nbr;
        for (auto [cx, cy] : cells)
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++) nbr.insert({cx + dx, cy + dy});
        u32 first = (u32)group_vis_objs.size();
        for (auto c : nbr) {
            auto jt = vis_by_cell.find(c);
            if (jt != vis_by_cell.end()) group_vis_objs.insert(group_vis_objs.end(), jt->second.begin(), jt->second.end());
        }
        group_vis_objs.insert(group_vis_objs.end(), lod_objs.begin(), lod_objs.end());
        std::pair<u32, u32> res{first, (u32)group_vis_objs.size() - first};
        vis_cache.emplace(cells, res);
        return res;
    };

    std::vector<SamplePt> all_samples;
    struct BatchSlice { u32 first, count, occ_first, occ_count, vis_first, vis_count; };
    std::vector<BatchSlice> batches;
    std::vector<size_t> group_first;
    for (size_t g0 = 0; g0 < active_views.size(); g0 += BATCH) {
        size_t g1 = std::min(active_views.size(), g0 + BATCH);
        size_t max_s = 0;
        std::set<std::pair<int, int>> gcells;
        for (size_t g = g0; g < g1; g++) {
            const auto &vs = jobs[active_views[g]].valid_samples;
            max_s = std::max(max_s, vs.size());
            for (const auto &sp : vs) gcells.insert({fdiv(sp.x, 4096.f), fdiv(sp.y, 4096.f)});
        }
        std::vector<std::pair<int, int>> cvec(gcells.begin(), gcells.end());
        auto [of, oc] = get_occ_range(cvec);
        auto [vf, vc] = get_vis_range(cvec);
        group_first.push_back(batches.size());
        for (size_t s = 0; s < max_s; s++) {
            // Sample 0 of each view cell has all objects undecided (worst-case vis_tris); sub-batch to <=4 samples
            // so even giant open-skyline LOD views stay well within POOL_VIS_CAP.
            const size_t step = (s == 0) ? std::min<size_t>(4, BATCH) : (size_t)BATCH;
            for (size_t gg = g0; gg < g1; gg += step) {
                size_t gg1 = std::min(g1, gg + step);
                u32 first = (u32)all_samples.size();
                for (size_t g = gg; g < gg1; g++) {
                    const auto &vs = jobs[active_views[g]].valid_samples;
                    if (s < vs.size()) all_samples.push_back(vs[s]);
                }
                u32 cnt = (u32)all_samples.size() - first;
                if (cnt) batches.push_back({first, cnt, of, oc, vf, vc});
            }
        }
    }

    // this part of the world: whole groups, as a view cell's later samples only look for what the earlier ones haven't seen
    const auto cut = [&](u32 k) {
        const auto it = std::lower_bound(group_first.begin(), group_first.end(), batches.size() * k / parts);
        return k == 0 ? 0 : it == group_first.end() ? batches.size() : *it;
    };
    const size_t batch_first = cut(part), batch_end = cut(part + 1);
    if (batch_first == batch_end) return true;
    size_t part_samples = 0;
    for (size_t b = batch_first; b < batch_end; b++) part_samples += batches[b].count;

    // RAII cleanup of all per-world GPU resources
    struct CompPipe { VkDescriptorSetLayout dsl = 0; VkPipelineLayout pl = 0; VkPipeline p = 0; VkDescriptorSet ds = 0; };
    struct Res {
        pvs_vk::Context &vk;
        explicit Res(pvs_vk::Context &v) : vk(v) {}
        VkCommandPool pools[2]{}; VkCommandBuffer cbs[2]{}; VkFence fences[2]{};
        Context::Buf bVerts, bIndices, bClusters, bGroupOcc, bGroupVis, bObjs, bSamplesAll, bVisBits, bTestBits;
        Context::Buf bSamples, bIndOcc, bIndVis, bDisp, bDstOcc, bDstVis, bWork1, bWorkV, bFarCand, bSurvObjs, bOvf, bOvfRead, bVisRead, bTestRead;
        Context::Img imgDepth, imgHiz4, imgHiz16;
        VkSampler samp = 0;
        VkRenderPass rp1a = 0, rp1b = 0, rp2 = 0;
        VkFramebuffer fb1a = 0, fb1b = 0, fb2 = 0;
        VkDescriptorPool dpool = 0;
        std::vector<CompPipe> cpipes;
        VkDescriptorSetLayout gDsl = 0; VkPipelineLayout gPl = 0;
        VkPipeline gpOccBack = 0, gpVis = 0;
        ~Res() {
            vk.vkQueueWaitIdle(vk.queue);
            if (gpOccBack) vk.vkDestroyPipeline(vk.dev, gpOccBack, nullptr);
            if (gpVis) vk.vkDestroyPipeline(vk.dev, gpVis, nullptr);
            if (gPl) vk.vkDestroyPipelineLayout(vk.dev, gPl, nullptr);
            if (gDsl) vk.vkDestroyDescriptorSetLayout(vk.dev, gDsl, nullptr);
            for (auto &c : cpipes) {
                if (c.p) vk.vkDestroyPipeline(vk.dev, c.p, nullptr);
                if (c.pl) vk.vkDestroyPipelineLayout(vk.dev, c.pl, nullptr);
                if (c.dsl) vk.vkDestroyDescriptorSetLayout(vk.dev, c.dsl, nullptr);
            }
            if (dpool) vk.vkDestroyDescriptorPool(vk.dev, dpool, nullptr);
            if (fb1a) vk.vkDestroyFramebuffer(vk.dev, fb1a, nullptr);
            if (fb1b) vk.vkDestroyFramebuffer(vk.dev, fb1b, nullptr);
            if (fb2) vk.vkDestroyFramebuffer(vk.dev, fb2, nullptr);
            if (rp1a) vk.vkDestroyRenderPass(vk.dev, rp1a, nullptr);
            if (rp1b) vk.vkDestroyRenderPass(vk.dev, rp1b, nullptr);
            if (rp2) vk.vkDestroyRenderPass(vk.dev, rp2, nullptr);
            if (samp) vk.vkDestroySampler(vk.dev, samp, nullptr);
            vk.free_img(imgDepth); vk.free_img(imgHiz4); vk.free_img(imgHiz16);
            vk.free_buf(bVerts); vk.free_buf(bIndices); vk.free_buf(bClusters);
            vk.free_buf(bGroupOcc); vk.free_buf(bGroupVis); vk.free_buf(bObjs);
            vk.free_buf(bSamplesAll); vk.free_buf(bVisBits); vk.free_buf(bTestBits);
            vk.free_buf(bSamples); vk.free_buf(bIndOcc); vk.free_buf(bIndVis); vk.free_buf(bDisp);
            vk.free_buf(bDstOcc); vk.free_buf(bDstVis); vk.free_buf(bWork1); vk.free_buf(bWorkV);
            vk.free_buf(bFarCand); vk.free_buf(bSurvObjs); vk.free_buf(bOvf); vk.free_buf(bOvfRead);
            vk.free_buf(bVisRead); vk.free_buf(bTestRead);
            for (int i = 0; i < 2; i++) {
                if (fences[i]) vk.vkDestroyFence(vk.dev, fences[i], nullptr);
                if (pools[i]) vk.vkDestroyCommandPool(vk.dev, pools[i], nullptr);
            }
        }
    } R{vk};

    for (int i = 0; i < 2; i++) {
        VkCommandPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = vk.qfam;
        if (vk.vkCreateCommandPool(vk.dev, &pci, nullptr, &R.pools[i]) != VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo cai{};
        cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cai.commandPool = R.pools[i]; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
        if (vk.vkAllocateCommandBuffers(vk.dev, &cai, &R.cbs[i]) != VK_SUCCESS) return false;
        VkFenceCreateInfo fci{};
        fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO; fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        if (vk.vkCreateFence(vk.dev, &fci, nullptr, &R.fences[i]) != VK_SUCCESS) return false;
    }

    std::vector<V4> verts4(w.verts.size());
    for (size_t i = 0; i < w.verts.size(); i++) verts4[i] = {w.verts[i].x, w.verts[i].y, w.verts[i].z, 0.f};

    const u32 words_per_view = ((u32)w.objs.size() + 31u) / 32u;
    const size_t bit_bytes = std::max<size_t>(16, (size_t)jobs.size() * words_per_view * 4);
    const u32 W = (u32)pa.res * 6u, H = (u32)pa.res * BATCH;
    const u32 NUM_TILES = BATCH * 6u;
    const bool low_vram = (vk.deviceLocalBytes > 0 && vk.deviceLocalBytes < (1500ull << 20));
    // Fixed generous pool caps so halving BATCH on retry always doubles per-sample headroom.
    const u32 POOL_OCC_CAP = low_vram ? 20000000u : 40000000u;
    const u32 POOL_VIS_CAP = low_vram ? 16000000u : 32000000u;
    const u32 MAX_WORK     = 1048576u;
    const u32 MAX_FAR      = 524288u;
    const u32 MAX_SURV     = 131072u;

    const VkFlags DEV = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    const VkFlags HOST = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (!vk.upload_dev(R.pools[0], verts4.data(), verts4.size() * sizeof(V4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, R.bVerts) ||
        !vk.upload_dev(R.pools[0], w.indices.data(), w.indices.size() * sizeof(u32), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, R.bIndices) ||
        !vk.upload_dev(R.pools[0], w.clusters.data(), w.clusters.size() * sizeof(GpuCluster), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, R.bClusters) ||
        !vk.upload_dev(R.pools[0], group_occ_cids.data(), group_occ_cids.size() * sizeof(u32), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, R.bGroupOcc) ||
        !vk.upload_dev(R.pools[0], group_vis_objs.data(), group_vis_objs.size() * sizeof(u32), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, R.bGroupVis) ||
        !vk.upload_dev(R.pools[0], w.gpu_objs.data(), w.gpu_objs.size() * sizeof(GpuObj), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, R.bObjs) ||
        !vk.upload_dev(R.pools[0], all_samples.data(), all_samples.size() * sizeof(SamplePt), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, R.bSamplesAll) ||
        !vk.upload_dev(R.pools[0], nullptr, bit_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, R.bVisBits) ||
        !vk.upload_dev(R.pools[0], nullptr, bit_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, R.bTestBits) ||
        !vk.upload_dev(R.pools[0], nullptr, 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, R.bOvf) ||
        !vk.make_buf(BATCH * sizeof(SamplePt), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, DEV, R.bSamples) ||
        !vk.make_buf(NUM_TILES * 20, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, DEV, R.bIndOcc) ||
        !vk.make_buf(NUM_TILES * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, DEV, R.bIndVis) ||
        !vk.make_buf(80, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, DEV, R.bDisp) ||
        !vk.make_buf((VkDeviceSize)POOL_OCC_CAP * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, DEV, R.bDstOcc) ||
        !vk.make_buf((VkDeviceSize)POOL_VIS_CAP * 8, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, DEV, R.bDstVis) ||
        !vk.make_buf((VkDeviceSize)MAX_WORK * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, DEV, R.bWork1) ||
        !vk.make_buf((VkDeviceSize)MAX_WORK * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, DEV, R.bWorkV) ||
        !vk.make_buf((VkDeviceSize)MAX_FAR * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, DEV, R.bFarCand) ||
        !vk.make_buf((VkDeviceSize)MAX_SURV * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, DEV, R.bSurvObjs) ||
        !vk.make_buf(16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, HOST, R.bOvfRead) ||
        !vk.make_buf(bit_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, HOST, R.bVisRead) ||
        !vk.make_buf(bit_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, HOST, R.bTestRead) ||
        !vk.make_img(W, H, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, R.imgDepth) ||
        !vk.make_img((W + 3) / 4, (H + 3) / 4, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT, R.imgHiz4) ||
        !vk.make_img((W + 15) / 16, (H + 15) / 16, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT, R.imgHiz16))
        return false;

    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_NEAREST; sci.minFilter = VK_FILTER_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vk.vkCreateSampler(vk.dev, &sci, nullptr, &R.samp) != VK_SUCCESS) return false;

    auto make_rp = [&](int32_t loadOp, int32_t storeOp, int32_t initL, int32_t finL) -> VkRenderPass {
        VkAttachmentDescription att{};
        att.format = VK_FORMAT_D32_SFLOAT; att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = loadOp; att.storeOp = storeOp;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = initL; att.finalLayout = finL;
        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.pDepthStencilAttachment = &ref;
        VkRenderPassCreateInfo rpi{}; rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpi.attachmentCount = 1; rpi.pAttachments = &att; rpi.subpassCount = 1; rpi.pSubpasses = &sub;
        VkRenderPass rp = 0;
        vk.vkCreateRenderPass(vk.dev, &rpi, nullptr, &rp);
        return rp;
    };
    R.rp1a = make_rp(VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    R.rp1b = make_rp(VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    R.rp2  = make_rp(VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    auto make_fb = [&](VkRenderPass rp) -> VkFramebuffer {
        VkFramebufferCreateInfo fbi{}; fbi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbi.renderPass = rp; fbi.attachmentCount = 1; fbi.pAttachments = &R.imgDepth.v; fbi.width = W; fbi.height = H; fbi.layers = 1;
        VkFramebuffer fb = 0;
        vk.vkCreateFramebuffer(vk.dev, &fbi, nullptr, &fb);
        return fb;
    };
    R.fb1a = make_fb(R.rp1a); R.fb1b = make_fb(R.rp1b); R.fb2 = make_fb(R.rp2);

    VkDescriptorPoolSize psizes[] = {
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 160},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 16},
    };
    VkDescriptorPoolCreateInfo dpci{}; dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets = 32; dpci.poolSizeCount = 3; dpci.pPoolSizes = psizes;
    if (vk.vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &R.dpool) != VK_SUCCESS) return false;

    auto make_comp = [&](const u32 *spv, size_t spv_bytes, u32 pc_bytes, const std::vector<int32_t> &types) -> CompPipe {
        std::vector<VkDescriptorSetLayoutBinding> binds(types.size());
        for (u32 i = 0; i < types.size(); i++) binds[i] = {i, types[i], 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo dli{}; dli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        dli.bindingCount = (u32)binds.size(); dli.pBindings = binds.data();
        CompPipe cp{};
        vk.vkCreateDescriptorSetLayout(vk.dev, &dli, nullptr, &cp.dsl);
        VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, pc_bytes};
        VkPipelineLayoutCreateInfo pli{}; pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pli.setLayoutCount = 1; pli.pSetLayouts = &cp.dsl;
        if (pc_bytes) { pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pcr; }
        vk.vkCreatePipelineLayout(vk.dev, &pli, nullptr, &cp.pl);
        VkShaderModule sm = vk.make_spv(spv, spv_bytes);
        VkComputePipelineCreateInfo cpi{}; cpi.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cpi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, sm, "main", nullptr};
        cpi.layout = cp.pl;
        vk.vkCreateComputePipelines(vk.dev, 0, 1, &cpi, nullptr, &cp.p);
        vk.vkDestroyShaderModule(vk.dev, sm, nullptr);
        VkDescriptorSetAllocateInfo dsai{}; dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool = R.dpool; dsai.descriptorSetCount = 1; dsai.pSetLayouts = &cp.dsl;
        vk.vkAllocateDescriptorSets(vk.dev, &dsai, &cp.ds);
        R.cpipes.push_back(cp);
        return cp;
    };
    const int32_t SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SI = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, CS = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;

    auto cpReset       = make_comp(kPvsSpv_k_reset_comp, sizeof(kPvsSpv_k_reset_comp), 8, {SB, SB, SB});
    auto cpCullOccNear = make_comp(kPvsSpv_k_cull_occ_near_comp, sizeof(kPvsSpv_k_cull_occ_near_comp), 28, {SB, SB, SB, SB, SB, SB, SB, SB, SB});
    auto cpCullOccFar  = make_comp(kPvsSpv_k_cull_occ_far_comp, sizeof(kPvsSpv_k_cull_occ_far_comp), 12, {SB, SB, SB, SB, SB, SB, SB, CS, SI, SI});
    auto cpPrefixOcc   = make_comp(kPvsSpv_k_prefix_occ_comp, sizeof(kPvsSpv_k_prefix_occ_comp), 16, {SB, SB, SB});
    auto cpCopyOcc     = make_comp(kPvsSpv_k_copy_occ_comp, sizeof(kPvsSpv_k_copy_occ_comp), 8, {SB, SB, SB, SB, SB, SB, SB, CS, SI, SI});
    auto cpHizAll      = make_comp(kPvsSpv_k_hiz_all_comp, sizeof(kPvsSpv_k_hiz_all_comp), 8, {CS, SI, SI, SB});
    auto cpCullVisObj  = make_comp(kPvsSpv_k_cull_vis_obj_comp, sizeof(kPvsSpv_k_cull_vis_obj_comp), 28, {SB, SB, SB, SB, SB, SB, SB, SB, SB, SB, SB, CS, SI, SI});
    auto cpCullVisCl   = make_comp(kPvsSpv_k_cull_vis_cl_comp, sizeof(kPvsSpv_k_cull_vis_cl_comp), 12, {SB, SB, SB, SB, SB, SB, SB, SB, CS, SI, SI});
    auto cpPrefixVis   = make_comp(kPvsSpv_k_prefix_vis_comp, sizeof(kPvsSpv_k_prefix_vis_comp), 12, {SB, SB, SB});
    auto cpCopyVis     = make_comp(kPvsSpv_k_copy_vis_comp, sizeof(kPvsSpv_k_copy_vis_comp), 4, {SB, SB, SB, SB, SB, SB, SB, CS, SI, SI});

    VkDescriptorSetLayoutBinding gbinds[4] = {
        {0, SB, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {1, SB, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {2, SB, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {3, SB, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo gdli{}; gdli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    gdli.bindingCount = 4; gdli.pBindings = gbinds;
    vk.vkCreateDescriptorSetLayout(vk.dev, &gdli, nullptr, &R.gDsl);
    VkPushConstantRange gpcr{VK_SHADER_STAGE_VERTEX_BIT, 0, 8};
    VkPipelineLayoutCreateInfo gpli{}; gpli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    gpli.setLayoutCount = 1; gpli.pSetLayouts = &R.gDsl; gpli.pushConstantRangeCount = 1; gpli.pPushConstantRanges = &gpcr;
    vk.vkCreatePipelineLayout(vk.dev, &gpli, nullptr, &R.gPl);

    VkDescriptorSet gDsOcc = 0, gDsVis = 0;
    {
        VkDescriptorSetLayout ls[2] = {R.gDsl, R.gDsl};
        VkDescriptorSet sets[2]{};
        VkDescriptorSetAllocateInfo dsai{}; dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool = R.dpool; dsai.descriptorSetCount = 2; dsai.pSetLayouts = ls;
        vk.vkAllocateDescriptorSets(vk.dev, &dsai, sets);
        gDsOcc = sets[0]; gDsVis = sets[1];
    }

    auto make_gfx = [&](const u32 *vs, size_t vs_b, const u32 *fs, size_t fs_b, VkFlags cull, int32_t cmp, VkBool32 zwrite, VkRenderPass rp) -> VkPipeline {
        VkShaderModule vsm = vk.make_spv(vs, vs_b), fsm = fs ? vk.make_spv(fs, fs_b) : 0;
        VkPipelineShaderStageCreateInfo st[2]{};
        st[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vsm, "main", nullptr};
        st[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fsm, "main", nullptr};
        VkPipelineVertexInputStateCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        VkPipelineInputAssemblyStateCreateInfo ia{}; ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{}; vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO; vp.viewportCount = 1; vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{}; rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = cull; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo ms{}; ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{}; ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_TRUE; ds.depthWriteEnable = zwrite; ds.depthCompareOp = cmp;
        int32_t dyns[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{}; dy.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO; dy.dynamicStateCount = 2; dy.pDynamicStates = dyns;
        VkGraphicsPipelineCreateInfo gci{}; gci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gci.stageCount = fs ? 2 : 1; gci.pStages = st; gci.pVertexInputState = &vi; gci.pInputAssemblyState = &ia;
        gci.pViewportState = &vp; gci.pRasterizationState = &rs; gci.pMultisampleState = &ms; gci.pDepthStencilState = &ds;
        gci.pDynamicState = &dy; gci.layout = R.gPl; gci.renderPass = rp;
        VkPipeline p = 0;
        vk.vkCreateGraphicsPipelines(vk.dev, 0, 1, &gci, nullptr, &p);
        vk.vkDestroyShaderModule(vk.dev, vsm, nullptr);
        if (fsm) vk.vkDestroyShaderModule(vk.dev, fsm, nullptr);
        return p;
    };
    R.gpOccBack = make_gfx(kPvsSpv_vs_occ_vert, sizeof(kPvsSpv_vs_occ_vert), nullptr, 0, VK_CULL_MODE_BACK_BIT, VK_COMPARE_OP_GREATER, VK_TRUE, R.rp1a);
    R.gpVis     = make_gfx(kPvsSpv_vs_vis_vert, sizeof(kPvsSpv_vs_vis_vert), kPvsSpv_fs_vis_frag, sizeof(kPvsSpv_fs_vis_frag), VK_CULL_MODE_NONE, VK_COMPARE_OP_GREATER_OR_EQUAL, VK_FALSE, R.rp2);

    auto wb = [&](VkDescriptorSet ds, u32 bind, VkBuffer b) {
        VkDescriptorBufferInfo bi{b, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet wd{}; wd.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        wd.dstSet = ds; wd.dstBinding = bind; wd.descriptorCount = 1; wd.descriptorType = SB; wd.pBufferInfo = &bi;
        vk.vkUpdateDescriptorSets(vk.dev, 1, &wd, 0, nullptr);
    };
    auto wi = [&](VkDescriptorSet ds, u32 bind, int32_t t, VkImageView v, int32_t l, VkSampler s = 0) {
        VkDescriptorImageInfo ii{s, v, l};
        VkWriteDescriptorSet wd{}; wd.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        wd.dstSet = ds; wd.dstBinding = bind; wd.descriptorCount = 1; wd.descriptorType = t; wd.pImageInfo = &ii;
        vk.vkUpdateDescriptorSets(vk.dev, 1, &wd, 0, nullptr);
    };

    wb(cpReset.ds, 0, R.bIndOcc.b); wb(cpReset.ds, 1, R.bIndVis.b); wb(cpReset.ds, 2, R.bDisp.b);
    wb(cpCullOccNear.ds, 0, R.bSamples.b); wb(cpCullOccNear.ds, 1, R.bObjs.b); wb(cpCullOccNear.ds, 2, R.bClusters.b); wb(cpCullOccNear.ds, 3, R.bGroupOcc.b);
    wb(cpCullOccNear.ds, 4, R.bIndOcc.b); wb(cpCullOccNear.ds, 5, R.bDisp.b); wb(cpCullOccNear.ds, 6, R.bWork1.b); wb(cpCullOccNear.ds, 7, R.bFarCand.b); wb(cpCullOccNear.ds, 8, R.bOvf.b);
    wb(cpCullOccFar.ds, 0, R.bSamples.b); wb(cpCullOccFar.ds, 1, R.bClusters.b); wb(cpCullOccFar.ds, 2, R.bFarCand.b);
    wb(cpCullOccFar.ds, 3, R.bIndOcc.b); wb(cpCullOccFar.ds, 4, R.bDisp.b); wb(cpCullOccFar.ds, 5, R.bWork1.b); wb(cpCullOccFar.ds, 6, R.bOvf.b);
    wi(cpCullOccFar.ds, 7, CS, R.imgDepth.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, R.samp);
    wi(cpCullOccFar.ds, 8, SI, R.imgHiz4.v, VK_IMAGE_LAYOUT_GENERAL); wi(cpCullOccFar.ds, 9, SI, R.imgHiz16.v, VK_IMAGE_LAYOUT_GENERAL);
    wb(cpPrefixOcc.ds, 0, R.bIndOcc.b); wb(cpPrefixOcc.ds, 1, R.bDisp.b); wb(cpPrefixOcc.ds, 2, R.bOvf.b);
    wb(cpCopyOcc.ds, 0, R.bClusters.b); wb(cpCopyOcc.ds, 1, R.bIndices.b); wb(cpCopyOcc.ds, 2, R.bIndOcc.b); wb(cpCopyOcc.ds, 3, R.bWork1.b); wb(cpCopyOcc.ds, 4, R.bDstOcc.b);
    wi(cpHizAll.ds, 0, CS, R.imgDepth.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, R.samp);
    wi(cpHizAll.ds, 1, SI, R.imgHiz4.v, VK_IMAGE_LAYOUT_GENERAL); wi(cpHizAll.ds, 2, SI, R.imgHiz16.v, VK_IMAGE_LAYOUT_GENERAL);
    wb(cpHizAll.ds, 3, R.bIndOcc.b);
    wb(cpCullVisObj.ds, 0, R.bSamples.b); wb(cpCullVisObj.ds, 1, R.bObjs.b); wb(cpCullVisObj.ds, 2, R.bClusters.b); wb(cpCullVisObj.ds, 3, R.bGroupVis.b);
    wb(cpCullVisObj.ds, 4, R.bVisBits.b); wb(cpCullVisObj.ds, 5, R.bTestBits.b); wb(cpCullVisObj.ds, 6, R.bIndVis.b); wb(cpCullVisObj.ds, 7, R.bDisp.b);
    wb(cpCullVisObj.ds, 8, R.bWorkV.b); wb(cpCullVisObj.ds, 9, R.bSurvObjs.b); wb(cpCullVisObj.ds, 10, R.bOvf.b);
    wi(cpCullVisObj.ds, 11, CS, R.imgDepth.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, R.samp);
    wi(cpCullVisObj.ds, 12, SI, R.imgHiz4.v, VK_IMAGE_LAYOUT_GENERAL); wi(cpCullVisObj.ds, 13, SI, R.imgHiz16.v, VK_IMAGE_LAYOUT_GENERAL);
    wb(cpCullVisCl.ds, 0, R.bSamples.b); wb(cpCullVisCl.ds, 1, R.bObjs.b); wb(cpCullVisCl.ds, 2, R.bClusters.b); wb(cpCullVisCl.ds, 3, R.bSurvObjs.b);
    wb(cpCullVisCl.ds, 4, R.bIndVis.b); wb(cpCullVisCl.ds, 5, R.bDisp.b); wb(cpCullVisCl.ds, 6, R.bWorkV.b); wb(cpCullVisCl.ds, 7, R.bOvf.b);
    wi(cpCullVisCl.ds, 8, CS, R.imgDepth.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, R.samp);
    wi(cpCullVisCl.ds, 9, SI, R.imgHiz4.v, VK_IMAGE_LAYOUT_GENERAL); wi(cpCullVisCl.ds, 10, SI, R.imgHiz16.v, VK_IMAGE_LAYOUT_GENERAL);
    wb(cpPrefixVis.ds, 0, R.bIndVis.b); wb(cpPrefixVis.ds, 1, R.bDisp.b); wb(cpPrefixVis.ds, 2, R.bOvf.b);
    wb(cpCopyVis.ds, 0, R.bClusters.b); wb(cpCopyVis.ds, 1, R.bIndices.b); wb(cpCopyVis.ds, 2, R.bIndVis.b); wb(cpCopyVis.ds, 3, R.bWorkV.b); wb(cpCopyVis.ds, 4, R.bDstVis.b);
    for (const CompPipe *cp : {&cpCopyOcc, &cpCopyVis}) {
        wb(cp->ds, 5, R.bVerts.b); wb(cp->ds, 6, R.bSamples.b);
        wi(cp->ds, 7, CS, R.imgDepth.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, R.samp);
        wi(cp->ds, 8, SI, R.imgHiz4.v, VK_IMAGE_LAYOUT_GENERAL); wi(cp->ds, 9, SI, R.imgHiz16.v, VK_IMAGE_LAYOUT_GENERAL);
    }
    wb(gDsOcc, 0, R.bVerts.b); wb(gDsOcc, 1, R.bSamples.b); wb(gDsOcc, 2, R.bDstOcc.b); wb(gDsOcc, 3, R.bVisBits.b);
    wb(gDsVis, 0, R.bVerts.b); wb(gDsVis, 1, R.bSamples.b); wb(gDsVis, 2, R.bDstVis.b); wb(gDsVis, 3, R.bVisBits.b);

    auto img_bar = [&](VkCommandBuffer c, VkImage im, VkFlags asp, int32_t ol, int32_t nl,
                       VkFlags sS, VkFlags dS, VkFlags sA, VkFlags dA) {
        VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask = sA; b.dstAccessMask = dA; b.oldLayout = ol; b.newLayout = nl;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = im; b.subresourceRange = {asp, 0, 1, 0, 1};
        vk.vkCmdPipelineBarrier(c, sS, dS, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    auto mem_bar = [&](VkCommandBuffer c, VkFlags sS, VkFlags dS, VkFlags sA, VkFlags dA) {
        VkMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER; b.srcAccessMask = sA; b.dstAccessMask = dA;
        vk.vkCmdPipelineBarrier(c, sS, dS, 0, 1, &b, 0, nullptr, 0, nullptr);
    };
    {
        VkCommandBufferBeginInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        vk.vkBeginCommandBuffer(R.cbs[0], &bi);
        img_bar(R.cbs[0], R.imgHiz4.im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);
        img_bar(R.cbs[0], R.imgHiz16.im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);
        vk.vkEndCommandBuffer(R.cbs[0]);
        VkSubmitInfo si{}; si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO; si.commandBufferCount = 1; si.pCommandBuffers = &R.cbs[0];
        vk.vkQueueSubmit(vk.queue, 1, &si, 0);
        vk.vkQueueWaitIdle(vk.queue);
    }

    auto draw_occ_rp = [&](VkCommandBuffer cb, VkRenderPass rp, VkFramebuffer fb, bool do_clear, u32 n_tiles, u32 h_use) {
        VkClearValue cv{}; cv.depthStencil = {0.0f, 0};
        VkRenderPassBeginInfo rbi{}; rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rbi.renderPass = rp; rbi.framebuffer = fb; rbi.renderArea = {{0, 0}, {W, h_use}};
        rbi.clearValueCount = do_clear ? 1u : 0u; rbi.pClearValues = do_clear ? &cv : nullptr;
        vk.vkCmdBeginRenderPass(cb, &rbi, VK_SUBPASS_CONTENTS_INLINE);
        vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, R.gPl, 0, 1, &gDsOcc, 0, nullptr);
        vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, R.gpOccBack);
        vk.vkCmdBindIndexBuffer(cb, R.bDstOcc.b, 0, VK_INDEX_TYPE_UINT32);
        for (u32 t = 0; t < n_tiles; t++) {
            u32 s = t / 6, f = t % 6;
            VkViewport vp{(float)(f * pa.res), (float)(s * pa.res), (float)pa.res, (float)pa.res, 0.f, 1.f};
            VkRect2D sc{{(s32)(f * pa.res), (s32)(s * pa.res)}, {(u32)pa.res, (u32)pa.res}};
            vk.vkCmdSetViewport(cb, 0, 1, &vp);
            vk.vkCmdSetScissor(cb, 0, 1, &sc);
            u32 gpc[2] = {t, words_per_view};
            vk.vkCmdPushConstants(cb, R.gPl, VK_SHADER_STAGE_VERTEX_BIT, 0, 8, gpc);
            vk.vkCmdDrawIndexedIndirect(cb, R.bIndOcc.b, t * 20, 1, 20);
        }
        vk.vkCmdEndRenderPass(cb);
    };

    const u32 hiz_skip_ok = (pa.res % 16 == 0) ? 1u : 0u;
    const size_t CB_BATCHES = 64;
    const float NEAR_DIST = 0.0f, NEAR_ANGLE = 0.10f;
    auto Tgpu = clk::now();
    auto Tprog = Tgpu;
    int slot = 0;
    size_t done_samples = 0;

    for (size_t b0 = batch_first; b0 < batch_end; b0 += CB_BATCHES) {
        vk.vkWaitForFences(vk.dev, 1, &R.fences[slot], VK_TRUE, UINT64_MAX);
        vk.vkResetFences(vk.dev, 1, &R.fences[slot]);
        vk.vkResetCommandPool(vk.dev, R.pools[slot], 0);
        VkCommandBuffer cb = R.cbs[slot];
        VkCommandBufferBeginInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkBeginCommandBuffer(cb, &bi);

        size_t b1 = std::min(batch_end, b0 + CB_BATCHES);
        for (size_t bi_idx = b0; bi_idx < b1; bi_idx++) {
            const BatchSlice &bs = batches[bi_idx];
            u32 s0 = bs.first, n_s = bs.count;
            u32 h_use = n_s * (u32)pa.res;
            u32 n_tiles = n_s * 6;
            done_samples += n_s;

            VkBufferCopy scp{(VkDeviceSize)s0 * sizeof(SamplePt), 0, (VkDeviceSize)n_s * sizeof(SamplePt)};
            vk.vkCmdCopyBuffer(cb, R.bSamplesAll.b, R.bSamples.b, 1, &scp);
            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpReset.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpReset.pl, 0, 1, &cpReset.ds, 0, nullptr);
            u32 pc_rst0[2] = {NUM_TILES, 0u};
            vk.vkCmdPushConstants(cb, cpReset.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, pc_rst0);
            vk.vkCmdDispatch(cb, (NUM_TILES + 127) / 128, 1, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

            // Stage 1a: cull large solid-angle occluders
            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullOccNear.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullOccNear.pl, 0, 1, &cpCullOccNear.ds, 0, nullptr);
            struct { u32 ns, of, oc, mw, mf; float nd, na; } pc_con{n_s, bs.occ_first, bs.occ_count, MAX_WORK, MAX_FAR, NEAR_DIST, NEAR_ANGLE};
            vk.vkCmdPushConstants(cb, cpCullOccNear.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 28, &pc_con);
            if (bs.occ_count) vk.vkCmdDispatch(cb, (bs.occ_count + 63) / 64, n_s, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpPrefixOcc.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpPrefixOcc.pl, 0, 1, &cpPrefixOcc.ds, 0, nullptr);
            u32 pc_po[4] = {NUM_TILES, POOL_OCC_CAP, MAX_FAR, MAX_WORK};
            vk.vkCmdPushConstants(cb, cpPrefixOcc.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 16, pc_po);
            vk.vkCmdDispatch(cb, 1, 1, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCopyOcc.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCopyOcc.pl, 0, 1, &cpCopyOcc.ds, 0, nullptr);
            u32 pc_co[2] = {(u32)pa.res, 0u}; // (no depth to test against yet)
            vk.vkCmdPushConstants(cb, cpCopyOcc.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, pc_co);
            vk.vkCmdDispatchIndirect(cb, R.bDisp.b, 0);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_INDEX_READ_BIT);

            draw_occ_rp(cb, R.rp1a, R.fb1a, true, n_tiles, h_use);
            mem_bar(cb, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

            u32 pc_hiz1[2] = {(u32)pa.res, 0u};
            u32 pc_hiz2[2] = {(u32)pa.res, hiz_skip_ok};
            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpHizAll.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpHizAll.pl, 0, 1, &cpHizAll.ds, 0, nullptr);
            vk.vkCmdPushConstants(cb, cpHizAll.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, pc_hiz1);
            vk.vkCmdDispatch(cb, (W + 15) / 16, (h_use + 15) / 16, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

            // Stage 1b: Hi-Z cull remaining far occluders and draw survivors
            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpReset.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpReset.pl, 0, 1, &cpReset.ds, 0, nullptr);
            u32 pc_rst1[2] = {NUM_TILES, 1u};
            vk.vkCmdPushConstants(cb, cpReset.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, pc_rst1);
            vk.vkCmdDispatch(cb, (NUM_TILES + 127) / 128, 1, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullOccFar.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullOccFar.pl, 0, 1, &cpCullOccFar.ds, 0, nullptr);
            u32 pc_cof[3] = {(u32)pa.res, MAX_WORK, MAX_FAR};
            vk.vkCmdPushConstants(cb, cpCullOccFar.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 12, pc_cof);
            vk.vkCmdDispatchIndirect(cb, R.bDisp.b, 48);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpPrefixOcc.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpPrefixOcc.pl, 0, 1, &cpPrefixOcc.ds, 0, nullptr);
            vk.vkCmdPushConstants(cb, cpPrefixOcc.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 16, pc_po);
            vk.vkCmdDispatch(cb, 1, 1, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCopyOcc.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCopyOcc.pl, 0, 1, &cpCopyOcc.ds, 0, nullptr);
            pc_co[1] = 1u;
            vk.vkCmdPushConstants(cb, cpCopyOcc.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, pc_co);
            vk.vkCmdDispatchIndirect(cb, R.bDisp.b, 0);
            img_bar(cb, R.imgDepth.im, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_INDEX_READ_BIT);

            draw_occ_rp(cb, R.rp1b, R.fb1b, false, n_tiles, h_use);
            mem_bar(cb, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpHizAll.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpHizAll.pl, 0, 1, &cpHizAll.ds, 0, nullptr);
            vk.vkCmdPushConstants(cb, cpHizAll.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, pc_hiz2);
            vk.vkCmdDispatch(cb, (W + 15) / 16, (h_use + 15) / 16, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

            // Pass 2: object Hi-Z cull + indirect surviving multi-cluster cull + depth-tested visibility write
            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullVisObj.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullVisObj.pl, 0, 1, &cpCullVisObj.ds, 0, nullptr);
            u32 pc_vo[7] = {n_s, bs.vis_first, bs.vis_count, (u32)pa.res, words_per_view, MAX_WORK, MAX_SURV};
            vk.vkCmdPushConstants(cb, cpCullVisObj.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 28, pc_vo);
            if (bs.vis_count) vk.vkCmdDispatch(cb, (bs.vis_count + 63) / 64, n_s, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullVisCl.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCullVisCl.pl, 0, 1, &cpCullVisCl.ds, 0, nullptr);
            u32 pc_vc[3] = {(u32)pa.res, MAX_WORK, MAX_SURV};
            vk.vkCmdPushConstants(cb, cpCullVisCl.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 12, pc_vc);
            vk.vkCmdDispatchIndirect(cb, R.bDisp.b, 64);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpPrefixVis.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpPrefixVis.pl, 0, 1, &cpPrefixVis.ds, 0, nullptr);
            u32 pc_pv[3] = {NUM_TILES, POOL_VIS_CAP, MAX_WORK};
            vk.vkCmdPushConstants(cb, cpPrefixVis.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 12, pc_pv);
            vk.vkCmdDispatch(cb, 1, 1, 1);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT);

            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCopyVis.p);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, cpCopyVis.pl, 0, 1, &cpCopyVis.ds, 0, nullptr);
            vk.vkCmdPushConstants(cb, cpCopyVis.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 4, pc_co);
            vk.vkCmdDispatchIndirect(cb, R.bDisp.b, 32);

            img_bar(cb, R.imgDepth.im, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
            mem_bar(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

            VkRenderPassBeginInfo rbi{}; rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            rbi.renderPass = R.rp2; rbi.framebuffer = R.fb2; rbi.renderArea = {{0, 0}, {W, h_use}};
            vk.vkCmdBeginRenderPass(cb, &rbi, VK_SUBPASS_CONTENTS_INLINE);
            vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, R.gPl, 0, 1, &gDsVis, 0, nullptr);
            vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, R.gpVis);
            for (u32 t = 0; t < n_tiles; t++) {
                u32 s = t / 6, f = t % 6;
                VkViewport vp{(float)(f * pa.res), (float)(s * pa.res), (float)pa.res, (float)pa.res, 0.f, 1.f};
                VkRect2D sc{{(s32)(f * pa.res), (s32)(s * pa.res)}, {(u32)pa.res, (u32)pa.res}};
                vk.vkCmdSetViewport(cb, 0, 1, &vp);
                vk.vkCmdSetScissor(cb, 0, 1, &sc);
                u32 gpc[2] = {t, words_per_view};
                vk.vkCmdPushConstants(cb, R.gPl, VK_SHADER_STAGE_VERTEX_BIT, 0, 8, gpc);
                vk.vkCmdDrawIndirect(cb, R.bIndVis.b, t * 16, 1, 16);
            }
            vk.vkCmdEndRenderPass(cb);

            mem_bar(cb, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        }
        vk.vkEndCommandBuffer(cb);
        VkSubmitInfo si{}; si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO; si.commandBufferCount = 1; si.pCommandBuffers = &cb;
        if (vk.vkQueueSubmit(vk.queue, 1, &si, R.fences[slot]) != VK_SUCCESS) return false;
        slot ^= 1;

        auto now = clk::now();
        if (std::chrono::duration<double>(now - Tprog).count() >= 5.0 || b1 == batch_end) {
            Tprog = now;
            double sec = std::chrono::duration<double>(now - Tgpu).count();
            std::printf("osk-pvs: %zu/%zu samples (%.0f%%, %.1fs)\n",
                        done_samples, part_samples, 100.0 * done_samples / part_samples, sec);
            std::fflush(stdout);
        }
    }
    vk.vkWaitForFences(vk.dev, 2, R.fences, VK_TRUE, UINT64_MAX);

    {
        vk.vkResetCommandPool(vk.dev, R.pools[0], 0);
        VkCommandBufferBeginInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        vk.vkBeginCommandBuffer(R.cbs[0], &bi);
        VkBufferCopy cp{0, 0, bit_bytes};
        vk.vkCmdCopyBuffer(R.cbs[0], R.bVisBits.b, R.bVisRead.b, 1, &cp);
        vk.vkCmdCopyBuffer(R.cbs[0], R.bTestBits.b, R.bTestRead.b, 1, &cp);
        VkBufferCopy ocp{0, 0, 16};
        vk.vkCmdCopyBuffer(R.cbs[0], R.bOvf.b, R.bOvfRead.b, 1, &ocp);
        vk.vkEndCommandBuffer(R.cbs[0]);
        VkSubmitInfo si{}; si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO; si.commandBufferCount = 1; si.pCommandBuffers = &R.cbs[0];
        vk.vkQueueSubmit(vk.queue, 1, &si, 0);
        vk.vkQueueWaitIdle(vk.queue);
    }

    const u32 *ovfp = (const u32 *)R.bOvfRead.mapped;
    const u32 ovf = ovfp[0] | ovfp[1] | ovfp[2] | ovfp[3];
    if (ovf != 0) {
        std::fprintf(stderr, "osk-pvs: GPU scratch pool overflow (occ_w=%u occ_p=%u vis_w=%u vis_p=%u) at batch=%u; retrying...\n",
                     ovfp[0], ovfp[1], ovfp[2], ovfp[3], BATCH);
        return false;
    }

    const u32 *vis_p = (const u32 *)R.bVisRead.mapped;
    const u32 *tst_p = (const u32 *)R.bTestRead.mapped;
    std::lock_guard<std::mutex> lock(share.mutex);
    share.vis.resize(jobs.size() * words_per_view);
    share.tested.resize(jobs.size() * words_per_view);
    for (size_t i = 0; i < share.vis.size(); i++) share.vis[i] |= vis_p[i], share.tested[i] |= tst_p[i];
    return true;
}

// What the parts of a world saw together, as the view cells' bits
void take_bits(const World &w, std::vector<ViewJob> &jobs, const Share &share) {
    const u32 words_per_view = ((u32)w.objs.size() + 31u) / 32u;
    if (share.vis.empty()) return;
    const u32 *vis_p = share.vis.data(), *tst_p = share.tested.data();
    for (size_t ji = 0; ji < jobs.size(); ji++) {
        ViewJob &j = jobs[ji];
        j.bits.assign((w.bits + 7) / 8, 0xFF);
        if (!j.covered) continue;
        const u32 *vp = vis_p + ji * words_per_view;
        const u32 *tp = tst_p + ji * words_per_view;
        for (u32 oi = 0; oi < w.objs.size(); oi++) {
            const Obj &o = w.objs[oi];
            if (o.bit < 0) continue;
            bool t = (tp[oi >> 5] >> (oi & 31)) & 1u;
            bool v = (vp[oi >> 5] >> (oi & 31)) & 1u;
            if (t) j.tested++;
            if (t && !v) {
                j.hidden++;
                j.bits[o.bit >> 3] &= (u8)~(1u << (o.bit & 7));
            }
        }
    }
}

// A world on its way through the passes: prepare, solve_vulkan for each part (or solve_cpu), finish
struct Baking {
    std::vector<ViewJob> jobs;
    std::map<std::pair<int, int>, std::vector<u32>> occ_by_cell, vis_by_cell;
    std::vector<u32> lod_objs;
    size_t samples = 0;
    Share share;
};

void prepare(const World &w, const Params &pa, Baking &bk) {
    NavGrid ng(w.nav);
    std::map<ViewKey, u64> want;
    const float sx = pa.view_xy / 4, sz = pa.view_z / 4;
    {
        std::set<std::tuple<int, int, int>> sub;
        for (const V3 &p : w.nav) {
            const int x0 = fdiv(p.x - 256.f, sx), x1 = fdiv(p.x + 256.f, sx);
            const int y0 = fdiv(p.y - 256.f, sx), y1 = fdiv(p.y + 256.f, sx);
            const int z0 = fdiv(p.z + 10.f, sz), z1 = fdiv(p.z + 380.f, sz);
            for (int z = z0; z <= z1; z++)
                for (int y = y0; y <= y1; y++)
                    for (int x = x0; x <= x1; x++) sub.insert({x, y, z});
        }
        for (const auto &t : sub) {
            auto [x, y, z] = t;
            ViewKey k{(s16)fdiv((float)z, 4.f), (s16)fdiv((float)y, 4.f), (s16)fdiv((float)x, 4.f)};
            want[k] |= 1ull << ((x - k.x * 4) + 4 * (y - k.y * 4) + 16 * (z - k.z * 4));
        }
    }
    std::vector<ViewJob> &jobs = bk.jobs;
    for (const auto &kv : want) {
        ViewJob j;
        j.k = kv.first;
        j.want = kv.second;
        if (pa.only && !(j.k.x == fdiv(pa.ox, pa.view_xy) && j.k.y == fdiv(pa.oy, pa.view_xy) && j.k.z == fdiv(pa.oz, pa.view_z)))
            continue;
        jobs.push_back(std::move(j));
    }
    std::printf("osk-pvs: %zu view cells to try\n", jobs.size());
    std::fflush(stdout);

    const unsigned nt = pa.threads ? pa.threads : oska::default_threads();
    {
        std::atomic<size_t> next{0};
        std::vector<std::thread> th;
        for (unsigned t = 0; t < nt; t++) {
            th.emplace_back([&] {
                static const float off[5][3] = {{0, 0, 0}, {.45f, .45f, .45f}, {-.45f, -.45f, .45f}, {.45f, -.45f, -.45f}, {-.45f, .45f, -.45f}};
                for (size_t ji; (ji = next++) < jobs.size();) {
                    ViewJob &j = jobs[ji];
                    const V3 vc{(j.k.x + 0.5f) * pa.view_xy, (j.k.y + 0.5f) * pa.view_xy, (j.k.z + 0.5f) * pa.view_z};
                    for (int v = 0; v < 64; v++) {
                        if (!(j.want >> v & 1)) continue;
                        const V3 c{(j.k.x * 4 + (v & 3) + 0.5f) * sx, (j.k.y * 4 + (v >> 2 & 3) + 0.5f) * sx, (j.k.z * 4 + (v >> 4) + 0.5f) * sz};
                        bool centre_ok = false;
                        for (int s = 0; s < pa.samples; s++) {
                            const float *o5 = off[s ? 1 + (s - 1 + v + (v >> 2)) % 4 : 0];
                            const V3 e{c.x + o5[0] * sx, c.y + o5[1] * sx, c.z + o5[2] * sz};
                            bool ok = false;
                            ng.near(e, 1, [&](const V3 &p) {
                                for (float h : {60.f, 120.f}) {
                                    V3 q{p.x, p.y, p.z + h};
                                    V3 d = q - e;
                                    if (d.x * d.x + d.y * d.y > 320.f * 320.f || std::fabs(d.z) > 420.f) continue;
                                    if (point_visible_bvh(w, e, q, pa.res)) { ok = true; return false; }
                                }
                                return true;
                            });
                            if (s == 0) centre_ok = ok;
                            if (!ok) {
                                if (s == 0) break;
                                continue;
                            }
                            j.valid_samples.push_back({e.x, e.y, e.z, (u32)ji});
                        }
                        if (centre_ok) j.covered |= 1ull << v;
                    }
                    // Corner-first ordering discovers >95% of visible objects in the first few samples.
                    std::sort(j.valid_samples.begin(), j.valid_samples.end(), [&](const SamplePt &a, const SamplePt &b) {
                        V3 da{a.x - vc.x, a.y - vc.y, a.z - vc.z}, db{b.x - vc.x, b.y - vc.y, b.z - vc.z};
                        return dot(da, da) > dot(db, db);
                    });
                    j.samples = (u32)j.valid_samples.size();
                }
            });
        }
        for (auto &t : th) t.join();
    }

    for (const ViewJob &j : jobs) bk.samples += j.valid_samples.size();
    for (u32 cid : w.occ_cluster_ids) {
        const Obj &o = w.objs[w.clusters[cid].obj_idx];
        bk.occ_by_cell[{o.cx, o.cy}].push_back(cid);
    }
    for (u32 oi = 0; oi < w.objs.size(); oi++) {
        const Obj &o = w.objs[oi];
        if (o.bit < 0) continue;
        if (o.lod) bk.lod_objs.push_back(oi);
        else bk.vis_by_cell[{o.cx, o.cy}].push_back(oi);
    }

}

// All of a world by one thread
void solve(const World &w, const Params &pa, pvs_vk::Context *vk, Baking &bk) {
    bool gpu_ok = false;
    if (vk && !pa.force_cpu) {
        for (u32 b = pa.gpu_batch; b >= 1 && !gpu_ok; b = (b > 1 ? b / 2 : 0)) {
            bk.share.vis.clear();
            bk.share.tested.clear();
            gpu_ok = solve_vulkan(*vk, w, pa, bk.jobs, bk.occ_by_cell, bk.vis_by_cell, bk.lod_objs, b, 0, 1, bk.share);
        }
        if (!gpu_ok) std::fprintf(stderr, "osk-pvs: Vulkan GPU pass failed; falling back to CPU\n");
    }
    if (gpu_ok) take_bits(w, bk.jobs, bk.share);
    else solve_cpu(w, pa, bk.jobs, bk.occ_by_cell, bk.vis_by_cell, bk.lod_objs, pa.threads ? pa.threads : oska::default_threads());
}

bool finish(World &w, const Params &pa, std::vector<ViewJob> &jobs, std::vector<u8> &payload) {
    std::vector<u8> ever((w.bits + 7) / 8, 0);
    for (const ViewJob &j : jobs)
        if (j.covered)
            for (size_t k = 0; k < ever.size(); k++) ever[k] |= (u8)~j.bits[k];
    std::vector<u16> remap(w.bits, 0xFFFF);
    u32 vars = 0;
    for (u32 b = 0; b < w.bits; b++)
        if (ever[b >> 3] >> (b & 7) & 1) remap[b] = (u16)vars++;
    for (ViewJob &j : jobs) {
        if (!j.covered) continue;
        std::vector<u8> p((vars + 7) / 8, 0);
        for (u32 b = 0; b < w.bits; b++)
            if (remap[b] != 0xFFFF && (j.bits[b >> 3] >> (b & 7) & 1)) p[remap[b] >> 3] |= (u8)(1u << (remap[b] & 7));
        j.bits = std::move(p);
    }
    std::map<std::vector<u8>, u32> sets;
    std::vector<const std::vector<u8> *> order;
    std::vector<OskPvsView> views;
    u64 samples = 0, tested = 0, hidden = 0;
    for (const ViewJob &j : jobs) {
        if (!j.covered) continue;
        samples += j.samples;
        tested += j.tested;
        hidden += j.hidden;
        auto it = sets.find(j.bits);
        if (it == sets.end()) {
            it = sets.emplace(j.bits, (u32)sets.size()).first;
            order.push_back(&it->first);
        }
        OskPvsView v{};
        v.x = j.k.x; v.y = j.k.y; v.z = j.k.z;
        v.set = it->second;
        v.covered = j.covered;
        views.push_back(v);
    }
    auto al = [](u32 v) { return (v + 15u) & ~15u; };
    OskPvsHeader h{};
    h.magic = OSK_PVS_MAGIC; h.version = OSK_PVS_VERSION; h.header_size = sizeof h;
    h.world_form_id = w.id;
    h.view_xy = pa.view_xy; h.view_z = pa.view_z;
    std::sort(w.cells.begin(), w.cells.end(), [](const OskPvsCell &a, const OskPvsCell &b) {
        return a.grid_y != b.grid_y ? a.grid_y < b.grid_y : a.grid_x < b.grid_x;
    });
    h.cell_count = (u32)w.cells.size(); h.cell_offset = al(sizeof h);
    h.view_count = (u32)views.size(); h.view_offset = al(h.cell_offset + h.cell_count * (u32)sizeof(OskPvsCell));
    h.set_count = (u32)order.size(); h.remap_offset = al(h.view_offset + h.view_count * (u32)sizeof(OskPvsView));
    h.bit_count = w.bits; h.var_count = vars; h.set_bytes = (vars + 7) / 8;
    h.set_offset = al(h.remap_offset + h.bit_count * 2);
    h.lod_first_bit = w.lod_first; h.lod_count = w.hdr->lod_count; h.lod_hash = osk_pvs_lod_hash(w.lods, w.hdr->lod_count);
    payload.assign(al(h.set_offset + h.set_count * h.set_bytes), 0);
    std::memcpy(payload.data(), &h, sizeof h);
    std::memcpy(payload.data() + h.cell_offset, w.cells.data(), w.cells.size() * sizeof(OskPvsCell));
    if (!views.empty()) std::memcpy(payload.data() + h.view_offset, views.data(), views.size() * sizeof(OskPvsView));
    std::memcpy(payload.data() + h.remap_offset, remap.data(), remap.size() * 2);
    for (u32 i = 0; i < h.set_count; i++) std::memcpy(payload.data() + h.set_offset + (size_t)i * h.set_bytes, order[i]->data(), h.set_bytes);
    std::printf("osk-pvs: world %08x: %u view cells (%llu sample points), %u sets of %u bytes, %zu KB; of the objects tested "
                "in a view cell %.1f%% hidden\n",
                w.id, h.view_count, (unsigned long long)samples, h.set_count, h.set_bytes, payload.size() >> 10,
                tested ? 100.0 * hidden / tested : 0.0);
    return !views.empty();
}

/* One pak from separately baked ones. A world in more than one input is an error (which one is current is unknown). */
int merge_tables(const std::vector<std::string> &in, const std::string &out) {
    PakWriter pw;
    const std::string tmp = out + ".tmp";
    if (!pw.open(tmp, 1)) { std::fprintf(stderr, "error: cannot write %s\n", tmp.c_str()); return 1; }
    std::vector<u32> seen;
    for (const std::string &p : in) {
        oska::PakReader r;
        std::string err;
        if (!r.open(p, &err)) { std::fprintf(stderr, "error: %s: %s\n", p.c_str(), err.c_str()); return 1; }
        u32 n = 0;
        for (const OskPakEntry &e : r.entries()) {
            std::vector<u8> b;
            if (e.type != OSK_ASSET_PVS) continue;
            if (!r.read(e.key, b, &err) || b.size() < sizeof(OskPvsHeader)) { std::fprintf(stderr, "error: %s: %s\n", p.c_str(), err.c_str()); return 1; }
            OskPvsHeader h;
            std::memcpy(&h, b.data(), sizeof h);
            if (h.magic != OSK_PVS_MAGIC || h.version != OSK_PVS_VERSION || e.key != osk_synth_key(OSK_ASSET_PVS, h.world_form_id, 0, 0)) {
                std::fprintf(stderr, "error: %s: not a visibility table of this version\n", p.c_str());
                return 1;
            }
            if (std::find(seen.begin(), seen.end(), h.world_form_id) != seen.end()) {
                std::fprintf(stderr, "error: world %08x is in more than one input\n", h.world_form_id);
                return 1;
            }
            seen.push_back(h.world_form_id);
            char nm[32];
            std::snprintf(nm, sizeof nm, "pvs/%08x", h.world_form_id);
            if (!pw.add(e.key, OSK_ASSET_PVS, b.data(), b.size(), nm)) return 1;
            std::printf("osk-pvs: world %08x: %u places, %zu KB\n", h.world_form_id, h.view_count, b.size() >> 10);
            n++;
        }
        if (!n) { std::fprintf(stderr, "error: %s: no visibility table\n", p.c_str()); return 1; }
    }
    if (!pw.finish() || std::rename(tmp.c_str(), out.c_str()) != 0) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    std::printf("osk-pvs: %zu worlds -> %s\n", seen.size(), out.c_str());
    return 0;
}

bool open_data(Data &d, const std::string &dir) {
    for (const char *n : {"worlds.osk", "world_tamriel.osk"}) {
        auto p = std::make_unique<oska::PakReader>();
        if (p->open(dir + n)) d.worlds.push_back(std::move(p));
    }
    for (const char *n : {"meshes.osk", "meshes_lodblk.osk"}) {
        auto p = std::make_unique<oska::PakReader>();
        if (p->open(dir + n)) d.meshes.push_back(std::move(p));
    }
    d.has_nav = d.nav.open(dir + "navmesh.osk");
    d.has_hide = d.hide.open(dir + "landhide.osk");
    if (d.worlds.empty() || d.meshes.empty() || !d.has_nav) {
        std::fprintf(stderr, "error: %s: worlds / meshes / navmesh paks missing\n", dir.c_str());
        return false;
    }
    return true;
}

bool write_part(const std::string &out, u32 id, const std::vector<u8> &payload) {
    PakWriter pw;
    const std::string tmp = out + ".tmp";
    char nm[32];
    std::snprintf(nm, sizeof nm, "pvs/%08x", id);
    if (!pw.open(tmp, 1) || !pw.add(osk_synth_key(OSK_ASSET_PVS, id, 0, 0), OSK_ASSET_PVS, payload.data(), payload.size(), nm) ||
        !pw.finish() || std::rename(tmp.c_str(), out.c_str()) != 0) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return false;
    }
    std::printf("osk-pvs: world %08x -> %s\n", id, out.c_str());
    std::fflush(stdout);
    return true;
}

// Without a graphics card every core is busy here for an hour or more: the other converters go first then.
static void step_back() {
#if defined(_WIN32)
    SetPriorityClass(GetCurrentProcess(), IDLE_PRIORITY_CLASS);
#else
    setpriority(PRIO_PROCESS, 0, 15);
#endif
}

// The passes of a batch wait for one another inside the GPU (cull, draw, reduce, cull ...), so one queue alone leaves it idle for
// about half the time; several fill the gaps. Each has buffers of its own, about 700 MB. They take the worlds in parts, so all
// of them have work to the end.
int bake_parts(const std::string &dir, const std::vector<u32> &ids, const Params &pa, const std::string &parts,
               const std::string &read_mark, const std::string &out) {
    std::vector<std::string> files;
    std::vector<size_t> todo;
    for (size_t i = 0; i < ids.size(); i++) {
        char nm[32];
        std::snprintf(nm, sizeof nm, "/%X.osk", ids[i]);
        files.push_back(parts + nm);
        oska::PakReader have;
        if (!have.open(files[i])) todo.push_back(i);
    }
    std::vector<std::unique_ptr<World>> worlds(todo.size());
    std::atomic<bool> ok{true};
    oska::parallel_for(todo.size(), pa.threads, [&](size_t i) {
        Data d;
        auto w = std::make_unique<World>();
        if (!open_data(d, dir)) ok = false;
        else if (!load_world(d, ids[todo[i]], *w)) std::fprintf(stderr, "error: world %08x: no data or no navmesh\n", ids[todo[i]]);
        else worlds[i] = std::move(w);
    });
    if (!ok) return 1;
    if (!read_mark.empty())
        if (std::FILE *f = std::fopen(read_mark.c_str(), "wb")) std::fclose(f);

    std::vector<std::unique_ptr<pvs_vk::Context>> gpus;
    if (!pa.force_cpu && !todo.empty()) {
        for (size_t most = 1; gpus.size() < most;) {
            auto vk = std::make_unique<pvs_vk::Context>();
            if (!vk->init()) break;
            if (gpus.empty()) {
                most = vk->deviceLocalBytes >= (7000ull << 20) ? 4 : vk->deviceLocalBytes >= (5000ull << 20) ? 3 : vk->deviceLocalBytes >= (3500ull << 20) ? 2 : 1;
                most = std::min(most, todo.size());
            }
            gpus.push_back(std::move(vk));
        }
    }
    if (gpus.empty()) std::printf("osk-pvs: no Vulkan GPU used, using fast CPU backend\n");
    else std::printf("osk-pvs: using Vulkan GPU (%s), %zu worlds at a time\n", gpus[0]->gpuName.c_str(), gpus.size());
    std::fflush(stdout);
    if (gpus.empty()) {
        step_back();
        gpus.emplace_back(nullptr);
    }
    struct Step { size_t world; u32 part, parts; };
    std::vector<std::unique_ptr<Baking>> bakings(todo.size());
    std::vector<u32> left(todo.size(), 0);
    std::vector<char> gpu_failed(todo.size(), 0);
    std::deque<Step> steps;
    std::mutex m;
    std::condition_variable more;
    size_t next = 0, preparing = 0;
    const auto done = [&](size_t i, pvs_vk::Context *vk) {
        std::vector<u8> payload;
        if (gpu_failed[i]) solve(*worlds[i], pa, vk, *bakings[i]);  // (smaller batches, then the processor)
        else take_bits(*worlds[i], bakings[i]->jobs, bakings[i]->share);
        if (!finish(*worlds[i], pa, bakings[i]->jobs, payload)) std::fprintf(stderr, "error: world %08x: no view cells\n", ids[todo[i]]);
        else if (!write_part(files[todo[i]], ids[todo[i]], payload)) ok = false;
        bakings[i].reset();
        worlds[i].reset();
    };
    const auto run = [&](pvs_vk::Context *vk) {
        std::unique_lock<std::mutex> lock(m);
        for (;;) {
            if (next < todo.size()) {
                const size_t i = next++;
                if (!worlds[i]) continue;
                preparing++;
                lock.unlock();
                auto bk = std::make_unique<Baking>();
                prepare(*worlds[i], pa, *bk);
                lock.lock();
                bakings[i] = std::move(bk);
                left[i] = vk ? (u32)std::max<size_t>(1, bakings[i]->samples / 100000) : 1;
                for (u32 k = 0; k < left[i]; k++) steps.push_back({i, k, left[i]});
                gpu_failed[i] = !vk;
                preparing--;
                more.notify_all();
            } else if (!steps.empty()) {
                const Step st = steps.front();
                const size_t i = st.world;
                steps.pop_front();
                const bool failed = gpu_failed[i];
                lock.unlock();
                Baking &bk = *bakings[i];
                const bool good = !failed && solve_vulkan(*vk, *worlds[i], pa, bk.jobs, bk.occ_by_cell, bk.vis_by_cell, bk.lod_objs,
                                                                 pa.gpu_batch, st.part, st.parts, bk.share);
                lock.lock();
                if (!good) gpu_failed[i] = 1;
                if (--left[i] == 0) {
                    lock.unlock();
                    done(i, vk);
                    lock.lock();
                }
            } else if (preparing) {
                more.wait(lock);
            } else {
                return;
            }
        }
    };
    std::vector<std::thread> th;
    for (size_t k = 1; k < gpus.size(); k++) th.emplace_back(run, gpus[k].get());
    run(gpus[0].get());
    for (auto &t : th) t.join();
    return ok ? merge_tables(files, out) : 1;
}

} // namespace

int main(int argc, char **argv) {
    std::string dir, out, parts, read_mark;
    std::vector<u32> ids;
    std::vector<std::string> merge;
    Params pa;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char * {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value after %s\n", a.c_str()); std::exit(2); }
            return argv[++i];
        };
        if (a == "--data") dir = next();
        else if (a == "--world") ids.push_back((u32)std::strtoul(next(), nullptr, 0));
        else if (a == "--out") out = next();
        else if (a == "--merge") merge.push_back(next());
        else if (a == "--parts") parts = next();
        else if (a == "--read") read_mark = next();
        else if (a == "--view") pa.view_xy = (float)std::atof(next());
        else if (a == "--view-z") pa.view_z = (float)std::atof(next());
        else if (a == "--res") pa.res = std::atoi(next());
        else if (a == "--samples") pa.samples = std::min(5, std::max(1, std::atoi(next())));
        else if (a == "--threads") pa.threads = (unsigned)std::atoi(next());
        else if (a == "--cpu") pa.force_cpu = true;
        else if (a == "--batch") pa.gpu_batch = (u32)std::max(1, std::atoi(next()));
        else if (a == "--only") { pa.only = true; pa.ox = (float)std::atof(next()); pa.oy = (float)std::atof(next()); pa.oz = (float)std::atof(next()); }
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (!merge.empty() && !out.empty() && ids.empty()) return merge_tables(merge, out);
    if (dir.empty() || out.empty() || ids.empty()) {
        std::fprintf(stderr, "usage: osk-pvs --data DIR --world 0x1A26F [--world ...] --out pvs.osk [--view 256] [--view-z 128] "
                             "[--res 320] [--samples 2] [--threads N] [--cpu] [--only X Y Z]\n"
                             "       osk-pvs --merge A.osk [--merge B.osk ...] --out pvs.osk   (one table per world, from separate bakes)\n");
        return 2;
    }
    if (dir.back() != '/') dir += '/';
    if (!parts.empty()) return bake_parts(dir, ids, pa, parts, read_mark, out);
    Data d;
    if (!open_data(d, dir)) return 1;

    pvs_vk::Context vk;
    pvs_vk::Context *vk_ptr = nullptr;
    if (!pa.force_cpu) {
        if (vk.init()) {
            vk_ptr = &vk;
            std::printf("osk-pvs: using Vulkan GPU (%s)\n", vk.gpuName.c_str());
        } else {
            std::printf("osk-pvs: Vulkan GPU unavailable, using fast CPU backend\n");
        }
    } else {
        std::printf("osk-pvs: using fast CPU backend (--cpu)\n");
    }
    std::fflush(stdout);

    PakWriter pw;
    const std::string tmp = out + ".tmp";
    if (!pw.open(tmp, 1)) { std::fprintf(stderr, "error: cannot write %s\n", tmp.c_str()); return 1; }
    u32 n = 0;
    for (u32 id : ids) {
        World w;
        std::vector<u8> payload;
        if (!load_world(d, id, w)) { std::fprintf(stderr, "error: world %08x: no data or no navmesh\n", id); continue; }
        Baking bk;
        prepare(w, pa, bk);
        solve(w, pa, vk_ptr, bk);
        if (!finish(w, pa, bk.jobs, payload)) { std::fprintf(stderr, "error: world %08x: no view cells\n", id); continue; }
        char nm[32];
        std::snprintf(nm, sizeof nm, "pvs/%08x", id);
        if (pw.add(osk_synth_key(OSK_ASSET_PVS, id, 0, 0), OSK_ASSET_PVS, payload.data(), payload.size(), nm)) n++;
        d.mesh_cache.clear();
    }
    if (!n || !pw.finish() || std::rename(tmp.c_str(), out.c_str()) != 0) {
        std::fprintf(stderr, "error: nothing written\n");
        return 1;
    }
    std::printf("osk-pvs: %u worlds -> %s\n", n, out.c_str());
    return 0;
}
