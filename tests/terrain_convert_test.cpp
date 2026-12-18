// Terrain converter parity (tools/oskc/terrain_convert.cpp): Skyrim's checkerboard triangle diagonals and the raw
// linear layer sum (base = 1 - sum, unclamped, no renormalisation). Synthetic LAND data only.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "core_check.h"
#include "terrain_convert.h"

using namespace osk::world;

static bool has(const u16 *t, u16 v) { return t[0] == v || t[1] == v || t[2] == v; }

int main() {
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
    printf("terrain convert tests ok\n");
    return 0;
}
