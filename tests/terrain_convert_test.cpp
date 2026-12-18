// Terrain converter parity (tools/oskc/terrain_convert.cpp): Skyrim's checkerboard triangle diagonals and the raw
// linear layer sum (base = 1 - sum, unclamped, no renormalisation), and the ATXT slot model with the loader's layer
// repair (004bee70 / 004b98c0 / 004b89e0). Synthetic LAND data only.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "oskc_world_builders.h"
#include "terrain_convert.h"

#include <osk/hash.h>

using namespace osk;
using namespace osk::world;

// ---- ATXT slots + repair, through parse_land on a synthetic plugin ----
static Bytes btxt(u32 ltex, u8 q) { Bytes b; put(b, ltex); b.push_back(q); b.push_back(0); put(b, (s16)-1); return sub("BTXT", b); }
static Bytes atxt(u32 ltex, u8 q, u16 layer) { Bytes b; put(b, ltex); b.push_back(q); b.push_back(0); put(b, layer); return sub("ATXT", b); }
static Bytes vtxt(const std::vector<std::pair<u16, f32>> &e) {
    Bytes b;
    for (auto &p : e) { put(b, p.first); put(b, (u16)0); put(b, p.second); }
    return sub("VTXT", b);
}
static Bytes vtxt_all(f32 op) {
    std::vector<std::pair<u16, f32>> e;
    for (u16 v = 0; v < kQuadVerts; v++) e.push_back({v, op});
    return vtxt(e);
}
static const LandLayer *layer_of(const LandQuad &q, u32 ltex) {
    for (const LandLayer &L : q.layers) if (L.ltex == ltex) return &L;
    return nullptr;
}

