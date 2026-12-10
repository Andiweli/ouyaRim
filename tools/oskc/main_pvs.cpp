// osk-pvs: T-PVS precomputed visibility (osk/pvs.h) of one or more exterior worldspaces.
//
//   osk-pvs --data DIR --world 0x1A26F [--world ...] --out pvs.osk [--view 256] [--view-z 128] [--res 320]
//           [--samples 2] [--threads N] [--only X Y Z]
//
// DIR = a converted data set (worlds.osk / world_tamriel.osk, meshes.osk, navmesh.osk, landhide.osk). For every view cell a
// camera can be in, the world is rasterised (six 90 degree faces) from sample points all over the cell: static opaque
// geometry makes the depth, then every ref and distant LOD block is drawn against it. A bit is cleared only when no sample
// point saw a single pixel of the object, and the object was really drawn (unknown = visible).
// What the rasteriser may treat as a wall is what the game surely draws there: opaque, depth-writing submeshes of refs that
// no script can hide or move (no persistent / disabled / enable-parent / door / activator / container / flora refs), inside
// the cells that are loaded for every camera in the sample's place, nearer than their fade range.
#include "pak_read.h"

#include <common/pak_writer.h>
#include <osk/hash.h>
#include <osk/landhide.h>
#include <osk/mesh.h>
#include <osk/navmesh.h>
#include <osk/pak.h>
#include <osk/pvs.h>
#include <osk/world.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

using namespace osk;

namespace {

struct V3 {
    float x, y, z;
};
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); }

struct Tri {
    V3 p[3];
};

// A run of triangles with a bounding sphere: cheap face / hidden tests before the triangles.
struct Cluster {
    u32 first, count;
    V3 c;
    float r;
};
struct TriList {
    std::vector<Tri> t;
    std::vector<Cluster> cl;
    void build() {
        cl.clear();
        for (size_t i = 0; i < t.size(); i += 48) {
            Cluster k{(u32)i, (u32)std::min<size_t>(48, t.size() - i), {0, 0, 0}, 0};
            V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
            for (u32 j = 0; j < k.count; j++)
                for (const V3 &v : t[i + j].p) {
                    mn = {std::min(mn.x, v.x), std::min(mn.y, v.y), std::min(mn.z, v.z)};
                    mx = {std::max(mx.x, v.x), std::max(mx.y, v.y), std::max(mx.z, v.z)};
                }
            k.c = (mn + mx) * 0.5f;
            k.r = len(mx - mn) * 0.5f + 0.01f;
            cl.push_back(k);
        }
    }
};

// One thing the renderer can skip: a ref or a distant LOD block.
struct Obj {
    TriList occ;   // surely drawn opaque, single-sided (front = CCW)
    TriList occ2;  // the same, two-sided
    TriList rest;  // everything else that is drawn (tested two-sided, makes no depth)
    V3 c{0, 0, 0};
    float r = 0;
    int bit = -1;        // -1 = terrain (occluder only)
    int cx = 0, cy = 0;  // owner cell
    bool occluder = false, lod = false, always = false;
    u8 level = 0;
    s16 gx = 0, gy = 0;
    float fade = 1e30f;  // refs: distance the runtime draws it to
};

struct Params {
    float view_xy = 256.f, view_z = 128.f;
    int res = 320;
    int samples = 2; // per sub-voxel (the middle, then corners), at most 5
    unsigned threads = 0;
    bool only = false;
    float ox = 0, oy = 0, oz = 0;
};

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

