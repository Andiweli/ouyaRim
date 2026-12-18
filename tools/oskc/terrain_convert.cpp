// LAND -> OSKL. Facts used (UESP Tes5Mod:Mod_File_Format/LAND, cross-checked with OpenMW's ESM loader):
//  VHGT: f32 offset, s8 delta[33*33], 3 pad bytes. Heights are in units of 8 world units.
//  VNML: s8 xyz[33*33]   VCLR: u8 rgb[33*33]
//  BTXT: u32 LTEX, u8 quadrant, u8 pad, u16 layer(unused)
//  ATXT: u32 LTEX, u8 quadrant, u8 pad, u16 layer; followed by VTXT: {u16 position (0..288 within the 17x17
//        quadrant grid), u16 pad, f32 opacity}[n]
//  Quadrants: 0 = SW (bottom-left), 1 = SE, 2 = NW, 3 = NE.
// Layer blending (default, clean-room behaviour notes): Skyrim sums the layers linearly, each weighted by its VTXT
// opacity as authored, and the base takes the unclamped rest, base = 1 - sum(overlays) (terrain_f computes it from
// the stored weights). No renormalisation. We keep the 4 layers with the largest total weight over the quadrant
// (preserving their draw order); a dropped layer's share falls to the base.
// Legacy model (OSKC_TERRAIN_BLEND=over): layers composited in ascending layer order over the base, each with its
// own opacity ("alpha over"): e_i = a_i * prod_{j>i}(1 - a_j), base = prod_j(1 - a_j), kept weights renormalised.
// Triangulation: Skyrim's alternating checkerboard diagonals, (x + y) & 1 (odd quads split SE-NW); the engine reads
// the diagonals back from these indices (collision, renderer IB choice).
#include "terrain_convert.h"

