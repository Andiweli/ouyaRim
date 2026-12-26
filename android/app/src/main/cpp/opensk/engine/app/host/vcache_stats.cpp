// osk-sim HOST analysis (T-E6), see vcache_stats.h. Label HOST: cache models are assumptions, not SGX measurements.
#include "vcache_stats.h"

#include <meshoptimizer.h>
#include <osk/mesh.h>
#include <osk/world.h>
#include "gfx/gfx_meshlod.h"

#include "world/synth_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

// Cache models: FIFO 16/24/32, LRU 16/32.
enum { M_F16, M_F24, M_F32, M_L16, M_L32, NM };
const char *k_model_name[NM] = {"fifo16", "fifo24", "fifo32", "lru16", "lru32"};
// Index orders: as stored (cur), meshopt vertex-cache (vc), meshopt FIFO-16 (fifo16).
enum { O_CUR, O_VC, O_FIFO16, O_WELD, O_BAND, NO };
// weld = exact weld of byte-identical vertices + meshopt vertex cache (meshes); band = terrain banded order (gfx)
const char *k_order_name[NO] = {"cur", "vc", "fifo16", "weld", "band"};

struct Sim {
    double t[NO][NM];
    u32 tris, uverts;
};

u32 sim_fifo(const u32 *idx, size_t n, u32 size) {
    std::vector<u32> q(size, ~0u);
    u32 head = 0, miss = 0;
    for (size_t i = 0; i < n; i++) {
        u32 v = idx[i];
        bool hit = false;
        for (u32 k = 0; k < size; k++)
            if (q[k] == v) { hit = true; break; }
        if (hit) continue;
        miss++;
        q[head] = v;
        head = (head + 1) % size;
    }
    return miss;
}

u32 sim_lru(const u32 *idx, size_t n, u32 size) {
    std::vector<u32> c;
    c.reserve(size + 1);
    u32 miss = 0;
    for (size_t i = 0; i < n; i++) {
        u32 v = idx[i];
        size_t k = 0;
        while (k < c.size() && c[k] != v) k++;
        if (k == c.size()) {
            miss++;
            c.insert(c.begin(), v);
            if (c.size() > size) c.pop_back();
        } else {
            c.erase(c.begin() + (long)k);
            c.insert(c.begin(), v);
        }
    }
    return miss;
}

void sim_all(const u32 *idx, size_t n, double out[NM]) {
    out[M_F16] = sim_fifo(idx, n, 16);
    out[M_F24] = sim_fifo(idx, n, 24);
    out[M_F32] = sim_fifo(idx, n, 32);
    out[M_L16] = sim_lru(idx, n, 16);
    out[M_L32] = sim_lru(idx, n, 32);
}

void simulate(const std::vector<u32> &idx, u32 nv, Sim &s, const u8 *vb = nullptr, u32 stride = 0) {
    s.tris = (u32)(idx.size() / 3);
    std::vector<u8> used(nv, 0);
    s.uverts = 0;
    for (u32 v : idx)
        if (v < nv && !used[v]) { used[v] = 1; s.uverts++; }
    sim_all(idx.data(), idx.size(), s.t[O_CUR]);
    std::vector<u32> o(idx.size());
    meshopt_optimizeVertexCache(o.data(), idx.data(), idx.size(), nv);
    sim_all(o.data(), o.size(), s.t[O_VC]);
    meshopt_optimizeVertexCacheFifo(o.data(), idx.data(), idx.size(), nv, 16);
    sim_all(o.data(), o.size(), s.t[O_FIFO16]);
    if (vb && stride) {
        std::vector<u32> remap(nv), wi(idx.size());
        size_t uw = meshopt_generateVertexRemap(remap.data(), idx.data(), idx.size(), vb, nv, stride);
        meshopt_remapIndexBuffer(wi.data(), idx.data(), idx.size(), remap.data());
        meshopt_optimizeVertexCache(o.data(), wi.data(), wi.size(), uw);
        sim_all(o.data(), o.size(), s.t[O_WELD]);
    } else {
        std::memcpy(s.t[O_WELD], s.t[O_VC], sizeof s.t[O_WELD]);
    }
    std::memcpy(s.t[O_BAND], s.t[O_CUR], sizeof s.t[O_BAND]);
}

