/* See mesh_cloud.h. */
#include "asset/mesh_cloud.h"

#include <stdlib.h>
#include <string.h>

#include <osk/skin.h>

#include <osk/mesh.h>

enum { AT_BONES = 24, AT_WEIGHTS = 28, STRIDE = 32, ENDS = 2 * OSK_CLOUD_AXES };

static u32 heaviest(const u8 *v) { /* the bone (of the submesh's palette) that moves this vertex most */
    u32 b = 0;
    for (u32 k = 1; k < 4; k++)
        if (v[AT_WEIGHTS + k] > v[AT_WEIGHTS + b]) b = k;
    return v[AT_BONES + b];
}

typedef struct End { f32 much[ENDS]; u32 v[ENDS]; int used; } End; /* the farthest vertex each way, and how far */
static void end_add(End *e, const u8 *v0, u32 i, const f32 scale[3]) {
    s16 q[3];
    memcpy(q, v0 + (size_t)i * STRIDE, sizeof q);
    const f32 x = (f32)q[0] * scale[0], y = (f32)q[1] * scale[1], z = (f32)q[2] * scale[2];
    const f32 d[OSK_CLOUD_AXES] = {x, y, z, x + y + z, x + y - z, x - y + z, y + z - x};
    for (int k = 0; k < OSK_CLOUD_AXES; k++) {
        if (!e->used || d[k] > e->much[k]) e->much[k] = d[k], e->v[k] = i;
        if (!e->used || d[k] < e->much[OSK_CLOUD_AXES + k]) e->much[OSK_CLOUD_AXES + k] = d[k], e->v[OSK_CLOUD_AXES + k] = i;
    }
    e->used = 1;
}

OskMeshCloud *osk_mesh_cloud_build(const void *payload, u32 size) {
    const u8 *pl = (const u8 *)payload;
    const OskMeshHeader *h = (const OskMeshHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION || !h->submesh_count ||
        h->vertex_format != OSK_VF_SKINNED || h->vertex_stride != STRIDE ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->vertex_offset + (u64)h->vertex_count * STRIDE > size || (u64)h->index_offset + (u64)h->index_count * 2u > size)
        return NULL;
    const OskSubmesh *sm = (const OskSubmesh *)(const void *)(pl + h->submesh_offset);
    const u8 *verts = pl + h->vertex_offset;
    u8 *of = (u8 *)malloc(h->vertex_count ? h->vertex_count : 1u); /* each vertex' bone */
    End *end = (End *)malloc(256 * sizeof(End));
    if (!of || !end) return free(of), free(end), (OskMeshCloud *)NULL;
    for (u32 i = 0; i < h->vertex_count; i++) of[i] = (u8)heaviest(verts + (size_t)i * STRIDE);
    u32 total = 0;
    for (u32 s = 0; s < h->submesh_count; s++) {
        if ((u64)sm[s].vertex_first + sm[s].vertex_count > h->vertex_count || (u64)sm[s].index_first + sm[s].index_count > h->index_count) {
            total = 0;
            break;
        }
        u32 n = 0;
        for (u32 i = 0; i < sm[s].vertex_count; i++)
            if (of[sm[s].vertex_first + i] >= n) n = of[sm[s].vertex_first + i] + 1u;
        total += n;
    }
    const u32 head = (u32)sizeof(OskMeshCloud) + (h->submesh_count + 1u + total + 1u) * 4u;
    OskMeshCloud *o = total ? (OskMeshCloud *)malloc(head + total * ENDS * 6u) : NULL;
    if (!o) return free(of), free(end), (OskMeshCloud *)NULL;
    o->submeshes = h->submesh_count, o->slots = total;
    f32 scale[3];
    for (int a = 0; a < 3; a++) scale[a] = o->scale[a] = h->pos_scale[a], o->bias[a] = h->pos_bias[a];
    u32 *slot = (u32 *)(void *)(o + 1), *at = slot + h->submesh_count + 1u, done = 0, points = 0;
    s16 *pt = (s16 *)(void *)(at + total + 1u);
    for (u32 s = 0; s < h->submesh_count; s++) {
        const u32 count = sm[s].vertex_count;
        const u8 *v0 = verts + (size_t)sm[s].vertex_first * STRIDE, *bone = of + sm[s].vertex_first;
        const u16 *ix = (const u16 *)(const void *)(pl + h->index_offset) + sm[s].index_first;
        u32 n = 0;
        slot[s] = done;
        for (u32 i = 0; i < count; i++)
            for (; n <= bone[i]; n++) end[n].used = 0;
        for (u32 i = 0; i < count; i++) end_add(&end[bone[i]], v0, i, scale);
        for (u32 t = 0; t + 2u < sm[s].index_count; t += 3u) { /* what lies between two bones belongs to one of them: no gaps */
            const u32 a = ix[t], b = ix[t + 1u], c = ix[t + 2u];
            if (a >= count || b >= count || c >= count || (bone[a] == bone[b] && bone[a] == bone[c])) continue;
            End *e = &end[bone[b] == bone[c] ? bone[b] : bone[a]];
            end_add(e, v0, a, scale), end_add(e, v0, b, scale), end_add(e, v0, c, scale);
        }
        for (u32 b = 0; b < n; b++) {
            at[done++] = points;
            for (int k = 0; end[b].used && k < ENDS; k++) {
                int again = 0;
                for (int j = 0; j < k; j++) again |= end[b].v[j] == end[b].v[k];
                if (!again) memcpy(pt + points++ * 3u, v0 + (size_t)end[b].v[k] * STRIDE, 6);
            }
        }
    }
    slot[h->submesh_count] = done;
    at[done] = points;
    free(of), free(end);
    o->bytes = head + points * 6u;
    OskMeshCloud *fit = (OskMeshCloud *)realloc(o, o->bytes);
    return fit ? fit : o;
}
