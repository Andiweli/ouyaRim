#include "mock_submit.h"
#include "vcache_stats.h"
#include "gfx/gfx_meshlod.h"
#include "gfx/gfx_governor.h"

#include <math.h>

#include <osk/mesh.h>
#include <osk/world.h>

#include <stdio.h>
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
    vcs_forget(h);
    free(g_obj[h].tex);
    memset(&g_obj[h], 0, sizeof g_obj[h]);
}

/* Program id interning: the approximate program value -> small id for the sort key (gfx uses 7 bits). */
static s64 g_prog_vals[128];
static u32 g_prog_n;
static u32 prog_id(s64 v) {
    for (u32 i = 0; i < g_prog_n; i++) if (g_prog_vals[i] == v) return i;
    if (g_prog_n < 128) { g_prog_vals[g_prog_n] = v; return g_prog_n++; }
    return 127;
}

static u64 fnv64(const void *d, size_t n, u64 h) {
    const u8 *b = (const u8 *)d;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

/* Sort/material model (E4, mirrors gfx_submit.c): OSK_MOCK_SORT=producer keeps the producer's keys and per-submesh
 * material blocks (the O1 model); default = gfx's re-key (program | diffuse | shared block, terrain by layer set)
 * with content-shared material blocks (meshes: material + dequantisation; terrain: one block per z step). */
static int mock_producer_sort(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("OSK_MOCK_SORT"); v = e && !strcmp(e, "producer"); }
    return v;
}

/* T-E6 per-mesh LOD (mirror of gfx_submit.c draw_mesh_lod; threshold OSK_MESH_LOD_PX, default 2.0 (T-LOD2), 0 = off) */
static const OskFrameView *g_view;
static OskMeshLodCache g_lod_cache;
void mock_submit_set_view(const OskFrameView *view) { g_view = view; }
static f32 mock_lod_px(void) {
    static f32 v = -1.f;
    if (v < 0.f) { const char *e = getenv("OSK_MESH_LOD_PX"); v = e ? (f32)atof(e) : 2.0f; }
    return v;
}
/* T-D1: OSK_LODBLK_OFF=1 = distant LOD blocks at full detail (mirror of OSK_GFX_DBG_LODBLK_LOD_OFF / gfx_lodblk_off) */
static int mock_lodblk_off(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("OSK_LODBLK_OFF"); v = e && *e == '1'; }
    return v;
}
static f32 mock_proj_scale(void) { return 272.0f / tanf(0.5f * (g_view->fov_y > 0.01f ? g_view->fov_y : 1.134f)); }
static u32 mock_mesh_lod_px(const OskDrawItem *it, const OskMeshHeader *h, const OskMeshLodTable *lt, f32 px) {
    if (!g_view || !lt || px <= 0.f) return 0;
    if (it->lod && mock_lodblk_off()) return 0;
    return osk_meshlod_select_cached(&g_lod_cache, it->world, it->mesh, lt->error, lt->level_count,
                                      osk_meshlod_k(it->world, h->sphere, g_view->cam_pos, mock_proj_scale()), px);
}
static u32 mock_mesh_lod(const OskDrawItem *it, const OskMeshHeader *h, const OskMeshLodTable *lt) {
    return mock_mesh_lod_px(it, h, lt, mock_lod_px());
}

/* T-SPIKE frame-cost governor (gfx/gfx_governor.h, same decisions as gfx_submit.c). OSK_GOVERNOR unset = on with the
 * defaults, "0" = off (pre-T-SPIKE), else "budget_ms [max_px [lod_max [min_px]]]" (mirror of gfx_governor.txt). */
