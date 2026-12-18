// Shared cell building blocks (exterior + interior): base-form classification, REFR decoding, OSKC payload
// serialisation and the OSKX side table (shared/include/osk/cell_ext.h). Owner: B3 (extracted from B2's
// world_convert.cpp so exteriors and interiors use one code path).
#pragma once

#include "esm_reader.h"
#include "world_convert.h"

#include <osk/cell_ext.h>

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/world.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace osk {
namespace cell {

enum BaseKind { BK_UNKNOWN, BK_RENDER, BK_MARKER, BK_NOMODEL_SKIP };

struct BaseInfo {
    u32 type = 0;
    std::string edid;
    u32 water = 0;              // ACTI WNAM (WATR form id)
    std::string model;          // normalised meshes/... ('' = none)
    u16 ref_flags = 0;
    BaseKind kind = BK_UNKNOWN;
    bool is_light = false;
    u32 light_radius = 0;
    u8 light_color[4] = {};
    u32 light_flags = 0;
    f32 light_fade = 1.f;
    s32 light_time = 0;
    f32 light_falloff = 1.f, light_fov = 90.f, light_near_clip = 0.f, light_flicker_period_inv = 0.f,
        light_intensity_amp = 0.f, light_movement_amp = 0.f;
};

bool type_has_world_model(u32 t);
bool model_looks_like_marker(const std::string &m);

// Lazily classified base forms (winning records only).
// Texture-swapped models (mesh_variants.h): base forms listed there use the variant's mesh path. Loaded once per run.
bool load_mesh_variants(const std::string &file);

class BaseCache {
public:
    explicit BaseCache(const esm::LoadOrder &lo) : lo_(lo) {}
    const BaseInfo *get(u32 form_id);

private:
    const esm::LoadOrder &lo_;
    std::unordered_map<u32, BaseInfo> bases_;
};

// One decoded REFR (all subrecords the cell builders use).
struct RefOut {
    OskCellRef r{};
    int gx = 0, gy = 0;
    const BaseInfo *base = nullptr;
    const esm::Record *rec = nullptr;
    bool has_light = false;
    OskCellLight light{};
    OskCellLightExt light_ext{};
    bool enable_parent = false;  // XESP present
    u32 enable_parent_form = 0;  // resolved parent ref (XESP @0)
    u8 enable_parent_flags = 0;  // XESP @4: 0x01 opposite, 0x02 pop in
    bool is_map_marker = false;
    std::string marker_name;
    u8 marker_type = 0;
    // XTEL
    bool has_tel = false;
    u32 tel_door = 0;            // resolved destination door REFR
    f32 tel_pos[3] = {}, tel_rot[3] = {};
    u32 tel_flags = 0;
    bool locked = false;         // XLOC present
    u8 lock_level = 0;           // XLOC @0
    u8 lock_flags = 0;           // XLOC @8
    u32 lock_key = 0;            // XLOC @4 (resolved KEYM form id)
    std::vector<std::pair<u32, u32>> linked_refs;  // XLKR: {keyword (0 = none), target ref}
    // rooms / portals / primitives
    bool has_prim = false;       // XPRM
    f32 prim_bounds[3] = {};
    u32 prim_type = 0;
    bool has_mbo = false;        // XMBO
    f32 mbo_bounds[3] = {};
    bool has_room = false;       // XRMR
    u32 room_lighting = 0;       // LNAM on a room marker
    std::vector<u32> linked_rooms;  // XLRM (resolved)
    bool has_portal = false;     // XPOD
    u32 portal_from = 0, portal_to = 0;
};

// Decode a REFR (already read into `d`). Returns false if it has no DATA. Position/rotation/scale/flags,
// world matrix, light (base radius + XRDS, base fade + XLIG), XTEL, XLOC, XPRM/XMBO/XRMR/XLRM/XPOD.
bool decode_ref(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, BaseCache &bases, RefOut &out);

// Global accumulators across cells (reports + needed lists).
struct Accum {
    std::map<std::string, int> base_type_hist, unknown_hist, nomodel_hist;
    int no_model_total = 0, unknown_total = 0, marker_total = 0, light_total = 0, estimated_total = 0;
    int enable_parent_total = 0, enable_parent_opposite = 0, enable_parent_same_cell = 0;
    std::set<std::string> meshes;
    std::string refs_csv;   // appended when want_csv
    bool want_csv = true;
};

// Serialise refs into an OSKC payload. `ch` must be pre-filled (magic, flags, ids, grid, lighting, water,
// editor id); bmin/bmax are the initial bounds (exterior: cell square, z inverted; interior: inverted box).
// Updates ch (counts, offsets, bounds) and per-cell stats. Each RefOut's r.mesh_index is set to the cell mesh
// table slot; ref_index_out[i] = index of refs[i] in the stored ref table (all refs are stored).
void serialize_cell(OskCellHeader &ch, std::vector<RefOut *> &refs, const world::MeshPakBounds &bounds,
                    f32 placeholder_radius, f32 bmin[3], f32 bmax[3], world::CellStats &cs, Accum &acc,
                    std::vector<u8> &out);

// Lighting: CELL XCLL + LTMP template resolution (Skyrim inherit bits). `d` = the CELL record data.
void resolve_lighting(const esm::LoadOrder &lo, const esm::Record &cell, const esm::RecordData &d, OskCellLighting &out,
                      std::string *note = nullptr);
// Decode a 92-byte XCLL / LGTM DATA block (layout identical, see osk/cell_ext.h) into `out`.
void decode_xcll(const u8 *p, u32 size, OskCellLighting &out);

// Cell record lookups for door destinations (CELL -> world/grid/interior), cached.
class CellIndex {
public:
    explicit CellIndex(const esm::LoadOrder &lo) : lo_(lo) {}
    struct Info {
        bool found = false, interior = false, persistent = false;
        u32 world = 0;
        int gx = 0, gy = 0;
        std::string edid;
    };
    const Info &get(u32 cell_form_id);

private:
    const esm::LoadOrder &lo_;
    std::unordered_map<u32, Info> cache_;
};

struct DoorStats {
    int links = 0, to_interior = 0, to_exterior = 0, unresolved = 0, persistent_dest = 0;
};

// Build the OSKX side table for a cell. refs = the serialised refs (same order as the OSKC ref table).
// Returns false (and leaves `out` empty) if the table would carry nothing and `always` is false.
bool build_cell_ext(const esm::LoadOrder &lo, CellIndex &cells, u64 cell_key, const OskCellHeader &ch,
                    const esm::Record *cell_rec, const esm::RecordData *cell_data, const OskCellLighting &lighting,
                    const std::vector<RefOut *> &refs, bool always, std::vector<u8> &out, DoorStats &ds,
                    std::vector<OskDoorLink> *links_out = nullptr);

inline u64 cell_ext_key(u64 cell_key) {
    return osk_synth_key(OSK_ASSET_RECORDS, OSK_CELLX_KIND, (u32)cell_key, (u32)(cell_key >> 32));
}
inline u64 interior_cell_key(u32 cell_form_id) { return osk_synth_key(OSK_ASSET_CELL, 0, cell_form_id, 0); }
inline u64 exterior_cell_key(u32 world, int gx, int gy) {
    return osk_synth_key(OSK_ASSET_CELL, world, (u32)(s32)gx, (u32)(s32)gy);
}

void appendf(std::string &s, const char *fmt, ...);

}  // namespace cell
}  // namespace osk
