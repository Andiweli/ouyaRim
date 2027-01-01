/* OSAL reduced-detail levels of skinned meshes, v1 (T-ACTORLOD, 2026-12-10). CONTRACT FILE (additive: no existing
 * payload changes).
 *
 * Purpose: skinned meshes (actors, armour, FaceGen heads) never carry the v1.5 LOD levels of osk/mesh.h (header.reserved[0]
 * is their skin header), and re-publishing the actor paks would mean copying 190 MB to the Vita again. This sidecar adds
 * index-only levels next to the existing meshes: a level re-uses the mesh's vertices (bone indices and weights included).
 *
 * File: an ordinary OSKP pak (pak.h), normally `actorlod.osk`, with ONE entry per mesh:
 *   key  = osk_actorlod_key(mesh key), type = OSK_ASSET_ACTORLOD, never compressed
 * Payload (little-endian):
 *   OskActorLodHeader                                          (48 B)
 *   OskMeshLodTable                                            (24 B, osk/mesh.h v1.5: levels, errors)
 *   OskMeshLodRange ranges[level_count][submesh_count]         index_first counts u16 from `index_offset` (or, with
 *                                                              OSK_ACTORLOD_BASE, in the mesh's own index array)
 *   u16 indices[index_count]                                   @ index_offset (16-aligned), relative to the submesh's
 *                                                              vertex_first like the base indices
 * An empty range draws nothing: the inside of a mouth, or a piece whose triangles are in the range of an earlier submesh
 * with the same material and the same bone palette (that range's indices reach past the submesh's own vertices, into the
 * ones that follow it). So a level's submeshes must be drawn all or none, and all at the same level.
 *
 * Built offline by `osk-actorlod` from the actor paks (derived data, never committed).
 *
 * Runtime (engine/asset/resource.c): when a mesh is loaded and an entry exists, the GPU allocation gets
 * OSK_ALIGN_UP(mesh size, 16) + entry size bytes, the entry is read after the mesh (both async), then
 * osk_actorlod_attach() checks it, rebases its ranges IN PLACE to the mesh's own index_offset and sets the runtime-only
 * header flag OSK_MESH_F_ACTORLOD + reserved[1] (the OskMeshLodTable's payload offset). From there on the levels go the
 * same way as a static mesh's. A bad or stale entry is ignored (full detail, as without the file).
 *
 * Staleness: src_size = the mesh pak entry's size, src_hash = osk_actorlod_fingerprint of the mesh payload. It depends on
 * the mesh's CONTENT only, so a pak relayout (offsets move) does not make the sidecar stale. */
#ifndef OSK_ACTORLOD_H
#define OSK_ACTORLOD_H

#include "hash.h"
#include "mesh.h"
#include "pak.h"
#include "skin.h"
#include <osk/le_begin.h>

#define OSK_ACTORLOD_MAGIC OSK_FOURCC('O', 'S', 'A', 'L')
#define OSK_ACTORLOD_VERSION 1

/* OskMeshLodRange.index_first in the FILE: this bit = the range is in the mesh's own (base) index array, which a piece that
 * is not simplified at a level uses instead of a copy. */
#define OSK_ACTORLOD_BASE 0x80000000u

typedef struct OskActorLodHeader {
    u32 magic;          /* OSK_ACTORLOD_MAGIC */
    u16 version;        /* OSK_ACTORLOD_VERSION */
    u16 header_size;    /* sizeof(OskActorLodHeader) */
    u64 mesh_key;
    u64 src_hash;       /* osk_actorlod_fingerprint(mesh payload) */
    u32 src_size;       /* the mesh entry's size */
    u32 index_count;
    u32 index_offset;   /* from this header */
    u32 reserved[3];
} OskActorLodHeader;
OSK_STATIC_ASSERT(sizeof(OskActorLodHeader) == 48, "OskActorLodHeader size"); /* 16-aligned: the table follows */

static inline u64 osk_actorlod_key(u64 mesh_key) {
    return osk_synth_key(OSK_ASSET_ACTORLOD, (u32)mesh_key, (u32)(mesh_key >> 32), 0);
}

/* Content fingerprint of an OSKM payload: the header without the fields the runtime patches (flags, reserved), the
 * submesh table, and 16 vertices / 16 indices spread over the streams (more would be read back from CDRAM, which is
 * uncached). `size` bounds every read; 0 = not a usable mesh. */
