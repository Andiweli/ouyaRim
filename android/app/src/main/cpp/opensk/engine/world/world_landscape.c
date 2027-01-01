/* Tree LOD billboards (OSKB, OskWorldLodEntry kind 2) and cell water planes (OSKQ) for engine/world (W2).
 *
 * Tree LOD: every kind-2 block whose 4x4-cell square lies within cfg.tree_lod_cells of the camera is read (async,
 * staging heap) and turned into ONE synthetic OSKM mesh (world/synth_mesh.h, OSK_SYNTH_TREELOD): 4 vertices and 6
 * indices per tree, expanded to a camera-facing quad about world Z by treelod_v. Submesh 0 covers the whole block,
 * submesh 1 + c covers OskTreeLodCell c (instances are sorted by cell), so a block is one draw unless one of its
 * cells shows full-detail refs; then each remaining cell is its own draw and the detailed cells are skipped.
 * The payload is freed once the mesh exists (only the cell table is kept). GPU memory: 92 B per tree
 * (20 B x 4 vertices + 12 B indices), outside the residency budgets (gfx CDRAM pool).
 *
 * Water: ready exterior cells with OSK_CELLF_HAS_WATER draw a 4096^2 grid (8x8 quads) at water_height with the
 * cell's WATR type (OskCellHeader.water_form_id, else the world default); cells drawn as terrain alone (no OSKC loaded)
 * take both from cellwater.osk (osk/cellwater.h). One synthetic mesh per water type
 * (OSK_SYNTH_WATER, material env_mask_key = form id); gfx fills the water material from the OSKQ table
 * (osk_world_water_table -> osk_gfx_set_water_types, wired by the app). */
#include "core/frame.h"
#include "world/world_landscape.h"
#include "world/world_prop_int.h"

#include <math.h>
#include <string.h>

#include <osk/cellwater.h>
#include <osk/hash.h>
#include <osk/landscape.h>

#include "asset/asset_shim.h"
#include "world/synth_mesh.h"

#define TL_MAX_BLOCKS 160
#define TL_MAX_CELLS 32       /* cell ranges kept per block (Skyrim LE level-4 blocks have <= 16) */
#define TL_MAX_INST 16383     /* u16 indices: 4 vertices per tree */
#define TL_MAX_ATLAS 4
#define TL_MAX_INFLIGHT 2
#define TL_SUPER_CELLS 32     /* 32x32-cell merged far tree super-blocks (~12 for all of Skyrim -> 3-5 draws!) */
#define TL_MAX_SUPER 24
#define TL_SUPER_CHILD_MAX 64
#define TL_SUPER_INST_CAP 2400
#define WL_MAX_WATER_TYPES 64 /* types met in one world (Tamriel's table has 17); past it their planes are not drawn */
#define WL_MAX_WATER_DRAWS 96
#define WL_MAX_READY 160
#define WATER_GRID 8
/* Shoreline water: per-cell planes whose vertex alpha (water_f's depth d) is the real water depth over the terrain,
 * saturate((water z - ground z) / SHORE_DEPTH), so the water fades into the shore instead of ending in a hard opaque
 * edge. Built from the cell's OSKL heights (land vertex every 2 = 256 units) once per cell; cells deep everywhere keep
 * the shared plane, cells dry everywhere draw no water. */
#define SHORE_GRID 16
#define SHORE_CACHE 128 /* > WL_MAX_WATER_DRAWS (96) so coastal views (Solitude) never thrash the shoreline cache */
#define SHORE_DEPTH 256.0f
#define SHORE_INFLIGHT 2

enum { TB_FREE = 0, TB_READING, TB_PAYLOAD, TB_READY, TB_DYING, TB_FAILED };

typedef struct SuperTree {
    f32 pos[3];
    f32 hw, hh;
    f32 u0, v0, u1, v1;
} SuperTree;

typedef struct TreeSuper {
    s16 gx, gy;
    u8 state;
    u8 nchild;
    u8 next_child;
    u8 atlas;
    u32 child_entry[TL_SUPER_CHILD_MAX];
    u32 child_first[TL_SUPER_CHILD_MAX];
    u32 child_count[TL_SUPER_CHILD_MAX];
    u8 child_oct[TL_SUPER_CHILD_MAX];    /* 0..15: 8x8 octant (q = oct >> 2 is 16x16 quadrant 0..3) */
    u32 quad_first[4];                   /* contiguous tree range for each 16x16 quadrant */
    u32 quad_count[4];
    u32 oct_first[16];                   /* contiguous tree range for each 8x8 octant */
    u32 oct_count[16];
    u32 last_frame;
    u32 instances;
    f32 bmin[3], bmax[3];
    OskGpuMesh mesh;
    OskGpuTexture bound;                 /* atlas handle the mesh samples (rebound when the atlas mips change) */
} TreeSuper;

typedef struct TreeBlock {
    u8 state;
    u8 atlas;
    u16 ncell;
    u32 entry;              /* index into the world LOD table */
    OskStreamId stream;
    u8 *payload;
    u32 payload_size;
    OskGpuMesh mesh;
    u32 last_frame;
    u32 instances;
    f32 bmin[3], bmax[3];
    s16 cell_x[TL_MAX_CELLS], cell_y[TL_MAX_CELLS];
    u32 cell_inst[TL_MAX_CELLS];
    OskGpuTexture bound;    /* atlas handle the mesh samples: the handle changes on a mip upgrade / downgrade */
    OskLeU32 *refs;         /* copy of the payload's ref_form_id table (L.heap, nrefs entries), NULL = none */
    u32 nrefs;
    u32 hid_sig;            /* signature of the instances built hidden (disabled refs) */
    u32 last_egen;          /* last enable_gen verified for this block */
    u32 last_hgen;          /* last s_tree_hide_gen verified for this block */
    u8 gen_valid;           /* 1 = last_egen/last_hgen are populated */
    u8 refresh;             /* 1 = re-reading the payload to rebuild with the current enable states (mesh kept) */
} TreeBlock;

typedef struct ShoreCell {
    s16 gx, gy;
    u32 form;
    f32 z;
    u8 state;            /* 0 free, 1 terrain read in flight, 2 depths known, 3 no terrain */
    u8 kind;             /* state 2: 0 shore mesh, 1 deep everywhere (shared plane), 2 dry everywhere (no water) */
    u32 last;            /* L.frame when last drawn */
    OskStreamId id;
    u8 *buf;
    u32 size;
    OskGpuMesh mesh;
    OskGpuTexture bound;
    u8 alpha[(SHORE_GRID + 1) * (SHORE_GRID + 1)];
} ShoreCell;

typedef struct WaterType {
    u32 form;
    OskResTexture tex;
    OskGpuMesh mesh;
    OskGpuTexture bound; /* what the mesh samples: the texture's handle changes when its full mips arrive */
    u8 wait; /* no memory for its mesh: asked for again after so many updates */
} WaterType;

static struct {
    int init;
    OskWorldConfig cfg;
    const OskGpuApi *gpu;
    u8 *heap_mem;
    OskShimHeap *heap;
    /* world */
    const OskWorldHeader *hdr;
    const OskWorldLodEntry *lods;
    u32 world_form;
    int interior;
    u32 frame;
    f32 cam[3];
    /* tree LOD */
    TreeBlock blocks[TL_MAX_BLOCKS];
    u32 inflight;
    u64 atlas_key[TL_MAX_ATLAS];
    OskResTexture atlas_res[TL_MAX_ATLAS];
    u16 *tl_entry_block;    /* LOD entry -> block slot + 1 */
    u32 tl_entry_cap;
    /* far merged 16x16 tree super-blocks (active only when cfg.tree_far_cells > cfg.tree_lod_cells) */
    TreeSuper supers[TL_MAX_SUPER];
    u32 nsuper;
    u32 sb_build;           /* index of super-block currently assembling, or TL_MAX_SUPER */
    OskStreamId sb_stream;
    u8 *sb_payload;
    u32 sb_payload_size;
    u8 sb_payload_ready;
    u8 sb_dying;
    u64 sb_atlas_key;
    SuperTree *sb_trees;    /* temporary staging array on L.heap while assembling L.sb_build */
    u32 sb_tree_count;
    u32 trees_hidden;       /* tree LOD instances left out as disabled refs (built blocks / super-blocks, cumulative) */
    /* water */
    u8 *water_mem;
    const OskWaterHeader *water;
    OskStreamId water_req;  /* T-P4: table read in flight (streamed, not a sync read in the door transition) */
    u8 *water_req_mem;
    u32 water_req_world;
    WaterType wtypes[WL_MAX_WATER_TYPES];
    u32 nwtypes;
    f32 water_mats[WL_MAX_WATER_DRAWS][12];
    ShoreCell shore[SHORE_CACHE];
    u32 shore_inflight;     /* live shoreline terrain reads */
    u32 shore_orphans;      /* reads dropped after they started: their callbacks still come (they only free) */
    OskGpuMesh dead_meshes[64]; /* T-RTIDLE: shore meshes evicted during build_draws, freed in wl_update after RT sync */
    u32 ndead_meshes;
    u32 tl_refresh_cursor;  /* round-robin block whose enable states are re-checked this update */
    u32 tl_clean_egen;      /* enable_gen at which all ready tree blocks were verified up-to-date */
    u32 tl_clean_hgen;      /* s_tree_hide_gen at which all ready tree blocks were verified up-to-date */
    u8 tl_clean_valid;      /* 1 = skip per-frame tree_refresh_enable scan until egen/hgen changes */
    void *cw_mem;           /* cellwater.osk: water of the cells drawn as terrain alone */
    const OskCellWaterEntry *cw;
    u32 cw_count, patch_count;
    const OskWaterPatch *patch; /* in cw_mem, or patch_mem */
    OskWaterPatch *patch_mem;
} L;

/* ---------------------------------------------------------------- helpers */
static u64 sort_key(u32 pass, f32 dist, const OskFrameView *v) {
    f32 range = v->z_far > v->z_near ? v->z_far - v->z_near : 1.0f;
    f32 t = (dist - v->z_near) / range;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return ((u64)(pass & 0xFu) << OSK_SORT_PASS_SHIFT) | (u64)(u32)(t * 16777215.0f);
}

static int push(OskDrawList *out, OskWorldStats *st, u64 key, OskGpuMesh mesh, u16 sub, u8 pass, const f32 *world,
                u8 lod) {
    if (out->count >= out->capacity) {
        st->draws_overflow++;
        return 0;
    }
    OskDrawItem *it = &out->items[out->count++];
    memset(it->tint, 0, sizeof it->tint);
    memset(it->actor_tint, 0, sizeof it->actor_tint);
    it->sun_shade = 0; /* T-CHARS3 */
    it->lod_cell_mask = 0;
    it->snow = 0;
    it->sort_key = key;
    it->mesh = mesh;
    it->submesh = sub;
    it->pass = pass;
    it->lod = lod;
    it->world = world;
    it->bones = NULL;
    st->draws++;
    return 1;
}

static void default_material(OskMaterial *m) {
    memset(m, 0, sizeof *m);
    m->uv_scale[0] = m->uv_scale[1] = 1.0f;
    m->alpha = 1.0f;
}

/* ---------------------------------------------------------------- tree LOD */
static u32 atlas_slot(u64 key) {
    for (u32 i = 0; i < TL_MAX_ATLAS; i++)
        if (L.atlas_key[i] == key && L.atlas_res[i]) return i;
    for (u32 i = 0; i < TL_MAX_ATLAS; i++)
        if (!L.atlas_res[i]) {
            L.atlas_key[i] = key;
            L.atlas_res[i] = osk_res_texture_acquire(key, 1000.0f);
            return L.atlas_res[i] ? i : TL_MAX_ATLAS;
        }
    return TL_MAX_ATLAS;
}

