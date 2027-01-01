/* See pak_native.h. */
#include "asset/pak_native.h"

#if OSK_BIG_ENDIAN
#include <osk/actorlod.h>
#include <osk/anim.h>
#include <osk/collision.h>
#include <osk/mesh.h>
#include <osk/particles.h>
#include <osk/physics.h>
#include <osk/records.h>
#include <osk/script.h>
#include <osk/sky.h>
#include <osk/world.h>

#include "game/collision.h"
#include "gfx/gfx_meshlod.h"

static int in(u32 size, u64 off, u64 count, u32 elem) { return off + count * elem <= size; }
static void swap16(u8 *p, u32 n) { osk_le16_copy(p, p, (size_t)n * 2u); }
static void swap32(u8 *p, u32 n) { osk_le32_copy(p, p, (size_t)n * 4u); }

/* s16 position[4], bytes, and (all but terrain) two half floats */
static void vertices(u8 *v, u32 n, u32 stride, int uv) {
    for (u32 i = 0; i < n; i++, v += stride) {
        swap16(v, 4);
        if (uv) swap16(v + 12, 2);
    }
}

static void mesh(u8 *p, u32 size) {
    const OskMeshHeader *h = (const OskMeshHeader *)p;
    if (h->version != OSK_MESH_VERSION || h->vertex_stride < 20u || h->vertex_format < OSK_VF_STATIC || h->vertex_format > OSK_VF_SKINNED ||
        !in(size, h->vertex_offset, h->vertex_count, h->vertex_stride) || !in(size, h->index_offset, h->index_count, 2))
        return;
    u32 n = h->index_count; /* the simpler versions' indices follow */
    const OskMeshLodTable *t = osk_meshlod_table(h, size);
    const OskMeshLodRange *r = t ? osk_meshlod_ranges(t) : NULL;
    for (u32 i = 0; r && i < (u32)t->level_count * h->submesh_count; i++)
        if (r[i].index_first + r[i].index_count > n && in(size, h->index_offset, (u64)r[i].index_first + r[i].index_count, 2))
            n = r[i].index_first + r[i].index_count;
    vertices(p + h->vertex_offset, h->vertex_count, h->vertex_stride, 1);
    swap16(p + h->index_offset, n);
}

static void terrain(u8 *p, u32 size) {
    const OskTerrainHeader *h = (const OskTerrainHeader *)p;
    const u32 n = OSK_TERRAIN_QUAD_VERTS * OSK_TERRAIN_QUAD_VERTS;
    if (size < sizeof *h || h->version != OSK_WORLD_VERSION || !in(size, h->index_offset, h->index_count, 2)) return;
    for (int q = 0; q < 4; q++)
        if (!in(size, h->quad[q].vertex_offset, n, 16)) return;
    for (int q = 0; q < 4; q++) vertices(p + h->quad[q].vertex_offset, n, 16, 0);
    swap16(p + h->index_offset, h->index_count);
}

/* where things stand: used all the time, and pointed at by what is drawn */
static void cell(u8 *p, u32 size) {
    const OskCellHeader *h = (const OskCellHeader *)p;
    if (size < sizeof *h || h->version != OSK_WORLD_VERSION || !in(size, h->ref_offset, h->ref_count, sizeof(OskCellRef))) return;
    OskCellRef *r = (OskCellRef *)(void *)(p + h->ref_offset);
    for (u32 i = 0; i < h->ref_count; i++) swap32((u8 *)r[i].world, 12), swap32((u8 *)r[i].sphere, 4);
    const u32 at = osk_cell_batch_table_offset(h);
    if (!at || !in(size, at, 1, sizeof(OskCellBatchTable))) return;
    const OskCellBatchTable *t = (const OskCellBatchTable *)(const void *)(p + at);
    if (t->magic != OSK_CELL_BATCH_MAGIC || !in(size, at + sizeof *t, t->batch_count, sizeof(OskCellBatch))) return;
    OskCellBatch *b = (OskCellBatch *)(void *)(p + at + sizeof *t);
    for (u32 i = 0; i < t->batch_count; i++) swap32((u8 *)b[i].world, 12), swap32((u8 *)b[i].sphere, 4);
}

