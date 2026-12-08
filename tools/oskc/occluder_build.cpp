// T-O1 occluder boxes, see occluder_build.h and osk/occluder.h for the method and the guarantees.
#include "occluder_build.h"

#include <osk/mesh.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace {
static int g_ignore_facing = -1; // debug: OSK_OCC_BUILD_IGNORE_FACING=1 treats every triangle as two-sided
static int g_debug = -1;
static size_t g_debug_tris; // debug prints only for the mesh with this many eligible triangles (0 = all)

using occb::V3;
using occb::Tri;
static inline V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Same rules as engine/app/host/occ_oracle.c mat_occluder: drawn opaque with depth writes, no vertex motion.
static bool eligible(const OskMaterial *mt, const OskSubmesh *sm) {
    if (!mt) return false;
    u32 f = mt->flags;
    if (f & (OSK_MAT_ALPHA_TEST | OSK_MAT_ALPHA_BLEND | OSK_MAT_NO_ZWRITE | OSK_MAT_DECAL | OSK_MAT_EFFECT | OSK_MAT_SKY |
             OSK_MAT_WATER | OSK_MAT_REFRACTION | OSK_MAT_TREE_ANIM))
        return false;
    if (mt->shader_class == OSK_SHADER_FOLIAGE || mt->shader_class == OSK_SHADER_EFFECT ||
        mt->shader_class == OSK_SHADER_SKY || mt->shader_class == OSK_SHADER_WATER)
        return false;
    if (mt->diffuse_key && mt->diffuse_key == mt->normal_key) return false; // gfx material_skipped (refraction)
    if (sm->flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD)) return false;
    return true;
}