static void block_release(u32 bi) {
    TreeBlock *b = &L.blocks[bi];
    if (b->refs) {
        oskshim_heap_free(L.heap, b->refs);
        b->refs = NULL;
        b->nrefs = 0;
    }
    if (b->state == TB_READING || (b->state == TB_READY && b->refresh && b->stream)) {
        if (osk_stream_cancel(b->stream) != 1) {
            if (b->mesh && L.gpu) L.gpu->mesh_destroy(L.gpu->user, b->mesh);
            b->mesh = 0;
            b->state = TB_DYING; /* freed by the read callback */
            if (L.tl_entry_block) L.tl_entry_block[b->entry] = 0;
            return;
        }
        L.inflight--;
    }
    if (b->mesh && L.gpu) L.gpu->mesh_destroy(L.gpu->user, b->mesh);
    if (b->payload) oskshim_heap_free(L.heap, b->payload);
    if (L.tl_entry_block && b->state != TB_DYING) L.tl_entry_block[b->entry] = 0;
    memset(b, 0, sizeof *b);
}

static void on_block_read(void *user, OskStreamId id, OskResult result, void *dst, u32 size) {
    (void)id;
    (void)dst;
    (void)size;
    TreeBlock *b = &L.blocks[(u32)(uintptr_t)user];
    L.inflight--;
    b->stream = 0;
    if (b->state == TB_DYING || result != OSK_OK) {
        int dying = b->state == TB_DYING;
        oskshim_heap_free(L.heap, b->payload);
        b->payload = NULL;
        if (dying) memset(b, 0, sizeof *b);
        else if (b->refresh) b->refresh = 0; /* refresh read failed: keep drawing the mesh it has */
        else b->state = TB_FAILED;
        return;
    }
    if (b->refresh) return; /* TB_READY keeps drawing its old mesh; tree_update rebuilds from b->payload */
    b->state = TB_PAYLOAD;
}

/* Event-driven per-tree-reference BTT hide table (REPORT_behaviour.md: tree LOD replacement is tracked per tree
 * reference when its full-detail 3D ref loads/unloads in an attached cell; ZERO per-frame overhead!). */
#define OSK_TREE_HIDE_CAP 1024u /* power of 2, open-addressed hash table, 0 heap alloc */
#define OSK_TREE_HIDE_TOMB 0xFFFFFFFFu
static u32 s_tree_hide_keys[OSK_TREE_HIDE_CAP];
static u32 s_tree_hide_count;
static u32 s_tree_hide_gen;

static u32 tree_hide_hash(u32 k) {
    k ^= k >> 16;
    k *= 0x7FEB352Du;
    k ^= k >> 15;
    return k & (OSK_TREE_HIDE_CAP - 1u);
}

void osk_world_tree_ref_set_hidden(u32 ref_form_id, int hidden) {
    if (!ref_form_id || ref_form_id == OSK_TREE_HIDE_TOMB) return;
    u32 idx = tree_hide_hash(ref_form_id);
    if (hidden) {
        s32 first_tomb = -1;
        for (u32 step = 0; step < OSK_TREE_HIDE_CAP; step++) {
            const u32 slot = (idx + step) & (OSK_TREE_HIDE_CAP - 1u);
            const u32 cur = s_tree_hide_keys[slot];
            if (cur == ref_form_id) return; /* already hidden */
            if (cur == OSK_TREE_HIDE_TOMB && first_tomb < 0) first_tomb = (s32)slot;
            if (cur == 0u) {
                const u32 put = first_tomb >= 0 ? (u32)first_tomb : slot;
                s_tree_hide_keys[put] = ref_form_id;
                s_tree_hide_count++;
                s_tree_hide_gen++;
                return;
            }
        }
        if (first_tomb >= 0) {
            s_tree_hide_keys[(u32)first_tomb] = ref_form_id;
            s_tree_hide_count++;
            s_tree_hide_gen++;
        }
    } else {
        if (!s_tree_hide_count) return;
        for (u32 step = 0; step < OSK_TREE_HIDE_CAP; step++) {
            const u32 slot = (idx + step) & (OSK_TREE_HIDE_CAP - 1u);
            const u32 cur = s_tree_hide_keys[slot];
            if (cur == 0u) return;
            if (cur == ref_form_id) {
                s_tree_hide_keys[slot] = OSK_TREE_HIDE_TOMB;
                if (s_tree_hide_count > 0u) s_tree_hide_count--;
                s_tree_hide_gen++;
                return;
            }
        }
    }
}

int osk_world_tree_ref_is_hidden(u32 ref_form_id) {
    if (!s_tree_hide_count || !ref_form_id || ref_form_id == OSK_TREE_HIDE_TOMB) return 0;
    u32 idx = tree_hide_hash(ref_form_id);
    for (u32 step = 0; step < OSK_TREE_HIDE_CAP; step++) {
        const u32 slot = (idx + step) & (OSK_TREE_HIDE_CAP - 1u);
        const u32 cur = s_tree_hide_keys[slot];
        if (cur == 0u) return 0;
        if (cur == ref_form_id) return 1;
    }
    return 0;
}

u32 osk_world_tree_ref_hidden_count(void) { return s_tree_hide_count; }

void osk_world_tree_ref_clear_hidden(void) {
    if (!s_tree_hide_count) return;
    memset(s_tree_hide_keys, 0, sizeof s_tree_hide_keys);
    s_tree_hide_count = 0u;
    s_tree_hide_gen++;
}

/* The parallel ref_form_id[instance_count] table of an OSKB payload (landscape.h), NULL when absent or out of range, or
 * when neither a ref state source nor per-tree hide entries exist. Read only while a block's mesh is built (once per
 * load or ref-state change), never per frame. */
static const OskLeU32 *tree_refs(const OskTreeLodHeader *h, u32 n) {
    if (!h->ref_offset || (h->ref_offset & 3) || (u64)h->ref_offset + (u64)h->instance_count * 4u > n) return NULL;
    if (!we_ref_state_known() && !s_tree_hide_count) return NULL;
    return (const OskLeU32 *)((const u8 *)h + h->ref_offset);
}
static int tree_ref_off(u32 form) {
    if (!form) return 0;
    if (s_tree_hide_count && osk_world_tree_ref_is_hidden(form)) return 1;
    return we_ref_state(form) == 1;
}
/* Signature of the hidden instances of a ref table (order-dependent FNV over hidden indices + count). */
static u32 tree_hid_sig(const OskLeU32 *refs, u32 n) {
    u32 h = 2166136261u, cnt = 0;
    if (!refs) return 0;
    for (u32 k = 0; k < n; k++)
        if (tree_ref_off(refs[k].v)) {
            h = (h ^ k) * 16777619u;
            cnt++;
        }
    return cnt ? h ^ cnt : 0;
}
u32 wl_tree_lod_hidden(void) { return L.trees_hidden; }