static void skeleton(u8 *p, u32 size) {
    const OskSkelHeader *h = (const OskSkelHeader *)p;
    if (size < sizeof *h || h->total_size > size || !in(size, h->parent_offset, h->bone_count, 2) ||
        !in(size, h->name_hash_offset, h->bone_count, 4) || !in(size, h->bind_offset, h->bone_stride * 8u, 4))
        return;
    swap16(p + h->parent_offset, h->bone_count);
    swap32(p + h->name_hash_offset, h->bone_count);
    swap32(p + h->bind_offset, h->bone_stride * 8u);
}

static void clip(u8 *p, u32 size) {
    const OskAnimHeader *h = (const OskAnimHeader *)p;
    if (size < sizeof *h || h->total_size > size) return; /* (or something else that starts with 'OSKA') */
    const u32 rg = h->rot_groups, tg = h->trans_groups, sg = h->scale_groups;
    if (!in(size, h->rot_static_offset, h->rot_static_count, 2) || !in(size, h->rot_static_data, h->rot_static_count, 8) ||
        !in(size, h->trans_static_offset, h->trans_static_count, 2) || !in(size, h->trans_static_data, h->trans_static_count, 12) ||
        !in(size, h->scale_static_offset, h->scale_static_count, 2) || !in(size, h->scale_static_data, h->scale_static_count, 4) ||
        !in(size, h->rot_dyn_offset, rg, 8) || !in(size, h->trans_dyn_offset, tg, 8) || !in(size, h->scale_dyn_offset, sg, 8) ||
        !in(size, h->frames_offset, h->frame_count, h->frame_stride) || h->frame_stride < 32u * rg + 24u * tg + 8u * sg)
        return;
    swap16(p + h->rot_static_offset, h->rot_static_count);
    swap16(p + h->rot_static_data, h->rot_static_count * 4u);
    swap16(p + h->trans_static_offset, h->trans_static_count);
    swap32(p + h->trans_static_data, h->trans_static_count * 3u);
    swap16(p + h->scale_static_offset, h->scale_static_count);
    swap32(p + h->scale_static_data, h->scale_static_count);
    swap16(p + h->rot_dyn_offset, rg * 4u);
    swap16(p + h->trans_dyn_offset, tg * 4u);
    swap16(p + h->scale_dyn_offset, sg * 4u);
    for (u32 f = 0; f < h->frame_count; f++) swap16(p + h->frames_offset + (size_t)f * h->frame_stride, 16u * rg + 12u * tg + 4u * sg);
}

/* All of a shape is u32 and f32 but for its triangles; game/collision.c builds shapes of its own the same way, so here the
 * header and the nodes are turned as well. */
static void collision(u8 *p, u32 size) {
    for (;;) {
        OskColShape *s = (OskColShape *)(void *)p;
        if (size < sizeof *s) return;
        OskColShape h;
        osk_le32_copy(&h, s, sizeof h);
        if (h.magic != OSK_COLSHAPE_MAGIC || !in(size, h.node_offset, h.node_count, sizeof(OskColNode)) ||
            !in(size, h.vert_offset, h.vert_count, 12) || !in(size, h.index_offset, h.tri_count, 6))
            return;
        *s = h;
        swap32(p + h.node_offset, h.node_count * (u32)(sizeof(OskColNode) / 4u));
        swap32(p + h.vert_offset, h.vert_count * 3u);
        swap16(p + h.index_offset, h.tri_count * 3u);
        if (!h.ext_offset || !in(size, h.ext_offset, 1, sizeof(OskColShapeExt))) return;
        const OskColShapeExt *x = (const OskColShapeExt *)(p + h.ext_offset);
        if (x->magic != OSK_COLEXT_MAGIC) return;
        if (in(size, x->material_offset, x->material_count, 4)) swap32(p + x->material_offset, x->material_count);
        const u32 next = x->next_part_offset;
        if (!next || next >= size) return;
        p += next, size -= next;
    }
}