static OskGov g_gov;
static int mock_gov_on(void) {
    static int v = -1;
    if (v < 0) {
        OskGovConfig c;
        osk_gov_defaults(&c);
        const char *e = getenv("OSK_GOVERNOR");
        if (e && *e) osk_gov_parse(&c, e);
        osk_gov_init(&g_gov, &c);
        v = c.budget_ms > 0.f;
        fprintf(stderr, "mock submit: frame-cost governor %s (budget %.1f ms, radius %.2f..%.2f px, LOD x%.2f max)\n",
                v ? "on" : "off", (double)c.budget_ms, (double)g_gov.cfg.min_px, (double)g_gov.cfg.max_px,
                (double)g_gov.cfg.lod_max);
    }
    return v;
}
const OskGovStats *mock_submit_governor(void) { return &g_gov.last; }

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
    static u8 *s_lv, *s_keep;
    static u32 rec_cap;
    if (list->count > rec_cap) {
        free(rec);
        free(s_lv);
        free(s_keep);
        rec_cap = list->count * 2;
        rec = (SortRec *)malloc(sizeof *rec * rec_cap);
        s_lv = (u8 *)malloc(rec_cap);
        s_keep = (u8 *)malloc(rec_cap);
    }
    /* T-SPIKE pass A (mirror of gfx_submit.c): per-mesh LOD level, projected radius, triangles -> governor */
    osk_gov_begin(&g_gov, mock_gov_on());
    static f32 *s_r;
    static u32 *s_tris, r_cap;
    if (list->count > r_cap) {
        free(s_r);
        free(s_tris);
        r_cap = rec_cap;
        s_r = (f32 *)malloc(sizeof *s_r * r_cap);
        s_tris = (u32 *)malloc(sizeof *s_tris * r_cap);
    }
    const f32 gov_lod = osk_gov_lod_px(&g_gov, mock_lod_px());
    for (u32 i = 0; i < list->count; i++) {
        const OskDrawItem *it = &list->items[i];
        s_lv[i] = 0;
        s_keep[i] = 0;
        s_r[i] = -1.f;
        if (it->mesh >= MS_MAX) continue;
        const MsObj *o = &g_obj[it->mesh];
        if (o->kind == 2) {
            if (it->submesh > 3) continue;
            s_tris[i] = ((const OskTerrainHeader *)o->payload)->index_count / 3;
        } else if (o->kind == 1) {
            const OskMeshHeader *h = (const OskMeshHeader *)o->payload;
            if (it->submesh >= h->submesh_count) continue;
            const OskSubmesh *sm = (const OskSubmesh *)(o->payload + h->submesh_offset) + it->submesh;
            const OskMeshLodTable *lt = osk_meshlod_table(h, 0xFFFFFFF0u);
            u32 lv = mock_mesh_lod_px(it, h, lt, gov_lod);
            s_lv[i] = (u8)lv;
            u32 tris = sm->index_count / 3;
            if (lv) tris = osk_meshlod_ranges(lt)[(lv - 1) * h->submesh_count + it->submesh].index_count / 3;
            s_tris[i] = tris;
            u32 pass = (u32)(it->sort_key >> OSK_SORT_PASS_SHIFT);
            if (g_view && (pass == OSK_PASS_OPAQUE || pass == OSK_PASS_ALPHA_TEST) && !it->lod && !it->bones)
                s_r[i] = h->sphere[3] * osk_meshlod_k(it->world, h->sphere, g_view->cam_pos, mock_proj_scale());
            if (lv && !tris) { s_keep[i] = 1; continue; } /* empty LOD level: no draw (counted as saved below) */
        } else {
            continue;
        }
        s_keep[i] = 2;
        osk_gov_add(&g_gov, s_r[i] >= 0.f, s_r[i], s_tris[i]);
    }
    osk_gov_resolve(&g_gov);
    for (u32 i = 0; i < list->count; i++)
        if (s_keep[i] == 2 && osk_gov_scale(&g_gov, s_r[i] >= 0.f, s_r[i], s_tris[i]) <= 0.f) s_keep[i] = 0;
    osk_gov_end(&g_gov);
    out->gov = g_gov.last;
    int producer = mock_producer_sort();
    u32 nrec = 0;
    for (u32 i = 0; i < list->count; i++) {
        const OskDrawItem *it = &list->items[i];
        if (!s_keep[i]) continue;
        u64 key = it->sort_key;
        u32 pass = (u32)(key >> OSK_SORT_PASS_SHIFT);
        if (!producer && pass < OSK_PASS_SKY && it->mesh < MS_MAX) {
            const MsObj *o = &g_obj[it->mesh];
            if (o->kind == 2 && it->submesh < 4) {
                const OskGpuTexture *t = o->terr[it->submesh];
                u32 l34 = (t[3] & 0x1FFFu) * 0x9E37u ^ (t[4] & 0x1FFFu);
                key = ((u64)pass << 60) | ((u64)prog_id(1000) << 53) | ((u64)(t[0] & 0x1FFFu) << 40) |
                      ((u64)(t[1] & 0x1FFFu) << 27) | ((u64)(t[2] & 0x1FFFu) << 14) | ((l34 ^ (l34 >> 14)) & 0x3FFFu);
            } else if (o->kind == 1) {
                const OskMeshHeader *h = (const OskMeshHeader *)o->payload;
                if (it->submesh < h->submesh_count) {
                    const OskSubmesh *sm = (const OskSubmesh *)(o->payload + h->submesh_offset) + it->submesh;
                    const OskMaterial *mt = sm->material < h->material_count
                                                ? (const OskMaterial *)(o->payload + h->material_offset) + sm->material
                                                : NULL;
                    u32 flags = mt ? mt->flags : 0, sc = mt ? mt->shader_class : 0;
                    s64 prog = (s64)(sc | (h->vertex_format << 8) | (!!(flags & OSK_MAT_ALPHA_TEST) << 16) |
                                     (!!(flags & OSK_MAT_ALPHA_BLEND) << 17) |
                                     (mt ? ((u32)mt->blend_src << 18 | (u32)mt->blend_dst << 22) : 0));
                    u32 diffuse = o->tex && mt ? o->tex[sm->material].diffuse : 0;
                    u64 mh = fnv64(h->pos_scale, sizeof h->pos_scale, fnv64(h->pos_bias, sizeof h->pos_bias, 1469598103934665603ull));
                    if (mt) mh = fnv64(mt, sizeof *mt, mh);
                    key = ((u64)pass << 60) | ((u64)prog_id(prog) << 53) | ((u64)(diffuse & 0x1FFFu) << 40) |
                          ((mh & 0x3FFFu) << 24) | (key & 0xFFFFFFu);
                }
            }
        }
        rec[nrec].key = key;
        rec[nrec].idx = i;
        nrec++;
    }
    qsort(rec, nrec, sizeof *rec, cmp_rec);
    /* gfx_submit.c terrain_greedy: each next terrain quadrant = the candidate among the next `window` (16; env
     * OSK_MOCK_TERRAIN_GREEDY overrides, 0 = whole run, -1 = off) that changes the fewest of the 5 units. */
    const char *greedy = getenv("OSK_MOCK_TERRAIN_GREEDY");
    int gwin = greedy && *greedy ? atoi(greedy) : 16;
    if (gwin >= 0 && !producer) {
        u32 win = (u32)gwin;
        u32 a = 0;
        while (a < nrec && (u32)(rec[a].key >> OSK_SORT_PASS_SHIFT) != OSK_PASS_TERRAIN) a++;
        u32 b = a;
        while (b < nrec && (u32)(rec[b].key >> OSK_SORT_PASS_SHIFT) == OSK_PASS_TERRAIN) b++;
        u32 cur[5] = {~0u, ~0u, ~0u, ~0u, ~0u};
        for (u32 i = a; i < b; i++) {
            u32 best = i, best_c = 99, lim = win && i + win < b ? i + win : b;
            for (u32 j = i; j < lim; j++) {
                const OskDrawItem *it = &list->items[rec[j].idx];
                const OskGpuTexture *t = g_obj[it->mesh].terr[it->submesh];
                u32 c = 0;
                for (int u = 0; u < 5; u++) c += t[u] != cur[u];
                if (c < best_c) { best_c = c; best = j; }
            }
            if (best != i) {
                SortRec pick = rec[best];
                memmove(&rec[i + 1], &rec[i], (best - i) * sizeof *rec);
                rec[i] = pick;
            }
            const OskDrawItem *it = &list->items[rec[i].idx];
            memcpy(cur, g_obj[it->mesh].terr[it->submesh], sizeof cur);
        }
    }
    s64 cur_prog = -1, cur_state = -1;
    u32 cur_tex[5] = {~0u, ~0u, ~0u, ~0u, ~0u};
    u64 cur_mat = ~0ull;
    /* T-D1: OSK_MOCK_DRAW_DUMP=<file.csv> writes the replayed draw list in submit order (every 30th frame, overwritten:
     * the file holds the last one, or one file per dump with %u in the path) for offline draw-count analysis (scripts/draw_dump_report.py). */
    static const char *dump_path;
    static int dump_init;
    static u32 dump_frame;
    if (!dump_init) { dump_init = 1; dump_path = getenv("OSK_MOCK_DRAW_DUMP"); }
    FILE *dump = NULL;
    if (dump_path && *dump_path && (dump_frame++ % 30u) == 29u) {
        char pth[512]; /* a "%u" in the path keeps every dump (frame number), else the file holds the last one */
        if (strstr(dump_path, "%u")) snprintf(pth, sizeof pth, dump_path, (unsigned)dump_frame);
        else snprintf(pth, sizeof pth, "%s", dump_path);
        dump = fopen(pth, "w");
        if (dump) fprintf(dump, "k,mesh,submesh,pass,kind,lod_block,mesh_lod,tris,full_tris,prog,state,tex0,tex1,mat,x,y,z,dist,radius,vertex_count,mat_flags,diffuse_key,tint\n");
    }
    for (u32 k = 0; k < nrec; k++) {
        const OskDrawItem *it = &list->items[rec[k].idx];
        if (it->mesh >= MS_MAX) continue;
        const MsObj *o = &g_obj[it->mesh];
        u32 tex[5] = {0, ~0u, ~0u, ~0u, ~0u};
        s64 prog, state = 0;
        u32 tris;
        u64 mat = ~0ull;
        u32 lv = 0;
        if (o->kind == 2) {
            const OskTerrainHeader *th = (const OskTerrainHeader *)o->payload;
            if (it->submesh > 3) continue;
            prog = 1000;
            for (int l = 0; l < 5; l++) tex[l] = o->terr[it->submesh][l];
            tris = th->index_count / 3;
            /* producer model: 4 private blocks per terrain; E4: one shared block per z step */
            if (producer) mat = ((u64)it->mesh << 16) | it->submesh;
            else { u32 zs; memcpy(&zs, &th->pos_scale[2], 4); mat = (1ull << 63) | zs; }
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
            const OskMeshLodTable *lt = osk_meshlod_table(h, 0xFFFFFFF0u);
            lv = s_lv[rec[k].idx]; /* pass A (T-D1: LOD blocks too, meshes_lodblk.osk; T-SPIKE: governor LOD multiplier) */
            if (lv) {
                const OskMeshLodRange *rg = &osk_meshlod_ranges(lt)[(lv - 1) * h->submesh_count + it->submesh];
                out->mesh_lod_tris_saved += tris - rg->index_count / 3;
                if (!rg->index_count) continue;
                out->mesh_lod_draws[lv - 1]++;
                tris = rg->index_count / 3;
            }
            if (producer) {
                mat = ((u64)it->mesh << 16) | it->submesh;
            } else { /* content-shared block: same material + dequantisation -> same block */
                mat = fnv64(h->pos_scale, sizeof h->pos_scale, fnv64(h->pos_bias, sizeof h->pos_bias, 1469598103934665603ull));
                if (mt) mat = fnv64(mt, sizeof *mt, mat);
                mat &= ~(1ull << 63);
            }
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
        if (dump) {
            const f32 *W = it->world;
            f32 wx = W ? W[3] : 0.f, wy = W ? W[7] : 0.f, wz = W ? W[11] : 0.f, rad = 0.f, full = (f32)tris;
            u32 vc = 0, mflags = 0;
            u64 dkey = 0;
            if (o->kind == 1) {
                const OskMeshHeader *h = (const OskMeshHeader *)o->payload;
                const OskSubmesh *sm = (const OskSubmesh *)(o->payload + h->submesh_offset) + it->submesh;
                if (sm->material < h->material_count) {
                    const OskMaterial *dm = (const OskMaterial *)(o->payload + h->material_offset) + sm->material;
                    mflags = dm->flags;
                    dkey = dm->diffuse_key;
                }
                f32 sc = W ? sqrtf(W[0] * W[0] + W[4] * W[4] + W[8] * W[8]) : 1.f;
                if (W) { /* sphere centre in world space */
                    wx += W[0] * h->sphere[0] + W[1] * h->sphere[1] + W[2] * h->sphere[2];
                    wy += W[4] * h->sphere[0] + W[5] * h->sphere[1] + W[6] * h->sphere[2];
                    wz += W[8] * h->sphere[0] + W[9] * h->sphere[1] + W[10] * h->sphere[2];
                }
                rad = h->sphere[3] * sc;
                full = (f32)(sm->index_count / 3);
                vc = h->vertex_count;
            }
            f32 dist = 0.f;
            if (g_view) {
                f32 dx = wx - g_view->cam_pos[0], dy = wy - g_view->cam_pos[1], dz = wz - g_view->cam_pos[2];
                dist = sqrtf(dx * dx + dy * dy + dz * dz);
            }
            fprintf(dump, "%u,%u,%u,%u,%u,%u,%u,%u,%.0f,%lld,%lld,%u,%u,%llx,%.0f,%.0f,%.0f,%.0f,%.1f,%u,%x,%llx,%02x%02x%02x%02x\n", k, it->mesh,
                    it->submesh, (u32)(rec[k].key >> OSK_SORT_PASS_SHIFT), o->kind, it->lod, lv, tris, (double)full,
                    (long long)prog, (long long)state, tex[0], tex[1], (unsigned long long)mat, (double)wx, (double)wy,
                    (double)wz, (double)dist, (double)rad, vc, mflags, (unsigned long long)dkey, it->tint[0], it->tint[1],
                    it->tint[2], it->tint[3]);
        }
        vcs_draw(it->mesh, o->kind, o->payload, it, lv);
        if (o->kind == 2) out->terrain_draws++;
        else if (it->lod) { out->lod_draws++; out->lod_tris += tris; }
        else { out->ref_draws++; out->ref_tris += tris; }
        out->draws++;
        out->triangles += tris;
    }
    if (dump) fclose(dump);
}