/* Validates the OSKB payload and builds the GPU mesh. 1 = done, 0 = retry later (atlas / GPU memory), -1 = bad. */
static int block_build(TreeBlock *b) {
    const OskTreeLodHeader *h = (const OskTreeLodHeader *)b->payload;
    u32 n = b->payload_size;
    if (n < sizeof *h || h->magic != OSK_TREELOD_MAGIC || h->version != OSK_TREELOD_VERSION ||
        (u64)h->type_offset + (u64)h->type_count * sizeof(OskTreeLodType) > n ||
        (u64)h->instance_offset + (u64)h->instance_count * sizeof(OskTreeLodInstance) > n ||
        (u64)h->cell_offset + (u64)h->cell_count * sizeof(OskTreeLodCell) > n || (h->type_offset & 3) ||
        (h->instance_offset & 3) || (h->cell_offset & 3))
        return -1;
    u32 ai = atlas_slot(h->atlas_key);
    if (ai >= TL_MAX_ATLAS) return -1;
    OskGpuTexture atlas = osk_res_texture_gpu(L.atlas_res[ai]);
    if (!atlas) {
        OskResState rs = osk_res_state(L.atlas_res[ai]);
        return rs == OSK_RES_FAILED ? -1 : 0;
    }
    const OskTreeLodType *types = (const OskTreeLodType *)(b->payload + h->type_offset);
    const OskTreeLodInstance *inst = (const OskTreeLodInstance *)(b->payload + h->instance_offset);
    const OskTreeLodCell *cells = (const OskTreeLodCell *)(b->payload + h->cell_offset);
    u32 ni = h->instance_count < TL_MAX_INST ? h->instance_count : TL_MAX_INST;
    const OskLeU32 *refs = tree_refs(h, n);
    u32 nc = 0;
    for (u32 c = 0; c < h->cell_count && nc < TL_MAX_CELLS; c++)
        if (cells[c].first < ni && cells[c].count) nc++;
    if (!ni) return -1;
    /* bounds over the billboards (recomputed: clamps to the instances actually used) */
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, max_hw = 1.0f;
    for (u32 k = 0; k < ni; k++) {
        const OskTreeLodInstance *t = &inst[k];
        if (t->type >= h->type_count) return -1;
        const OskTreeLodType *ty = &types[t->type];
        f32 sc = (f32)t->scale_q / 64.0f, hw = ty->width * sc * 0.5f, hh = ty->height * sc;
        if (hw > max_hw) max_hw = hw;
        f32 lo[3] = {t->pos[0] - hw, t->pos[1] - hw, t->pos[2]}, hi[3] = {t->pos[0] + hw, t->pos[1] + hw, t->pos[2] + hh};
        for (int a = 0; a < 3; a++) {
            if (lo[a] < mn[a]) mn[a] = lo[a];
            if (hi[a] > mx[a]) mx[a] = hi[a];
        }
    }
    u32 nsub = 1 + nc;
    OskSynthLayout lay = osk_synth_layout(nsub, 1, ni * 4, ni * 6);
    void *cookie = NULL;
    u8 *mem = (u8 *)L.gpu->mesh_alloc(L.gpu->user, lay.size, &cookie);
    if (!mem) return 0;
    OskMeshHeader *mh = (OskMeshHeader *)mem;
    osk_synth_header(mh, &lay, OSK_SYNTH_TREELOD, nsub, 1, ni * 4, ni * 6);
    f32 bias[3], scale[3], inv[3];
    for (int a = 0; a < 3; a++) {
        bias[a] = (mn[a] + mx[a]) * 0.5f;
        f32 half = (mx[a] - mn[a]) * 0.5f + 1.0f;
        scale[a] = half / 32767.0f;
        inv[a] = 1.0f / scale[a];
        mh->bounds_min[a] = mn[a];
        mh->bounds_max[a] = mx[a];
        mh->sphere[a] = bias[a];
        mh->pos_scale[a] = scale[a];
        mh->pos_bias[a] = bias[a];
    }
    f32 ex = mx[0] - mn[0], ey = mx[1] - mn[1], ez = mx[2] - mn[2];
    mh->sphere[3] = 0.5f * sqrtf(ex * ex + ey * ey + ez * ez);
    OskSubmesh *sm = (OskSubmesh *)(mem + lay.submesh_offset);
    memset(sm, 0, nsub * sizeof *sm);
    sm[0].vertex_count = ni * 4;
    sm[0].index_count = ni * 6;
    sm[0].flags = OSK_SUBMESH_BILLBOARD;
    memcpy(sm[0].sphere, mh->sphere, sizeof sm[0].sphere);
    b->ncell = 0;
    for (u32 c = 0; c < h->cell_count && b->ncell < nc; c++) {
        if (cells[c].first >= ni || !cells[c].count) continue;
        u32 cnt = cells[c].count;
        if (cells[c].first + cnt > ni) cnt = ni - cells[c].first;
        OskSubmesh *s = &sm[1 + b->ncell];
        s->vertex_first = cells[c].first * 4;
        s->vertex_count = cnt * 4;
        s->index_first = 0; /* indices are relative and identical for every run of quads */
        s->index_count = cnt * 6;
        s->flags = OSK_SUBMESH_BILLBOARD;
        s->sphere[0] = ((f32)cells[c].grid_x + 0.5f) * OSK_CELL_SIZE;
        s->sphere[1] = ((f32)cells[c].grid_y + 0.5f) * OSK_CELL_SIZE;
        s->sphere[2] = bias[2];
        s->sphere[3] = OSK_CELL_SIZE;
        b->cell_x[b->ncell] = cells[c].grid_x;
        b->cell_y[b->ncell] = cells[c].grid_y;
        b->cell_inst[b->ncell] = cnt;
        b->ncell++;
    }
    OskMaterial *mat = (OskMaterial *)(mem + lay.material_offset);
    default_material(mat);
    mat->diffuse_key = h->atlas_key;
    mat->flags = OSK_MAT_ALPHA_TEST | OSK_MAT_TWO_SIDED;
    mat->shader_class = OSK_SHADER_LOD;
    mat->alpha_ref = 128; /* B6: alpha-test ref 0.5 */
    mat->env_scale = max_hw;
    OskSynthVert *vt = (OskSynthVert *)(mem + lay.vertex_offset);
    u16 *ib = (u16 *)(mem + lay.index_offset);
    u32 hidden = 0, hid_h = 2166136261u;
    u32 build_egen = 0;
    const int have_egen = we_enable_gen(&build_egen);
    const u32 build_hgen = s_tree_hide_gen;
    for (u32 k = 0; k < ni; k++) {
        const OskTreeLodInstance *t = &inst[k];
        const OskTreeLodType *ty = &types[t->type];
        f32 sc = (f32)t->scale_q / 64.0f, hw = ty->width * sc * 0.5f, hh = ty->height * sc;
        f32 u0 = ty->uv_min[0] < 0 ? 0 : ty->uv_min[0], u1 = ty->uv_max[0] > 1 ? 1 : ty->uv_max[0];
        f32 v0 = ty->uv_min[1] < 0 ? 0 : ty->uv_min[1], v1 = ty->uv_max[1] > 1 ? 1 : ty->uv_max[1];
        u8 wq = (u8)(hw / max_hw * 255.0f + 0.5f);
        s16 qx = osk_synth_q16(t->pos[0], bias[0], inv[0]), qy = osk_synth_q16(t->pos[1], bias[1], inv[1]);
        s16 qz0 = osk_synth_q16(t->pos[2], bias[2], inv[2]), qz1 = osk_synth_q16(t->pos[2] + hh, bias[2], inv[2]);
        /* corners: 0 bottom-left, 1 bottom-right, 2 top-right, 3 top-left (uv_min.y = top of the tree) */
        static const s8 side[4] = {-127, 127, 127, -127};
        /* A disabled tree ref (initially disabled / disabled by a script, e.g. a burnt or cleared variant) keeps its slot
         * as a zero-area quad: the per-cell submesh ranges stay contiguous, so it costs no draw and no per-frame work. */
        const int off = refs && tree_ref_off(refs[k].v);
        if (off) {
            hid_h = (hid_h ^ k) * 16777619u;
            hidden++;
            qz1 = qz0;
            wq = 0;
        }
        const f32 cu[4] = {u0, u1, u1, u0}, cv[4] = {v1, v1, v0, v0};
        for (int j = 0; j < 4; j++) {
            OskSynthVert *o = &vt[k * 4 + (u32)j];
            o->pos[0] = qx;
            o->pos[1] = qy;
            o->pos[2] = j < 2 ? qz0 : qz1;
            o->pos[3] = 0;
            o->nrm[0] = off ? 0 : side[j];
            o->nrm[1] = 0;
            o->nrm[2] = 127;
            o->nrm[3] = 0;
            o->uv[0] = osk_f32_to_f16(cu[j]);
            o->uv[1] = osk_f32_to_f16(cv[j]);
            o->col[0] = o->col[1] = o->col[2] = 255;
            o->col[3] = wq;
        }
        u16 bse = (u16)(k * 4);
        u16 *q = &ib[k * 6];
        q[0] = bse;
        q[1] = (u16)(bse + 1);
        q[2] = (u16)(bse + 2);
        q[3] = bse;
        q[4] = (u16)(bse + 2);
        q[5] = (u16)(bse + 3);
    }
    OskMaterialTextures tex = {atlas, 0, 0, 0, 0};
    OskGpuMesh g = L.gpu->mesh_create(L.gpu->user, cookie, &tex);
    if (!g) {
        L.gpu->mesh_alloc_cancel(L.gpu->user, cookie);
        return -1;
    }
    if (b->mesh) L.gpu->mesh_destroy(L.gpu->user, b->mesh); /* refresh: the rebuilt mesh replaces the old one */
    b->mesh = g;
    b->atlas = (u8)ai;
    b->bound = atlas;
    b->instances = ni;
    L.trees_hidden += hidden;
    /* Keep the ref table (4 B per tree, only for payloads that have one) so a later Enable()/Disable() of a tree ref
     * is noticed by the round-robin check in tree_update and the block rebuilt. */
    if (refs && !b->refs) {
        b->refs = (OskLeU32 *)oskshim_heap_alloc(L.heap, ni * sizeof(u32));
        if (b->refs) {
            memcpy(b->refs, refs, ni * sizeof(u32));
            b->nrefs = ni;
        }
    }
    b->hid_sig = (b->refs && hidden) ? (hid_h ^ hidden) : 0u;
    b->last_egen = build_egen;
    b->last_hgen = build_hgen;
    b->gen_valid = (u8)(have_egen != 0);
    memcpy(b->bmin, mn, sizeof mn);
    memcpy(b->bmax, mx, sizeof mx);
    return 1;
}

static f32 block_dist_cells(const OskWorldLodEntry *e) {
    f32 cx = L.cam[0] / OSK_CELL_SIZE, cy = L.cam[1] / OSK_CELL_SIZE;
    f32 bx = (f32)e->grid_x, by = (f32)e->grid_y, lv = (f32)e->level;
    f32 dx = cx < bx ? bx - cx : cx > bx + lv ? cx - bx - lv : 0;
    f32 dy = cy < by ? by - cy : cy > by + lv ? cy - by - lv : 0;
    return sqrtf(dx * dx + dy * dy);
}

static f32 super_dist_cells(const TreeSuper *sb) {
    f32 cx = L.cam[0] / OSK_CELL_SIZE, cy = L.cam[1] / OSK_CELL_SIZE;
    f32 bx = (f32)sb->gx, by = (f32)sb->gy, lv = (f32)TL_SUPER_CELLS;
    f32 dx = cx < bx ? bx - cx : cx > bx + lv ? cx - bx - lv : 0;
    f32 dy = cy < by ? by - cy : cy > by + lv ? cy - by - lv : 0;
    return sqrtf(dx * dx + dy * dy);
}

static void super_build_abort(void) {
    if (L.sb_stream) {
        if (osk_stream_cancel(L.sb_stream) == 1) {
            L.inflight--;
            L.sb_stream = 0;
            if (L.sb_payload) { oskshim_heap_free(L.heap, L.sb_payload); L.sb_payload = NULL; }
        } else {
            L.sb_dying = 1;
        }
    } else if (L.sb_payload) {
        oskshim_heap_free(L.heap, L.sb_payload);
        L.sb_payload = NULL;
    }
    if (L.sb_trees) {
        oskshim_heap_free(L.heap, L.sb_trees);
        L.sb_trees = NULL;
    }
    L.sb_payload_ready = 0;
    L.sb_tree_count = 0;
    L.sb_atlas_key = 0;
    if (L.sb_build < L.nsuper && L.supers[L.sb_build].state == TB_READING)
        L.supers[L.sb_build].state = TB_FREE;
    L.sb_build = TL_MAX_SUPER;
}

static void super_release(u32 si) {
    TreeSuper *sb = &L.supers[si];
    if (L.sb_build == si) super_build_abort();
    if (sb->mesh && L.gpu) L.gpu->mesh_destroy(L.gpu->user, sb->mesh);
    sb->mesh = 0;
    sb->state = TB_FREE;
    sb->next_child = 0;
    sb->instances = 0;
    memset(sb->child_first, 0, sizeof sb->child_first);
    memset(sb->child_count, 0, sizeof sb->child_count);
}

static void on_super_read(void *user, OskStreamId id, OskResult result, void *dst, u32 size) {
    (void)user; (void)id; (void)dst; (void)size;
    L.inflight--;
    L.sb_stream = 0;
    if (L.sb_dying || result != OSK_OK) {
        if (L.sb_payload) { oskshim_heap_free(L.heap, L.sb_payload); L.sb_payload = NULL; }
        L.sb_dying = 0;
        if (result != OSK_OK && L.sb_build < L.nsuper) L.sb_payload_ready = 2; /* skip failed child */
        return;
    }
    L.sb_payload_ready = 1;
}

/* Append deterministically thinned trees from one 4x4 OSKB child into L.sb_trees. */
static void super_consume_child(TreeSuper *sb, u32 ci) {
    sb->child_first[ci] = L.sb_tree_count;
    sb->child_count[ci] = 0;
    if (!L.sb_payload || L.sb_payload_size < sizeof(OskTreeLodHeader)) return;
    const OskTreeLodHeader *h = (const OskTreeLodHeader *)L.sb_payload;
    u32 n = L.sb_payload_size;
    if (h->magic != OSK_TREELOD_MAGIC || h->version != OSK_TREELOD_VERSION ||
        (u64)h->type_offset + (u64)h->type_count * sizeof(OskTreeLodType) > n ||
        (u64)h->instance_offset + (u64)h->instance_count * sizeof(OskTreeLodInstance) > n ||
        (h->type_offset & 3) || (h->instance_offset & 3))
        return;
    if (!L.sb_atlas_key) L.sb_atlas_key = h->atlas_key;
    else if (L.sb_atlas_key != h->atlas_key) return;
    const OskTreeLodType *types = (const OskTreeLodType *)(L.sb_payload + h->type_offset);
    const OskTreeLodInstance *inst = (const OskTreeLodInstance *)(L.sb_payload + h->instance_offset);
    f32 dens = L.cfg.tree_far_density > 0.01f ? L.cfg.tree_far_density : 0.30f;
    if (dens > 1.0f) dens = 1.0f;
    const u32 thresh = (u32)(dens * 1024.0f + 0.5f);
    const u32 seed = ((u32)(s32)h->grid_x * 73856093u) ^ ((u32)(s32)h->grid_y * 19349663u);
    u32 added = 0;
    const OskLeU32 *refs = tree_refs(h, n);
    for (u32 k = 0; k < h->instance_count && L.sb_tree_count < TL_SUPER_INST_CAP; k++) {
        const OskTreeLodInstance *t = &inst[k];
        if (t->type >= h->type_count) continue;
        if (refs && tree_ref_off(refs[k].v)) { L.trees_hidden++; continue; } /* disabled tree ref (see block_build) */
        u32 hh = (k * 2654435761u) ^ seed;
        hh ^= hh >> 16;
        if ((hh & 1023u) >= thresh && !(k == 0 && h->instance_count <= 4)) continue;
        const OskTreeLodType *ty = &types[t->type];
        f32 sc = (f32)t->scale_q / 64.0f;
        SuperTree *o = &L.sb_trees[L.sb_tree_count++];
        o->pos[0] = t->pos[0];
        o->pos[1] = t->pos[1];
        o->pos[2] = t->pos[2];
        o->hw = ty->width * sc * 0.5f * 1.18f; /* slight width compensation keeps distant skylines lush at 30% density */
        o->hh = ty->height * sc;
        o->u0 = ty->uv_min[0] < 0 ? 0 : ty->uv_min[0];
        o->u1 = ty->uv_max[0] > 1 ? 1 : ty->uv_max[0];
        o->v0 = ty->uv_min[1] < 0 ? 0 : ty->uv_min[1];
        o->v1 = ty->uv_max[1] > 1 ? 1 : ty->uv_max[1];
        added++;
    }
    sb->child_count[ci] = added;
}