#include <osk/hash.h>
#include <osk/mesh.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace osk {
namespace world {

using esm::tag;

// Raw-sum layer model (default): each layer weight is its VTXT opacity as authored (absent = 0, not normalised;
// a legacy opacity > 1 is a percentage), the base takes 1 - sum unclamped (terrain_f), duplicate LTEX layers of a
// quadrant are merged by adding. OSKC_TERRAIN_BLEND=over selects the pre-parity alpha-over model.
static bool terrain_blend_sum() {
    static const int v = [] { const char *e = std::getenv("OSKC_TERRAIN_BLEND"); return e && !std::strcmp(e, "over") ? 0 : 1; }();
    return v != 0;
}

void decode_vhgt(const u8 *v, u32 size, f32 out[kLandGrid * kLandGrid]) {
    f32 offset = 0;
    std::memcpy(&offset, v, 4);
    const s8 *d = (const s8 *)(v + 4);
    const u32 n = kLandGrid * kLandGrid;
    f32 row = offset;
    for (int y = 0; y < kLandGrid; y++) {
        u32 i0 = (u32)(y * kLandGrid);
        row += (4 + i0 < size) ? (f32)d[i0] : 0.f;
        f32 col = row;
        out[i0] = row * 8.f;
        for (int x = 1; x < kLandGrid; x++) {
            u32 i = i0 + (u32)x;
            col += (4 + i < size && i < n) ? (f32)d[i] : 0.f;
            out[i] = col * 8.f;
        }
    }
}

bool parse_land(const esm::LoadOrder &lo, const esm::Record &rec, const esm::RecordData &d, LandData &out,
                std::string *err) {
    out = LandData();
    if (const auto *s = d.find(tag("DATA")); s && s->size >= 4) std::memcpy(&out.data_flags, s->data, 4);
    if (const auto *s = d.find(tag("VHGT")); s && s->size >= 4 + kLandGrid * kLandGrid) {
        decode_vhgt(s->data, s->size, out.heights);
        out.has_heights = true;
    }
    if (const auto *s = d.find(tag("VNML")); s && s->size >= kLandGrid * kLandGrid * 3) {
        std::memcpy(out.normals, s->data, sizeof out.normals);
        out.has_normals = true;
    }
    if (const auto *s = d.find(tag("VCLR")); s && s->size >= kLandGrid * kLandGrid * 3) {
        std::memcpy(out.colors, s->data, sizeof out.colors);
        out.has_colors = true;
    }
    const auto &subs = d.subs();
    for (size_t i = 0; i < subs.size(); i++) {
        const auto &s = subs[i];
        if (s.type == tag("BTXT") && s.size >= 8) {
            u32 f; std::memcpy(&f, s.data, 4);
            u8 q = s.data[4];
            if (q > 3) continue;
            out.quad[q].has_base = true;
            out.quad[q].base_ltex = lo.resolve(rec.plugin, f);
        } else if (s.type == tag("ATXT") && s.size >= 8) {
            u32 f; std::memcpy(&f, s.data, 4);
            u8 q = s.data[4];
            u16 layer; std::memcpy(&layer, s.data + 6, 2);
            if (q > 3) continue;
            LandLayer L;
            L.ltex = lo.resolve(rec.plugin, f);
            L.layer = layer;
            if (i + 1 < subs.size() && subs[i + 1].type == tag("VTXT")) {
                const auto &v = subs[i + 1];
                for (u32 k = 0; k + 8 <= v.size; k += 8) {
                    u16 pos; f32 op;
                    std::memcpy(&pos, v.data + k, 2);
                    std::memcpy(&op, v.data + k + 4, 4);
                    if (op > 1.f && terrain_blend_sum()) op /= 100.f;
                    if (!(op == op)) op = 0.f;  // NaN
                    // sum model: as authored (only negatives dropped); over model: an alpha in 0..1
                    if (pos < kQuadVerts) L.opacity[pos] = terrain_blend_sum() ? std::max(0.f, op) : std::min(1.f, std::max(0.f, op));
                }
                i++;
            }
            out.quad[q].layers.push_back(L);
        }
    }
    (void)err;
    return true;
}

void terrain_quad_indices(std::vector<u16> &out) {
    out.clear();
    out.reserve(16 * 16 * 6);
    for (int y = 0; y < kQuadGrid - 1; y++)
        for (int x = 0; x < kQuadGrid - 1; x++) {
            u16 i00 = (u16)(y * kQuadGrid + x), i10 = (u16)(i00 + 1);
            u16 i01 = (u16)(i00 + kQuadGrid), i11 = (u16)(i01 + 1);
            // CCW seen from +Z (x east, y north). Checkerboard: even quads (0,0) -> (1,0) -> (1,1), (0,0) -> (1,1) ->
            // (0,1) (SW-NE diagonal); odd quads (0,0) -> (1,0) -> (0,1), (1,0) -> (1,1) -> (0,1) (SE-NW diagonal).
            // Quadrants start at multiples of 16, so the local parity is the cell's.
            if ((x + y) & 1) out.insert(out.end(), {i00, i10, i01, i10, i11, i01});
            else out.insert(out.end(), {i00, i10, i11, i00, i11, i01});
        }
}

namespace {
template <typename T> void put(std::vector<u8> &b, size_t off, const T &v) { std::memcpy(b.data() + off, &v, sizeof(T)); }
size_t align16(size_t v) { return (v + 15) & ~size_t(15); }
}  // namespace

bool build_terrain_payload(const LandData &land, u32 world_form_id, int gx, int gy, f32 default_height,
                           const LtexResolver &resolve, std::vector<u8> &payload, TerrainBuildStats &st) {
    st = TerrainBuildStats();
    f32 h[kLandGrid * kLandGrid];
    for (int i = 0; i < kLandGrid * kLandGrid; i++) h[i] = land.has_heights ? land.heights[i] : default_height;
    f32 zmin = h[0], zmax = h[0];
    for (f32 v : h) { zmin = std::min(zmin, v); zmax = std::max(zmax, v); }
    st.z_min = zmin;
    st.z_max = zmax;

    // Quantisation: x/y local to the cell origin at 0.25 units (q = col*512, max 16384); z at a power-of-two
    // step >= 0.25 with a bias snapped to a multiple of 8 so shared edges between neighbouring cells
    // dequantise identically (VHGT heights are multiples of 8 whenever the offset is integral).
    f32 zbias = std::floor(zmin / 8.f) * 8.f;
    f32 zscale = 0.25f;
    while ((zmax - zbias) / zscale > 32767.f) zscale *= 2.f;
    const f32 ox = (f32)gx * OSK_CELL_SIZE, oy = (f32)gy * OSK_CELL_SIZE;

    std::vector<u16> idx;
    terrain_quad_indices(idx);

    const size_t vbytes = (size_t)kQuadVerts * 16;
    const size_t wbytes = align16((size_t)kQuadVerts * 4);
    size_t off = align16(sizeof(OskTerrainHeader));
    OskTerrainHeader hd{};
    hd.magic = OSK_TERRAIN_MAGIC;
    hd.version = OSK_WORLD_VERSION;
    hd.vertex_format = OSK_VF_TERRAIN;
    hd.world_form_id = world_form_id;
    hd.grid_x = (s16)gx;
    hd.grid_y = (s16)gy;
    hd.z_min = zmin;
    hd.z_max = zmax;
    hd.pos_scale[0] = 0.25f; hd.pos_scale[1] = 0.25f; hd.pos_scale[2] = zscale;
    hd.pos_bias[0] = ox; hd.pos_bias[1] = oy; hd.pos_bias[2] = zbias;
    for (int q = 0; q < 4; q++) {
        hd.quad[q].vertex_offset = (u32)off;
        off += vbytes;
        hd.quad[q].weight_offset = (u32)off;
        off += wbytes;
    }
    hd.index_offset = (u32)off;
    hd.index_count = (u32)idx.size();
    off += idx.size() * 2;
    payload.assign(align16(off), 0);

    for (int q = 0; q < 4; q++) {
        const int qx = (q & 1) * 16, qy = (q >> 1) * 16;
        const LandQuad &lq = land.quad[q];
        // Layers sorted by draw order.
        std::vector<const LandLayer *> layers;
        for (const auto &L : lq.layers) layers.push_back(&L);
        std::stable_sort(layers.begin(), layers.end(), [](const LandLayer *a, const LandLayer *b) { return a->layer < b->layer; });
        const bool sum_model = terrain_blend_sum();
        std::vector<LandLayer> merged;  // sum model: one entry per LTEX (opacities added, as Skyrim sums them)
        if (sum_model) {
            for (const LandLayer *L : layers) {
                LandLayer *m = nullptr;
                for (LandLayer &x : merged) if (x.ltex == L->ltex) m = &x;
                if (!m) { merged.push_back(*L); continue; }
                for (int v = 0; v < kQuadVerts; v++) m->opacity[v] += L->opacity[v];
            }
            layers.clear();
            for (const LandLayer &x : merged) layers.push_back(&x);
        }
        const size_t n = layers.size();
        // Effective weights e[i][v].
        std::vector<f32> e(n * kQuadVerts, 0.f), base(kQuadVerts, 1.f);
        for (int v = 0; v < kQuadVerts; v++) {
            f32 above = 1.f;
            if (sum_model) {
                for (size_t i = 0; i < n; i++) { e[i * kQuadVerts + v] = layers[i]->opacity[v]; above -= layers[i]->opacity[v]; }
                base[v] = above;
                continue;
            }
            for (size_t i = n; i-- > 0;) {
                f32 a = layers[i]->opacity[v];
                e[i * kQuadVerts + v] = a * above;
                above *= (1.f - a);
            }
            base[v] = above;
        }
        std::vector<std::pair<f32, size_t>> tot;
        for (size_t i = 0; i < n; i++) {
            f32 s = 0;
            for (int v = 0; v < kQuadVerts; v++) s += e[i * kQuadVerts + v];
            tot.push_back({s, i});
        }
        std::stable_sort(tot.begin(), tot.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        std::vector<size_t> keep;
        for (size_t k = 0; k < tot.size() && keep.size() < 4; k++) keep.push_back(tot[k].second);
        std::sort(keep.begin(), keep.end());  // draw order
        OskTerrainQuad &tq = hd.quad[q];
        st.slot_ltex[q][0] = lq.has_base ? lq.base_ltex : 0;
        for (size_t k = 0; k < keep.size(); k++) st.slot_ltex[q][1 + k] = layers[keep[k]]->ltex;
        for (size_t i = 0; i < n; i++)
            if (std::find(keep.begin(), keep.end(), i) == keep.end()) st.dropped_ltex[q].push_back(layers[i]->ltex);
        std::string bt = resolve(lq.has_base ? lq.base_ltex : 0);
        tq.layer_keys[0] = bt.empty() ? 0 : osk_path_key(bt.c_str());
        if (!bt.empty()) st.textures.push_back(bt);
        for (size_t k = 0; k < keep.size(); k++) {
            std::string t = resolve(layers[keep[k]]->ltex);
            tq.layer_keys[1 + k] = t.empty() ? 0 : osk_path_key(t.c_str());
            if (!t.empty()) st.textures.push_back(t);
        }
        tq.layer_count = (u8)(1 + keep.size());
        tq.dropped_layers = (u8)(n - keep.size());
        st.layer_count[q] = tq.layer_count;
        st.dropped_layers[q] = tq.dropped_layers;
        st.source_layers[q] = (int)n;

        for (int ly = 0; ly < kQuadGrid; ly++)
            for (int lx = 0; lx < kQuadGrid; lx++) {
                const int v = ly * kQuadGrid + lx;
                const int gi = (qy + ly) * kLandGrid + (qx + lx);
                u8 *vp = payload.data() + tq.vertex_offset + (size_t)v * 16;
                s16 pq[4];
                pq[0] = (s16)((qx + lx) * 512);
                pq[1] = (s16)((qy + ly) * 512);
                pq[2] = (s16)std::lround((h[gi] - zbias) / zscale);
                pq[3] = 0;
                std::memcpy(vp, pq, 8);
                s8 nn[4] = {0, 0, 127, 0};
                if (land.has_normals) { nn[0] = land.normals[gi * 3]; nn[1] = land.normals[gi * 3 + 1]; nn[2] = land.normals[gi * 3 + 2]; }
                std::memcpy(vp + 8, nn, 4);
                u8 cc[4] = {255, 255, 255, 255};
                if (land.has_colors) { cc[0] = land.colors[gi * 3]; cc[1] = land.colors[gi * 3 + 1]; cc[2] = land.colors[gi * 3 + 2]; }
                std::memcpy(vp + 12, cc, 4);
                // weights
                f32 sum = base[v];
                for (size_t k : keep) sum += e[k * kQuadVerts + v];
                u8 *wp = payload.data() + tq.weight_offset + (size_t)v * 4;
                int total = 0;
                if (sum_model) {  // raw opacities; a dropped layer's share falls to the base (1 - sum in terrain_f)
                    for (size_t k = 0; k < keep.size(); k++)
                        wp[k] = (u8)std::max(0L, std::min(255L, std::lround(e[keep[k] * kQuadVerts + v] * 255.f)));
                    continue;
                }
                for (size_t k = 0; k < keep.size(); k++) {
                    f32 w = sum > 1e-6f ? e[keep[k] * kQuadVerts + v] / sum : 0.f;
                    int iw = (int)std::lround(w * 255.f);
                    iw = std::max(0, std::min(255 - total, iw));
                    total += iw;
                    wp[k] = (u8)iw;
                }
            }
    }
    std::memcpy(payload.data() + hd.index_offset, idx.data(), idx.size() * 2);
    std::memcpy(payload.data(), &hd, sizeof hd);
    std::sort(st.textures.begin(), st.textures.end());
    st.textures.erase(std::unique(st.textures.begin(), st.textures.end()), st.textures.end());
    return true;
}

}  // namespace world
}  // namespace osk
