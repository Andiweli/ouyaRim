// T-O1: occluder boxes for one frame ref (osk/occluder.h): a triangle soup in the frame ref's object space (its own
// occluder triangles plus those of overlapping same-cell refs, each tagged with a ref id) -> validated boxes with
// their camera slab, keep-out AABB and contributor refs. Used by osk-occluders (main_occluders.cpp).
#pragma once

#include <osk/occluder.h>

#include <cstddef>
#include <vector>

namespace occb {

struct V3 {
    float x, y, z;
};

struct Tri {
    V3 a, b, c;
    V3 n;       // (b-a)x(c-a): points towards a viewer that sees the triangle counter-clockwise (the front)
    bool two;   // two-sided material
    u16 ref;    // caller's ref id (contributor tracking), < nrefs passed to build()
};

struct Params {
    float min_extent;     // frame geometry whose AABB is smaller than this (largest axis) gets no boxes; 256
    u32 max_res;          // voxels along the largest axis; 40
    float min_voxel;      // smallest voxel edge (units); 8
    u32 max_boxes;        // per frame ref; 4
    float min_box_frac;   // later boxes need this fraction of the first box's volume; 0.2
    u32 min_box_voxels;   // smallest box edge in voxels (before the half-voxel inset); 2
    int validate;         // ray validation (1)
};

struct Box {
    float min[3], max[3];
    float keep_min[3], keep_max[3];
    float cam_z_min, cam_z_max; // 3.4e38 = no upper limit
    float inset;
    u32 voxels;
    std::vector<u16> contrib;   // refs whose triangles blocked validation rays (sorted)
};

struct Info {
    u32 tris = 0;
    u32 grid[3] = {0, 0, 0};
    float voxel = 0.f;
    int cut_layer = -1;     // -1 = no cut
    int bottom_layer = 0;   // sealed bottom layers (0 = padding only)
    u32 rejected = 0;       // failed validations (each moves a face inward)
    u32 carved = 0;         // interior voxels removed by visibility carving
    u64 rays = 0;           // validation rays cast
    const char *skip = nullptr; // reason when no box is produced (static string)
};

void default_params(Params *p);
bool mesh_ok(const u8 *payload, size_t size);
// Appends the occluder triangles of an OSKM payload transformed by M (row-major 3x4, mesh -> frame space; mirrored
// transforms keep the front side), tagged with `ref`. With clip_mn/clip_mx, triangles whose AABB misses that box are
// skipped. mn/mx (optional) grow by the appended triangles. Returns the number appended.
u32 add_mesh(const u8 *payload, size_t size, const float M[12], u16 ref, const V3 *clip_mn, const V3 *clip_mx,
             std::vector<Tri> &out, V3 *mn, V3 *mx);
// Boxes inside the geometry around the frame AABB amn..amx (the voxel grid covers it plus one voxel; triangles
// outside the grid are ignored, which only makes validation stricter). nrefs bounds Tri::ref.
u32 build(const std::vector<Tri> &tris, V3 amn, V3 amx, u32 nrefs, const Params *p, std::vector<Box> &out, Info *info);

} // namespace occb