/* Finalize assembled L.sb_trees into one synthetic OSK_SYNTH_TREELOD mesh with submesh 0 = whole 16x16, 1+c = child c. */
static int super_finish_mesh(TreeSuper *sb) {
    u32 ni = L.sb_tree_count;
    if (!ni || !L.sb_atlas_key) return -1;
    u32 ai = atlas_slot(L.sb_atlas_key);
    if (ai >= TL_MAX_ATLAS) return -1;
    OskGpuTexture atlas = osk_res_texture_gpu(L.atlas_res[ai]);
    if (!atlas) return osk_res_state(L.atlas_res[ai]) == OSK_RES_FAILED ? -1 : 0;
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, max_hw = 1.0f;
    for (u32 k = 0; k < ni; k++) {
        const SuperTree *t = &L.sb_trees[k];
        if (t->hw > max_hw) max_hw = t->hw;
        f32 lo[3] = {t->pos[0] - t->hw, t->pos[1] - t->hw, t->pos[2]};
        f32 hi[3] = {t->pos[0] + t->hw, t->pos[1] + t->hw, t->pos[2] + t->hh};
        for (int a = 0; a < 3; a++) {
            if (lo[a] < mn[a]) mn[a] = lo[a];
            if (hi[a] > mx[a]) mx[a] = hi[a];
        }
    }
    u32 nsub = 21u; /* 0 = whole 32x32, 1..4 = four 16x16 quadrants, 5..20 = sixteen 8x8 octants */
    OskSynthLayout lay = osk_synth_layout(nsub, 1, ni * 4, ni * 6);
    void *cookie = NULL;
    u8 *mem = (u8 *)L.gpu->mesh_alloc(L.gpu->user, lay.size, &cookie);
    if (!mem) return 0;
    OskMeshHeader *mh = (OskMeshHeader *)mem;
    osk_synth_header(mh, &lay, OSK_SYNTH_TREELOD, nsub, 1, ni * 4, ni * 6);
    f32 bias[3], scale[3], inv[3];
    for (int a = 0; a < 3; a++) {
        bias[a] = (mn[a] + mx[a]) * 0.5f;
        f32 half = (mx[a] - mn[a]) * 0.5f + 1.0f;
        scale[a] = half / 32767.0f;
        inv[a] = 1.0f / scale[a];
        mh->bounds_min[a] = mn[a];
        mh->bounds_max[a] = mx[a];
        mh->sphere[a] = bias[a];
        mh->pos_scale[a] = scale[a];
        mh->pos_bias[a] = bias[a];
    }
    f32 ex = mx[0] - mn[0], ey = mx[1] - mn[1], ez = mx[2] - mn[2];
    mh->sphere[3] = 0.5f * sqrtf(ex * ex + ey * ey + ez * ez);
    OskSubmesh *sm = (OskSubmesh *)(mem + lay.submesh_offset);
    memset(sm, 0, nsub * sizeof *sm);
    sm[0].vertex_count = ni * 4;
    sm[0].index_count = ni * 6;
    sm[0].flags = OSK_SUBMESH_BILLBOARD;
    memcpy(sm[0].sphere, mh->sphere, sizeof sm[0].sphere);
    /* Children are sorted by 8x8 octant (0..15, where oct>>2 = 16x16 quadrant 0..3), so each quadrant & octant is contiguous. */
    for (u32 q = 0; q < 4u; q++) {
        u32 qf = ni, qe = 0;
        for (u32 c = 0; c < sb->nchild; c++) {
            if ((sb->child_oct[c] >> 2) != q || !sb->child_count[c]) continue;
            if (sb->child_first[c] < qf) qf = sb->child_first[c];
            if (sb->child_first[c] + sb->child_count[c] > qe) qe = sb->child_first[c] + sb->child_count[c];
        }
        sb->quad_first[q] = qe > qf ? qf : 0u;
        sb->quad_count[q] = qe > qf ? qe - qf : 0u;
        OskSubmesh *qs = &sm[1u + q];
        qs->vertex_first = sb->quad_first[q] * 4u;
        qs->vertex_count = sb->quad_count[q] * 4u;
        qs->index_first = 0;
        qs->index_count = sb->quad_count[q] * 6u;
        qs->flags = OSK_SUBMESH_BILLBOARD;
        qs->sphere[0] = ((f32)sb->gx + (q & 1u ? 24.0f : 8.0f)) * OSK_CELL_SIZE;
        qs->sphere[1] = ((f32)sb->gy + (q & 2u ? 24.0f : 8.0f)) * OSK_CELL_SIZE;
        qs->sphere[2] = bias[2];
        qs->sphere[3] = 12.0f * OSK_CELL_SIZE;
    }
    for (u32 o = 0; o < 16u; o++) {
        u32 of = ni, oe = 0;
        for (u32 c = 0; c < sb->nchild; c++) {
            if (sb->child_oct[c] != o || !sb->child_count[c]) continue;
            if (sb->child_first[c] < of) of = sb->child_first[c];
            if (sb->child_first[c] + sb->child_count[c] > oe) oe = sb->child_first[c] + sb->child_count[c];
        }
        sb->oct_first[o] = oe > of ? of : 0u;
        sb->oct_count[o] = oe > of ? oe - of : 0u;
        u32 q = o >> 2, so = o & 3u;
        OskSubmesh *os = &sm[5u + o];
        os->vertex_first = sb->oct_first[o] * 4u;
        os->vertex_count = sb->oct_count[o] * 4u;
        os->index_first = 0;
        os->index_count = sb->oct_count[o] * 6u;
        os->flags = OSK_SUBMESH_BILLBOARD;
        os->sphere[0] = ((f32)sb->gx + (q & 1u ? 16.0f : 0.0f) + (so & 1u ? 12.0f : 4.0f)) * OSK_CELL_SIZE;
        os->sphere[1] = ((f32)sb->gy + (q & 2u ? 16.0f : 0.0f) + (so & 2u ? 12.0f : 4.0f)) * OSK_CELL_SIZE;
        os->sphere[2] = bias[2];
        os->sphere[3] = 6.0f * OSK_CELL_SIZE;
    }
    OskMaterial *mat = (OskMaterial *)(mem + lay.material_offset);
    default_material(mat);
    mat->diffuse_key = L.sb_atlas_key;
    mat->flags = OSK_MAT_ALPHA_TEST | OSK_MAT_TWO_SIDED;
    mat->shader_class = OSK_SHADER_LOD;
    mat->alpha_ref = 128;
    mat->env_scale = max_hw;
    OskSynthVert *vt = (OskSynthVert *)(mem + lay.vertex_offset);
    u16 *ib = (u16 *)(mem + lay.index_offset);
    static const s8 side[4] = {-127, 127, 127, -127};
    for (u32 k = 0; k < ni; k++) {
        const SuperTree *t = &L.sb_trees[k];
        u8 wq = (u8)(t->hw / max_hw * 255.0f + 0.5f);
        s16 qx = osk_synth_q16(t->pos[0], bias[0], inv[0]), qy = osk_synth_q16(t->pos[1], bias[1], inv[1]);
        s16 qz0 = osk_synth_q16(t->pos[2], bias[2], inv[2]), qz1 = osk_synth_q16(t->pos[2] + t->hh, bias[2], inv[2]);
        const f32 cu[4] = {t->u0, t->u1, t->u1, t->u0}, cv[4] = {t->v1, t->v1, t->v0, t->v0};
        for (int j = 0; j < 4; j++) {
            OskSynthVert *o = &vt[k * 4 + (u32)j];
            o->pos[0] = qx;
            o->pos[1] = qy;
            o->pos[2] = j < 2 ? qz0 : qz1;
            o->pos[3] = 0;
            o->nrm[0] = side[j];
            o->nrm[1] = 0;
            o->nrm[2] = 127;
            o->nrm[3] = 0;
            o->uv[0] = osk_f32_to_f16(cu[j]);
            o->uv[1] = osk_f32_to_f16(cv[j]);
            o->col[0] = o->col[1] = o->col[2] = 255;
            o->col[3] = wq;
        }
        u16 bse = (u16)(k * 4);
        u16 *q = &ib[k * 6];
        q[0] = bse; q[1] = (u16)(bse + 1); q[2] = (u16)(bse + 2);
        q[3] = bse; q[4] = (u16)(bse + 2); q[5] = (u16)(bse + 3);
    }
    OskMaterialTextures tex = {atlas, 0, 0, 0, 0};
    OskGpuMesh g = L.gpu->mesh_create(L.gpu->user, cookie, &tex);
    if (!g) {
        L.gpu->mesh_alloc_cancel(L.gpu->user, cookie);
        return -1;
    }
    sb->mesh = g;
    sb->atlas = (u8)ai;
    sb->bound = atlas;
    sb->instances = ni;
    memcpy(sb->bmin, mn, sizeof mn);
    memcpy(sb->bmax, mx, sizeof mx);
    return 1;
}

static void tree_super_update(void) {
    if (!L.nsuper || !(L.cfg.tree_far_cells > L.cfg.tree_lod_cells)) return;
    const f32 want = L.cfg.tree_far_cells, keep = L.cfg.tree_far_cells + 8.0f;
    /* Touch wanted super-blocks and pick nearest unbuilt one if none is assembling */
    u32 best = TL_MAX_SUPER;
    f32 best_d = 1e30f;
    for (u32 i = 0; i < L.nsuper; i++) {
        TreeSuper *sb = &L.supers[i];
        f32 d = super_dist_cells(sb);
        if (sb->state == TB_READY || sb->state == TB_READING || sb->state == TB_PAYLOAD) {
            if (d <= keep) sb->last_frame = L.frame;
            continue;
        }
        if (sb->state == TB_FREE && d <= want && d < best_d) {
            best = i;
            best_d = d;
        }
    }
    /* Advance current super-block assembly */
    if (L.sb_build < L.nsuper) {
        TreeSuper *sb = &L.supers[L.sb_build];
        if (L.sb_payload_ready) {
            if (L.sb_payload_ready == 1) super_consume_child(sb, sb->next_child);
            if (L.sb_payload) { oskshim_heap_free(L.heap, L.sb_payload); L.sb_payload = NULL; }
            L.sb_payload_ready = 0;
            sb->next_child++;
        }
        if (!L.sb_stream && sb->next_child < sb->nchild && L.inflight < TL_MAX_INFLIGHT) {
            while (sb->next_child < sb->nchild) {
                const OskWorldLodEntry *le = &L.lods[sb->child_entry[sb->next_child]];
                OskPak *pak;
                const OskPakEntry *pe = osk_assets_find(le->mesh_key, &pak);
                if (!pe || pe->type != OSK_ASSET_WORLD || pe->size < sizeof(OskTreeLodHeader)) {
                    sb->child_first[sb->next_child] = L.sb_tree_count;
                    sb->child_count[sb->next_child] = 0;
                    sb->next_child++;
                    continue;
                }
                u8 *buf = (u8 *)oskshim_heap_alloc(L.heap, pe->size);
                if (!buf) break;
                L.sb_payload = buf;
                L.sb_payload_size = pe->size;
                L.sb_dying = 0;
                f32 d = super_dist_cells(sb);
                u32 prio = L.cfg.cell_stream_priority + (u32)(d < 150.0f ? 2000.0f - d * 10.0f : 500.0f);
                L.sb_stream = osk_stream_request_entry(pak, pe, 0, buf, pe->size, prio, on_super_read, NULL);
                if (!L.sb_stream) {
                    oskshim_heap_free(L.heap, buf);
                    L.sb_payload = NULL;
                    break;
                }
                L.inflight++;
                break;
            }
        }
        if (!L.sb_stream && sb->next_child >= sb->nchild) {
            int r = super_finish_mesh(sb);
            if (r != 0) {
                if (L.sb_trees) { oskshim_heap_free(L.heap, L.sb_trees); L.sb_trees = NULL; }
                L.sb_tree_count = 0;
                L.sb_atlas_key = 0;
                sb->state = r > 0 ? TB_READY : TB_FAILED;
                L.sb_build = TL_MAX_SUPER;
            }
        }
    } else if (best < L.nsuper && L.inflight == 0 && !L.sb_dying) {
        SuperTree *st = (SuperTree *)oskshim_heap_alloc(L.heap, TL_SUPER_INST_CAP * sizeof(SuperTree));
        if (st) {
            TreeSuper *sb = &L.supers[best];
            sb->state = TB_READING;
            sb->next_child = 0;
            sb->last_frame = L.frame;
            L.sb_trees = st;
            L.sb_tree_count = 0;
            L.sb_atlas_key = 0;
            L.sb_build = best;
        }
    }
    /* Release super-blocks that left keep radius */
    for (u32 i = 0; i < L.nsuper; i++) {
        TreeSuper *sb = &L.supers[i];
        if (sb->state == TB_FREE || sb->state == TB_FAILED) continue;
        if (L.frame - sb->last_frame > 60) super_release(i);
    }
}