/* T-O1 occlusion oracle helpers */
const void *mock_submit_payload(u32 h, u32 *kind) {
    if (h >= MS_MAX || !g_obj[h].kind) { if (kind) *kind = 0; return NULL; }
    if (kind) *kind = g_obj[h].kind;
    return g_obj[h].payload;
}

u32 mock_submit_item_tris(const OskDrawItem *it) {
    if (it->mesh >= MS_MAX) return 0;
    const MsObj *o = &g_obj[it->mesh];
    if (o->kind == 2) return ((const OskTerrainHeader *)o->payload)->index_count / 3;
    if (o->kind != 1) return 0;
    const OskMeshHeader *h = (const OskMeshHeader *)o->payload;
    if (it->submesh >= h->submesh_count) return 0;
    const OskSubmesh *sm = (const OskSubmesh *)(o->payload + h->submesh_offset) + it->submesh;
    const OskMeshLodTable *lt = osk_meshlod_table(h, 0xFFFFFFF0u);
    u32 lv = mock_mesh_lod(it, h, lt); /* T-D1: LOD blocks too (meshes_lodblk.osk) */
    if (lv) return osk_meshlod_ranges(lt)[(lv - 1) * h->submesh_count + it->submesh].index_count / 3;
    return sm->index_count / 3;
}