// Decodes a mesh into an object with a 3x4 world matrix; false = cannot be tested (skinned, missing): never culled.
bool add_mesh(Obj &o, const std::vector<u8> &b, const float *w, bool may_occlude) {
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
    V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
    for (u32 s = 0; s < h->submesh_count; s++) {
        const OskSubmesh &sm = subs[s];
        const OskMaterial *mt = sm.material < h->material_count ? &mats[sm.material] : nullptr;
        if (sm.flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD)) return false; // moves: the rest pose proves nothing
        const bool occ = may_occlude && mat_occluder(mt, &sm);
        const bool two = mt && (mt->flags & OSK_MAT_TWO_SIDED);
        if ((u64)sm.index_first + sm.index_count > h->index_count) return false;
        for (u32 t = 0; t + 2 < sm.index_count; t += 3) {
            Tri tr;
            for (int k = 0; k < 3; k++) {
                u32 vi = sm.vertex_first + idx[sm.index_first + t + k];
                if (vi >= h->vertex_count) return false;
                const s16 *q = (const s16 *)(pl + h->vertex_offset + (size_t)vi * h->vertex_stride);
                float p[3];
                for (int a = 0; a < 3; a++) p[a] = q[a] * h->pos_scale[a] + h->pos_bias[a];
                V3 v{w[0] * p[0] + w[1] * p[1] + w[2] * p[2] + w[3], w[4] * p[0] + w[5] * p[1] + w[6] * p[2] + w[7],
                     w[8] * p[0] + w[9] * p[1] + w[10] * p[2] + w[11]};
                tr.p[k] = v;
                mn = {std::min(mn.x, v.x), std::min(mn.y, v.y), std::min(mn.z, v.z)};
                mx = {std::max(mx.x, v.x), std::max(mx.y, v.y), std::max(mx.z, v.z)};
            }
            (occ ? (two ? o.occ2 : o.occ) : o.rest).t.push_back(tr);
        }
    }
    if (mn.x > mx.x) return false;
    o.c = (mn + mx) * 0.5f;
    o.r = len(mx - mn) * 0.5f;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
struct Raster {
    int N;
    std::vector<float> z, zb; // 6 faces: nearest 1/w of the front faces; of every face (reachability test)
    explicit Raster(int n) : N(n), z((size_t)n * n * 6), zb((size_t)n * n * 6) {}
    V3 eye{0, 0, 0};