/* The atlas' GPU handle changes when its full mips arrive or it is downgraded to its tail under budget pressure: the
 * synthetic tree meshes were bound to the handle of the moment they were built, so rebind them (and keep the atlas
 * warm while blocks draw it). */
static void tree_atlas_rebind(void) {
    OskGpuTexture cur[TL_MAX_ATLAS];
    for (u32 a = 0; a < TL_MAX_ATLAS; a++) {
        cur[a] = 0;
        if (!L.atlas_res[a]) continue;
        osk_res_touch(L.atlas_res[a], 1000.0f);
        cur[a] = osk_res_texture_gpu(L.atlas_res[a]);
    }
    if (!L.gpu || !L.gpu->mesh_set_textures) return;
    for (u32 i = 0; i < TL_MAX_BLOCKS; i++) {
        TreeBlock *b = &L.blocks[i];
        if (b->state != TB_READY || !b->mesh || b->atlas >= TL_MAX_ATLAS) continue;
        const OskGpuTexture t = cur[b->atlas];
        if (!t || t == b->bound) continue;
        OskMaterialTextures mt = {t, 0, 0, 0, 0};
        L.gpu->mesh_set_textures(L.gpu->user, b->mesh, &mt);
        b->bound = t;
    }
    for (u32 i = 0; i < L.nsuper; i++) {
        TreeSuper *sb = &L.supers[i];
        if (sb->state != TB_READY || !sb->mesh || sb->atlas >= TL_MAX_ATLAS) continue;
        const OskGpuTexture t = cur[sb->atlas];
        if (!t || t == sb->bound) continue;
        OskMaterialTextures mt = {t, 0, 0, 0, 0};
        L.gpu->mesh_set_textures(L.gpu->user, sb->mesh, &mt);
        sb->bound = t;
    }
}

/* Dynamic Enable()/Disable() of tree refs: one ready block with a ref table is re-checked per update (a few hundred
 * state lookups); when its hidden set changed, its payload is re-read and the mesh rebuilt while the old one keeps
 * drawing (no hole). Far super-blocks keep the state they were assembled with (thinned, far away). */
static void tree_refresh_enable(void) {
    if (!we_ref_state_known() || L.inflight >= TL_MAX_INFLIGHT) return;
    u32 egen = 0;
    const int have_egen = we_enable_gen(&egen);
    const u32 hgen = s_tree_hide_gen;
    if (have_egen && L.tl_clean_valid && L.tl_clean_egen == egen && L.tl_clean_hgen == hgen) return;
    for (u32 tries = 0; tries < TL_MAX_BLOCKS; tries++) {
        const u32 i = L.tl_refresh_cursor++ % TL_MAX_BLOCKS;
        TreeBlock *b = &L.blocks[i];
        if (b->state != TB_READY || !b->refs || b->refresh) continue;
        if (have_egen && b->gen_valid && b->last_egen == egen && b->last_hgen == hgen) continue;
        if (have_egen) {
            b->last_egen = egen;
            b->last_hgen = hgen;
            b->gen_valid = 1;
        }
        if (tree_hid_sig(b->refs, b->nrefs) == b->hid_sig) return;
        OskPak *pak;
        const OskPakEntry *pe = osk_assets_find(L.lods[b->entry].mesh_key, &pak);
        if (!pe || pe->type != OSK_ASSET_WORLD || pe->size < sizeof(OskTreeLodHeader)) return;
        u8 *buf = (u8 *)oskshim_heap_alloc(L.heap, pe->size);
        if (!buf) return;
        b->payload = buf;
        b->payload_size = pe->size;
        b->refresh = 1;
        b->stream = osk_stream_request_entry(pak, pe, 0, buf, pe->size, L.cfg.cell_stream_priority + 5000u, on_block_read,
                                             (void *)(uintptr_t)i);
        if (!b->stream) {
            oskshim_heap_free(L.heap, buf);
            b->payload = NULL;
            b->refresh = 0;
            return;
        }
        L.inflight++;
        return;
    }
    if (have_egen) {
        L.tl_clean_egen = egen;
        L.tl_clean_hgen = hgen;
        L.tl_clean_valid = 1;
    }
}

static void tree_update(void) {
    if (!L.gpu || !L.hdr || !L.cfg.tree_lod_enabled || !L.tl_entry_block) return;
    const f32 want = L.cfg.tree_lod_cells, keep = L.cfg.tree_lod_cells + 2.0f;
    /* finish payloads that arrived */
    for (u32 i = 0; i < TL_MAX_BLOCKS; i++) {
        TreeBlock *b = &L.blocks[i];
        if (b->state == TB_READY && b->refresh && !b->stream && b->payload) {
            const int r = block_build(b); /* 0 = retry next update; -1 keeps the old mesh */
            if (r != 0) {
                oskshim_heap_free(L.heap, b->payload);
                b->payload = NULL;
                b->refresh = 0;
            }
            continue;
        }
        if (b->state != TB_PAYLOAD) continue;
        int r = block_build(b);
        if (r != 0) {
            oskshim_heap_free(L.heap, b->payload);
            b->payload = NULL;
            b->state = r > 0 ? TB_READY : TB_FAILED;
        }
    }
    tree_atlas_rebind();
    tree_refresh_enable();
    /* select / request */
    u32 nlod = L.hdr->lod_count;
    for (u32 e = 0; e < nlod; e++) {
        const OskWorldLodEntry *le = &L.lods[e];
        if (le->kind != 2) continue;
        f32 d = block_dist_cells(le);
        u32 slot = L.tl_entry_block[e];
        if (slot) {
            if (d <= keep) L.blocks[slot - 1].last_frame = L.frame;
            continue;
        }
        if (d > want || L.inflight >= TL_MAX_INFLIGHT) continue;
        OskPak *pak;
        const OskPakEntry *pe = osk_assets_find(le->mesh_key, &pak);
        if (!pe || pe->type != OSK_ASSET_WORLD || pe->size < sizeof(OskTreeLodHeader)) continue;
        u32 bi = TL_MAX_BLOCKS;
        for (u32 i = 0; i < TL_MAX_BLOCKS; i++)
            if (L.blocks[i].state == TB_FREE) {
                bi = i;
                break;
            }
        if (bi == TL_MAX_BLOCKS) break;
        u8 *buf = (u8 *)oskshim_heap_alloc(L.heap, pe->size);
        if (!buf) break;
        TreeBlock *b = &L.blocks[bi];
        memset(b, 0, sizeof *b);
        b->entry = e;
        b->payload = buf;
        b->payload_size = pe->size;
        b->last_frame = L.frame;
        b->state = TB_READING;
        b->stream = osk_stream_request_entry(pak, pe, 0, buf, pe->size,
                                             L.cfg.cell_stream_priority + (u32)(10000.0f - d * 100.0f), on_block_read,
                                             (void *)(uintptr_t)bi);
        if (!b->stream) {
            oskshim_heap_free(L.heap, buf);
            memset(b, 0, sizeof *b);
            break;
        }
        L.inflight++;
        L.tl_entry_block[e] = (u16)(bi + 1);
    }
    /* release blocks that left the keep radius */
    for (u32 i = 0; i < TL_MAX_BLOCKS; i++) {
        TreeBlock *b = &L.blocks[i];
        if (b->state == TB_FREE || b->state == TB_DYING) continue;
        if (L.frame - b->last_frame > 30) block_release(i);
    }
    tree_super_update();
}

typedef struct ReadySet {
    u32 n;
    s16 x[WL_MAX_READY], y[WL_MAX_READY];
    const OskWorldCell *c[WL_MAX_READY];
} ReadySet;