static inline u64 osk_actorlod_fingerprint(const void *payload, u32 size) {
    const u8 *p = (const u8 *)payload;
    const OskMeshHeader *h = (const OskMeshHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->vertex_format != OSK_VF_SKINNED || h->vertex_stride != 32 ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->vertex_offset + (u64)h->vertex_count * 32u > size || (u64)h->index_offset + (u64)h->index_count * 2u > size)
        return 0;
    u64 x = osk_fnv1a64(p, 22, OSK_FNV64_OFFSET);            /* up to flags */
    x = osk_fnv1a64(p + 24, sizeof *h - 24 - 8, x);          /* bounds .. index_offset */
    x = osk_fnv1a64(p + h->submesh_offset, (size_t)h->submesh_count * sizeof(OskSubmesh), x);
    for (u32 i = 0; i < 16u && h->vertex_count && h->index_count; i++) {
        /* as in the file (asset/pak_native.h turns these two streams on a big-endian CPU) */
        u16 v[16], ix;
        memcpy(v, p + h->vertex_offset + (size_t)((u64)h->vertex_count * i / 16u) * 32u, sizeof v);
        memcpy(&ix, p + h->index_offset + (size_t)((u64)h->index_count * i / 16u) * 2u, sizeof ix);
        osk_le16_copy(v, v, 8), osk_le16_copy(v + 6, v + 6, 4), osk_le16_copy(&ix, &ix, 2);
        x = osk_fnv1a64(v, sizeof v, x);
        x = osk_fnv1a64(&ix, sizeof ix, x);
    }
    return x ? x : 1u;
}

/* Bytes the mesh allocation needs with an attached entry of `lod_size` bytes; *lod_off = where the entry goes. */
static inline u32 osk_actorlod_alloc_size(u32 mesh_size, u32 lod_size, u32 *lod_off) {
    *lod_off = OSK_ALIGN_UP(mesh_size, 16u);
    return *lod_off + lod_size;
}

/* Checks an OSAL entry against its mesh without changing anything. NULL = good, else the reason. Index values are not
 * checked (the same trust as a mesh's base indices); osk-actorlod checks them when it writes the file. */
static inline const char *osk_actorlod_check(const OskActorLodHeader *a, u32 lod_size, u64 mesh_key, const void *mesh,
                                             u32 mesh_size) {
    const OskMeshHeader *h = (const OskMeshHeader *)mesh;
    const OskMeshLodTable *t = (const OskMeshLodTable *)(a + 1);
    if (lod_size < sizeof *a + sizeof *t) return "truncated";
    if (a->magic != OSK_ACTORLOD_MAGIC || a->version != OSK_ACTORLOD_VERSION || a->header_size != sizeof *a ||
        t->magic != OSK_MESH_LOD_MAGIC)
        return "bad header";
    if (a->mesh_key != mesh_key) return "another mesh's entry";
    if (a->src_size != mesh_size || !a->src_hash || a->src_hash != osk_actorlod_fingerprint(mesh, mesh_size))
        return "stale (the mesh changed)";
    if (!t->level_count || t->level_count > OSK_MESH_MAX_LODS || t->submesh_count != h->submesh_count) return "bad table";
    const u32 nr = (u32)t->level_count * t->submesh_count;
    if ((a->index_offset & 15u) || a->index_offset < sizeof *a + sizeof *t + (u64)nr * sizeof(OskMeshLodRange) ||
        (u64)a->index_offset + (u64)a->index_count * 2u > lod_size)
        return "truncated";
    const OskMeshLodRange *r = (const OskMeshLodRange *)(t + 1);
    for (u32 i = 0; i < nr; i++) {
        const int base = (r[i].index_first & OSK_ACTORLOD_BASE) != 0;
        if (r[i].index_count % 3u ||
            (u64)(r[i].index_first & ~OSK_ACTORLOD_BASE) + r[i].index_count > (base ? h->index_count : a->index_count))
            return "bad index range";
    }
    for (u32 l = 0; l < t->level_count; l++)
        if (!(t->error[l] >= 0.0f) || (l && t->error[l] < t->error[l - 1])) return "bad errors";
    if ((h->flags & (OSK_MESH_F_LODS | OSK_MESH_F_LODCELLS | OSK_MESH_F_MATANIM)) || h->reserved[1]) return "reserved[1] in use";
    return NULL;
}

/* Attaches the entry at mesh + lod_off (see the top). Returns NULL on success, else the reason (mesh unchanged). */
static inline const char *osk_actorlod_attach(void *mesh, u32 mesh_size, u32 lod_off, u32 lod_size, u64 mesh_key) {
    OskMeshHeader *h = (OskMeshHeader *)mesh;
    OskActorLodHeader *a = (OskActorLodHeader *)((u8 *)mesh + lod_off);
    if ((lod_off & 15u) || lod_off < mesh_size) return "bad offset";
    const char *why = osk_actorlod_check(a, lod_size, mesh_key, mesh, mesh_size);
    if (why) return why;
    const u32 off = lod_off + a->index_offset - h->index_offset; /* the check bounds index_offset by mesh_size */
    if (off & 1u) return "bad offset";
    OskMeshLodTable *t = (OskMeshLodTable *)(a + 1);
    OskMeshLodRange *r = (OskMeshLodRange *)(t + 1);
    for (u32 i = 0; i < (u32)t->level_count * t->submesh_count; i++) {
        if (r[i].index_first & OSK_ACTORLOD_BASE) r[i].index_first &= ~OSK_ACTORLOD_BASE;
        else r[i].index_first += off / 2u;
    }
    h->reserved[1] = lod_off + (u32)sizeof *a;
    h->flags |= OSK_MESH_F_ACTORLOD;
    return NULL;
}

#include <osk/le_end.h>

#endif
