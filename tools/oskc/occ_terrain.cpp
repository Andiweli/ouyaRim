// See occ_terrain.h.
#include "occ_terrain.h"

#include <algorithm>
#include <cmath>

namespace oska {

static float tri_interp(float h00, float h10, float h01, float h11, float u, float v, bool odd) {
    if (!odd) {  // SW-NE: (00, 10, 11) for u >= v, (00, 11, 01) for u < v
        if (u >= v) return h00 + (h10 - h00) * u + (h11 - h10) * v;
        return h00 + (h11 - h01) * u + (h01 - h00) * v;
    }
    // SE-NW: (00, 10, 01) for u + v <= 1, (10, 11, 01) for u + v > 1
    if (u + v <= 1.f) return h00 + (h10 - h00) * u + (h01 - h00) * v;
    return h11 + (h01 - h11) * (1.f - u) + (h10 - h11) * (1.f - v);
}

float terrain_fine_height(const float H[33][33], float fx, float fy) {
    int x = std::min(31, std::max(0, (int)std::floor(fx))), y = std::min(31, std::max(0, (int)std::floor(fy)));
    float u = std::min(1.f, std::max(0.f, fx - (float)x)), v = std::min(1.f, std::max(0.f, fy - (float)y));
    return tri_interp(H[y][x], H[y][x + 1], H[y + 1][x], H[y + 1][x + 1], u, v, terrain_quad_odd(x, y));
}

float occ_coarse_height(const float C[5][5], int qx, int qy, float u, float v, bool odd) {
    return tri_interp(C[qy][qx], C[qy][qx + 1], C[qy + 1][qx], C[qy + 1][qx + 1], u, v, odd);
}

void occ_terrain_lower(const float H[33][33], float C[5][5], float safety, OccTerrainSplit split) {
    for (int iter = 0; iter < 64; iter++) {
        bool changed = false;
        for (int qy = 0; qy < 4; qy++)
            for (int qx = 0; qx < 4; qx++) {
                bool splits[2];
                int ns = 0;
                if (split == OccTerrainSplit::Fixed) splits[ns++] = false;
                else if (split == OccTerrainSplit::Checkerboard) splits[ns++] = terrain_quad_odd(qx, qy);
                else { splits[ns++] = false; splits[ns++] = true; }
                for (int si = 0; si < ns; si++) {
                    const bool odd = splits[si];
                    for (int dy = 0; dy <= 8; dy++)
                        for (int dx = 0; dx <= 8; dx++) {
                            const float u = (float)dx * 0.125f, v = (float)dy * 0.125f;
                            const float fine_z = H[qy * 8 + dy][qx * 8 + dx] - safety;
                            const float interp = occ_coarse_height(C, qx, qy, u, v, odd);
                            if (interp <= fine_z) continue;
                            // lower the corners of the triangle containing (u, v); lowering all three by `excess`
                            // lowers the plane by `excess` everywhere on that triangle
                            const float excess = interp - fine_z + 0.25f;
                            float &h00 = C[qy][qx], &h10 = C[qy][qx + 1], &h01 = C[qy + 1][qx], &h11 = C[qy + 1][qx + 1];
                            if (!odd) {
                                h00 -= excess;
                                h11 -= excess;
                                if (u >= v) h10 -= excess;
                                else h01 -= excess;
                            } else {
                                h10 -= excess;
                                h01 -= excess;
                                if (u + v <= 1.f) h00 -= excess;
                                else h11 -= excess;
                            }
                            changed = true;
                        }
                }
            }
        if (!changed) break;
    }
}

}  // namespace oska