struct SubInfo {
    bool valid = false, skipped = false;
    Sim sim{};
    Sim lod_sim[OSK_MESH_MAX_LODS]{};  // T-V3: per-mesh LOD index ranges actually drawn (osk/mesh.h v1.5)
    bool lod_valid[OSK_MESH_MAX_LODS] = {};
    f32 sphere[4] = {0, 0, 0, 0};  // object-space submesh sphere
    std::string cat, vs, vs_pl;    // vs_pl empty = no point-light variant
};

struct MeshInfo {
    const void *payload = nullptr;
    std::vector<SubInfo> subs;
    f32 sphere[4] = {0, 0, 0, 0};  // object-space mesh sphere
    // simulated per-mesh LODs (meshopt_simplify, absolute object-space error shared by all submeshes)
    bool lod_done = false;
    f32 lod_err[2] = {0, 0};
    std::vector<u32> lod_tris[2];   // per submesh
};

// LOD simulation parameters (env OSK_VCACHE_LOD="r1 e1 r2 e2": target ratios and relative error caps)
f32 g_lod_r[2] = {0.5f, 0.2f}, g_lod_e[2] = {0.02f, 0.06f};
u64 g_lod_cross = 0;  // joint simplification: output triangles spanning two submeshes (must stay 0)

void lod_simulate(MeshInfo &mi) {
    mi.lod_done = true;
    const u8 *P = (const u8 *)mi.payload;
    const OskMeshHeader *h = (const OskMeshHeader *)P;
    mi.lod_tris[0].assign(h->submesh_count, 0);
    mi.lod_tris[1].assign(h->submesh_count, 0);
    f32 ext = 0;
    for (int k = 0; k < 3; k++) ext = std::max(ext, h->bounds_max[k] - h->bounds_min[k]);
    for (int L = 0; L < 2; L++) mi.lod_err[L] = 0;
    if (!getenv("OSK_VCACHE_LOD_PERSUB")) {  // joint: all submeshes in one index list (seams collapse consistently)
        const u32 nv = h->vertex_count;
        std::vector<f32> pos((size_t)nv * 3);
        std::vector<u16> owner(nv, 0);
        for (u32 v = 0; v < nv; v++) {
            const s16 *q = (const s16 *)(P + h->vertex_offset + (size_t)v * h->vertex_stride);
            for (int k = 0; k < 3; k++) pos[v * 3 + k] = q[k] * h->pos_scale[k] + h->pos_bias[k];
        }
        std::vector<u32> idx;
        for (u32 si = 0; si < h->submesh_count; si++) {
            const OskSubmesh *sm = (const OskSubmesh *)(P + h->submesh_offset) + si;
            for (u32 v = 0; v < sm->vertex_count; v++) owner[sm->vertex_first + v] = (u16)si;
            const u16 *ix = (const u16 *)(P + h->index_offset) + sm->index_first;
            for (u32 i = 0; i < sm->index_count; i++) idx.push_back(sm->vertex_first + ix[i]);
        }
        std::vector<u32> prev = idx, out(idx.size());
        for (int L = 0; L < 2; L++) {
            f32 err = 0;
            if (idx.size() >= 192) {
                size_t tgt = (size_t)(idx.size() * g_lod_r[L]) / 3 * 3;
                size_t r = meshopt_simplify(out.data(), prev.data(), prev.size(), pos.data(), nv, 12, tgt, g_lod_e[L] * ext,
                                            meshopt_SimplifyErrorAbsolute, &err);
                prev.assign(out.begin(), out.begin() + (long)r);
            }
            for (size_t t = 0; t + 2 < prev.size(); t += 3) {
                u16 o = owner[prev[t]];
                if (owner[prev[t + 1]] != o || owner[prev[t + 2]] != o) g_lod_cross++;
                mi.lod_tris[L][o]++;
            }
            mi.lod_err[L] = std::max(L ? mi.lod_err[0] : 0.f, err);
        }
        return;
    }
    for (u32 si = 0; si < h->submesh_count; si++) {
        const OskSubmesh *sm = (const OskSubmesh *)(P + h->submesh_offset) + si;
        u32 nv = sm->vertex_count, n = sm->index_count;
        std::vector<f32> pos(nv * 3);
        const u8 *vb = P + h->vertex_offset + (size_t)sm->vertex_first * h->vertex_stride;
        for (u32 v = 0; v < nv; v++) {
            const s16 *q = (const s16 *)(vb + (size_t)v * h->vertex_stride);
            for (int k = 0; k < 3; k++) pos[v * 3 + k] = q[k] * h->pos_scale[k] + h->pos_bias[k];
        }
        const u16 *ix = (const u16 *)(P + h->index_offset) + sm->index_first;
        std::vector<u32> idx(ix, ix + n), out(n), prev = idx;
        for (int L = 0; L < 2; L++) {
            f32 err = 0;
            size_t tgt = (size_t)(n * g_lod_r[L]) / 3 * 3;
            size_t r = n < 192 ? prev.size()
                               : meshopt_simplify(out.data(), prev.data(), prev.size(), pos.data(), nv, 12, tgt,
                                                  g_lod_e[L] * ext, meshopt_SimplifyErrorAbsolute | (getenv("OSK_VCACHE_LOD_FREE") ? 0u : (unsigned)meshopt_SimplifyLockBorder), &err);
            if (n >= 192) prev.assign(out.begin(), out.begin() + (long)r);
            mi.lod_tris[L][si] = (u32)(prev.size() / 3);
            mi.lod_err[L] = std::max(mi.lod_err[L], err);
        }
    }
    if (mi.lod_err[1] < mi.lod_err[0]) mi.lod_err[1] = mi.lod_err[0];
}

