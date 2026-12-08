#include "mock_submit.h"

#include <osk/mesh.h>
#include <osk/world.h>

#include <stdlib.h>
#include <string.h>

#define MS_MAX 65536

typedef struct MsObj {
    const u8 *payload;
    OskMaterialTextures *tex; /* material_count entries (mesh) */
    OskGpuTexture terr[4][5];
    u8 kind;                  /* 0 none, 1 mesh, 2 terrain */
} MsObj;

static MsObj g_obj[MS_MAX];

static void set_tex(MsObj *o, const OskMaterialTextures *tex) {
    const OskMeshHeader *h = (const OskMeshHeader *)o->payload;
    free(o->tex);
    o->tex = NULL;
    if (!tex || !h->material_count) return;
    o->tex = (OskMaterialTextures *)malloc(sizeof *tex * h->material_count);
    if (o->tex) memcpy(o->tex, tex, sizeof *tex * h->material_count);
}

void mock_submit_mesh(u32 h, const void *payload, const OskMaterialTextures *tex) {
    if (h >= MS_MAX) return;
    mock_submit_forget(h);
    g_obj[h].payload = (const u8 *)payload;
    g_obj[h].kind = 1;
    set_tex(&g_obj[h], tex);
}

void mock_submit_mesh_textures(u32 h, const OskMaterialTextures *tex) {
    if (h < MS_MAX && g_obj[h].kind == 1) set_tex(&g_obj[h], tex);
}

void mock_submit_terrain(u32 h, const void *payload, const OskGpuTexture lt[4][5]) {
    if (h >= MS_MAX) return;
    mock_submit_forget(h);
    g_obj[h].payload = (const u8 *)payload;
    g_obj[h].kind = 2;
    if (lt) memcpy(g_obj[h].terr, lt, sizeof g_obj[h].terr);
}

void mock_submit_forget(u32 h) {
    if (h >= MS_MAX) return;
    free(g_obj[h].tex);
    memset(&g_obj[h], 0, sizeof g_obj[h]);
}

typedef struct SortRec { u64 key; u32 idx; } SortRec;
static int cmp_rec(const void *a, const void *b) {
    const SortRec *x = (const SortRec *)a, *y = (const SortRec *)b;
    if (x->key != y->key) return x->key < y->key ? -1 : 1;
    return x->idx < y->idx ? -1 : x->idx > y->idx;
}

void mock_submit_frame(const OskDrawList *list, MockSubmitStats *out) {
    memset(out, 0, sizeof *out);
    if (!list || !list->count) return;
    static SortRec *rec;
    static u32 rec_cap;
    if (list->count > rec_cap) {
        free(rec);
        rec_cap = list->count * 2;
        rec = (SortRec *)malloc(sizeof *rec * rec_cap);
    }
    for (u32 i = 0; i < list->count; i++) { rec[i].key = list->items[i].sort_key; rec[i].idx = i; }
    qsort(rec, list->count, sizeof *rec, cmp_rec);
    s64 cur_prog = -1, cur_state = -1;
    u32 cur_tex[5] = {~0u, ~0u, ~0u, ~0u, ~0u};
    u64 cur_mat = ~0ull;
    for (u32 k = 0; k < list->count; k++) {
        const OskDrawItem *it = &list->items[rec[k].idx];
        if (it->mesh >= MS_MAX) continue;
        const MsObj *o = &g_obj[it->mesh];
        u32 tex[5] = {0, ~0u, ~0u, ~0u, ~0u};
        s64 prog, state = 0;
        u32 tris;
        u64 mat = ~0ull;
        if (o->kind == 2) {
            const OskTerrainHeader *th = (const OskTerrainHeader *)o->payload;
            if (it->submesh > 3) continue;
            prog = 1000;
            for (int l = 0; l < 5; l++) tex[l] = o->terr[it->submesh][l];
            tris = th->index_count / 3;
        } else if (o->kind == 1) {
            const OskMeshHeader *h = (const OskMeshHeader *)o->payload;
            if (it->submesh >= h->submesh_count) continue;
            const OskSubmesh *sm = (const OskSubmesh *)(o->payload + h->submesh_offset) + it->submesh;
            const OskMaterial *mt = sm->material < h->material_count
                                        ? (const OskMaterial *)(o->payload + h->material_offset) + sm->material
                                        : NULL;
            u32 flags = mt ? mt->flags : 0, sc = mt ? mt->shader_class : 0;
            prog = (s64)(sc | (h->vertex_format << 8) | (!!(flags & OSK_MAT_ALPHA_TEST) << 16) |
                         (!!(flags & OSK_MAT_ALPHA_BLEND) << 17) | (mt ? ((u32)mt->blend_src << 18 | (u32)mt->blend_dst << 22) : 0));
            state = (flags & (OSK_MAT_TWO_SIDED | OSK_MAT_NO_ZWRITE | OSK_MAT_DECAL)) | (!!(flags & OSK_MAT_ALPHA_BLEND) << 20);
            const OskMaterialTextures *t = o->tex && mt ? &o->tex[sm->material] : NULL;
            tex[0] = t ? t->diffuse : 0;
            if ((flags & OSK_MAT_NORMAL_MAP) || sc == OSK_SHADER_LIT_NM) tex[1] = t ? t->normal : 0;
            tris = sm->index_count / 3;
            mat = ((u64)it->mesh << 16) | it->submesh;
        } else {
            continue;
        }
        if (prog != cur_prog) { out->program_changes++; cur_prog = prog; cur_mat = ~0ull; }
        if (mat != ~0ull && mat != cur_mat) { out->material_binds++; cur_mat = mat; }
        if (state != cur_state) { out->state_changes++; cur_state = state; }
        for (int u = 0; u < 5; u++)
            if (tex[u] != ~0u && tex[u] != cur_tex[u]) {
                out->texture_binds++;
                out->terrain_binds += o->kind == 2;
                cur_tex[u] = tex[u];
            }
        if (o->kind == 2) out->terrain_draws++;
        else if (it->lod) { out->lod_draws++; out->lod_tris += tris; }
        else { out->ref_draws++; out->ref_tris += tris; }
        out->draws++;
        out->triangles += tris;
    }
}