static void test_atxt_repair() {
    unsetenv("OSKC_TERRAIN_BLEND");
    Bytes ltex;
    for (u32 f = 0x200; f <= 0x20A; f++) ltex = cat({ltex, record("LTEX", 0, f, sub("TNAM", pod((u32)0x300)))});
    // LAND 0x900: an ATXT layer > 5 requests the repair of the whole record.
    Bytes r1 = cat({sub("DATA", pod((u32)0)),
                    // quad 0: layer 5 then layer 7 (clamped to 5): the second overwrites the texture and the vertex it
                    // lists; vertex 0 keeps the first ATXT's weight. Compaction moves the slot down to 0.
                    btxt(0x200, 0), atxt(0x201, 0, 5), vtxt({{0, 0.3f}, {1, 0.3f}}), atxt(0x202, 0, 7), vtxt({{1, 0.2f}}),
                    // quad 1: a dominant overlay (0.9 everywhere) swaps with the base; the old base keeps 1 - 0.9.
                    btxt(0x200, 1), atxt(0x203, 1, 0), vtxt_all(0.9f), atxt(0x204, 1, 1), vtxt({{5, 0.05f}}),
                    // quad 2: a form that is not an LTEX loses its slot.
                    btxt(0x200, 2), atxt(0x2FF, 2, 1), vtxt({{0, 1.f}}), atxt(0x205, 2, 2), vtxt({{0, 0.5f}}),
                    // quad 3: a negligible layer (mean opacity < 1e-4) is removed.
                    btxt(0x200, 3), atxt(0x206, 3, 0), vtxt({{0, 0.01f}}), atxt(0x207, 3, 1), vtxt({{0, 0.5f}})});
    // LAND 0x901: no repair request; quad 0 at most four overlays keeps its base even when an overlay dominates and
    // duplicate layer numbers overwrite; quad 1 with five distinct overlays is repaired (dominant overlay -> base).
    Bytes r2 = cat({sub("DATA", pod((u32)0)),
                    btxt(0x200, 0), atxt(0x201, 0, 1), vtxt({{0, 0.4f}}), atxt(0x202, 0, 1), vtxt({{1, 0.6f}}),
                    atxt(0x203, 0, 2), vtxt_all(0.9f),
                    btxt(0x200, 1), atxt(0x201, 1, 0), vtxt_all(0.8f), atxt(0x202, 1, 1), vtxt({{10, 0.1f}}),
                    atxt(0x203, 1, 2), vtxt({{11, 0.1f}}), atxt(0x204, 1, 3), vtxt({{12, 0.1f}}),
                    atxt(0x205, 1, 4), vtxt({{13, 0.1f}})});
    Bytes plugin = cat({tes4(0, {}), group(label_tag("LTEX"), 0, ltex),
                        group(label_tag("LAND"), 0, cat({record("LAND", 0, 0x900, r1), record("LAND", 0, 0x901, r2)}))});
    std::unique_ptr<esm::LoadOrder> lo(new esm::LoadOrder);
    std::string err;
    CHECK(lo->add_bytes("Base.esm", plugin, &err));
    CHECK(lo->build(&err));
    auto parse = [&](u32 fid, LandData &out) {
        const esm::Record *r = lo->winner(fid);
        esm::RecordData d;
        CHECK(r && lo->read(*r, d) && parse_land(*lo, *r, d, out, &err));
    };
    static LandData a, b;
    parse(0x900, a);

    const LandQuad &q0 = a.quad[0];
    CHECK(q0.layers.size() == 1 && q0.base_ltex == 0x200);
    if (q0.layers.size() == 1) {
        CHECK(q0.layers[0].ltex == 0x202 && q0.layers[0].layer == 0);
        CHECK_NEAR(q0.layers[0].opacity[0], 0.3f, 1e-6);  // survived the overwrite
        CHECK_NEAR(q0.layers[0].opacity[1], 0.2f, 1e-6);
    }
    const LandQuad &q1 = a.quad[1];
    CHECK(q1.has_base && q1.base_ltex == 0x203);
    const LandLayer *ob = layer_of(q1, 0x200);
    CHECK(ob && q1.layers.size() == 2 && ob->layer == 0);
    if (ob) {
        CHECK_NEAR(ob->opacity[0], 0.1f, 1e-5);   // 1 - 0.9
        CHECK_NEAR(ob->opacity[5], 0.05f, 1e-5);  // 1 - 0.9 - 0.05
    }
    const LandLayer *s1 = layer_of(q1, 0x204);
    CHECK(s1 && s1->layer == 1 && std::fabs(s1->opacity[5] - 0.05f) < 1e-6f);
    const LandQuad &q2 = a.quad[2];
    CHECK(q2.layers.size() == 1 && q2.layers[0].ltex == 0x205 && q2.layers[0].layer == 0 && q2.base_ltex == 0x200);
    const LandQuad &q3 = a.quad[3];
    CHECK(q3.layers.size() == 1 && q3.layers[0].ltex == 0x207 && q3.base_ltex == 0x200);

    parse(0x901, b);
    const LandQuad &p0 = b.quad[0];
    CHECK(p0.base_ltex == 0x200 && p0.layers.size() == 2);  // no repair: dominant 0x203 stays an overlay
    if (p0.layers.size() == 2) {
        CHECK(p0.layers[0].ltex == 0x202 && p0.layers[0].layer == 1);  // overwrote 0x201's slot
        CHECK_NEAR(p0.layers[0].opacity[0], 0.4f, 1e-6);
        CHECK_NEAR(p0.layers[0].opacity[1], 0.6f, 1e-6);
        CHECK(p0.layers[1].ltex == 0x203 && p0.layers[1].layer == 2);
    }
    const LandQuad &p1 = b.quad[1];
    CHECK(p1.base_ltex == 0x201 && p1.layers.size() == 5);
    const LandLayer *pb = layer_of(p1, 0x200);
    CHECK(pb && pb->layer == 0);
    if (pb) {
        CHECK_NEAR(pb->opacity[0], 0.2f, 1e-5);
        CHECK_NEAR(pb->opacity[10], 0.1f, 1e-5);
    }
    // payload: the dominant texture is now the exact base; the four strongest overlays are kept
    std::vector<u8> pay;
    TerrainBuildStats st;
    auto resolve = [](u32 lt) { return lt ? "textures/landscape/t" + std::to_string(lt) + ".dds" : std::string(); };
    CHECK(build_terrain_payload(b, 0x3C, 0, 0, 0.f, resolve, pay, st));
    const OskTerrainHeader *th = (const OskTerrainHeader *)pay.data();
    CHECK(th->quad[1].layer_keys[0] == osk_path_key("textures/landscape/t513.dds"));  // 0x201
    CHECK(th->quad[1].layer_count == 5 && th->quad[1].dropped_layers == 1);
    CHECK(st.slot_ltex[1][1] == 0x200);
}