std::unordered_map<u32, MeshInfo> g_mesh;
Sim g_terrain_sim;
bool g_terrain_sim_done = false;

struct Acc {
    double draws = 0, tris = 0, uverts = 0;
    double t[NO][NM] = {};
    void add(const Sim &s) {
        draws += 1;
        tris += s.tris;
        uverts += s.uverts;
        for (int o = 0; o < NO; o++)
            for (int m = 0; m < NM; m++) t[o][m] += s.t[o][m];
    }
};
std::map<std::string, Acc> g_acc;
u64 g_frames = 0, g_pl_frames = 0, g_seen = 0;
bool g_on = false;  // frame counted (after OSK_VCACHE_SKIP warm-up frames)
OskFrameView g_view;

int material_skipped(const OskMaterial *m) {  // gfx_resource.c material_skipped
    if ((m->flags & OSK_MAT_SKY) || m->shader_class == OSK_SHADER_SKY) return 1;
    if (m->flags & OSK_MAT_REFRACTION) return 1;
    if (!(m->flags & OSK_MAT_EFFECT) && m->diffuse_key && m->diffuse_key == m->normal_key) return 1;
    return 0;
}

// Mirrors gfx_resource.c abi_pair / abi_pair_pl (vertex program only).
void vs_pair(const OskMaterial *m, int layout, u32 synth, std::string &vs, std::string &vs_pl) {
    int at = (m->flags & OSK_MAT_ALPHA_TEST) != 0;
    int nm = (layout == OSK_VF_STATIC_NM || layout == OSK_VF_SKINNED) && (m->flags & OSK_MAT_NORMAL_MAP) && !at &&
             !(m->flags & OSK_MAT_MODEL_SPACE_NORMALS);
    vs_pl.clear();
    if ((m->flags & OSK_MAT_EFFECT) || m->shader_class == OSK_SHADER_EFFECT) vs = "effect_v";
    else if (m->flags & OSK_MAT_WATER) vs = "water_v";
    else if (layout == OSK_VF_SKINNED) vs = nm ? "litnm_skin_v" : "lit_skin_v";
    else switch (m->shader_class) {
        case OSK_SHADER_FOLIAGE: vs = "foliage_v"; break;
        case OSK_SHADER_WATER: vs = "water_v"; break;
        case OSK_SHADER_SKY: vs = "sky_v"; break;
        case OSK_SHADER_LOD: vs = (m->flags & OSK_MAT_MODEL_SPACE_NORMALS) ? "lodmsn_v" : "lod_v"; break;
        default:
            if (nm && (m->flags & OSK_MAT_SPECULAR) && m->specular[3] > 0.0f) vs = "litnm_spec_v";
            else if (nm) vs = "litnm_v";
            else vs = (m->flags & OSK_MAT_TREE_ANIM) ? "foliage_v" : "lit_v";
        }
    if (synth == OSK_SYNTH_TREELOD) { vs = "treelod_v"; return; }
    if (synth == OSK_SYNTH_GRASS) { vs = "grass_v"; return; }
    if (synth) return;
    if (vs == "lit_v") vs_pl = "lit_pl4_v";
    else if (vs == "foliage_v") vs_pl = "foliage_pl4_v";
    else if (vs == "lit_skin_v") vs_pl = "lit_skin_pl4_v";
    else if (vs == "litnm_skin_v") vs_pl = "litnm_skin_pl2_v";
    else if (vs == "litnm_v" || vs == "litnm_spec_v") vs_pl = "litnm_pl2_v";
}