    void begin(V3 e) {
        eye = e;
        std::fill(z.begin(), z.end(), 0.f);
        std::fill(zb.begin(), zb.end(), 0.f);
    }
    // face-local coordinates: w = depth along the face axis
    static inline V3 to_face(int f, V3 d) { // returns (x, y, w)
        switch (f) {
        case 0: return {d.y, d.z, d.x};
        case 1: return {-d.y, d.z, -d.x};
        case 2: return {-d.x, d.z, d.y};
        case 3: return {d.x, d.z, -d.y};
        case 4: return {d.x, d.y, d.z};
        default: return {d.x, -d.y, -d.z};
        }
    }
    // bit mask of the faces a sphere can touch
    unsigned faces(V3 c, float r) const {
        V3 d = c - eye;
        unsigned m = 0;
        for (int f = 0; f < 6; f++) {
            V3 q = to_face(f, d);
            const float k = 1.41421357f * r;
            if (q.z > -r && q.z + k >= std::fabs(q.x) && q.z + k >= std::fabs(q.y)) m |= 1u << f;
        }
        return m;
    }
    static int clip(const V3 *in, int n, V3 *out, float a, float b, float c, float d) {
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
    // mode 0: depth write (z and zb), 1: depth write to zb only, 2: test against z, true = some pixel visible
    bool tri(int f, const Tri &t, int mode, u32 *px) {
        V3 a[12], b[12];
        for (int k = 0; k < 3; k++) a[k] = to_face(f, t.p[k] - eye);
        const float NEARW = 4.f;
        // trivial rejects
        if (a[0].z < NEARW && a[1].z < NEARW && a[2].z < NEARW) return false;
        int out[4] = {1, 1, 1, 1};
        bool inside = true;
        for (int k = 0; k < 3; k++) {
            const bool i0 = a[k].x <= a[k].z, i1 = -a[k].x <= a[k].z, i2 = a[k].y <= a[k].z, i3 = -a[k].y <= a[k].z;
            if (i0) out[0] = 0;
            if (i1) out[1] = 0;
            if (i2) out[2] = 0;
            if (i3) out[3] = 0;
            inside &= i0 && i1 && i2 && i3 && a[k].z >= NEARW;
        }
        if (out[0] || out[1] || out[2] || out[3]) return false;
        int n = 3;
        const V3 *pp = a;
        if (!inside) {
            n = clip(a, n, b, 0, 0, 1, -NEARW); if (n < 3) return false;
            n = clip(b, n, a, -1, 0, 1, 0); if (n < 3) return false;
            n = clip(a, n, b, 1, 0, 1, 0); if (n < 3) return false;
            n = clip(b, n, a, 0, -1, 1, 0); if (n < 3) return false;
            n = clip(a, n, b, 0, 1, 1, 0); if (n < 3) return false;
            pp = b;
        }
        float X[12], Y[12], I[12];
        const float hn = N * 0.5f;
        for (int i = 0; i < n; i++) {
            float iw = 1.f / pp[i].z;
            X[i] = (pp[i].x * iw + 1.f) * hn;
            Y[i] = (pp[i].y * iw + 1.f) * hn;
            I[i] = iw;
        }
        float *zf = z.data() + (size_t)f * N * N, *zg = zb.data() + (size_t)f * N * N;
        for (int k = 1; k + 1 < n; k++) {
            float x0 = X[0], y0 = Y[0], i0 = I[0], x1 = X[k], y1 = Y[k], i1 = I[k], x2 = X[k + 1], y2 = Y[k + 1], i2 = I[k + 1];
            float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
            if (std::fabs(area) < 1e-9f) continue;
            if (area < 0) {
                std::swap(x1, x2), std::swap(y1, y2), std::swap(i1, i2);
                area = -area;
            }
            int by0 = std::max(0, (int)std::ceil(std::min({y0, y1, y2}) - 0.5f));
            int by1 = std::min(N - 1, (int)std::floor(std::max({y0, y1, y2}) - 0.5f));
            const float inv = 1.f / area;
            // 1/w plane
            const float dx = ((y1 - y2) * i0 + (y2 - y0) * i1 + (y0 - y1) * i2) * inv; // d(iw)/dx
            const float dy = ((x2 - x1) * i0 + (x0 - x2) * i1 + (x1 - x0) * i2) * inv;
            const float ex[3] = {x0, x1, x2}, ey[3] = {y0, y1, y2};
            for (int py = by0; py <= by1; py++) {
                const float cy = py + 0.5f;
                float lo = -1.f, hi = (float)N + 1.f;
                for (int e = 0; e < 3; e++) { // inside: (xb-xa)*(cy-ya) - (yb-ya)*(cx-xa) >= 0
                    const float xa = ex[e], ya = ey[e], xb = ex[(e + 1) % 3], yb = ey[(e + 1) % 3];
                    const float ddy = yb - ya, k0 = (xb - xa) * (cy - ya);
                    if (ddy > 0) hi = std::min(hi, xa + k0 / ddy);
                    else if (ddy < 0) lo = std::max(lo, xa + k0 / ddy);
                    else if (k0 < 0) hi = -2.f;
                }
                int px0 = std::max(0, (int)std::ceil(lo - 0.5f)), px1 = std::min(N - 1, (int)std::floor(hi - 0.5f));
                if (px0 > px1) continue;
                const float base = i0 + dy * (cy - y0) - dx * x0;
                float *r = zf + (size_t)py * N, *g = zg + (size_t)py * N;
                if (mode == 0) {
                    for (int x = px0; x <= px1; x++) {
                        const float iw = base + dx * (x + 0.5f);
                        r[x] = r[x] > iw ? r[x] : iw;
                        g[x] = g[x] > iw ? g[x] : iw;
                    }
                } else if (mode == 1) {
                    for (int x = px0; x <= px1; x++) {
                        const float iw = base + dx * (x + 0.5f);
                        g[x] = g[x] > iw ? g[x] : iw;
                    }
                } else {
                    *px += (u32)(px1 - px0 + 1);
                    int v = 0;
                    for (int x = px0; x <= px1; x++) v |= (base + dx * (x + 0.5f)) >= r[x] * 0.997f;
                    if (v) return true;
                }
            }
        }
        return false;
    }
    // false = the whole sphere is surely behind the depth (conservative: true when in doubt)
    bool sphere_visible(V3 c, float r) const {
        const V3 d = c - eye;
        if (len(d) <= r * 1.5f + 8.f) return true;
        const unsigned m = faces(c, r);
        for (int f = 0; f < 6; f++) {
            if (!(m >> f & 1)) continue;
            const V3 q = to_face(f, d);
            const float wn = q.z - r, wf = q.z + r;
            if (wn < 8.f) return true; // reaches behind the face plane: no bound on its projection
            const float hn = N * 0.5f, iw = 1.f / wn;
            auto lo = [&](float v) { return v - r < 0 ? (v - r) / wn : (v - r) / wf; };
            auto hi = [&](float v) { return v + r > 0 ? (v + r) / wn : (v + r) / wf; };
            const float fx0 = (lo(q.x) + 1.f) * hn - 1.f, fx1 = (hi(q.x) + 1.f) * hn + 1.f;
            const float fy0 = (lo(q.y) + 1.f) * hn - 1.f, fy1 = (hi(q.y) + 1.f) * hn + 1.f;
            const int x0 = (int)std::max(0.f, fx0), x1 = (int)std::min(N - 1.f, fx1);
            const int y0 = (int)std::max(0.f, fy0), y1 = (int)std::min(N - 1.f, fy1);
            const float *zf = z.data() + (size_t)f * N * N;
            for (int py = y0; py <= y1; py++) {
                int v = 0;
                for (int px = x0; px <= x1; px++) v |= iw >= zf[(size_t)py * N + px];
                if (v) return true;
            }
        }
        return false;
    }
    // is the point in plain sight, with nothing at all (front or back face) in between?
    bool point_visible(V3 p) const {
        V3 d = p - eye;
        for (int f = 0; f < 6; f++) {
            V3 q = to_face(f, d);
            if (q.z < std::fabs(q.x) || q.z < std::fabs(q.y)) continue;
            if (q.z < 8.f) return true;
            const float hn = N * 0.5f;
            int x = std::min(N - 1, std::max(0, (int)((q.x / q.z + 1.f) * hn)));
            int y = std::min(N - 1, std::max(0, (int)((q.y / q.z + 1.f) * hn)));
            return 1.f / q.z >= zb[((size_t)f * N + y) * N + x];
        }
        return len(d) < 8.f;
    }
};

struct World {
    u32 id = 0;
    std::vector<u8> index;
    const OskWorldHeader *hdr = nullptr;
    const OskWorldLodEntry *lods = nullptr;
    std::vector<OskPvsCell> cells;
    std::vector<Obj> objs;
    u32 bits = 0, lod_first = 0;
    std::vector<V3> nav; // nav surface points
};

inline s32 fdiv(float v, float s) { return (s32)std::floor(v / s); }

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
                         OSK_REFF_DISABLED | OSK_REFF_ENABLE_PARENT | OSK_REFF_BATCHED | OSK_REFF_DOOR |
                         OSK_REFF_PERSISTENT;
    u32 refs_total = 0, untestable = 0;
    size_t tris = 0;
    for (u32 c = 0; c < w.hdr->cell_count; c++) {
        const int gx = ce[c].grid_x, gy = ce[c].grid_y;
        std::vector<u8> cb;
        if (d.read_any(d.worlds, osk_synth_key(OSK_ASSET_CELL, id, (u32)(s32)gx, (u32)(s32)gy), cb) &&
            cb.size() >= sizeof(OskCellHeader)) {
            const OskCellHeader *ch = (const OskCellHeader *)cb.data();
            const OskCellRef *refs = (const OskCellRef *)(cb.data() + ch->ref_offset);
            const u64 *keys = (const u64 *)(cb.data() + ch->mesh_offset);
            OskPvsCell pc{};
            pc.grid_x = (s16)gx, pc.grid_y = (s16)gy;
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
                o.cx = gx, o.cy = gy;
                o.occluder = !(rf.flags & not_wall);
                if (!mb || !add_mesh(o, *mb, rf.world, o.occluder)) {
                    untestable++;
                    continue; // never tested = always visible
                }
                // T-FADERANGE as the runtime computes it for the smallest loaded grid, less 10%: beyond it no wall
                float far = std::min(10.f * rf.sphere[3], 4096.f - rf.sphere[3]);
                o.fade = 5.f * std::max(far, 1000.f) * 0.9f;
                if (rf.sphere[3] < 8.f) o.occluder = false;
                if (!o.occluder) {
                    o.rest.t.insert(o.rest.t.end(), o.occ.t.begin(), o.occ.t.end());
                    o.rest.t.insert(o.rest.t.end(), o.occ2.t.begin(), o.occ2.t.end());
                    o.occ.t.clear(), o.occ2.t.clear();
                }
                tris += o.occ.t.size() + o.occ2.t.size() + o.rest.t.size();
                w.objs.push_back(std::move(o));
            }
            w.bits += ch->ref_count;
        }
        std::vector<u8> tb;
        if (d.read_any(d.worlds, osk_synth_key(OSK_ASSET_TERRAIN, id, (u32)(s32)gx, (u32)(s32)gy), tb) &&
            tb.size() >= sizeof(OskTerrainHeader)) {
            const OskTerrainHeader *th = (const OskTerrainHeader *)tb.data();
            const u16 *ix = (const u16 *)(tb.data() + th->index_offset);
            const u32 hide = hidden.count({gx, gy}) ? hidden[{gx, gy}] : 0;
            for (u32 q = 0; q < 4; q++) {
                if (hide & (1u << q)) continue;
                Obj o;
                o.cx = gx, o.cy = gy;
                o.occluder = true;
                const s16 *vb = (const s16 *)(tb.data() + th->quad[q].vertex_offset);
                V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
                for (u32 t = 0; t + 2 < th->index_count; t += 3) {
                    Tri tr;
                    for (int k = 0; k < 3; k++) {
                        const s16 *s = vb + ix[t + k] * 8;
                        V3 v{s[0] * th->pos_scale[0] + th->pos_bias[0], s[1] * th->pos_scale[1] + th->pos_bias[1],
                             s[2] * th->pos_scale[2] + th->pos_bias[2]};
                        tr.p[k] = v;
                        mn = {std::min(mn.x, v.x), std::min(mn.y, v.y), std::min(mn.z, v.z)};
                        mx = {std::max(mx.x, v.x), std::max(mx.y, v.y), std::max(mx.z, v.z)};
                    }
                    o.occ.t.push_back(tr);
                }
                o.c = (mn + mx) * 0.5f, o.r = len(mx - mn) * 0.5f;
                tris += o.occ.t.size();
                w.objs.push_back(std::move(o));
            }
        }
        std::vector<u8> nb;
        u32 gk = ((u32)(u16)(s16)gx << 16) | (u32)(u16)(s16)gy; // osk_rec_grid_key (osk/actors.h)
        u64 nkeys[1] = {osk_nav_cell_key(id, gk)};
        if (d.has_nav && d.nav.read(nkeys[0], nb) && nb.size() >= sizeof(OskNavHeader)) {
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
    // the blocks the runtime can select from inside the world's cells (any switch distance up to the world default
    // {5, 8, 32}, with room); the others stay "visible"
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
        o.level = e.level, o.gx = e.grid_x, o.gy = e.grid_y;
        if (!add_mesh(o, *mb, m, false)) continue;
        tris += o.rest.t.size();
        nlod++;
        w.objs.push_back(std::move(o));
    }
    w.bits += w.hdr->lod_count;
    for (Obj &o : w.objs) o.occ.build(), o.occ2.build(), o.rest.build();
    std::printf("osk-pvs: world %08x %.32s: %zu cells, %u refs (%u never culled: skinned / moving / missing mesh), %u of %u LOD "
                "blocks, %zu k tris, %zu nav points, %u bits\n",
                id, w.hdr->editor_id, w.cells.size(), refs_total, untestable, nlod, w.hdr->lod_count, tris / 1000, w.nav.size(),
                w.bits);
    return !w.nav.empty() && !w.cells.empty();
}

