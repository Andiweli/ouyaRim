/* How far apart the vertices of the effect surfaces lie that take light (OSK_MAT_EFFECT_LIT): the mean longest edge of a submesh's
 * triangles, in the mesh's units. The renderer lights those with long triangles per pixel. Worked out where the payload is in cached
 * memory, on the IO thread: read back from the graphics memory it held the game up by 2 to 4 ms for each cloud bank. */
#ifndef OSK_ASSET_MESH_EDGE_H
#define OSK_ASSET_MESH_EDGE_H

#include <math.h>
#include <stdlib.h>

#include <osk/mesh.h>

static inline int osk_mesh_effect_lit(const OskMeshHeader *h, const OskMaterial *m) {
    return h->vertex_format != OSK_VF_SKINNED && (m->flags & OSK_MAT_EFFECT_LIT) && m->effect_lighting;
}

static inline f32 osk_mesh_edge(const OskMeshHeader *h, const u8 *base, const OskSubmesh *sm) {
    const u16 *ix = (const u16 *)(base + h->index_offset) + sm->index_first;
    const u8 *vb = base + h->vertex_offset + (size_t)sm->vertex_first * h->vertex_stride;
    f32 sum = 0.0f;
    const u32 tris = sm->index_count / 3u;
    for (u32 t = 0; t < tris; t++) {
        f32 p[3][3], most = 0.0f;
        for (int k = 0; k < 3; k++) {
            if (ix[t * 3u + (u32)k] >= sm->vertex_count) return 0.0f;
            const s16 *q = (const s16 *)(const void *)(vb + (size_t)ix[t * 3u + (u32)k] * h->vertex_stride);
            for (int a = 0; a < 3; a++) p[k][a] = (f32)q[a] * h->pos_scale[a];
        }
        for (int k = 0; k < 3; k++) {
            const f32 *u = p[k], *v = p[(k + 1) % 3];
            const f32 l = (u[0] - v[0]) * (u[0] - v[0]) + (u[1] - v[1]) * (u[1] - v[1]) + (u[2] - v[2]) * (u[2] - v[2]);
            if (l > most) most = l;
        }
        sum += sqrtf(most);
    }
    return tris ? sum / (f32)tris : 0.0f;
}

/* f32[submesh_count] of a whole OSKM payload (free() it), 0 for what takes no light; NULL = nothing in it does, or it is damaged. */
static inline f32 *osk_mesh_edges_build(const void *payload, u32 size) {
    const u8 *pl = (const u8 *)payload;
    const OskMeshHeader *h = (const OskMeshHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION || !h->submesh_count || h->vertex_format == OSK_VF_SKINNED ||
        h->vertex_stride < 8u || (h->index_offset & 1u) || (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > size ||
        (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > size || (u64)h->index_offset + (u64)h->index_count * 2u > size)
        return NULL;
    const OskSubmesh *sm = (const OskSubmesh *)(const void *)(pl + h->submesh_offset);
    const OskMaterial *mt = (const OskMaterial *)(const void *)(pl + h->material_offset);
    f32 *out = NULL;
    for (u32 i = 0; i < h->submesh_count; i++) {
        const OskSubmesh *s = &sm[i];
        if (s->material >= h->material_count || !osk_mesh_effect_lit(h, &mt[s->material]) || (u64)s->index_first + s->index_count > h->index_count ||
            (u64)s->vertex_first + s->vertex_count > h->vertex_count) continue;
        if (!out && !(out = (f32 *)calloc(h->submesh_count, sizeof *out))) return NULL;
        out[i] = osk_mesh_edge(h, pl, s);
    }
    return out;
}
#endif