MeshInfo &mesh_info(u32 handle, const void *payload) {
    MeshInfo &mi = g_mesh[handle];
    if (mi.payload != payload) {
        mi = MeshInfo();
        mi.payload = payload;
        const OskMeshHeader *h = (const OskMeshHeader *)payload;
        mi.subs.resize(h->submesh_count);
        std::memcpy(mi.sphere, h->sphere, sizeof mi.sphere);
    }
    return mi;
}

SubInfo &sub_info(MeshInfo &mi, u32 si, u32 lod) {
    SubInfo &s = mi.subs[si];
    if (s.valid) return s;
    s.valid = true;
    const u8 *P = (const u8 *)mi.payload;
    const OskMeshHeader *h = (const OskMeshHeader *)P;
    const OskSubmesh *sm = (const OskSubmesh *)(P + h->submesh_offset) + si;
    const OskMaterial *mt = sm->material < h->material_count ? (const OskMaterial *)(P + h->material_offset) + sm->material
                                                             : nullptr;
    std::memcpy(s.sphere, sm->sphere, sizeof s.sphere);
    u32 synth = osk_synth_kind(h);
    if (mt) {
        s.skipped = material_skipped(mt) != 0;
        vs_pair(mt, h->vertex_format, synth, s.vs, s.vs_pl);
        if (getenv("OSK_VCACHE_SPLIT_SOFT") && s.vs == "foliage_v")  // T-V3 analysis: foliage with / without soft light
            s.vs += (mt->flags & OSK_MAT_SOFT_LIGHT) && mt->param_h[0] ? ":soft" : ":nosoft";
    } else {
        s.vs = "lit_v";
    }
    if (synth == OSK_SYNTH_TREELOD) s.cat = "treelod";
    else if (synth == OSK_SYNTH_GRASS) s.cat = "grass";
    else if (synth == OSK_SYNTH_WATER || (mt && (mt->flags & OSK_MAT_WATER))) s.cat = "water";
    else if (h->vertex_format == OSK_VF_SKINNED) s.cat = "skinned";
    else if (lod) s.cat = "lod_block";
    else if (mt && ((mt->flags & OSK_MAT_EFFECT) || mt->shader_class == OSK_SHADER_EFFECT)) s.cat = "static_effect";
    else if (mt && (mt->flags & OSK_MAT_ALPHA_TEST)) s.cat = "static_alphatest";
    else s.cat = "static_opaque";
    const u16 *ix = (const u16 *)(P + h->index_offset) + sm->index_first;
    std::vector<u32> idx(ix, ix + sm->index_count);
    simulate(idx, sm->vertex_count, s.sim, P + h->vertex_offset + (size_t)sm->vertex_first * h->vertex_stride,
             h->vertex_stride);
    return s;
}

void xform(const f32 *W, const f32 c[3], f32 out[3], f32 *scale) {
    if (!W) {
        std::memcpy(out, c, 12);
        *scale = 1.f;
        return;
    }
    for (int r = 0; r < 3; r++) out[r] = W[r * 4 + 0] * c[0] + W[r * 4 + 1] * c[1] + W[r * 4 + 2] * c[2] + W[r * 4 + 3];
    *scale = std::sqrt(W[0] * W[0] + W[4] * W[4] + W[8] * W[8]);
}

const char *dist_band(f32 d) {
    static const f32 e[] = {512, 1024, 2048, 4096, 8192, 16384, 32768};
    static const char *n[] = {"d0000-0512", "d0512-1024", "d1024-2048", "d2048-4096", "d4096-8192",
                              "d8192-16k", "d16k-32k", "d32k+"};
    for (int i = 0; i < 7; i++)
        if (d < e[i]) return n[i];
    return n[7];
}