static void tree_draws(const OskFrameView *v, const OskFrustum *fr, OskDrawList *out, OskWorldStats *st,
                       const ReadySet *rs) {
    for (u32 i = 0; i < TL_MAX_BLOCKS; i++) {
        TreeBlock *b = &L.blocks[i];
        if (b->state != TB_READY || !b->mesh || b->last_frame != L.frame) continue;
        st->tree_blocks++;
        if (osk_frustum_aabb(fr, b->bmin, b->bmax) == OSK_CULL_OUT) {
            st->tree_blocks_culled++;
            continue;
        }
        if (w_lod_occluded(b->entry, b->bmin, b->bmax)) {
            st->tree_blocks_culled++;
            st->occ_draws_culled++;
            continue;
        }
        f32 dx = (b->bmin[0] + b->bmax[0]) * 0.5f - v->cam_pos[0], dy = (b->bmin[1] + b->bmax[1]) * 0.5f - v->cam_pos[1];
        f32 dist = sqrtf(dx * dx + dy * dy);
        u64 key = sort_key(OSK_PASS_ALPHA_TEST, dist, v);
        /* Complementary IGN cross-fade: outgoing tree LOD billboards dissolve out while incoming 3D trees dissolve in! */
        (void)rs;
        int any_trans = 0;
        for (u32 c = 0; c < b->ncell && !any_trans; c++)
            any_trans = w_cell_lod_fade(b->cell_x[c], b->cell_y[c]) != 0;
        if (!any_trans) {
            if (push(out, st, key, b->mesh, 0, OSK_PASS_ALPHA_TEST, NULL, 4)) st->tree_instances += b->instances;
            continue;
        }
        for (u32 c = 0; c < b->ncell; c++) {
            u8 lf = w_cell_lod_fade(b->cell_x[c], b->cell_y[c]);
            if (lf == 255u) {
                st->tree_cells_hidden++;
                continue;
            }
            if (push(out, st, key, b->mesh, (u16)(1 + c), OSK_PASS_ALPHA_TEST, NULL, lf ? 0 : 4)) {
                if (lf) out->items[out->count - 1].dither_fade = (u16)(0x100u | lf); /* complementary IGN fade-out */
                st->tree_instances += b->cell_inst[c];
            }
        }
    }
    /* Far merged 32x32 tree super-blocks: 1 draw per 32x32 region beyond tree_lod_cells, 16x16/8x8 split on boundary */
    for (u32 i = 0; i < L.nsuper; i++) {
        TreeSuper *sb = &L.supers[i];
        if (sb->state != TB_READY || !sb->mesh || sb->last_frame != L.frame) continue;
        u32 ncov = 0;
        u8 oct_tot[16] = {0}, oct_cov[16] = {0};
        for (u32 c = 0; c < sb->nchild; c++) {
            u8 o = sb->child_oct[c];
            oct_tot[o]++;
            u32 sl = L.tl_entry_block ? L.tl_entry_block[sb->child_entry[c]] : 0;
            if (sl && L.blocks[sl - 1].state == TB_READY && L.blocks[sl - 1].mesh &&
                L.blocks[sl - 1].last_frame == L.frame) {
                oct_cov[o]++;
                ncov++;
            }
        }
        if (ncov == sb->nchild) continue;
        st->tree_blocks++;
        if (osk_frustum_aabb(fr, sb->bmin, sb->bmax) == OSK_CULL_OUT) {
            st->tree_blocks_culled++;
            continue;
        }
        if (w_horizon_occluded(sb->bmin, sb->bmax)) {
            st->tree_blocks_culled++;
            continue;
        }
        /* Same-frame occ_neon when it runs, else the depth buffer the T-CORE3 thread last published (game-thread copy,
         * swapped in oa_begin only while the thread is idle; pads by 1.5 px and honours the age/turn gates). */
        if (osk_world_occ_neon_test_aabb(sb->bmin, sb->bmax)) {
            st->tree_blocks_culled++;
            st->occ_draws_culled++;
            continue;
        }
        f32 dx = (sb->bmin[0] + sb->bmax[0]) * 0.5f - v->cam_pos[0];
        f32 dy = (sb->bmin[1] + sb->bmax[1]) * 0.5f - v->cam_pos[1];
        u64 key = sort_key(OSK_PASS_ALPHA_TEST, sqrtf(dx * dx + dy * dy), v);
        if (ncov == 0) {
            if (push(out, st, key, sb->mesh, 0, OSK_PASS_ALPHA_TEST, NULL, 32)) st->tree_instances += sb->instances;
        } else {
            /* Emit uncovered 16x16 quadrants as 1 draw each; split partially-covered quadrants into uncovered 8x8 octants. */
            for (u32 q = 0; q < 4u; q++) {
                if (!sb->quad_count[q]) continue;
                u32 q_tot = 0, q_cov = 0;
                for (u32 so = 0; so < 4u; so++) { q_tot += oct_tot[q * 4u + so]; q_cov += oct_cov[q * 4u + so]; }
                if (!q_tot || q_cov == q_tot) continue;
                f32 qmn[3] = {((f32)sb->gx + (q & 1u ? 16.0f : 0.0f)) * OSK_CELL_SIZE,
                              ((f32)sb->gy + (q & 2u ? 16.0f : 0.0f)) * OSK_CELL_SIZE, sb->bmin[2]};
                f32 qmx[3] = {qmn[0] + 16.0f * OSK_CELL_SIZE, qmn[1] + 16.0f * OSK_CELL_SIZE, sb->bmax[2]};
                if (osk_frustum_aabb(fr, qmn, qmx) == OSK_CULL_OUT) continue;
                if (w_horizon_occluded(qmn, qmx)) continue;
                if (q_cov == 0) {
                    if (push(out, st, key, sb->mesh, (u16)(1u + q), OSK_PASS_ALPHA_TEST, NULL, 16))
                        st->tree_instances += sb->quad_count[q];
                    continue;
                }
                for (u32 so = 0; so < 4u; so++) {
                    u32 o = q * 4u + so;
                    if (sb->oct_count[o] < 24u || oct_cov[o] * 2u >= oct_tot[o]) continue;
                    f32 omn[3] = {qmn[0] + (so & 1u ? 8.0f : 0.0f) * OSK_CELL_SIZE,
                                  qmn[1] + (so & 2u ? 8.0f : 0.0f) * OSK_CELL_SIZE, sb->bmin[2]};
                    f32 omx[3] = {omn[0] + 8.0f * OSK_CELL_SIZE, omn[1] + 8.0f * OSK_CELL_SIZE, sb->bmax[2]};
                    if (osk_frustum_aabb(fr, omn, omx) == OSK_CULL_OUT) continue;
                    if (push(out, st, key, sb->mesh, (u16)(5u + o), OSK_PASS_ALPHA_TEST, NULL, 16))
                        st->tree_instances += sb->oct_count[o];
                }
            }
        }
    }
}

/* ---------------------------------------------------------------- water */
static const OskWaterType *water_type(u32 form) {
    if (!L.water || !form) return NULL;
    const OskWaterType *t = (const OskWaterType *)((const u8 *)L.water + L.water->type_offset);
    u32 lo = 0, hi = L.water->type_count;
    while (lo < hi) { /* sorted by form_id */
        u32 mid = (lo + hi) >> 1;
        if (t[mid].form_id < form) lo = mid + 1;
        else hi = mid;
    }
    return lo < L.water->type_count && t[lo].form_id == form ? &t[lo] : NULL;
}

/* T-P4: the OSKQ table is streamed (it was a synchronous read on the game thread at every world / interior open).
 * Water draws start once it has arrived (a few frames). */
static void on_water_table(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)user;
    if (!id || id != L.water_req) { /* cancelled by wl_close (read had started) */
        oskshim_free(dst);
        return;
    }
    L.water_req = 0;
    L.water_req_mem = NULL;
    u8 *mem = (u8 *)dst;
    const OskWaterHeader *h = (const OskWaterHeader *)mem;
    if (r != OSK_OK || size < sizeof(OskWaterHeader) || h->magic != OSK_WATER_MAGIC || h->version != OSK_WATER_VERSION ||
        (h->type_offset & 7) || (u64)h->type_offset + (u64)h->type_count * sizeof(OskWaterType) > size) {
        OSK_LOGW("world: bad OSKQ water table for %08x", (unsigned)L.water_req_world);
        oskshim_free(mem);
        return;
    }
    L.water_mem = mem;
    L.water = h;
    OSK_LOGI("world: water table %08x: %u types, default %08x, lod %08x", (unsigned)L.water_req_world, h->type_count,
             (unsigned)h->default_water_form_id, (unsigned)h->lod_water_form_id);
}

static void load_water_table(u32 world_form) {
    OskPak *pak;
    const OskPakEntry *e = osk_assets_find(osk_water_table_key(world_form), &pak);
    if (!e || e->type != OSK_ASSET_WORLD || e->size < sizeof(OskWaterHeader)) return;
    u8 *mem = (u8 *)oskshim_alloc(e->size);
    if (!mem) return;
    L.water_req_world = world_form;
    L.water_req_mem = mem;
    L.water_req = osk_stream_request_entry(pak, e, 0, mem, e->size, 0x7ffff800u, on_water_table, NULL);
    if (!L.water_req) {
        OSK_LOGW("world: water table %08x: stream request failed", (unsigned)world_form);
        L.water_req_mem = NULL;
        oskshim_free(mem);
    }
}

static void water_types_release(void) {
    for (u32 i = 0; i < L.nwtypes; i++) {
        if (L.wtypes[i].mesh && L.gpu) L.gpu->mesh_destroy(L.gpu->user, L.wtypes[i].mesh);
        if (L.wtypes[i].tex) osk_res_release(L.wtypes[i].tex);
    }
    memset(L.wtypes, 0, sizeof L.wtypes);
    L.nwtypes = 0;
}

/* A water plane over one cell, grid x grid quads. alpha: (grid + 1)^2 vertex alphas (water depth 0..255), NULL = 255. */
static OskGpuMesh water_mesh_build(u32 form, OskGpuTexture tex, u32 grid, const u8 *alpha, int *create_failed) {
    *create_failed = 0;
    const u32 nv = (grid + 1) * (grid + 1), ni = grid * grid * 6;
    OskSynthLayout lay = osk_synth_layout(1, 1, nv, ni);
    void *cookie = NULL;
    u8 *mem = (u8 *)L.gpu->mesh_alloc(L.gpu->user, lay.size, &cookie);
    if (!mem) return 0;
    OskMeshHeader *mh = (OskMeshHeader *)mem;
    osk_synth_header(mh, &lay, OSK_SYNTH_WATER, 1, 1, nv, ni);
    const f32 half = OSK_CELL_SIZE * 0.5f;
    for (int a = 0; a < 2; a++) {
        mh->bounds_min[a] = 0;
        mh->bounds_max[a] = OSK_CELL_SIZE;
        mh->pos_bias[a] = half;
        mh->pos_scale[a] = half / 32767.0f;
        mh->sphere[a] = half;
    }
    mh->pos_scale[2] = 1.0f / 32767.0f;
    mh->sphere[3] = half * 1.415f;
    OskSubmesh *sm = (OskSubmesh *)(mem + lay.submesh_offset);
    memset(sm, 0, sizeof *sm);
    sm->vertex_count = nv;
    sm->index_count = ni;
    memcpy(sm->sphere, mh->sphere, sizeof sm->sphere);
    OskMaterial *m = (OskMaterial *)(mem + lay.material_offset);
    default_material(m);
    m->flags = OSK_MAT_WATER | OSK_MAT_ALPHA_BLEND | OSK_MAT_TWO_SIDED | OSK_MAT_NO_ZWRITE;
    m->blend_src = 6;
    m->blend_dst = 7;
    m->shader_class = OSK_SHADER_WATER;
    m->env_mask_key = form;
    OskSynthVert *vt = (OskSynthVert *)(mem + lay.vertex_offset);
    for (u32 j = 0; j <= grid; j++)
        for (u32 i = 0; i <= grid; i++) {
            OskSynthVert *o = &vt[j * (grid + 1) + i];
            memset(o, 0, sizeof *o);
            o->pos[0] = osk_synth_q16((f32)i / (f32)grid * OSK_CELL_SIZE, half, 32767.0f / half);
            o->pos[1] = osk_synth_q16((f32)j / (f32)grid * OSK_CELL_SIZE, half, 32767.0f / half);
            o->nrm[2] = 127;
            o->col[0] = o->col[1] = o->col[2] = 255;
            o->col[3] = alpha ? alpha[j * (grid + 1) + i] : 255;
        }
    u16 *ib = (u16 *)(mem + lay.index_offset);
    for (u32 j = 0; j < grid; j++)
        for (u32 i = 0; i < grid; i++) {
            u16 a = (u16)(j * (grid + 1) + i), b = (u16)(a + 1), c = (u16)(a + grid + 1), d = (u16)(c + 1);
            *ib++ = a; *ib++ = b; *ib++ = d;
            *ib++ = a; *ib++ = d; *ib++ = c;
        }
    OskMaterialTextures mt = {tex, tex, 0, 0, 0};
    OskGpuMesh h = L.gpu->mesh_create(L.gpu->user, cookie, &mt);
    if (!h) {
        L.gpu->mesh_alloc_cancel(L.gpu->user, cookie);
        *create_failed = 1;
    }
    return h;
}

static void water_dead_flush(void) {
    if (!L.gpu) { L.ndead_meshes = 0; return; }
    for (u32 i = 0; i < L.ndead_meshes; i++)
        if (L.dead_meshes[i]) L.gpu->mesh_destroy(L.gpu->user, L.dead_meshes[i]);
    L.ndead_meshes = 0;
}

static void water_type_update(WaterType *w) {
    if (!w || !L.gpu || (w->wait && w->wait--)) return;
    if (!w->tex) {
        const OskWaterType *t = water_type(w->form);
        u64 key = t ? t->noise_texture_key[0] : 0;
        if (!key) key = osk_path_key("textures/water/defaultwater.dds");
        w->tex = osk_res_texture_acquire(key, 2000.0f);
    } else osk_res_touch(w->tex, 2000.0f); /* untouched, it is the first to be cut to its 16 pixel tail when memory is full: no waves */
    OskGpuTexture tex = osk_res_texture_gpu(w->tex);
    if (w->mesh) {
        if (tex != w->bound && L.gpu->mesh_set_textures) {
            OskMaterialTextures mt = {tex, tex, 0, 0, 0};
            L.gpu->mesh_set_textures(L.gpu->user, w->mesh, &mt);
            w->bound = tex;
        }
        return;
    }
    if (!tex) {
        if (!w->tex || osk_res_state(w->tex) == OSK_RES_FAILED) tex = 0; /* no texture: flat normal */
        else return;
    }
    int create_failed;
    w->mesh = water_mesh_build(w->form, tex, WATER_GRID, NULL, &create_failed);
    w->bound = tex;
    if (create_failed) w->wait = 120;
}

