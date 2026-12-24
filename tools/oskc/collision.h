// Havok (bhk*) collision of Skyrim LE NIFs -> OSKH collision payload (engine/game OskColShape blobs,
// built by the runtime's own osk_colshape_build, + an OskColShapeExt trailer per part).
// Format: docs/collision/collision_format.h. Notes: docs/collision/README.md.
#pragma once

#include "nif.h"

#include <osk/types.h>

#include <map>
#include <string>
#include <vector>

namespace oska {

// Skyrim units per Havok unit (Skyrim LE; cf. bhkWorld scale 1/69.99124).
constexpr f32 kHavokScale = 69.99124f;

// SkyrimLayer ids (nif.xml "SkyrimLayer").
enum SkyrimLayer : u8 {
    SKL_UNIDENTIFIED = 0, SKL_STATIC = 1, SKL_ANIMSTATIC = 2, SKL_TRANSPARENT = 3, SKL_CLUTTER = 4,
    SKL_WEAPON = 5, SKL_PROJECTILE = 6, SKL_SPELL = 7, SKL_BIPED = 8, SKL_TREES = 9, SKL_PROPS = 10,
    SKL_WATER = 11, SKL_TRIGGER = 12, SKL_TERRAIN = 13, SKL_TRAP = 14, SKL_NONCOLLIDABLE = 15,
    SKL_CLOUD_TRAP = 16, SKL_GROUND = 17, SKL_PORTAL = 18, SKL_DEBRIS_SMALL = 19, SKL_DEBRIS_LARGE = 20,
    SKL_ACOUSTIC_SPACE = 21, SKL_ACTORZONE = 22, SKL_PROJECTILEZONE = 23, SKL_GASTRAP = 24,
    SKL_SHELLCASING = 25, SKL_TRANSPARENT_SMALL = 26, SKL_INVISIBLE_WALL = 27,
    SKL_TRANSPARENT_SMALL_ANIM = 28, SKL_WARD = 29, SKL_CHARCONTROLLER = 30, SKL_STAIRHELPER = 31,
    SKL_DEADBIP = 32, SKL_BIPED_NO_CC = 33, SKL_AVOIDBOX = 34, SKL_COLLISIONBOX = 35,
    SKL_CAMERASPHERE = 36, SKL_DOORDETECTION = 37, SKL_CONEPROJECTILE = 38, SKL_CAMERAPICK = 39,
    SKL_ITEMPICK = 40, SKL_LINEOFSIGHT = 41, SKL_PATHPICK = 42, SKL_CUSTOMPICK1 = 43,
    SKL_CUSTOMPICK2 = 44, SKL_SPELLEXPLOSION = 45, SKL_DROPPINGPICK = 46, SKL_COUNT = 47
};
const char *skyrim_layer_name(u32 layer);
// hkpMotion::MotionType (Havok 2010, as stored by Skyrim LE): verified from TESV.exe 0x00d34930
// (isDynamicMotion returns true iff motion in {1, 2, 3, 6}; 4=KEYFRAMED, 5=FIXED, 7=CHARACTER are non-dynamic).
enum : u8 {
    kMotionDynamic = 1,
    kMotionSphereInertia = 2,
    kMotionBoxInertia = 3,
    kMotionKeyframed = 4,
    kMotionFixed = 5,
    kMotionThinBoxInertia = 6,
    kMotionCharacter = 7
};
inline bool is_dynamic_motion(u8 m) { return (m >= kMotionDynamic && m <= kMotionBoxInertia) || m == kMotionThinBoxInertia; }
// Default player-solid layer set (see docs/collision/README.md for the rationale).
u64 default_solid_layers();

struct ColOptions {
    u64 solid_layers = default_solid_layers();  // bit i = SkyrimLayer i is kept
    bool keep_dynamic = false;     // also keep bodies with a dynamic motion type (pushable clutter, props)
    bool only_dynamic = false;     // physics: keep ONLY dynamic bodies, whatever their layer (ColSoup::bodies)
    bool include_hidden = true;    // collision objects whose owner node is hidden
    bool phantoms = true;          // bhkSPCollisionObject / bhkPCollisionObject phantoms (triggers, acoustic / actor
                                   // zones) -> ColSoup::phantom_* (never the solid soup)
    int round_segments = 8;        // sphere/capsule tessellation (around the axis)
};

// Flat triangle soup in mesh object space (Skyrim units), before welding.
struct ColSoup {
    std::vector<f32> verts;        // xyz per corner (3 corners per triangle)
    std::vector<u32> material;     // SkyrimHavokMaterial CRC per triangle
    std::vector<u8> layer;         // SkyrimLayer per triangle
    std::vector<u32> part;         // convex piece per triangle (a box, a sphere, a hull of a list shape...)
    // physics (only_dynamic): one entry per dynamic rigid body, its triangles = [tri_first, tri_first + tri_count)
    struct Body {
        u32 tri_first = 0, tri_count = 0;
        u8 layer = 0, motion = 0, quality = 0;
        f32 mass = 0, friction = 0.5f, restitution = 0.4f, lin_damp = 0, ang_damp = 0.05f;
        f32 com[3] = {0, 0, 0};    // object space (Skyrim units)
        f32 inertia[3] = {0, 0, 0}; // diagonal of the havok inertia tensor, kg * unit^2 (body frame)
        f32 rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; // body frame -> object space (rotation part)
        u32 material = 0;          // havok material CRC of its first triangle
        f32 skin = 0;              // the largest convex radius of its box / convex shapes (units): all a flat one is thick
    };
    std::vector<Body> bodies;
    // phantoms (ColOptions::phantoms): bhkSimpleShapePhantom shapes / bhkAabbPhantom boxes, object space, not solid
    std::vector<f32> phantom_verts;  // xyz per corner
    std::vector<u8> phantom_layer;   // SkyrimLayer of the phantom's havok filter, per triangle
};

struct ColStats {
    u32 objects = 0, bodies = 0, phantoms = 0, hidden_objects = 0, blend_objects = 0;
    u32 phantom_tris = 0;                    // triangles of converted phantoms (ColSoup::phantom_*)
    std::map<std::string, u32> shapes;       // shape block types met (count)
    std::map<std::string, u32> unsupported;  // shape/body/object types not converted (count)
    std::map<u32, u32> layer_tris_kept, layer_tris_dropped;  // SkyrimLayer -> triangles
    std::map<u32, u32> motion_types;
    std::map<u32, u32> layer_motion_tris;    // (layer << 8 | motion type) -> triangles (before filtering)         // bhkRigidBody motion type -> bodies
    std::map<u32, u32> materials;            // havok material CRC -> triangles kept
    u32 src_tris = 0;        // triangles produced before layer filtering
    u32 kept_tris = 0;       // after layer filter
    u32 degenerate = 0;      // zero-area triangles dropped
    u32 out_tris = 0, out_verts = 0, parts = 0;
    u32 size_mismatch = 0;   // bhk blocks whose consumed size != block size table
    std::vector<std::string> size_mismatch_types;
    std::vector<std::string> warnings;
    std::vector<std::string> object_desc;  // one line per collision object (debug / --dump)
    f32 min[3] = {0, 0, 0}, max[3] = {0, 0, 0};  // of the output (kept) triangles
    bool has_bounds = false;
};

// Walks NifFile::collisions (parse with NifParseOptions::collision) and emits triangles.
bool extract_collision(const NifFile &nif, const u8 *data, size_t size, const ColOptions &opt, ColSoup &out,
                       ColStats &st, std::string &err);
// Welds, drops degenerates, splits at 65535 vertices and builds the OSKH payload. Empty payload when
// there are no triangles (no error).
bool build_collision_payload(const ColSoup &soup, std::vector<u8> &payload, ColStats &st, std::string &err);
// NIF bytes -> payload (parse + extract + build).
bool convert_collision(const u8 *data, size_t size, const ColOptions &opt, std::vector<u8> &payload, ColStats &st,
                       std::string &err, NifFile *nif_out = nullptr);
// Same, plus the phantom payload (empty when the NIF has no phantom triangles).
bool convert_collision_phantoms(const u8 *data, size_t size, const ColOptions &opt, std::vector<u8> &payload,
                                std::vector<u8> &phantom_payload, ColStats &st, std::string &err, NifFile *nif_out = nullptr);

// Phantom (trigger) collision: the same OSKH part layout as the solid payload, built from ColSoup::phantom_*, every
// part's OskColShapeExt.flags carrying kColxPhantom, stored under phantom_collision_key(mesh key) so a runtime that only
// looks up osk_collision_key() never treats it as solid. (Mirror into shared/include/osk/collision.h as OSK_COLX_PHANTOM
// / osk_collision_phantom_key when the runtime consumes it.)
constexpr u32 kColxPhantom = 1u << 2;
u64 phantom_collision_key(u64 mesh_key);
bool build_phantom_payload(const ColSoup &soup, std::vector<u8> &payload, std::string &err);
// Structural validation of an OSKH payload (all parts). Empty string when valid.
std::string validate_oskh(const u8 *p, size_t n, u32 *total_tris = nullptr);
// Collision payload key for a mesh key (docs/collision/collision_format.h).
u64 collision_key(u64 mesh_key);

}  // namespace oska