const char *px_band(f32 px) {
    static const f32 e[] = {1, 2, 4, 8, 16, 32, 64, 128};
    static const char *n[] = {"r<1px", "r1-2px", "r2-4px", "r4-8px", "r8-16px", "r16-32px", "r32-64px", "r64-128px",
                              "r128px+"};
    for (int i = 0; i < 8; i++)
        if (px < e[i]) return n[i];
    return n[8];
}

void add(const std::string &k, const Sim &s) { g_acc[k].add(s); }

// Projected radius in pixels (960x544, vertical fov) of a world sphere.
f32 proj_px(const f32 c[3], f32 r) {
    f32 dx = c[0] - g_view.cam_pos[0], dy = c[1] - g_view.cam_pos[1], dz = c[2] - g_view.cam_pos[2];
    f32 d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (d <= r) return 1e6f;
    f32 t = std::tan(0.5f * (g_view.fov_y > 0 ? g_view.fov_y : 1.0f));
    return r / (d * t) * 272.f;
}

f32 surface_dist(const f32 c[3], f32 r) {
    f32 dx = c[0] - g_view.cam_pos[0], dy = c[1] - g_view.cam_pos[1], dz = c[2] - g_view.cam_pos[2];
    f32 d = std::sqrt(dx * dx + dy * dy + dz * dz) - r;
    return d > 0 ? d : 0;
}

bool lights_reach(const f32 c[3], f32 r) {
    for (u32 l = 0; l < g_view.point_light_count && l < 4; l++) {
        const f32 *L = g_view.point_lights[l];
        f32 dx = c[0] - L[0], dy = c[1] - L[1], dz = c[2] - L[2];
        f32 rr = r + L[3];
        if (dx * dx + dy * dy + dz * dz < rr * rr) return true;
    }
    return false;
}

void record(const Sim &s, const std::string &cat, const std::string &vs_eff, const std::string &vs_ideal,
            const f32 mc[3], f32 mr) {
    add("all", s);
    add("cat:" + cat, s);
    add("vs:" + vs_eff, s);
    add("vs_ideal:" + vs_ideal, s);
    add("dist:" + cat + ":" + dist_band(surface_dist(mc, mr)), s);
    add("px:" + cat + ":" + px_band(proj_px(mc, mr)), s);
}

}  // namespace

extern "C" {

int vcs_enabled(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("OSK_VCACHE_STATS"); v = e && *e; }
    return v;
}

void vcs_forget(u32 handle) {
    if (vcs_enabled()) g_mesh.erase(handle);
}

void vcs_frame(const OskFrameView *view) {
    if (!vcs_enabled()) return;
    g_view = *view;
    static int lod_env = 0;
    if (!lod_env) {
        lod_env = 1;
        if (const char *e = getenv("OSK_VCACHE_LOD"))
            sscanf(e, "%f %f %f %f", &g_lod_r[0], &g_lod_e[0], &g_lod_r[1], &g_lod_e[1]);
    }
    static long skip = -1;
    if (skip < 0) { const char *e = getenv("OSK_VCACHE_SKIP"); skip = e ? atol(e) : 0; }
    g_on = (long)(g_seen++) >= skip;
    if (!g_on) return;
    g_frames++;
    if (view->point_light_count) g_pl_frames++;
}