struct ViewKey {
    s16 z, y, x;
    bool operator<(const ViewKey &o) const { return z != o.z ? z < o.z : y != o.y ? y < o.y : x < o.x; }
};

struct ViewJob {
    ViewKey k;
    u64 want = 0, covered = 0; // sub-voxels
    std::vector<u8> bits;
    u32 samples = 0, tested = 0, hidden = 0;
};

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
                for (u32 i : it->second)
                    if (!f(nav_[i])) return;
            }
    }

private:
    static u64 key(int x, int y) { return ((u64)(u32)x << 32) | (u32)y; }
    const std::vector<V3> &nav_;
    std::unordered_map<u64, std::vector<u32>> g_;
};

void run_view(const World &w, const NavGrid &ng, const Params &pa, ViewJob &j, Raster &rs, std::vector<u8> &state) {
    const size_t no = w.objs.size();
    state.assign(no, 0); // 1 = tested, 2 = visible
    const float sx = pa.view_xy / 4, sz = pa.view_z / 4;
    struct Ord { float d; u32 i; };
    std::vector<Ord> ord;
    for (int v = 0; v < 64; v++) {
        if (!(j.want >> v & 1)) continue;
        const V3 c{(j.k.x * 4 + (v & 3) + 0.5f) * sx, (j.k.y * 4 + (v >> 2 & 3) + 0.5f) * sx, (j.k.z * 4 + (v >> 4) + 0.5f) * sz};
        static const float off[5][3] = {{0, 0, 0}, {.45f, .45f, .45f}, {-.45f, -.45f, .45f}, {.45f, -.45f, -.45f}, {-.45f, .45f, -.45f}};
        bool centre_ok = false;
        for (int s = 0; s < pa.samples; s++) {
            const float *o5 = off[s ? 1 + (s - 1 + v + (v >> 2)) % 4 : 0]; // fewer than 5: the corners alternate
            const V3 e{c.x + o5[0] * sx, c.y + o5[1] * sx, c.z + o5[2] * sz};
            rs.begin(e);
            ord.clear();
            for (u32 i = 0; i < no; i++) {
                const Obj &o = w.objs[i];
                if (!o.occluder) continue;
                if (!surely_loaded(e.x, o.cx) || !surely_loaded(e.y, o.cy)) continue;
                float d = len(o.c - e);
                if (o.bit >= 0 && d > o.fade) continue;
                ord.push_back({d - o.r, i});
            }
            std::sort(ord.begin(), ord.end(), [](const Ord &a, const Ord &b) { return a.d < b.d; });
            for (const Ord &q : ord) {
                const Obj &o = w.objs[q.i];
                u32 px = 0;
                for (const Cluster &k : o.occ.cl) {
                    const unsigned fm = rs.faces(k.c, k.r);
                    for (u32 ti = k.first; ti < k.first + k.count; ti++) {
                        const Tri &t = o.occ.t[ti];
                        const V3 nrm = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
                        const int mode = dot(nrm, e - t.p[0]) > 0 ? 0 : 1;
                        for (int f = 0; f < 6; f++)
                            if (fm >> f & 1) rs.tri(f, t, mode, &px);
                    }
                }
                for (const Cluster &k : o.occ2.cl) {
                    const unsigned fm = rs.faces(k.c, k.r);
                    for (u32 ti = k.first; ti < k.first + k.count; ti++)
                        for (int f = 0; f < 6; f++)
                            if (fm >> f & 1) rs.tri(f, o.occ2.t[ti], 0, &px);
                }
            }
            // can a camera really be here? some walkable spot's eye must be in plain sight
            bool ok = false;
            ng.near(e, 1, [&](const V3 &p) {
                for (float h : {60.f, 120.f}) {
                    V3 q{p.x, p.y, p.z + h};
                    V3 d = q - e;
                    if (d.x * d.x + d.y * d.y > 320.f * 320.f || std::fabs(d.z) > 420.f) continue;
                    if (rs.point_visible(q)) { ok = true; return false; }
                }
                return true;
            });
            if (s == 0) centre_ok = ok;
            if (!ok) {
                if (s == 0) break; // inside a solid: not covered (no culling there)
                continue;
            }
            j.samples++;
            for (u32 i = 0; i < no; i++) {
                const Obj &o = w.objs[i];
                if (o.bit < 0 || (state[i] & 2)) continue;
                if (!o.lod) {
                    const int cx = fdiv(e.x, 4096.f), cy = fdiv(e.y, 4096.f);
                    if (std::abs(o.cx - cx) > 2 || std::abs(o.cy - cy) > 2) { state[i] |= 4; continue; } // not drawn from here
                }
                state[i] |= 1;
                if (len(o.c - e) <= o.r + 64.f && !o.lod) { state[i] |= 2; continue; }
                u32 px = 0;
                bool vis = false;
                for (const auto *lst : {&o.rest, &o.occ2, &o.occ}) {
                    for (const Cluster &k : lst->cl) {
                        if (!rs.sphere_visible(k.c, k.r)) continue;
                        const unsigned fm = rs.faces(k.c, k.r);
                        for (u32 ti = k.first; ti < k.first + k.count && !vis; ti++)
                            for (int f = 0; f < 6 && !vis; f++)
                                if ((fm >> f & 1) && rs.tri(f, lst->t[ti], 2, &px)) vis = true;
                        if (vis) break;
                    }
                    if (vis) break;
                }
                if (!vis && !o.lod && o.r / std::max(1.f, len(o.c - e)) * pa.res * 0.5f < 8.f) vis = rs.sphere_visible(o.c, o.r);
                if (vis) state[i] |= 2;
            }
        }
        if (centre_ok) j.covered |= 1ull << v;
    }
    j.bits.assign((w.bits + 7) / 8, 0xFF);
    for (u32 i = 0; i < no; i++) {
        const Obj &o = w.objs[i];
        if (o.bit < 0) continue;
        if (state[i] & 1) j.tested++;
        if ((state[i] & 1) && !(state[i] & 2)) {
            j.hidden++;
            j.bits[o.bit >> 3] &= (u8)~(1u << (o.bit & 7));
        }
    }
}