/* The key column only: the lists hold structs too. */
static void records(u8 *p, u32 size) {
    const OskRecTableHeader *h = (const OskRecTableHeader *)p;
    switch (h->rec_type) { /* string pools */
    case OSK_FOURCC('S', 'T', 'R', 'P'): case OSK_FOURCC('A', 'S', 'T', 'R'):
    case OSK_FOURCC('S', 'T', 'R', 'L'): case OSK_FOURCC('P', 'C', 'L', 'S'): return;
    default: break;
    }
    if (size >= sizeof *h && h->key_kind != 0xFFFFu && h->keys_offset >= sizeof *h && h->row_size && in(size, h->keys_offset, h->count, 4) &&
        in(size, h->rows_offset, h->count, h->row_size) && in(size, h->lists_offset, h->lists_count, 4))
        swap32(p + h->keys_offset, h->count);
}

/* What follows the bodies: corners, planes, the forms that never move. */
static void physics(u8 *p, u32 size) {
    const OskPhysHeader *h = (const OskPhysHeader *)p;
    if (size < sizeof *h || (h->version != 2u && h->version != OSK_PHYSICS_VERSION)) return;
    const u64 n = (u64)h->vert_count * 3u + (u64)h->plane_count * 4u + (h->version >= 3u ? (u64)h->fixed_base_count + h->fixed_ref_count : 0u);
    const u64 at = sizeof *h + (u64)h->body_count * sizeof(OskPhysBody);
    if (in(size, at, n, 4)) swap32(p + at, (u32)n);
}

static void sky(u8 *p, u32 size) {
    const OskSkyHeader *h = (const OskSkyHeader *)p;
    if (size < sizeof *h || !in(size, h->vertex_offset, h->vertex_count, OSK_SKY_VERTEX_STRIDE) || !in(size, h->index_offset, h->index_count, 2)) return;
    vertices(p + h->vertex_offset, h->vertex_count, OSK_SKY_VERTEX_STRIDE, 1);
    swap16(p + h->index_offset, h->index_count);
}

static void particles(u8 *p, u32 size) {
    const OskPsysHeader *h = (const OskPsysHeader *)p;
    if (size < sizeof *h || !in(size, h->point_offset, h->point_count, 16) || !in(size, h->uv_offset, h->uv_count, 8)) return;
    swap32(p + h->point_offset, h->point_count * 4u);
    swap16(p + h->uv_offset, h->uv_count * 4u);
    const OskPsysMore *m = (const OskPsysMore *)(p + h->more_offset);
    if (h->more_offset && in(size, h->more_offset, 1, sizeof *m) && in(size, m->key_offset, m->key_count, 8)) swap32(p + m->key_offset, m->key_count * 2u);
}

static void script_class(u8 *p, u32 size) {
    const OskScrClassHeader *h = (const OskScrClassHeader *)p;
    if (size >= sizeof *h && h->version == OSK_SCR_VERSION && in(size, h->code_off, h->code_words, 4)) swap32(p + h->code_off, h->code_words);
}

static void actorlod(u8 *p, u32 size) {
    const OskActorLodHeader *h = (const OskActorLodHeader *)p;
    if (size >= sizeof *h && in(size, h->index_offset, h->index_count, 2)) swap16(p + h->index_offset, h->index_count);
}

void osk_payload_native(void *payload, u32 size) {
    u8 *p = (u8 *)payload;
    if (size < 56u || ((uintptr_t)p & 3u)) return;
    switch (osk_le32_at(p, 0)) {
    case OSK_MESH_MAGIC: if (size >= sizeof(OskMeshHeader)) mesh(p, size); break;
    case OSK_TERRAIN_MAGIC: terrain(p, size); break;
    case OSK_CELL_MAGIC: cell(p, size); break;
    case OSK_SKEL_MAGIC: skeleton(p, size); break;
    case OSK_ANIM_MAGIC: clip(p, size); break;
    case OSK_COLSHAPE_MAGIC: collision(p, size); break;
    case OSK_ACTORLOD_MAGIC: actorlod(p, size); break;
    case OSK_RECORDS_MAGIC: records(p, size); break;
    case OSK_PHYSICS_MAGIC: /* the sky's models start with the same four letters */
        if (osk_le32_at(p, 4) == (OSK_SKY_VERSION | (u32)sizeof(OskSkyHeader) << 16)) sky(p, size);
        else physics(p, size);
        break;
    case OSK_PSYS_MAGIC: particles(p, size); break;
    case OSK_SCR_MAGIC_CLASS: script_class(p, size); break;
    default: break;
    }
}
#endif