void vcs_draw(u32 handle, u32 kind, const void *payload, const OskDrawItem *it, u32 mesh_lod) {
    if (!vcs_enabled() || !payload || !g_on) return;
    if (kind == 2) {
        if (!g_terrain_sim_done) {  // gfx_resource.c shared 17x17 topology (a b d, a d c per quad, row-major)
            std::vector<u32> idx;
            const u32 n = OSK_TERRAIN_QUAD_VERTS, q = n - 1;
            for (u32 y = 0; y < q; y++)
                for (u32 x = 0; x < q; x++) {
                    u32 a = y * n + x, b = a + 1, c = a + n, d = c + 1;
                    idx.insert(idx.end(), {a, b, d, a, d, c});
                }
            simulate(idx, n * n, g_terrain_sim);
            // banded order (4-quad-wide column bands, rows within a band): what gfx_resource.c emits since T-E6
            std::vector<u32> band;
            for (u32 x0 = 0; x0 < q; x0 += 4)
                for (u32 y = 0; y < q; y++)
                    for (u32 x = x0; x < x0 + 4 && x < q; x++) {
                        u32 a = y * n + x, b = a + 1, c = a + n, d = c + 1;
                        band.insert(band.end(), {a, b, d, a, d, c});
                    }
            for (int m = 0; m < NM; m++) g_terrain_sim.t[O_BAND][m] = 0;
            sim_all(band.data(), band.size(), g_terrain_sim.t[O_BAND]);
            g_terrain_sim_done = true;
        }
        const OskTerrainHeader *th = (const OskTerrainHeader *)payload;
        u32 qd = it->submesh;
        f32 c[3] = {(f32)th->grid_x * OSK_CELL_SIZE + ((qd & 1) ? 3072.f : 1024.f),
                    (f32)th->grid_y * OSK_CELL_SIZE + ((qd & 2) ? 3072.f : 1024.f), 0.5f * (th->z_min + th->z_max)};
        f32 hz = 0.5f * (th->z_max - th->z_min);
        f32 r = std::sqrt(2.f * 1024.f * 1024.f + hz * hz);
        record(g_terrain_sim, "terrain", "terrain_v", "terrain_v", c, r);
        return;
    }
    MeshInfo &mi = mesh_info(handle, payload);
    if (it->submesh >= mi.subs.size()) return;
    SubInfo &s = sub_info(mi, it->submesh, it->lod);
    if (s.skipped) return;
    const Sim *drawn = &s.sim;  // T-V3: the per-mesh LOD level the mock submit drew (full detail when 0)
    if (mesh_lod && mesh_lod <= OSK_MESH_MAX_LODS) {
        const OskMeshHeader *h = (const OskMeshHeader *)payload;
        const OskMeshLodTable *lt = osk_meshlod_table(h, 0xFFFFFFF0u);
        if (lt && mesh_lod <= lt->level_count) {
            Sim &ls = s.lod_sim[mesh_lod - 1];
            if (!s.lod_valid[mesh_lod - 1]) {
                s.lod_valid[mesh_lod - 1] = true;
                const OskMeshLodRange *rg = &osk_meshlod_ranges(lt)[(mesh_lod - 1) * h->submesh_count + it->submesh];
                const u8 *P = (const u8 *)payload;
                const OskSubmesh *sm = (const OskSubmesh *)(P + h->submesh_offset) + it->submesh;
                const u16 *ix = (const u16 *)(P + h->index_offset) + rg->index_first;
                std::vector<u32> idx(ix, ix + rg->index_count);
                simulate(idx, sm->vertex_count, ls, P + h->vertex_offset + (size_t)sm->vertex_first * h->vertex_stride,
                         h->vertex_stride);
            }
            drawn = &ls;
        }
    }
    Sim range_sim{}; // v1.9: restart the post-transform cache for each actual draw range.
    if (it->lod && it->lod_cell_mask) {
        const OskMeshHeader *h = (const OskMeshHeader *)payload;
        const OskMeshCellRange *ct = osk_mesh_cell_table(h, 0xFFFFFFF0u);
        if (ct) {
            OskMeshLodRange runs[16];
            u32 nr = osk_mesh_cell_runs(&ct[mesh_lod * h->submesh_count + it->submesh], it->lod_cell_mask, runs, nullptr);
            const u8 *P = (const u8 *)payload;
            const OskSubmesh *sm = (const OskSubmesh *)(P + h->submesh_offset) + it->submesh;
            for (u32 r = 0; r < nr; r++) {
                const u16 *ix = (const u16 *)(P + h->index_offset) + runs[r].index_first;
                std::vector<u32> idx(ix, ix + runs[r].index_count);
                Sim part{};
                simulate(idx, sm->vertex_count, part, P + h->vertex_offset + (size_t)sm->vertex_first * h->vertex_stride,
                         h->vertex_stride);
                range_sim.tris += part.tris;
                range_sim.uverts += part.uverts;
                for (u32 o = 0; o < NO; o++) for (u32 m = 0; m < NM; m++) range_sim.t[o][m] += part.t[o][m];
            }
            drawn = &range_sim;
        }
    }
    f32 sc, mc[3], scc[3];
    xform(it->world, mi.sphere, mc, &sc);
    f32 mr = mi.sphere[3] * sc;
    xform(it->world, s.sphere, scc, &sc);
    f32 sr = s.sphere[3] * sc;
    bool pl = g_view.point_light_count > 0 && !s.vs_pl.empty();
    std::string vs_eff = pl ? s.vs_pl : s.vs;
    // skinned bounds are not world-meaningful (FaceGen): treat as "lights reach" when lights are on
    bool reach = pl && (s.cat == "skinned" || lights_reach(scc, sr));
    std::string vs_ideal = reach ? s.vs_pl : s.vs;
    if (s.cat == "skinned" && it->world) {  // use the draw's origin, 128-unit sphere
        mc[0] = it->world[3]; mc[1] = it->world[7]; mc[2] = it->world[11];
        mr = 128.f;
    }
    record(*drawn, s.cat, vs_eff, vs_ideal, mc, mr);
    if (s.cat.rfind("static", 0) == 0) {  // per-mesh LOD simulation: error-bounded level by projected error
        if (!mi.lod_done) lod_simulate(mi);
        f32 dx = mc[0] - g_view.cam_pos[0], dy = mc[1] - g_view.cam_pos[1], dz = mc[2] - g_view.cam_pos[2];
        f32 dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        f32 ps = 272.f / std::tan(0.5f * (g_view.fov_y > 0 ? g_view.fov_y : 1.134f));
        static const f32 thr[3] = {0.5f, 1.0f, 2.0f};
        static const char *tn[3] = {"0.5px", "1px", "2px"};
        for (int t = 0; t < 3; t++) {
            int L = 0;
            for (int l = 1; l >= 0 && !L; l--)
                if (mi.lod_err[l] * sc * ps < thr[t] * dist) L = l + 1;
            Sim q{};
            q.tris = L ? mi.lod_tris[L - 1][it->submesh] : s.sim.tris;
            add(std::string("lodsim:") + tn[t] + ":L" + std::to_string(L), q);
            add(std::string("lodsim:") + tn[t] + ":all", q);
        }
    }
    if (it->lod) add("lodlvl:" + std::to_string(it->lod) + ":" + dist_band(surface_dist(mc, mr)), s.sim);
}