// ---- triangle / box overlap (Akenine-Moeller SAT) ----
static bool axis_test(V3 ax, V3 v0, V3 v1, V3 v2, V3 h) {
    float p0 = dot(ax, v0), p1 = dot(ax, v1), p2 = dot(ax, v2);
    float mn = std::min(p0, std::min(p1, p2)), mx = std::max(p0, std::max(p1, p2));
    float r = h.x * std::fabs(ax.x) + h.y * std::fabs(ax.y) + h.z * std::fabs(ax.z);
    return !(mn > r || mx < -r);
}
static bool tri_box(V3 c, V3 h, const Tri &t) {
    V3 v0 = sub(t.a, c), v1 = sub(t.b, c), v2 = sub(t.c, c);
    V3 e[3] = {sub(v1, v0), sub(v2, v1), sub(v0, v2)};
    V3 ax[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            if (!axis_test(cross(ax[i], e[j]), v0, v1, v2, h)) return false;
    for (int i = 0; i < 3; i++)
        if (!axis_test(ax[i], v0, v1, v2, h)) return false;
    V3 n = cross(e[0], e[1]);
    return axis_test(n, v0, v1, v2, h);
}

struct Grid {
    int nx, ny, nz;
    float s;
    V3 o;                          // world position of voxel (0,0,0)'s min corner
    std::vector<u8> surf;          // 1 = touched by an occluder triangle
    std::vector<u32> cell_start;   // CSR triangle lists per voxel
    std::vector<u32> cell_tris;
    int idx(int x, int y, int z) const { return (z * ny + y) * nx + x; }
};

static void voxelise(Grid &g, const std::vector<Tri> &tris) {
    size_t n = (size_t)g.nx * g.ny * g.nz;
    g.surf.assign(n, 0);
    std::vector<std::vector<u32>> lists(n);
    V3 h = {g.s * 0.5f * 1.001f + 1e-3f, g.s * 0.5f * 1.001f + 1e-3f, g.s * 0.5f * 1.001f + 1e-3f};
    for (u32 ti = 0; ti < tris.size(); ti++) {
        const Tri &t = tris[ti];
        float mn[3] = {std::min(t.a.x, std::min(t.b.x, t.c.x)), std::min(t.a.y, std::min(t.b.y, t.c.y)),
                       std::min(t.a.z, std::min(t.b.z, t.c.z))};
        float mx[3] = {std::max(t.a.x, std::max(t.b.x, t.c.x)), std::max(t.a.y, std::max(t.b.y, t.c.y)),
                       std::max(t.a.z, std::max(t.b.z, t.c.z))};
        int lo[3], hi[3], dim[3] = {g.nx, g.ny, g.nz};
        float o[3] = {g.o.x, g.o.y, g.o.z};
        for (int k = 0; k < 3; k++) {
            lo[k] = std::max(0, (int)std::floor((mn[k] - o[k]) / g.s - 0.01f));
            hi[k] = std::min(dim[k] - 1, (int)std::floor((mx[k] - o[k]) / g.s + 0.01f));
        }
        for (int z = lo[2]; z <= hi[2]; z++)
            for (int y = lo[1]; y <= hi[1]; y++)
                for (int x = lo[0]; x <= hi[0]; x++) {
                    V3 c = {g.o.x + (x + 0.5f) * g.s, g.o.y + (y + 0.5f) * g.s, g.o.z + (z + 0.5f) * g.s};
                    if (tri_box(c, h, t)) {
                        int i = g.idx(x, y, z);
                        g.surf[i] = 1;
                        lists[i].push_back(ti);
                    }
                }
    }
    g.cell_start.assign(n + 1, 0);
    for (size_t i = 0; i < n; i++) g.cell_start[i + 1] = g.cell_start[i] + (u32)lists[i].size();
    g.cell_tris.resize(g.cell_start[n]);
    for (size_t i = 0; i < n; i++) std::copy(lists[i].begin(), lists[i].end(), g.cell_tris.begin() + g.cell_start[i]);
}

// interior for a given bottom seal (layers z <= bot blocked; bot >= 0, layer 0 is padding) and top cut layer
// (layers z >= cut blocked; cut < 0: none).
static void interior(const Grid &g, int bot, int cut, std::vector<u8> &in, std::vector<u8> *reach_out = nullptr) {
    size_t n = (size_t)g.nx * g.ny * g.nz;
    std::vector<u8> reach(n, 0);
    auto blocked = [&](int x, int y, int z) { return z <= bot || (cut >= 0 && z >= cut) || g.surf[g.idx(x, y, z)]; };
    std::vector<int> q;
    q.reserve(n / 4);
    for (int z = 0; z < g.nz; z++)
        for (int y = 0; y < g.ny; y++)
            for (int x = 0; x < g.nx; x++) {
                bool border = x == 0 || y == 0 || x == g.nx - 1 || y == g.ny - 1 || z == g.nz - 1;
                if (border && !blocked(x, y, z)) {
                    int i = g.idx(x, y, z);
                    reach[i] = 1;
                    q.push_back(i);
                }
            }
    for (size_t qi = 0; qi < q.size(); qi++) {
        int i = q[qi];
        int x = i % g.nx, y = (i / g.nx) % g.ny, z = i / (g.nx * g.ny);
        const int d[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (auto &dd : d) {
            int a = x + dd[0], b = y + dd[1], c = z + dd[2];
            if (a < 0 || b < 0 || c < 0 || a >= g.nx || b >= g.ny || c >= g.nz) continue;
            int j = g.idx(a, b, c);
            if (reach[j] || blocked(a, b, c)) continue;
            reach[j] = 1;
            q.push_back(j);
        }
    }
    in.assign(n, 0);
    for (int z = 0; z < g.nz; z++)
        for (int y = 0; y < g.ny; y++)
            for (int x = 0; x < g.nx; x++) {
                int i = g.idx(x, y, z);
                in[i] = !reach[i] && !blocked(x, y, z);
            }
    if (reach_out) reach_out->swap(reach);
}

struct VBox {
    int x0, y0, z0, x1, y1, z1; // inclusive voxel range
    long vol() const { return (long)(x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1); }
    // occlusion value: half the surface area (sum of the three face areas), so thin slabs behind walls compete with
    // thick blocks (what a box hides depends on its projected area, not its volume)
    long score() const {
        long a = x1 - x0 + 1, b = y1 - y0 + 1, c = z1 - z0 + 1;
        return a * b + a * c + b * c;
    }
};

// Best axis-aligned box of 1-voxels (edge >= minv voxels) by VBox::score: z ranges x maximal 2D rectangles (histogram
// method; every box lies in a maximal rectangle of its z range and the score grows with each extent).
static bool largest_box(const Grid &g, const std::vector<u8> &in, int minv, VBox &best) {
    long best_vol = 0; // best score
    const long side = (long)g.nx + g.ny;
    std::vector<u8> m((size_t)g.nx * g.ny);
    std::vector<int> hgt(g.nx);
    std::vector<int> st;
    for (int z0 = 0; z0 < g.nz; z0++) {
        if ((long)g.nx * g.ny + side * (g.nz - z0) <= best_vol) break;
        std::fill(m.begin(), m.end(), 1);
        for (int z1 = z0; z1 < g.nz; z1++) {
            long area = 0;
            for (int y = 0; y < g.ny; y++)
                for (int x = 0; x < g.nx; x++) {
                    u8 &v = m[y * g.nx + x];
                    v = v && in[g.idx(x, y, z1)];
                    area += v;
                }
            // the column set only shrinks as z1 grows: area + perimeter-ish x remaining height bounds every later box
            if (area == 0 || area + side * (g.nz - z0) <= best_vol) break;
            int dz = z1 - z0 + 1;
            if (area + side * dz <= best_vol) continue;
            std::fill(hgt.begin(), hgt.end(), 0);
            for (int y = 0; y < g.ny; y++) {
                for (int x = 0; x < g.nx; x++) hgt[x] = m[y * g.nx + x] ? hgt[x] + 1 : 0;
                st.clear();
                for (int x = 0; x <= g.nx; x++) {
                    int hcur = x < g.nx ? hgt[x] : 0;
                    while (!st.empty() && hgt[st.back()] >= hcur) {
                        int hh = hgt[st.back()];
                        st.pop_back();
                        int left = st.empty() ? 0 : st.back() + 1;
                        int w = x - left;
                        if (hh >= minv && w >= minv && dz >= minv) {
                            long vol = (long)hh * w + (long)(hh + w) * dz;
                            if (vol > best_vol) {
                                best_vol = vol;
                                best = {left, y - hh + 1, z0, x - 1, y, z1};
                            }
                        }
                    }
                    st.push_back(x);
                }
            }
        }
    }
    return best_vol > 0;
}

// ---- validation ----
static bool ray_tri(V3 o, V3 d, const Tri &t, float tmax, float *tt) {
    V3 e1 = sub(t.b, t.a), e2 = sub(t.c, t.a);
    V3 p = cross(d, e2);
    float det = dot(e1, p);
    if (std::fabs(det) < 1e-12f) return false;
    float inv = 1.0f / det;
    V3 s = sub(o, t.a);
    // barycentric tolerance 1e-6 (relative): a ray through a shared edge or vertex must not slip between the two
    // triangles by rounding (that only rejects boxes, but closed meshes would lose them)
    const float eps = 1e-6f;
    float u = dot(s, p) * inv;
    if (u < -eps || u > 1.f + eps) return false;
    V3 q = cross(s, e1);
    float v = dot(d, q) * inv;
    if (v < -eps || u + v > 1.f + eps) return false;
    float tv = dot(e2, q) * inv;
    if (tv <= 1e-4f || tv >= tmax) return false;
    *tt = tv;
    return true;
}

// Index of a front-facing (or two-sided) occluder triangle blocking the segment o -> target before the target, -1 if
// none (only triangles inside the grid count).
static int blocked_ray(const Grid &g, const std::vector<Tri> &tris, V3 o, V3 target, std::vector<u32> &mark, u32 &stamp) {
    V3 d = sub(target, o);
    float len = std::sqrt(dot(d, d));
    if (len <= 0.f) return -1;
    // the target lies on/inside the box; stop a little before it so the box's own face never counts
    float tmax = 1.0f - 1e-4f;
    stamp++;
    // clip the segment to the grid
    float bmin[3] = {g.o.x, g.o.y, g.o.z}, bmax[3] = {g.o.x + g.nx * g.s, g.o.y + g.ny * g.s, g.o.z + g.nz * g.s};
    float of[3] = {o.x, o.y, o.z}, df[3] = {d.x, d.y, d.z};
    float t0 = 0.f, t1 = tmax;
    for (int k = 0; k < 3; k++) {
        if (std::fabs(df[k]) < 1e-12f) {
            if (of[k] < bmin[k] || of[k] > bmax[k]) return -1;
            continue;
        }
        float a = (bmin[k] - of[k]) / df[k], b = (bmax[k] - of[k]) / df[k];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
    }
    if (t0 > t1) return -1;
    // 3D DDA over voxels from t0 to t1
    float p[3] = {of[0] + df[0] * t0, of[1] + df[1] * t0, of[2] + df[2] * t0};
    int dim[3] = {g.nx, g.ny, g.nz}, c[3], step[3];
    float tdelta[3], tnext[3];
    for (int k = 0; k < 3; k++) {
        c[k] = std::min(dim[k] - 1, std::max(0, (int)std::floor((p[k] - bmin[k]) / g.s)));
        if (df[k] > 0) { step[k] = 1; tdelta[k] = g.s / df[k]; tnext[k] = (bmin[k] + (c[k] + 1) * g.s - of[k]) / df[k]; }
        else if (df[k] < 0) { step[k] = -1; tdelta[k] = -g.s / df[k]; tnext[k] = (bmin[k] + c[k] * g.s - of[k]) / df[k]; }
        else { step[k] = 0; tdelta[k] = 1e30f; tnext[k] = 1e30f; }
    }
    float tcur = t0;
    while (tcur <= t1) {
        int i = g.idx(c[0], c[1], c[2]);
        for (u32 k = g.cell_start[i]; k < g.cell_start[i + 1]; k++) {
            u32 ti = g.cell_tris[k];
            if (mark[ti] == stamp) continue;
            mark[ti] = stamp;
            const Tri &t = tris[ti];
            float tt;
            if (!t.two && !g_ignore_facing && dot(t.n, d) >= 0.f) continue; // back face: culled by the GPU, does not occlude
            if (ray_tri(o, d, t, tmax, &tt)) return (int)ti;
        }
        int a = tnext[0] < tnext[1] ? (tnext[0] < tnext[2] ? 0 : 2) : (tnext[1] < tnext[2] ? 1 : 2);
        tcur = tnext[a];
        c[a] += step[a];
        if (c[a] < 0 || c[a] >= dim[a]) break;
        tnext[a] += tdelta[a];
    }
    return -1;
}

struct ValidateIn {
    V3 bmn, bmx;            // box
    V3 kmn, kmx;            // keep-out AABB (cameras inside it are not tested; the runtime does not use the box there)
    float zlo;              // lowest camera height (top of the sealed bottom layers)
    V3 amn, amx;            // occluder geometry AABB
    const std::vector<u8> *cam_ok; // grid voxels usable as camera positions (exterior, not surface), or null
};

// Ray validation: cameras at increasing heights from zlo; returns the highest height up to which every sampled camera
// position (a ring outside the geometry AABB at three radii, plus exterior voxels inside it and outside the keep-out
// AABB) sees all box sample points only through front-facing occluder triangles. Returns 3.4e38 when every height
// passes, including cameras overhead; -1e30 when even the lowest fails.
// fails != null: collect mode, every camera position with a failing ray is appended (up to max_fails) instead of
// stopping at the first failure.
static float validate_box(const Grid &g, const std::vector<Tri> &tris, const ValidateIn &vi, u64 *rays, int *fail_face,
                          std::vector<u8> &used_ref, std::vector<V3> *fails = nullptr, size_t max_fails = 48) {
    std::vector<u32> mark(tris.size(), 0);
    u32 stamp = 0;
    const V3 amn = vi.amn, amx = vi.amx;
    V3 ctr = {(amn.x + amx.x) * 0.5f, (amn.y + amx.y) * 0.5f, (amn.z + amx.z) * 0.5f};
    float hd = 0.5f * std::sqrt((amx.x - amn.x) * (amx.x - amn.x) + (amx.y - amn.y) * (amx.y - amn.y)) + g.s;
    const float radii[3] = {1.05f, 1.6f, 3.0f};
    const int naz = 24;
    std::vector<V3> pts; // 4x4 per face
    std::vector<int> pface;
    for (int f = 0; f < 6; f++)
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                float u = (i + 0.5f) / 4.f, v = (j + 0.5f) / 4.f;
                int ax = f >> 1;
                float c3[3];
                c3[ax] = (f & 1) ? 1.f : 0.f;
                c3[(ax + 1) % 3] = u;
                c3[(ax + 2) % 3] = v;
                pts.push_back({vi.bmn.x + (vi.bmx.x - vi.bmn.x) * c3[0], vi.bmn.y + (vi.bmx.y - vi.bmn.y) * c3[1],
                               vi.bmn.z + (vi.bmx.z - vi.bmn.z) * c3[2]});
                pface.push_back(f);
            }
    *fail_face = -1;
    auto cam_ok = [&](V3 cam) {
        for (size_t pi = 0; pi < pts.size(); pi++) {
            const V3 &p = pts[pi];
            (*rays)++;
            int bt = blocked_ray(g, tris, cam, p, mark, stamp);
            if (bt >= 0) {
                used_ref[tris[(size_t)bt].ref] = 1;
            } else {
                *fail_face = pface[pi];
                if (g_debug > 0 && (!g_debug_tris || g_debug_tris == tris.size()))
                    std::fprintf(stderr, "occ validate fail: cam %.0f %.0f %.0f z %.0f -> %.0f %.0f %.0f (box %.0f %.0f %.0f .. %.0f %.0f %.0f)\n",
                                 cam.x, cam.y, cam.z, cam.z, p.x, p.y, p.z, vi.bmn.x, vi.bmn.y, vi.bmn.z, vi.bmx.x, vi.bmx.y, vi.bmx.z);
                return false;
            }
        }
        return true;
    };
    // true = stop (validation mode, or enough failing cameras collected)
    auto fail_out = [&](V3 cam) {
        if (!fails) return true;
        fails->push_back(cam);
        return fails->size() >= max_fails;
    };
    auto in_keep = [&](V3 c) {
        return c.x >= vi.kmn.x && c.x <= vi.kmx.x && c.y >= vi.kmn.y && c.y <= vi.kmx.y && c.z >= vi.kmn.z && c.z <= vi.kmx.z;
    };
    // heights: just above the seal, every voxel layer centre above it, then above the geometry
    std::vector<std::pair<float, int>> hs; // (z, grid layer or -1)
    hs.push_back({vi.zlo + 1.f, -1});
    for (int k = 0; k < g.nz; k++) {
        float z = g.o.z + (k + 0.5f) * g.s;
        if (z > vi.zlo + 1.f) hs.push_back({z, k});
    }
    const float above[3] = {0.5f, 1.f, 2.f};
    for (float a : above) hs.push_back({amx.z + g.s + a * hd, -1});
    float pass = -1e30f;
    for (auto &hz : hs) {
        float z = hz.first;
        for (float rr : radii)
            for (int a = 0; a < naz; a++) {
                float ang = (a + 0.5f) * 6.2831853f / naz;
                V3 cam = {ctr.x + std::cos(ang) * hd * rr, ctr.y + std::sin(ang) * hd * rr, z};
                if (!cam_ok(cam) && fail_out(cam)) return pass;
            }
        if (hz.second >= 0 && vi.cam_ok) { // exterior voxels of this layer inside the grid (porches, alcoves, courtyards)
            int k = hz.second, cnt = 0;
            for (int y = 0; y < g.ny; y++)
                for (int x = 0; x < g.nx; x++) if ((*vi.cam_ok)[g.idx(x, y, k)]) cnt++;
            int stride = 1;
            while (cnt / (stride * stride) > 96) stride++;
            for (int y = 0; y < g.ny; y += stride)
                for (int x = 0; x < g.nx; x += stride) {
                    if (!(*vi.cam_ok)[g.idx(x, y, k)]) continue;
                    V3 cam = {g.o.x + (x + 0.5f) * g.s, g.o.y + (y + 0.5f) * g.s, z};
                    if (in_keep(cam)) continue;
                    if (!cam_ok(cam) && fail_out(cam)) return pass;
                }
        }
        pass = z;
    }
    for (int a = 0; a < 9; a++) { // straight above, looking down from several offsets
        V3 cam = {ctr.x + (a % 3 - 1) * hd * 0.5f, ctr.y + (a / 3 - 1) * hd * 0.5f, amx.z + 4.f * hd};
        if (!cam_ok(cam) && fail_out(cam)) return pass;
    }
    return 3.4e38f;
}

// Removes from `in` the voxels of box b whose centre one of the cameras sees (a ray not blocked by a front-facing
// occluder triangle). Returns the number removed.
static u32 carve(const Grid &g, const std::vector<Tri> &tris, const VBox &b, const std::vector<V3> &cams,
                 std::vector<u8> &in, u64 *rays) {
    std::vector<u32> mark(tris.size(), 0);
    u32 stamp = 0, n = 0;
    for (int z = b.z0; z <= b.z1; z++)
        for (int y = b.y0; y <= b.y1; y++)
            for (int x = b.x0; x <= b.x1; x++) {
                int i = g.idx(x, y, z);
                if (!in[i]) continue;
                V3 c = {g.o.x + (x + 0.5f) * g.s, g.o.y + (y + 0.5f) * g.s, g.o.z + (z + 0.5f) * g.s};
                for (const V3 &cam : cams) {
                    (*rays)++;
                    if (blocked_ray(g, tris, cam, c, mark, stamp) < 0) {
                        in[i] = 0;
                        n++;
                        break;
                    }
                }
            }
    return n;
}

} // namespace