static bool has(const u16 *t, u16 v) { return t[0] == v || t[1] == v || t[2] == v; }

int main() {
    test_atxt_repair();
    // ---- checkerboard diagonals: even quads SW-NE, odd quads SE-NW, all CCW from +Z ----
    std::vector<u16> idx;
    terrain_quad_indices(idx);
    CHECK(idx.size() == 16 * 16 * 6);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const u16 *q = &idx[(size_t)(y * 16 + x) * 6];
            const u16 sw = (u16)(y * 17 + x), se = (u16)(sw + 1), nw = (u16)(sw + 17), ne = (u16)(nw + 1);
            const bool both_diag = (has(q, sw) && has(q, ne)) && (has(q + 3, sw) && has(q + 3, ne));
            const bool both_anti = (has(q, se) && has(q, nw)) && (has(q + 3, se) && has(q + 3, nw));
            if ((x + y) & 1) CHECK(both_anti && !both_diag);
            else CHECK(both_diag && !both_anti);
            for (int t = 0; t < 2; t++) { // CCW: positive signed area in (x east, y north)
                const u16 *tr = q + t * 3;
                f32 px[3], py[3];
                for (int k = 0; k < 3; k++) px[k] = (f32)(tr[k] % 17), py[k] = (f32)(tr[k] / 17);
                const f32 area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]);
                CHECK(area > 0.f);
            }
        }

    // ---- raw linear sum: layer weights as authored, duplicates added, no renormalisation ----
    unsetenv("OSKC_TERRAIN_BLEND"); // default model
    static LandData land;
    land.quad[0].has_base = true;
    land.quad[0].base_ltex = 0x10;
    LandLayer a, b, c;
    a.ltex = 0x20, a.layer = 0;
    b.ltex = 0x30, b.layer = 1;
    c.ltex = 0x20, c.layer = 2; // same LTEX as a: merged by adding
    a.opacity[0] = 0.4f, b.opacity[0] = 0.4f;       // alpha-over would give a 0.24, b 0.4, base 0.36
    a.opacity[1] = 0.5f, c.opacity[1] = 0.25f;      // merged 0.75
    land.quad[0].layers = {a, b, c};
    std::vector<u8> pay;
    TerrainBuildStats st;
    auto resolve = [](u32 lt) { return lt ? "textures/landscape/t" + std::to_string(lt) + ".dds" : std::string(); };
    CHECK(build_terrain_payload(land, 0x3C, 0, 0, 0.f, resolve, pay, st));
    const OskTerrainHeader *th = (const OskTerrainHeader *)pay.data();
    CHECK(th->quad[0].layer_count == 3); // base + 2 merged LTEX
    const u8 *w = pay.data() + th->quad[0].weight_offset;
    CHECK(std::abs((int)w[0] - 102) <= 1 && std::abs((int)w[1] - 102) <= 1); // 0.4 / 0.4, not 0.24 / 0.4
    CHECK(std::abs((int)w[4] - 191) <= 1 && w[5] == 0);                     // 0.5 + 0.25
    const u16 *pi = (const u16 *)(pay.data() + th->index_offset);
    CHECK(pi[6] == 1 && pi[7] == 2 && pi[8] == 18); // quad (1,0): SE-NW split
    if (g_fail) { printf("%d of %d checks failed\n", g_fail, g_checks); return 1; }
    printf("terrain convert tests ok (%d checks)\n", g_checks);
    return 0;
}