void vcs_write(void) {
    if (!vcs_enabled()) return;
    const char *path = getenv("OSK_VCACHE_STATS");
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "vcache_stats: cannot write %s\n", path); return; }
    double fr = g_frames ? (double)g_frames : 1.0;
    fprintf(f, "{\n  \"label\": \"HOST\",\n  \"frames\": %llu,\n  \"pl_frames\": %llu,\n  \"models\": [",
            (unsigned long long)g_frames, (unsigned long long)g_pl_frames);
    for (int m = 0; m < NM; m++) fprintf(f, "%s\"%s\"", m ? ", " : "", k_model_name[m]);
    fprintf(f, "],\n  \"orders\": [");
    for (int o = 0; o < NO; o++) fprintf(f, "%s\"%s\"", o ? ", " : "", k_order_name[o]);
    fprintf(f, "],\n  \"per_frame\": {\n");
    size_t i = 0;
    for (auto &kv : g_acc) {
        const Acc &a = kv.second;
        fprintf(f, "    \"%s\": {\"draws\": %.2f, \"tris\": %.1f, \"uverts\": %.1f, \"transforms\": {", kv.first.c_str(),
                a.draws / fr, a.tris / fr, a.uverts / fr);
        for (int o = 0; o < NO; o++) {
            fprintf(f, "%s\"%s\": [", o ? ", " : "", k_order_name[o]);
            for (int m = 0; m < NM; m++) fprintf(f, "%s%.1f", m ? ", " : "", a.t[o][m] / fr);
            fprintf(f, "]");
        }
        fprintf(f, "}}%s\n", ++i < g_acc.size() ? "," : "");
    }
    fprintf(f, "  }\n}\n");
    fclose(f);
    fprintf(stderr, "vcache_stats: lod cross-submesh triangles %llu\n", (unsigned long long)g_lod_cross);
    fprintf(stderr, "vcache_stats: %llu frames -> %s\n", (unsigned long long)g_frames, path);
}

}  // extern "C"