/* Water plane mesh for a WATR type, built once its noise (normal) texture is resident.
 * Under T-RT, GPU create/rebind/acquire is deferred to water_update() (inside osk_world_idle_update after RT sync)
 * so water_plane() never stalls mid-frame on osk_gfx_rt_sync(). */
static OskGpuMesh water_mesh(u32 form) {
    WaterType *w = NULL;
    for (u32 i = 0; i < L.nwtypes; i++)
        if (L.wtypes[i].form == form) w = &L.wtypes[i];
    if (!w) {
        if (L.nwtypes >= WL_MAX_WATER_TYPES) return 0;
        w = &L.wtypes[L.nwtypes++];
        memset(w, 0, sizeof *w);
        w->form = form;
    }
    if (!g_osk_render_sync) water_type_update(w);
    return w->mesh;
}

/* ---- shoreline water (per-cell depth alpha) ---- */
static void shore_free(ShoreCell *c) {
    if (c->state == 1 && c->id) {
        OskStreamId id = c->id;
        c->id = 0; /* the callback of a read that already started sees a stale id and frees the buffer */
        if (L.shore_inflight) L.shore_inflight--;
        if (osk_stream_cancel(id) == 1) oskshim_free(c->buf);
        else L.shore_orphans++; /* its callback frees the buffer and drains the orphan count */
        c->buf = NULL;
    }
    if (c->mesh && L.gpu) {
        if (g_osk_render_sync && L.ndead_meshes < OSK_ARRAY_COUNT(L.dead_meshes))
            L.dead_meshes[L.ndead_meshes++] = c->mesh;
        else
            L.gpu->mesh_destroy(L.gpu->user, c->mesh);
    }
    oskshim_free(c->buf);
    memset(c, 0, sizeof *c);
}

static void on_shore_terrain(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)size;
    ShoreCell *c = &L.shore[(u32)(uintptr_t)user];
    if (c->state != 1 || c->id != id || c->buf != dst) { /* dropped meanwhile (counted as an orphan by shore_free) */
        if (L.shore_orphans) L.shore_orphans--;
        oskshim_free(dst);
        return;
    }
    if (L.shore_inflight) L.shore_inflight--;
    c->id = 0;
    const OskTerrainHeader *th = (const OskTerrainHeader *)c->buf;
    const u32 nq = OSK_TERRAIN_QUAD_VERTS;
    int ok = r == OSK_OK && c->size >= sizeof *th && th->magic == OSK_TERRAIN_MAGIC && nq == 17u;
    for (int q = 0; ok && q < 4; q++)
        ok = (u64)th->quad[q].vertex_offset + nq * nq * 16u <= c->size;
    if (!ok) {
        c->state = 3;
    } else {
        u32 n255 = 0, n0 = 0;
        const u32 g = SHORE_GRID + 1, step = 32u / SHORE_GRID;
        for (u32 j = 0; j < g; j++)
            for (u32 i = 0; i < g; i++) {
                const u32 X = i * step, Y = j * step, qx = X < 16u ? 0u : 1u, qy = Y < 16u ? 0u : 1u;
                const u32 lx = X - 16u * qx, ly = Y - 16u * qy, q = qx + 2u * qy;
                const s16 *pq = (const s16 *)(c->buf + th->quad[q].vertex_offset + (size_t)(ly * nq + lx) * 16u);
                const f32 ground = (f32)pq[2] * th->pos_scale[2] + th->pos_bias[2];
                f32 d = (c->z - ground) * (1.0f / SHORE_DEPTH);
                d = d < 0.0f ? 0.0f : d > 1.0f ? 1.0f : d;
                const u8 a = (u8)(d * 255.0f + 0.5f);
                c->alpha[j * g + i] = a;
                n255 += a == 255u;
                n0 += a == 0u;
            }
        c->kind = n255 == g * g ? 1u : n0 == g * g ? 2u : 0u;
        c->state = 2;
    }
    oskshim_free(c->buf);
    c->buf = NULL;
    c->size = 0;
}

/* The shoreline state of a water cell: NULL = not known (yet): draw the shared plane. */
static ShoreCell *shore_get(s32 gx, s32 gy, f32 z, u32 form) {
    ShoreCell *free_slot = NULL, *lru = NULL;
    for (u32 i = 0; i < SHORE_CACHE; i++) {
        ShoreCell *c = &L.shore[i];
        if (c->state && c->gx == gx && c->gy == gy && c->form == form && c->z == z) {
            c->last = L.frame;
            return c;
        }
        if (!c->state) free_slot = free_slot ? free_slot : c;
        else if (c->state != 1 && c->last != L.frame && (!lru || c->last < lru->last)) lru = c;
    }
    if (L.shore_inflight + L.shore_orphans >= SHORE_INFLIGHT) return NULL;
    const u32 tw = osk_world_terrain_world();
    if (!tw) return NULL;
    ShoreCell *c = free_slot ? free_slot : lru;
    if (!c) return NULL;
    if (c->state) shore_free(c);
    c->gx = (s16)gx;
    c->gy = (s16)gy;
    c->form = form;
    c->z = z;
    c->last = L.frame;
    OskPak *pak;
    const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_TERRAIN, tw, (u32)gx, (u32)gy), &pak);
    if (!e || e->type != OSK_ASSET_TERRAIN || e->size < sizeof(OskTerrainHeader)) {
        c->state = 3;
        return c;
    }
    c->buf = (u8 *)oskshim_alloc(e->size);
    if (!c->buf) {
        memset(c, 0, sizeof *c);
        return NULL;
    }
    c->size = e->size;
    c->state = 1;
    L.shore_inflight++;
    c->id = osk_stream_request_entry(pak, e, 0, c->buf, e->size, 0x30000000u, on_shore_terrain,
                                     (void *)(uintptr_t)(c - L.shore));
    if (!c->id) {
        L.shore_inflight--;
        oskshim_free(c->buf);
        memset(c, 0, sizeof *c);
        return NULL;
    }
    return NULL;
}

static void shore_release_all(void) {
    for (u32 i = 0; i < SHORE_CACHE; i++)
        if (L.shore[i].state) shore_free(&L.shore[i]);
    /* every live read was cancelled or turned into an orphan: drain the orphans' callbacks so a read of this world can
     * never be counted against (or free a buffer of) the next one */
    for (int spin = 0; L.shore_orphans && spin < 100000; spin++) {
        osk_stream_pump(1000);
        if (L.shore_orphans) oskshim_sleep_us(100);
    }
    L.shore_inflight = 0;
    L.shore_orphans = 0;
}

static void shore_mesh_sync(ShoreCell *sc, const WaterType *wt) {
    if (!wt || !L.gpu) return;
    if (!sc->mesh) {
        int create_failed;
        sc->mesh = water_mesh_build(sc->form, wt->bound, SHORE_GRID, sc->alpha, &create_failed);
        sc->bound = wt->bound;
        if (create_failed) sc->kind = 1; /* cannot be made: the shared plane */
    } else if (sc->bound != wt->bound && L.gpu->mesh_set_textures) {
        OskMaterialTextures mt = {wt->bound, wt->bound, 0, 0, 0};
        L.gpu->mesh_set_textures(L.gpu->user, sc->mesh, &mt);
        sc->bound = wt->bound;
    }
}

/* T-RTIDLE: runs in wl_update() (after osk_render_sync) so all water GPU create/rebind/destroy happens with RT idle. */
static void water_update(void) {
    water_dead_flush();
    if (!L.cfg.water_enabled || L.interior || !L.gpu) return;
    for (u32 i = 0; i < L.nwtypes; i++) water_type_update(&L.wtypes[i]);
    for (u32 i = 0; i < SHORE_CACHE; i++) {
        ShoreCell *sc = &L.shore[i];
        if (sc->state != 2 || sc->kind != 0) continue;
        const WaterType *wt = NULL;
        for (u32 k = 0; k < L.nwtypes; k++)
            if (L.wtypes[k].form == sc->form) { wt = &L.wtypes[k]; break; }
        if (wt && wt->mesh) shore_mesh_sync(sc, wt);
    }
}

/* Returns 0 when the frame has no room for another plane. */
static int water_plane(const OskFrameView *v, const OskFrustum *fr, OskDrawList *out, OskWorldStats *st, s32 gx, s32 gy,
                       f32 z, u32 form) {
    f32 x0 = (f32)gx * OSK_CELL_SIZE, y0 = (f32)gy * OSK_CELL_SIZE;
    f32 mn[3] = {x0, y0, z - 1.0f}, mx[3] = {x0 + OSK_CELL_SIZE, y0 + OSK_CELL_SIZE, z + 1.0f};
    if (osk_frustum_aabb(fr, mn, mx) == OSK_CULL_OUT) return 1;
    OskGpuMesh m = water_mesh(form);
    if (!m) return 1;
    ShoreCell *sc = shore_get(gx, gy, z, form);
    if (sc && sc->state == 2) {
        if (sc->kind == 2) return 1; /* the ground is above the water everywhere: nothing to see */
        if (sc->kind == 0) {
            if (!g_osk_render_sync) {
                const WaterType *wt = NULL;
                for (u32 i = 0; i < L.nwtypes; i++)
                    if (L.wtypes[i].form == form) { wt = &L.wtypes[i]; break; }
                shore_mesh_sync(sc, wt);
            }
            if (sc->mesh) m = sc->mesh;
        }
    }
    f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
    if (!w) return 0;
    w[0] = 1; w[1] = 0; w[2] = 0; w[3] = x0;
    w[4] = 0; w[5] = 1; w[6] = 0; w[7] = y0;
    w[8] = 0; w[9] = 0; w[10] = 1; w[11] = z;
    f32 dx = x0 + OSK_CELL_SIZE * 0.5f - v->cam_pos[0], dy = y0 + OSK_CELL_SIZE * 0.5f - v->cam_pos[1];
    if (push(out, st, sort_key(OSK_PASS_WATER, sqrtf(dx * dx + dy * dy), v), m, 0, OSK_PASS_WATER, w, 0)) st->water_draws++;
    return st->water_draws < WL_MAX_WATER_DRAWS;
}

static int cw_cmp(const OskCellWaterEntry *e, u32 world, s32 gx, s32 gy) {
    if (e->world_form_id != world) return e->world_form_id < world ? -1 : 1;
    if (e->grid_y != gy) return e->grid_y < gy ? -1 : 1;
    return e->grid_x < gx ? -1 : e->grid_x > gx;
}

static const OskCellWaterEntry *cell_water(s32 gx, s32 gy) {
    u32 lo = 0, hi = L.cw_count;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (cw_cmp(&L.cw[mid], L.world_form, gx, gy) < 0) lo = mid + 1; else hi = mid;
    }
    return lo < L.cw_count && !cw_cmp(&L.cw[lo], L.world_form, gx, gy) ? &L.cw[lo] : NULL;
}

static void cell_water_load(void) {
    OskPak *pak;
    const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_RAW, OSK_CELLWATER_MAGIC, 0, 0), &pak);
    if (!e || e->size < sizeof(OskCellWaterHeader) || (e->flags & OSK_PAK_F_LZ4)) return;
    OskCellWaterHeader *h = (OskCellWaterHeader *)oskshim_alloc(e->size);
    if (!h) return;
    if (osk_pak_read_sync(pak, e, 0, h, e->size) != (s64)e->size || h->magic != OSK_CELLWATER_MAGIC ||
        !h->version || h->version > OSK_CELLWATER_VERSION || /* (v1: no placed waters, the count is 0) */ h->entry_size != sizeof(OskCellWaterEntry) ||
        (u64)sizeof *h + (u64)h->count * sizeof(OskCellWaterEntry) + (u64)h->patch_count * (h->version < 3 ? OSK_CELLWATER_PATCH_V2 : sizeof(OskWaterPatch)) > e->size) {
        OSK_LOGW("world: cellwater.osk unreadable");
        oskshim_free(h);
        return;
    }
    L.cw_mem = h;
    L.cw = (const OskCellWaterEntry *)(h + 1);
    L.cw_count = h->count;
    L.patch = (const OskWaterPatch *)(L.cw + h->count);
    L.patch_count = h->patch_count;
    if (h->version < 3 && L.patch_count) { /* (an older conversion: nobody knows which ref a water is) */
        OskWaterPatch *p = (OskWaterPatch *)oskshim_alloc(L.patch_count * sizeof *p);
        for (u32 i = 0; p && i < L.patch_count; i++)
            memcpy(&p[i], (const u8 *)(L.cw + h->count) + (size_t)i * OSK_CELLWATER_PATCH_V2, OSK_CELLWATER_PATCH_V2), p[i].ref = 0, p[i].rise = 0.f;
        L.patch = L.patch_mem = p;
        if (!p) L.patch_count = 0;
    }
    OSK_LOGI("world: water heights of %u cells, %u placed waters", (unsigned)L.cw_count, (unsigned)L.patch_count);
}

