// Terrain occluder cells for osk-occmesh (osk/occmesh.h OskOccTerrainCell): a 5x5 coarse heightfield over one
// exterior cell, lowered until every coarse triangle lies below the fine terrain surface.
//
// The fine terrain is triangulated with Skyrim's alternating checkerboard diagonals, (x + y) & 1 (terrain_convert.cpp:
// even quads split SW-NE, odd quads SE-NW). The coarse grid's quads span 8 x 8 fine quads, so a coarse SW-NE diagonal
// runs through even fine quads only and a coarse SE-NW diagonal through odd ones: either coarse split follows fine
// edges, and the coarse surface is below the fine surface iff it is below every fine vertex. The lowering therefore
// tests the fine vertices against the coarse split the runtime rasterises (OccTerrainSplit).
#pragma once

#include <osk/types.h>

namespace oska {

enum class OccTerrainSplit {
    Fixed,         // every coarse quad SW-NE (00,10,11)+(00,11,01): the runtime's fixed k_terr_tris (engine/world/occ_neon.c)
    Checkerboard,  // coarse quad (qx + qy) & 1 split SE-NW, like the fine terrain
    Both,          // conservative under either split (default: stays valid if the runtime switches its index list)
};

// Fine-quad diagonal of Skyrim terrain: true = SE-NW ((x + y) odd), false = SW-NE.
inline bool terrain_quad_odd(int x, int y) { return ((x + y) & 1) != 0; }

// Height of the fine terrain surface at fine-grid coordinates (fx, fy) in [0, 32] (checkerboard triangulation).
float terrain_fine_height(const float H[33][33], float fx, float fy);

// Height of a coarse quad (qx, qy) at local u, v in [0, 1] for the given diagonal (odd = SE-NW).
float occ_coarse_height(const float C[5][5], int qx, int qy, float u, float v, bool odd);

// C = coarse heights (initialised by the caller, e.g. fine samples at multiples of 8 minus a margin); lowered in place
// until every coarse triangle (for `split`) lies at least `safety` below every fine vertex of its quad.
void occ_terrain_lower(const float H[33][33], float C[5][5], float safety, OccTerrainSplit split);

}  // namespace oska