namespace occb {

void default_params(Params *p) { // also reads the debug environment (call before starting worker threads)
    if (g_ignore_facing < 0) { const char *e = std::getenv("OSK_OCC_BUILD_IGNORE_FACING"); g_ignore_facing = e && *e == '1'; }
    if (g_debug < 0) {
        const char *e = std::getenv("OSK_OCC_BUILD_DEBUG");
        g_debug = e ? std::atoi(e) : 0;
        e = std::getenv("OSK_OCC_BUILD_DEBUG_TRIS");
        g_debug_tris = e ? (size_t)std::atol(e) : 0;
    }
    p->min_extent = 256.f;
    p->max_res = 40;
    p->min_voxel = 8.f;
    p->max_boxes = 4;
    p->min_box_frac = 0.2f;
    p->min_box_voxels = 2;
    p->validate = 1;
}

bool mesh_ok(const u8 *pl, size_t size) {
    if (size < sizeof(OskMeshHeader)) return false;
    const OskMeshHeader *h = (const OskMeshHeader *)pl;
    if (h->magic != OSK_MESH_MAGIC || h->vertex_format == OSK_VF_SKINNED || h->vertex_format == OSK_VF_TERRAIN) return false;
    return (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) <= size &&
           (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) <= size &&
           (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride <= size &&
           (u64)h->index_offset + (u64)h->index_count * 2 <= size;
}

u32 add_mesh(const u8 *pl, size_t size, const float M[12], u16 ref, const V3 *clip_mn, const V3 *clip_mx,
             std::vector<Tri> &out, V3 *mn, V3 *mx) {
    if (!mesh_ok(pl, size)) return 0;
    const OskMeshHeader *h = (const OskMeshHeader *)pl;
    const OskSubmesh *subs = (const OskSubmesh *)(pl + h->submesh_offset);
    const OskMaterial *mats = (const OskMaterial *)(pl + h->material_offset);
    const u16 *ix = (const u16 *)(pl + h->index_offset);
    // mirror test: a negative determinant flips the winding of every triangle
    float det = M[0] * (M[5] * M[10] - M[6] * M[9]) - M[1] * (M[4] * M[10] - M[6] * M[8]) + M[2] * (M[4] * M[9] - M[5] * M[8]);
    auto pos = [&](u32 v) {
        const s16 *q = (const s16 *)(pl + h->vertex_offset + (size_t)v * h->vertex_stride);
        float p[3] = {q[0] * h->pos_scale[0] + h->pos_bias[0], q[1] * h->pos_scale[1] + h->pos_bias[1],
                      q[2] * h->pos_scale[2] + h->pos_bias[2]};
        return V3{M[0] * p[0] + M[1] * p[1] + M[2] * p[2] + M[3], M[4] * p[0] + M[5] * p[1] + M[6] * p[2] + M[7],
                  M[8] * p[0] + M[9] * p[1] + M[10] * p[2] + M[11]};
    };
    u32 n = 0;
    for (u32 s = 0; s < h->submesh_count; s++) {
        const OskSubmesh *sm = &subs[s];
        const OskMaterial *mt = sm->material < h->material_count ? &mats[sm->material] : nullptr;
        if (!eligible(mt, sm)) continue;
        if ((u64)sm->index_first + sm->index_count > h->index_count) continue;
        for (u32 t = 0; t + 2 < sm->index_count; t += 3) {
            u32 i0 = sm->vertex_first + ix[sm->index_first + t], i1 = sm->vertex_first + ix[sm->index_first + t + 1],
                i2 = sm->vertex_first + ix[sm->index_first + t + 2];
            if (i0 >= h->vertex_count || i1 >= h->vertex_count || i2 >= h->vertex_count) continue;
            Tri tr;
            tr.a = pos(i0), tr.b = det < 0.f ? pos(i2) : pos(i1), tr.c = det < 0.f ? pos(i1) : pos(i2);
            if (clip_mn && clip_mx) {
                float lo[3] = {std::min(tr.a.x, std::min(tr.b.x, tr.c.x)), std::min(tr.a.y, std::min(tr.b.y, tr.c.y)),
                               std::min(tr.a.z, std::min(tr.b.z, tr.c.z))};
                float hi[3] = {std::max(tr.a.x, std::max(tr.b.x, tr.c.x)), std::max(tr.a.y, std::max(tr.b.y, tr.c.y)),
                               std::max(tr.a.z, std::max(tr.b.z, tr.c.z))};
                if (hi[0] < clip_mn->x || hi[1] < clip_mn->y || hi[2] < clip_mn->z || lo[0] > clip_mx->x ||
                    lo[1] > clip_mx->y || lo[2] > clip_mx->z)
                    continue;
            }
            tr.n = cross(sub(tr.b, tr.a), sub(tr.c, tr.a));
            if (dot(tr.n, tr.n) <= 0.f) continue;
            tr.two = (mt->flags & OSK_MAT_TWO_SIDED) != 0;
            tr.ref = ref;
            out.push_back(tr);
            n++;
            if (mn && mx)
                for (const V3 &p : {tr.a, tr.b, tr.c}) {
                    mn->x = std::min(mn->x, p.x), mn->y = std::min(mn->y, p.y), mn->z = std::min(mn->z, p.z);
                    mx->x = std::max(mx->x, p.x), mx->y = std::max(mx->y, p.y), mx->z = std::max(mx->z, p.z);
                }
        }
    }
    return n;
}

u32 build(const std::vector<Tri> &tris, V3 amn, V3 amx, u32 nrefs, const Params *prm, std::vector<Box> &out, Info *info) {
    Info dummy;
    if (!info) info = &dummy;
    *info = Info();
    info->cut_layer = -1;
    out.clear();
    info->tris = (u32)tris.size();
    if (tris.empty()) { info->skip = "no opaque triangles"; return 0; }
    float ext = std::max(amx.x - amn.x, std::max(amx.y - amn.y, amx.z - amn.z));
    if (ext < prm->min_extent) { info->skip = "small"; return 0; }
    Grid g;
    g.s = std::max(ext / (float)prm->max_res, prm->min_voxel);
    g.o = {amn.x - g.s, amn.y - g.s, amn.z - g.s};
    g.nx = (int)std::ceil((amx.x - amn.x) / g.s) + 2;
    g.ny = (int)std::ceil((amx.y - amn.y) / g.s) + 2;
    g.nz = (int)std::ceil((amx.z - amn.z) / g.s) + 2;
    info->grid[0] = (u32)g.nx, info->grid[1] = (u32)g.ny, info->grid[2] = (u32)g.nz;
    info->voxel = g.s;
    if (g.nx < 2 + (int)prm->min_box_voxels || g.ny < 2 + (int)prm->min_box_voxels || g.nz < 2 + (int)prm->min_box_voxels) {
        info->skip = "flat";
        return 0;
    }
    voxelise(g, tris);
    std::vector<u8> used(std::max<u32>(nrefs, 1), 0);
    // Configurations (bottom seal, top cut): the interior grows when the grid is sealed higher at the bottom (meshes
    // open where they meet the ground) or lower at the top (alpha-tested roofs), at the cost of a narrower camera
    // slab. Largest first; the first configuration whose largest box passes validation wins.
    struct Cfg { int bot, cut; long vol; };
    std::vector<Cfg> cfgs;
    std::vector<u8> in;
    int stepc = std::max(1, g.nz / 8);
    int max_bot = std::min(4, g.nz / 4);
    std::vector<int> cuts = {-1};
    for (int cut = g.nz - 2; cut >= 1 + (int)prm->min_box_voxels; cut -= stepc) cuts.push_back(cut);
    for (int bot = 0; bot <= max_bot; bot++)
        for (int cut : cuts) {
            if (cut >= 0 && cut < bot + 1 + (int)prm->min_box_voxels) continue;
            interior(g, bot, cut, in);
            VBox b;
            long vol = largest_box(g, in, (int)prm->min_box_voxels, b) ? b.score() : 0;
            // prefer wider slabs: a higher bottom seal or a top cut must be clearly larger to win
            if (vol) cfgs.push_back({bot, cut, vol * 8 / (8 + bot + (cut >= 0 ? 2 : 0))});
        }
    if (cfgs.empty()) { info->skip = "no interior"; return 0; }
    std::stable_sort(cfgs.begin(), cfgs.end(), [](const Cfg &a, const Cfg &b) { return a.vol > b.vol; });
    // Evaluate the best configurations fully (boxes + validated camera slabs) and keep the one with the largest
    // usable volume: box volume weighted by the fraction of the geometry's height the camera slab covers.
    const u32 max_cfg_tries = 6;
    std::vector<occb::Box> best_boxes, cur;
    float best_score = 0.f;
    std::vector<u8> reach, in0, comp;
    std::vector<int> stack;
    for (u32 ci = 0; ci < cfgs.size() && ci < max_cfg_tries; ci++) {
        const Cfg &c = cfgs[ci];
        interior(g, c.bot, c.cut, in, &reach);
        in0 = in;
        // camera candidates inside the grid: exterior (reached from outside), not surface, above the bottom seal
        std::vector<u8> camv((size_t)g.nx * g.ny * g.nz, 0);
        for (size_t i = 0; i < camv.size(); i++) camv[i] = reach[i] && !g.surf[i];
        float zlo = g.o.z + (c.bot + 1) * g.s; // top of the sealed bottom layers
        cur.clear();
        float score = 0.f;
        long first = 0;
        auto keepout = [&](const VBox &b, ValidateIn &out) {
            // keep-out: bounding box of the interior component holding the box, grown by one voxel (its walls)
            comp.assign(in0.size(), 0);
            stack.clear();
            int kx0 = b.x0, ky0 = b.y0, kz0 = b.z0, kx1 = b.x1, ky1 = b.y1, kz1 = b.z1;
            int s0 = g.idx(b.x0, b.y0, b.z0);
            comp[s0] = 1;
            stack.push_back(s0);
            while (!stack.empty()) {
                int i = stack.back();
                stack.pop_back();
                int x = i % g.nx, y = (i / g.nx) % g.ny, z = i / (g.nx * g.ny);
                kx0 = std::min(kx0, x), ky0 = std::min(ky0, y), kz0 = std::min(kz0, z);
                kx1 = std::max(kx1, x), ky1 = std::max(ky1, y), kz1 = std::max(kz1, z);
                const int d[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                for (auto &dd : d) {
                    int a2 = x + dd[0], b2 = y + dd[1], c2 = z + dd[2];
                    if (a2 < 0 || b2 < 0 || c2 < 0 || a2 >= g.nx || b2 >= g.ny || c2 >= g.nz) continue;
                    int j = g.idx(a2, b2, c2);
                    if (comp[j] || !in0[j]) continue;
                    comp[j] = 1;
                    stack.push_back(j);
                }
            }
            out.kmn = {g.o.x + (kx0 - 1) * g.s, g.o.y + (ky0 - 1) * g.s, g.o.z + (kz0 - 1) * g.s};
            out.kmx = {g.o.x + (kx1 + 2) * g.s, g.o.y + (ky1 + 2) * g.s, g.o.z + (kz1 + 2) * g.s};
        };
        std::vector<V3> fails;
        for (u32 k = 0; k < prm->max_boxes; k++) {
            VBox b;
            if (!largest_box(g, in, (int)prm->min_box_voxels, b)) break;
            // visibility carving: cameras that see into the box (through windows, floor gaps, roof openings) remove
            // the voxels they see; the largest box of what is left is tried again
            for (int it = 0; it < 6 && prm->validate; it++) {
                ValidateIn cv;
                keepout(b, cv);
                float hv = 0.5f * g.s;
                cv.bmn = {g.o.x + b.x0 * g.s + hv, g.o.y + b.y0 * g.s + hv, g.o.z + b.z0 * g.s + hv};
                cv.bmx = {g.o.x + (b.x1 + 1) * g.s - hv, g.o.y + (b.y1 + 1) * g.s - hv, g.o.z + (b.z1 + 1) * g.s - hv};
                cv.zlo = zlo;
                cv.amn = amn, cv.amx = amx;
                cv.cam_ok = &camv;
                fails.clear();
                int ff = -1;
                validate_box(g, tris, cv, &info->rays, &ff, used, &fails);
                if (fails.empty()) break;
                info->carved += carve(g, tris, b, fails, in, &info->rays);
                if (!largest_box(g, in, (int)prm->min_box_voxels, b)) { b.x1 = b.x0 - 1; break; }
            }
            if (b.x1 < b.x0) break;
            if (!first) first = b.score();
            else if ((float)b.score() < prm->min_box_frac * (float)first) break;
            for (int z = b.z0; z <= b.z1; z++) // remove from the interior so the next box is a different region
                for (int y = b.y0; y <= b.y1; y++)
                    for (int x = b.x0; x <= b.x1; x++) in[g.idx(x, y, z)] = 0;
            ValidateIn vi;
            keepout(b, vi);
            vi.zlo = zlo;
            vi.amn = amn, vi.amx = amx;
            vi.cam_ok = &camv;
            // Validate; on a failure move the face that a failing ray reached inward by one voxel and retry, keeping
            // the variant with the best volume x slab coverage (pulls boxes away from windows and roof gaps).
            bool ok = false;
            VBox v = b;
            float best_s = 0.f;
            occb::Box best_o;
            const float span = amx.z - zlo;
            for (int it = 0; it < 12; it++) {
                if (v.x1 - v.x0 + 1 < (int)prm->min_box_voxels || v.y1 - v.y0 + 1 < (int)prm->min_box_voxels ||
                    v.z1 - v.z0 + 1 < (int)prm->min_box_voxels)
                    break;
                float hv = 0.5f * g.s;
                vi.bmn = {g.o.x + v.x0 * g.s + hv, g.o.y + v.y0 * g.s + hv, g.o.z + v.z0 * g.s + hv};
                vi.bmx = {g.o.x + (v.x1 + 1) * g.s - hv, g.o.y + (v.y1 + 1) * g.s - hv, g.o.z + (v.z1 + 1) * g.s - hv};
                int ff = -1;
                std::fill(used.begin(), used.end(), 0);
                float zhi = prm->validate ? validate_box(g, tris, vi, &info->rays, &ff, used) : 3.4e38f;
                float cover = zhi > 1e30f || span <= 0.f ? 1.f : std::max(0.f, std::min(1.f, (zhi - zlo) / span));
                float ex = vi.bmx.x - vi.bmn.x, ey = vi.bmx.y - vi.bmn.y, ez = vi.bmx.z - vi.bmn.z;
                float sc = (ex * ey + ex * ez + ey * ez) * cover;
                if (zhi >= zlo + 2.f * g.s && sc > best_s) { // the slab must reach two voxels above the seal
                    best_s = sc;
                    best_o.contrib.clear();
                    for (size_t r = 0; r < used.size(); r++)
                        if (used[r]) best_o.contrib.push_back((u16)r);
                    best_o.min[0] = vi.bmn.x, best_o.min[1] = vi.bmn.y, best_o.min[2] = vi.bmn.z;
                    best_o.max[0] = vi.bmx.x, best_o.max[1] = vi.bmx.y, best_o.max[2] = vi.bmx.z;
                    best_o.keep_min[0] = vi.kmn.x, best_o.keep_min[1] = vi.kmn.y, best_o.keep_min[2] = vi.kmn.z;
                    best_o.keep_max[0] = vi.kmx.x, best_o.keep_max[1] = vi.kmx.y, best_o.keep_max[2] = vi.kmx.z;
                    best_o.cam_z_min = zlo;
                    best_o.cam_z_max = zhi;
                    best_o.inset = hv;
                    best_o.voxels = (u32)((v.x1 - v.x0 + 1) * (v.y1 - v.y0 + 1) * (v.z1 - v.z0 + 1));
                    ok = true;
                }
                if (zhi > 1e30f || ff < 0) break;
                info->rejected++;
                switch (ff) { // faces: 0/1 = -x/+x, 2/3 = -y/+y, 4/5 = -z/+z
                case 0: v.x0++; break;
                case 1: v.x1--; break;
                case 2: v.y0++; break;
                case 3: v.y1--; break;
                case 4: v.z0++; break;
                default: v.z1--; break;
                }
            }
            if (ok) {
                cur.push_back(best_o);
                score += best_s;
            }
            if (!ok && k == 0) break; // the largest box of this configuration failed: try the next configuration
        }
        if (score > best_score) {
            best_score = score;
            best_boxes = cur;
            info->cut_layer = c.cut;
            info->bottom_layer = c.bot;
        }
    }
    out = best_boxes;
    if (out.empty()) info->skip = "validation";
    return (u32)out.size();
}

} // namespace occb
