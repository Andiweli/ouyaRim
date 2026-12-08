// Static batching of small exterior references into per-cell batch meshes (Agent O1, contract v1.4 additions at the
// end of shared/include/osk/world.h: OSK_REFF_BATCHED, OskCellBatchTable/OskCellBatch, header word 38).
//
// Post-pass over a converted world pak: for every exterior OSKC cell, refs that pass the eligibility filter
// (static, small, opaque/alpha-test, no billboard/animated submesh, no effect/blend/decal material, not scripted or
// enable-parented when an ESM filter is given) are grouped per cell sub-square (split x split) and vertex format,
// their geometry is transformed to world space (relative to the batch centre) and re-quantised into one OSKM per
// group, one submesh per distinct material (byte-identical OskMaterial). The cell payload gets an OskCellBatch
// table appended and the merged refs get OSK_REFF_BATCHED. Only rendering is batched: the ref table (collision,
// activation, doors, lights, OSKX indices) is unchanged.
#pragma once

#include <osk/mesh.h>
#include <osk/world.h>

#include <functional>
#include <string>
#include <vector>

namespace osk {
namespace batch {

struct Options {
    f32 max_radius = 512.f;      // world-space bounding-sphere radius limit for a ref to be batched
    int split = 2;               // batches per cell side (2 = quadrants)
    int min_refs = 2;            // a group with fewer refs is left unbatched
    u32 max_tris_per_ref = 6000; // dense small props stay individual (their own culling is worth more)
    bool lod = true;             // build a simplified LOD mesh per batch (meshoptimizer)
    f32 lod_ratio = 0.35f;       // target index ratio of the LOD
    f32 lod_error = 0.02f;       // meshopt relative error limit
    f32 lod_distance = 6144.f;   // runtime switches to the LOD beyond this distance (stored per batch)
};

struct Stats {
    int cells = 0, cells_batched = 0, refs = 0, refs_eligible = 0, refs_batched = 0, batches = 0, submeshes = 0;
    int rejected_flags = 0, rejected_filter = 0, rejected_radius = 0, rejected_mesh = 0, rejected_material = 0,
        rejected_tris = 0, rejected_group = 0;
    int ref_draws_before = 0, ref_draws_after = 0; // submesh draws of the batched refs vs batch submeshes
    u64 tris = 0, lod_tris = 0, batch_bytes = 0, lod_bytes = 0;
};

struct MeshOut {
    u64 key = 0;
    std::vector<u8> bytes;
    std::string name;
};

// Returns the OSKM payload for a mesh key, or nullptr.
using MeshLookup = std::function<const std::vector<u8> *(u64 key)>;
// Extra per-ref veto (e.g. ESM: base type, scripts, enable parent). Return true to allow.
using RefFilter = std::function<bool(const OskCellRef &ref)>;

// Key of batch `index` of the cell (lod 0 = full detail, 1 = simplified).
u64 batch_mesh_key(u32 cell_form_id, u32 index, u32 lod);

// Removes a previous batching pass from a cell payload in place (truncates at the batch table, clears
// OSK_REFF_BATCHED, zeroes the header's batch word). Returns true if the payload had batch data.
bool strip_cell(std::vector<u8> &cell);

// Batches one cell payload (already stripped). On return `cell` holds the new payload (unchanged if nothing was
// batched) and `meshes` the batch meshes. Returns false on a malformed payload (cell untouched).
bool batch_cell(std::vector<u8> &cell, const MeshLookup &lookup, const RefFilter &filter, const Options &opt,
                std::vector<MeshOut> &meshes, Stats &st, std::string *err = nullptr);

// Validates the batch table of a cell payload (offsets, counts, ref indices, flags). Used by tests and the tool.
bool validate_cell(const std::vector<u8> &cell, std::string *err = nullptr);

}  // namespace batch
}  // namespace osk