bool build(World &w, const Params &pa, std::vector<u8> &payload) {
    NavGrid ng(w.nav);
    std::map<ViewKey, u64> want;
    const float sx = pa.view_xy / 4, sz = pa.view_z / 4;
    {
        std::set<std::tuple<int, int, int>> sub;
        for (const V3 &p : w.nav) {
            const int x0 = fdiv(p.x - 256.f, sx), x1 = fdiv(p.x + 256.f, sx), y0 = fdiv(p.y - 256.f, sx), y1 = fdiv(p.y + 256.f, sx);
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
    std::vector<ViewJob> jobs;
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
    std::atomic<size_t> next{0}, done{0};
    std::vector<std::thread> th;
    unsigned nt = pa.threads ? pa.threads : std::max(1u, std::thread::hardware_concurrency() - 2);
    for (unsigned t = 0; t < nt; t++)
        th.emplace_back([&] {
            Raster rs(pa.res);
            std::vector<u8> st;
            for (size_t i; (i = next++) < jobs.size();) {
                run_view(w, ng, pa, jobs[i], rs, st);
                size_t n = ++done;
                if (n % 100 == 0) std::printf("osk-pvs:   %zu / %zu\n", n, jobs.size()), std::fflush(stdout);
            }
        });
    for (auto &t : th) t.join();

    // objects hidden from somewhere get a bit; the others are always drawn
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
        samples += j.samples, tested += j.tested, hidden += j.hidden;
        auto it = sets.find(j.bits);
        if (it == sets.end()) {
            it = sets.emplace(j.bits, (u32)sets.size()).first;
            order.push_back(&it->first);
        }
        OskPvsView v{};
        v.x = j.k.x, v.y = j.k.y, v.z = j.k.z;
        v.set = it->second;
        v.covered = j.covered;
        views.push_back(v);
    }
    auto al = [](u32 v) { return (v + 15u) & ~15u; };
    OskPvsHeader h{};
    h.magic = OSK_PVS_MAGIC, h.version = OSK_PVS_VERSION, h.header_size = sizeof h;
    h.world_form_id = w.id;
    h.view_xy = pa.view_xy, h.view_z = pa.view_z;
    std::sort(w.cells.begin(), w.cells.end(), [](const OskPvsCell &a, const OskPvsCell &b) {
        return a.grid_y != b.grid_y ? a.grid_y < b.grid_y : a.grid_x < b.grid_x;
    });
    h.cell_count = (u32)w.cells.size(), h.cell_offset = al(sizeof h);
    h.view_count = (u32)views.size(), h.view_offset = al(h.cell_offset + h.cell_count * (u32)sizeof(OskPvsCell));
    h.set_count = (u32)order.size(), h.remap_offset = al(h.view_offset + h.view_count * (u32)sizeof(OskPvsView));
    h.bit_count = w.bits, h.var_count = vars, h.set_bytes = (vars + 7) / 8;
    h.set_offset = al(h.remap_offset + h.bit_count * 2);
    h.lod_first_bit = w.lod_first, h.lod_count = w.hdr->lod_count, h.lod_hash = osk_pvs_lod_hash(w.lods, w.hdr->lod_count);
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

} // namespace

int main(int argc, char **argv) {
    std::string dir, out;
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
        else if (a == "--view") pa.view_xy = (float)std::atof(next());
        else if (a == "--view-z") pa.view_z = (float)std::atof(next());
        else if (a == "--res") pa.res = std::atoi(next());
        else if (a == "--samples") pa.samples = std::min(5, std::max(1, std::atoi(next())));
        else if (a == "--threads") pa.threads = (unsigned)std::atoi(next());
        else if (a == "--only") { pa.only = true; pa.ox = (float)std::atof(next()); pa.oy = (float)std::atof(next()); pa.oz = (float)std::atof(next()); }
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (!merge.empty() && !out.empty() && ids.empty()) return merge_tables(merge, out);
    if (dir.empty() || out.empty() || ids.empty()) {
        std::fprintf(stderr, "usage: osk-pvs --data DIR --world 0x1A26F [--world ...] --out pvs.osk [--view 256] [--view-z 128] "
                             "[--res 320] [--samples 2] [--threads N] [--only X Y Z]\n"
                             "       osk-pvs --merge A.osk [--merge B.osk ...] --out pvs.osk   (one table per world, from separate bakes)\n");
        return 2;
    }
    if (dir.back() != '/') dir += '/';
    Data d;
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
    if (d.worlds.empty() || d.meshes.empty() || !d.has_nav) { std::fprintf(stderr, "error: %s: worlds / meshes / navmesh paks missing\n", dir.c_str()); return 1; }
    PakWriter pw;
    const std::string tmp = out + ".tmp";
    if (!pw.open(tmp, 1)) { std::fprintf(stderr, "error: cannot write %s\n", tmp.c_str()); return 1; }
    u32 n = 0;
    for (u32 id : ids) {
        World w;
        std::vector<u8> payload;
        if (!load_world(d, id, w)) { std::fprintf(stderr, "error: world %08x: no data or no navmesh\n", id); continue; }
        if (!build(w, pa, payload)) { std::fprintf(stderr, "error: world %08x: no view cells\n", id); continue; }
        char nm[32];
        std::snprintf(nm, sizeof nm, "pvs/%08x", id);
        if (pw.add(osk_synth_key(OSK_ASSET_PVS, id, 0, 0), OSK_ASSET_PVS, payload.data(), payload.size(), nm)) n++;
        d.mesh_cache.clear();
    }
    if (!n || !pw.finish() || std::rename(tmp.c_str(), out.c_str()) != 0) { std::fprintf(stderr, "error: nothing written\n"); return 1; }
    std::printf("osk-pvs: %u worlds -> %s\n", n, out.c_str());
    return 0;
}