/* The water patches of the cell: [*first, end) of L.patch, sorted by (world, cell). */
static u32 cell_patches(u32 world, u32 cell, u32 *first) {
    u32 lo = 0, hi = L.patch_count;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        const OskWaterPatch *p = &L.patch[mid];
        if (p->world_form_id < world || (p->world_form_id == world && p->cell < cell)) lo = mid + 1; else hi = mid;
    }
    *first = lo;
    while (hi < L.patch_count && L.patch[hi].world_form_id == world && L.patch[hi].cell == cell) hi++;
    return hi;
}

static u32 water_surfaces(f32 x, f32 y, f32 z[8], u32 form[8], u32 *open) {
    u32 n = 0, i;
    *open = 0;
    if (!L.init || !L.world_form) return 0;
    const s32 gx = (s32)floorf(x / OSK_CELL_SIZE), gy = (s32)floorf(y / OSK_CELL_SIZE);
    if (!L.interior) {
        const OskCellWaterEntry *c = cell_water(gx, gy);
        if (c) form[n] = c->water_form_id, z[n++] = c->height, *open = 1u;
    }
    const u32 end = L.interior ? cell_patches(0, L.world_form, &i) : cell_patches(L.world_form, osk_cellwater_grid(gx, gy), &i);
    for (; i < end && n < 8u; i++) {
        const OskWaterPatch *p = &L.patch[i];
        const f32 dx = x - p->pos[0], dy = y - p->pos[1];
        f32 at[3];
        if (fabsf(dx * p->axis[0] + dy * p->axis[1]) > p->half[0] || fabsf(dy * p->axis[0] - dx * p->axis[1]) > p->half[1]) continue;
        if (p->ref && we_ref_state(p->ref) == 1) continue; /* (not let in yet: the flood of Irkngthand) */
        const int rises = p->ref && w_moved_to(p->ref, at); /* (a flood is everywhere under its surface, below a ledge too) */
        *open |= (u32)rises << n;
        form[n] = p->water_form_id, z[n++] = rises ? at[2] + p->rise : p->pos[2];
    }
    return n;
}

u32 osk_world_water_surfaces(void *user, f32 x, f32 y, f32 z[8], u32 *open) {
    u32 form[8];
    (void)user;
    return water_surfaces(x, y, z, form, open);
}

const OskWaterType *osk_world_water_type(f32 x, f32 y, f32 z) {
    f32 at[8];
    u32 form[8], open;
    const u32 n = water_surfaces(x, y, at, form, &open);
    for (u32 i = 0; i < n; i++)
        if (fabsf(at[i] - z) < 1.f) return water_type(form[i] ? form[i] : L.water ? L.water->default_water_form_id : 0);
    return NULL;
}

static void water_draws(const OskFrameView *v, const OskFrustum *fr, OskDrawList *out, OskWorldStats *st,
                        const ReadySet *rs) {
    if (!L.cfg.water_enabled || L.interior || !L.gpu) return;
    u32 def_form = L.water ? L.water->default_water_form_id : 0;
    for (u32 i = 0; i < rs->n; i++) {
        const OskCellHeader *h = rs->c[i]->hdr;
        if (!(h->flags & OSK_CELLF_HAS_WATER)) continue;
        f32 z = h->water_height;
        if (!(z > h->bounds_min[2] - 1.0f) || !(z < 1e6f)) continue; /* below everything in the cell (ocean default) */
        if (!water_plane(v, fr, out, st, rs->c[i]->grid_x, rs->c[i]->grid_y, z, h->water_form_id ? h->water_form_id : def_form)) return;
    }
    if (!L.cw_count) return;
    s16 xy[WL_MAX_READY][2];
    const u32 n = osk_world_terrain_only_cells(xy, WL_MAX_READY);
    for (u32 i = 0; i < n; i++) {
        const OskCellWaterEntry *c = cell_water(xy[i][0], xy[i][1]);
        if (c && !water_plane(v, fr, out, st, xy[i][0], xy[i][1], c->height, c->water_form_id ? c->water_form_id : def_form)) return;
    }
}

/* ---------------------------------------------------------------- public hooks */
void wl_set_reach(const OskWorldConfig *c) { L.cfg.tree_lod_cells = c->tree_lod_cells, L.cfg.tree_far_cells = c->tree_far_cells; }
OskResult wl_init(const OskWorldConfig *cfg) {
    memset(&L, 0, sizeof L);
    L.sb_build = TL_MAX_SUPER;
    L.cfg = *cfg;
    L.gpu = cfg->gpu;
    u32 hb = cfg->landscape_heap_bytes ? cfg->landscape_heap_bytes : (512u << 10);
    L.heap_mem = (u8 *)oskshim_alloc(hb);
    L.heap = L.heap_mem ? oskshim_heap_create(L.heap_mem, hb) : NULL;
    if (!L.heap) {
        oskshim_free(L.heap_mem);
        memset(&L, 0, sizeof L);
        return OSK_ERR_NOMEM;
    }
    L.init = 1;
    cell_water_load();
    return OSK_OK;
}

void wl_close(void) {
    osk_world_tree_ref_clear_hidden();
    if (!L.init) return;
    for (u32 i = 0; i < TL_MAX_BLOCKS; i++)
        if (L.blocks[i].state != TB_FREE) block_release(i);
    super_build_abort();
    for (u32 i = 0; i < L.nsuper; i++) super_release(i);
    L.nsuper = 0;
    for (int spin = 0; L.inflight && spin < 100000; spin++) {
        osk_stream_pump(1000);
        if (L.inflight) oskshim_sleep_us(100);
    }
    for (u32 i = 0; i < TL_MAX_ATLAS; i++) {
        if (L.atlas_res[i]) osk_res_release(L.atlas_res[i]);
        L.atlas_res[i] = 0;
        L.atlas_key[i] = 0;
    }
    shore_release_all();
    water_dead_flush();
    water_types_release();
    if (L.water_req) {
        OskStreamId id = L.water_req;
        L.water_req = 0; /* a callback still to come (read started) sees a stale id and frees its buffer */
        if (osk_stream_cancel(id) == 1) oskshim_free(L.water_req_mem);
        L.water_req_mem = NULL;
    }
    oskshim_free(L.water_mem);
    oskshim_free(L.tl_entry_block);
    L.water_mem = NULL;
    L.water = NULL;
    L.tl_entry_block = NULL;
    L.hdr = NULL;
    L.lods = NULL;
}

void wl_shutdown(void) {
    if (!L.init) return;
    wl_close();
    oskshim_free(L.cw_mem);
    oskshim_free(L.patch_mem);
    oskshim_free(L.heap_mem);
    memset(&L, 0, sizeof L);
}

void wl_open(const OskWorldHeader *hdr, const OskWorldLodEntry *lods, u32 world_form, int interior) {
    if (!L.init) return;
    wl_close();
    L.hdr = hdr;
    L.lods = lods;
    L.world_form = world_form;
    L.interior = interior;
    if (L.cfg.water_enabled) load_water_table(interior ? 0 : world_form);
    L.sb_build = TL_MAX_SUPER;
    if (hdr && hdr->lod_count) {
        L.tl_entry_block = (u16 *)oskshim_alloc(hdr->lod_count * sizeof(u16) + 16);
        u32 n2 = 0;
        for (u32 i = 0; i < hdr->lod_count; i++) {
            if (lods[i].kind != 2) continue;
            n2++;
            if (L.cfg.tree_far_cells > L.cfg.tree_lod_cells) {
                s16 sx = (s16)(lods[i].grid_x >= 0 ? (lods[i].grid_x / TL_SUPER_CELLS) * TL_SUPER_CELLS
                                                   : ((lods[i].grid_x - TL_SUPER_CELLS + 1) / TL_SUPER_CELLS) * TL_SUPER_CELLS);
                s16 sy = (s16)(lods[i].grid_y >= 0 ? (lods[i].grid_y / TL_SUPER_CELLS) * TL_SUPER_CELLS
                                                   : ((lods[i].grid_y - TL_SUPER_CELLS + 1) / TL_SUPER_CELLS) * TL_SUPER_CELLS);
                u32 si = L.nsuper;
                for (u32 k = 0; k < L.nsuper; k++)
                    if (L.supers[k].gx == sx && L.supers[k].gy == sy) { si = k; break; }
                if (si == L.nsuper && L.nsuper < TL_MAX_SUPER) {
                    memset(&L.supers[si], 0, sizeof L.supers[si]);
                    L.supers[si].gx = sx;
                    L.supers[si].gy = sy;
                    L.nsuper++;
                }
                if (si < L.nsuper && L.supers[si].nchild < TL_SUPER_CHILD_MAX) {
                    TreeSuper *sb = &L.supers[si];
                    s32 rx = lods[i].grid_x - sx, ry = lods[i].grid_y - sy;
                    u8 q = (u8)((rx >= 16 ? 1u : 0u) + (ry >= 16 ? 2u : 0u));
                    u8 so = (u8)(((rx & 15) >= 8 ? 1u : 0u) + ((ry & 15) >= 8 ? 2u : 0u));
                    u8 oct = (u8)(q * 4u + so);
                    /* Insertion-sort by octant so each 16x16 quadrant and 8x8 octant is contiguous in the merged VB. */
                    u32 pos = sb->nchild++;
                    while (pos > 0 && sb->child_oct[pos - 1] > oct) {
                        sb->child_entry[pos] = sb->child_entry[pos - 1];
                        sb->child_oct[pos] = sb->child_oct[pos - 1];
                        pos--;
                    }
                    sb->child_entry[pos] = i;
                    sb->child_oct[pos] = oct;
                }
            }
        }
        if (n2) OSK_LOGI("world: %u tree LOD blocks indexed (%u far 32x32 super-blocks)", n2, L.nsuper);
    }
}

void wl_update(const f32 cam[3], u32 frame) {
    if (!L.init) return;
    L.frame = frame;
    memcpy(L.cam, cam, sizeof L.cam);
    tree_update();
    water_update();
}

void wl_build_draws(const OskFrameView *v, const OskFrustum *fr, OskDrawList *out, OskWorldStats *st) {
    st->tree_blocks = st->tree_blocks_culled = st->tree_instances = st->tree_cells_hidden = st->water_draws = 0;
    if (!L.init || (!L.hdr && !L.interior)) return;
    static ReadySet rs;
    const OskWorldCell *cells[WL_MAX_READY];
    rs.n = osk_world_ready_cells(cells, WL_MAX_READY);
    for (u32 i = 0; i < rs.n; i++) {
        rs.c[i] = cells[i];
        rs.x[i] = (s16)cells[i]->grid_x;
        rs.y[i] = (s16)cells[i]->grid_y;
    }
    if (!L.interior) tree_draws(v, fr, out, st, &rs);
    water_draws(v, fr, out, st, &rs);
}

const OskWaterHeader *osk_world_water_table(void) { return L.init ? L.water : NULL; }
