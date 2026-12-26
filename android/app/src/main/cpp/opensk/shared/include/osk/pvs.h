/* OSPV precomputed visibility v1 (T-PVS). Optional pak `pvs.osk`, one entry per worldspace:
 *   key = osk_synth_key(OSK_ASSET_PVS, world_form_id, 0, 0), type OSK_ASSET_PVS
 * Built by `osk-pvs` (tools/oskc/main_pvs.cpp) from the converted paks for the walled cities, where most of what is in
 * the view frustum stands behind houses and walls.
 *
 * Space is cut into view cells (view_xy x view_xy x view_z units, index = floor(pos / size)), each into 4 x 4 x 4
 * sub-voxels. A view exists only where a camera can be (around the navmesh, in sight of it). For a camera in a COVERED
 * sub-voxel (bit x + 4 y + 16 z of OskPvsView.covered) bit remap[b] of the view's set is 0 when object b was hidden from every
 * sample point of the view cell; anywhere else nothing is known and nothing may be culled.
 *   objects: OskPvsCell.first_bit + ref index (OSKC ref table) for every ref of the listed cells, then lod_count from
 *         lod_first_bit, one per OskWorldLodEntry of the world index.
 * Stale data: a cell's bits are valid only while ref_count and osk_pvs_refs_hash match the loaded cell; the LOD bits only
 * while lod_count and osk_pvs_lod_hash match the world index. Anything that does not match is never culled.
 *
 * Payload: OskPvsHeader, OskPvsCell[cell_count] sorted by (grid_y, grid_x), OskPvsView[view_count] sorted by (z, y, x),
 * u16 remap[bit_count], u8 sets[set_count][set_bytes = (var_count + 7) / 8] (equal sets shared). */
#ifndef OSK_PVS_H
#define OSK_PVS_H

#include "types.h"
#include "world.h"

#define OSK_PVS_MAGIC OSK_FOURCC('O', 'S', 'P', 'V')
#define OSK_PVS_VERSION 1

typedef struct OskPvsHeader {
    u32 magic;
    u16 version, header_size;
    u32 world_form_id;
    f32 view_xy, view_z;
    u32 cell_count, cell_offset; /* OskPvsCell[] */
    u32 view_count, view_offset; /* OskPvsView[] (8-byte aligned) */
    u32 set_count, set_offset, set_bytes;
    u32 bit_count;               /* objects */
    u32 remap_offset, var_count; /* u16 remap[bit_count]: object -> bit of a set, 0xFFFF = never hidden anywhere */
    u32 lod_first_bit, lod_count, lod_hash;
    u32 reserved[2];
} OskPvsHeader;
OSK_STATIC_ASSERT(sizeof(OskPvsHeader) == 80, "OskPvsHeader size");

typedef struct OskPvsCell {
    s16 grid_x, grid_y;
    u32 ref_count, first_bit, hash;
} OskPvsCell;
OSK_STATIC_ASSERT(sizeof(OskPvsCell) == 16, "OskPvsCell size");

typedef struct OskPvsView {
    s16 z, y, x;
    u16 reserved;
    u32 set, reserved2;
    u64 covered;
} OskPvsView;
OSK_STATIC_ASSERT(sizeof(OskPvsView) == 24, "OskPvsView size");

static inline u32 osk_pvs_mix(u32 h, u32 v) {
    h ^= v;
    h *= 0x01000193u;
    return h ^ (h >> 15);
}
static inline u32 osk_pvs_f2u(f32 f) {
    union { f32 f; u32 u; } x;
    x.f = f;
    return x.u;
}
static inline u32 osk_pvs_refs_hash(const OskCellRef *r, u32 n) {
    u32 h = 0x811C9DC5u;
    for (u32 i = 0; i < n; i++) {
        h = osk_pvs_mix(h, r[i].form_id);
        h = osk_pvs_mix(h, r[i].mesh_index);
        for (u32 k = 0; k < 3; k++) h = osk_pvs_mix(h, osk_pvs_f2u(r[i].world[k * 4u + 3u]));
    }
    return h;
}
static inline u32 osk_pvs_lod_hash(const OskWorldLodEntry *e, u32 n) {
    u32 h = 0x811C9DC5u;
    for (u32 i = 0; i < n; i++) {
        h = osk_pvs_mix(h, (u32)e[i].mesh_key);
        h = osk_pvs_mix(h, (u32)(e[i].mesh_key >> 32));
    }
    return h;
}

/* Binary search: the view cell at (x, y, z) indices, NULL when there is none. */
static inline const OskPvsView *osk_pvs_find(const OskPvsView *v, u32 n, s32 x, s32 y, s32 z) {
    u32 lo = 0, hi = n;
    while (lo < hi) {
        u32 m = (lo + hi) / 2u;
        s32 d = v[m].z != z ? v[m].z - z : v[m].y != y ? v[m].y - y : v[m].x - x;
        if (!d) return &v[m];
        if (d < 0) lo = m + 1u;
        else hi = m;
    }
    return 0;
}

#endif
