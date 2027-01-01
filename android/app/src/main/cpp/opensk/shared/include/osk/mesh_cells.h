/* v1.9 cell-range validation and coalescing shared by converter, resource loader, Vita submit and HOST. */
#ifndef OSK_MESH_CELLS_H
#define OSK_MESH_CELLS_H
#include "mesh.h"
#include <osk/le_begin.h>

/* NULL means absent or malformed; consumers retain the old cut path. Validate every level, including the base. */
static inline const OskMeshCellRange *osk_mesh_cell_table(const OskMeshHeader *h, u32 size) {
    if (!(h->flags & OSK_MESH_F_LODCELLS) || h->vertex_format == OSK_VF_SKINNED) return NULL;
    u32 off = h->reserved[0];
    if (!off || (off & 15u) || (u64)off + sizeof(OskMeshLodTable) > size) return NULL;
    const OskMeshLodTable *t = (const OskMeshLodTable *)((const u8 *)h + off);
    if (t->magic != OSK_MESH_LOD_MAGIC || t->level_count > OSK_MESH_MAX_LODS || t->submesh_count != h->submesh_count ||
        (!!t->level_count != !!(h->flags & OSK_MESH_F_LODS)) ||
        (u64)off + sizeof *t + (u64)t->level_count * t->submesh_count * sizeof(OskMeshLodRange) > size ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size) return NULL;
    u32 co = t->reserved[0];
    if (!co || (co & 15u) || (u64)co + (u64)(1u + t->level_count) * t->submesh_count * sizeof(OskMeshCellRange) > size)
        return NULL;
    const OskMeshCellRange *cells = (const OskMeshCellRange *)((const u8 *)h + co);
    const OskSubmesh *sm = (const OskSubmesh *)((const u8 *)h + h->submesh_offset);
    const OskMeshLodRange *lr = (const OskMeshLodRange *)(t + 1);
    for (u32 l = 0; l <= t->level_count; l++)
        for (u32 s = 0; s < t->submesh_count; s++) {
            const OskLeU32 *a = (const OskLeU32 *)(const void *)&cells[l * t->submesh_count + s];
            u32 first = l ? lr[(l - 1) * t->submesh_count + s].index_first : sm[s].index_first;
            u32 count = l ? lr[(l - 1) * t->submesh_count + s].index_count : sm[s].index_count;
            if ((u64)first + count > 0xFFFFFFFFu || a[0].v != first || a[16].v != first + count ||
                (u64)h->index_offset + (u64)a[16].v * 2u > size) return NULL;
            for (u32 c = 0; c < 16; c++)
                if (a[c].v > a[c + 1].v || a[c].v % 3u || a[c + 1].v % 3u) return NULL;
        }
    return cells;
}

/* Expand a covered-cell mask to nonempty contiguous uncovered index runs. At most 8 runs (16 cells).
 * Adjacent ranges separated only by empty cells also merge. out has room for 16 ranges. */
static inline u32 osk_mesh_cell_runs(const OskMeshCellRange *cells, u32 covered, OskMeshLodRange out[16], u32 *skipped) {
    const OskLeU32 *a = (const OskLeU32 *)(const void *)cells;
    u32 n = 0, skip = 0;
    for (u32 c = 0; c < 16; c++) {
        u32 count = a[c + 1].v - a[c].v;
        if (covered & (1u << c)) { skip += count; continue; }
        if (!count) continue;
        if (n && out[n - 1].index_first + out[n - 1].index_count == a[c].v) out[n - 1].index_count += count;
        else { out[n].index_first = a[c].v; out[n++].index_count = count; }
    }
    if (skipped) *skipped = skip / 3u;
    return n;
}
#include <osk/le_end.h>

#endif
