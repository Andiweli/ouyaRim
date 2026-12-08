#include "asset/resource.h"

#include <string.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"
#include "common/draw.h"
#include <osk/world.h>

#define IDX_BITS 20u
#define IDX_MASK ((1u << IDX_BITS) - 1u)
#define GEN_MASK 0xFFFu
#define NONE 0xFFFFFFFFu
#define MAX_ISSUE 32u
#define MESH_MAX_MATERIALS 256u
#define TERRAIN_DEPS 20u

enum {
    F_PENDING = 1u << 0,     /* in pending list */
    F_TAIL = 1u << 1,        /* texture: resident data is a mip tail */
    F_HDR_PENDING = 1u << 2, /* texture: header read in flight */
    F_UPGRADING = 1u << 3,   /* texture: full-chain read in flight while tail resident */
    F_HDR_KNOWN = 1u << 4,
    F_IN_CACHE = 1u << 5,    /* in the per-type LRU cache list (refcount 0, resident) */
    F_DIRTY = 1u << 6        /* texture gpu handle changed this update (rebind dependents) */
};

typedef struct ResMeta {
    u16 submesh_count;
    u16 material_count;
    u16 dep_count;
    u16 pad;
    f32 sphere[4];
    OskResSubmeshInfo *subs;
    u32 *deps; /* texture handles: mesh = material_count*4 (diffuse, normal, glow, env); terrain = 20 */
} ResMeta;

typedef struct ResSlot {
    u64 key;
    void *dst;
    void *cookie;
    ResMeta *meta;
    OskStreamId stream;
    u32 gpu;
    u32 bytes;         /* resident payload bytes */
    u32 pend_bytes;    /* bytes of the outstanding allocation */
    f32 priority;
    u32 touch_frame;
    u32 refcount;
    u32 lru_prev, lru_next; /* slot indices, NONE terminated */
    u32 pend_pos;      /* position in pending[] */
    u32 res_pos;       /* position in resident-with-deps list, NONE if absent */
    u32 wait_pos;      /* position in waiting list, NONE if absent */
    u32 wait_frames;
    u16 gen;
    u16 tex_hdr;       /* header pool index + 1 */
    u8 type;
    u8 state;
    u8 flags;
    u8 first_mip;      /* resident base mip */
    u8 pend_first_mip; /* first mip of the outstanding read */
    u8 pad[3];
} ResSlot;

typedef struct ResState {
    int initialized;
    OskResConfig cfg;
    const OskGpuApi *gpu;
    ResSlot *slots;
    u32 *hash;
    u32 hash_mask;
    u32 free_head;
    u32 *pending;
    u32 pending_count;
    u32 *with_deps; /* resident meshes/terrain with dependency lists (rebind scan) */
    u32 with_deps_count;
    u32 *waiting;
    u32 waiting_count;
    u32 *dirty;
    u32 dirty_count;
    u32 lru_head[OSK_RES_TYPE_COUNT], lru_tail[OSK_RES_TYPE_COUNT];
    OskTextureHeader *tex_headers;
    u16 *tex_hdr_free;
    u32 tex_hdr_free_count;
    OskShimHeap *meta_heap;
    void *meta_mem;
    u32 frame;
    u32 in_flight;
    OskResStats stats;
    OskMaterialTextures mat_scratch[MESH_MAX_MATERIALS];
} ResState;

static ResState R;

/* ---------------- handles / hash ---------------- */
static OskResHandle make_handle(u32 idx) { return ((u32)R.slots[idx].gen << IDX_BITS) | idx; }

static ResSlot *slot_of(OskResHandle h, u32 *out_idx) {
    if (!R.initialized || !h) return NULL;
    u32 idx = h & IDX_MASK;
    if (idx >= R.cfg.max_resources) return NULL;
    ResSlot *s = &R.slots[idx];
    if (s->gen != (h >> IDX_BITS) || s->refcount == 0xFFFFFFFFu) return NULL;
    if (out_idx) *out_idx = idx;
    return s;
}

static u32 hash_key(u64 key) { return (u32)((key * 0x9E3779B97F4A7C15ull) >> 32) & R.hash_mask; }

static u32 hash_find(u64 key) {
    for (u32 i = hash_key(key);; i = (i + 1) & R.hash_mask) {
        u32 e = R.hash[i];
        if (!e) return NONE;
        if (R.slots[e - 1].key == key) return e - 1;
    }
}

static void hash_insert(u32 idx) {
    u32 i = hash_key(R.slots[idx].key);
    while (R.hash[i]) i = (i + 1) & R.hash_mask;
    R.hash[i] = idx + 1;
}

static void hash_remove(u64 key) {
    u32 i = hash_key(key);
    while (R.hash[i] && R.slots[R.hash[i] - 1].key != key) i = (i + 1) & R.hash_mask;
    if (!R.hash[i]) return;
    /* backward-shift deletion keeps probe chains intact without tombstones */
    u32 j = i;
    for (;;) {
        R.hash[i] = 0;
        for (;;) {
            j = (j + 1) & R.hash_mask;
            if (!R.hash[j]) return;
            u32 home = hash_key(R.slots[R.hash[j] - 1].key);
            /* move entry j to the hole i if its home is not cyclically in (i, j] */
            if (i <= j ? (home <= i || home > j) : (home <= i && home > j)) break;
        }
        R.hash[i] = R.hash[j];
        i = j;
    }
}

/* ---------------- lists ---------------- */
static void pending_add(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (s->flags & F_PENDING) return;
    s->flags |= F_PENDING;
    s->pend_pos = R.pending_count;
    R.pending[R.pending_count++] = idx;
}

static void pending_remove(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (!(s->flags & F_PENDING)) return;
    u32 last = R.pending[--R.pending_count];
    R.pending[s->pend_pos] = last;
    R.slots[last].pend_pos = s->pend_pos;
    s->flags &= (u8)~F_PENDING;
}

static void list_add(u32 *list, u32 *count, u32 *pos_field, u32 idx) {
    if (*pos_field != NONE) return;
    *pos_field = *count;
    list[(*count)++] = idx;
}

static void with_deps_remove(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (s->res_pos == NONE) return;
    u32 last = R.with_deps[--R.with_deps_count];
    R.with_deps[s->res_pos] = last;
    R.slots[last].res_pos = s->res_pos;
    s->res_pos = NONE;
}

static void waiting_remove(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (s->wait_pos == NONE) return;
    u32 last = R.waiting[--R.waiting_count];
    R.waiting[s->wait_pos] = last;
    R.slots[last].wait_pos = s->wait_pos;
    s->wait_pos = NONE;
}

static void lru_push(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (s->flags & F_IN_CACHE) return;
    u32 t = s->type;
    s->flags |= F_IN_CACHE;
    s->lru_next = NONE;
    s->lru_prev = R.lru_tail[t];
    if (R.lru_tail[t] != NONE) R.slots[R.lru_tail[t]].lru_next = idx;
    else R.lru_head[t] = idx;
    R.lru_tail[t] = idx;
}

static void lru_remove(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (!(s->flags & F_IN_CACHE)) return;
    u32 t = s->type;
    if (s->lru_prev != NONE) R.slots[s->lru_prev].lru_next = s->lru_next;
    else R.lru_head[t] = s->lru_next;
    if (s->lru_next != NONE) R.slots[s->lru_next].lru_prev = s->lru_prev;
    else R.lru_tail[t] = s->lru_prev;
    s->flags &= (u8)~F_IN_CACHE;
}

/* ---------------- slot lifetime ---------------- */
static void tex_hdr_free(ResSlot *s) {
    if (!s->tex_hdr) return;
    R.tex_hdr_free[R.tex_hdr_free_count++] = (u16)(s->tex_hdr - 1);
    s->tex_hdr = 0;
    s->flags &= (u8)~F_HDR_KNOWN;
}

static void slot_free(u32 idx) {
    ResSlot *s = &R.slots[idx];
    pending_remove(idx);
    lru_remove(idx);
    with_deps_remove(idx);
    waiting_remove(idx);
    tex_hdr_free(s);
    hash_remove(s->key);
    u16 gen = (u16)((s->gen + 1) & GEN_MASK);
    memset(s, 0, sizeof *s);
    s->gen = gen ? gen : 1;
    s->refcount = 0xFFFFFFFFu; /* marks free */
    s->lru_next = R.free_head;
    s->res_pos = s->wait_pos = NONE;
    R.free_head = idx;
    R.stats.slots_used--;
}

static OskResHandle acquire(u64 key, OskResType type, f32 priority) {
    if (!R.initialized || !key) return 0;
    u32 idx = hash_find(key);
    if (idx == NONE) {
        if (R.free_head == NONE) {
            OSK_LOGE("res: slot table full (%u)", R.cfg.max_resources);
            return 0;
        }
        idx = R.free_head;
        ResSlot *s = &R.slots[idx];
        R.free_head = s->lru_next;
        u16 gen = s->gen;
        memset(s, 0, sizeof *s);
        s->gen = gen;
        s->key = key;
        s->type = (u8)type;
        s->state = OSK_RES_UNLOADED;
        s->lru_prev = s->lru_next = NONE;
        s->res_pos = s->wait_pos = NONE;
        s->touch_frame = R.frame;
        hash_insert(idx);
        R.stats.slots_used++;
    }
    ResSlot *s = &R.slots[idx];
    if (s->type != type) {
        OSK_LOGE("res: key %016llx requested as type %d but is type %d", (unsigned long long)key, type, s->type);
        return 0;
    }
    s->refcount++;
    lru_remove(idx);
    if (s->touch_frame != R.frame || priority > s->priority) s->priority = priority;
    s->touch_frame = R.frame;
    if (s->state == OSK_RES_UNLOADED) pending_add(idx);
    return make_handle(idx);
}

OskResMesh osk_res_mesh_acquire(u64 key, f32 priority) { return acquire(key, OSK_RES_MESH, priority); }
OskResTexture osk_res_texture_acquire(u64 key, f32 priority) { return acquire(key, OSK_RES_TEXTURE, priority); }
OskResTerrain osk_res_terrain_acquire(u64 key, f32 priority) { return acquire(key, OSK_RES_TERRAIN, priority); }

static void gpu_alloc_cancel(u32 type, void *cookie) {
    if (!cookie) return;
    if (type == OSK_RES_MESH) R.gpu->mesh_alloc_cancel(R.gpu->user, cookie);
    else if (type == OSK_RES_TEXTURE) R.gpu->texture_alloc_cancel(R.gpu->user, cookie);
    else R.gpu->terrain_alloc_cancel(R.gpu->user, cookie);
}

static void gpu_destroy(u32 type, u32 h) {
    if (!h) return;
    if (type == OSK_RES_MESH) R.gpu->mesh_destroy(R.gpu->user, h);
    else if (type == OSK_RES_TEXTURE) R.gpu->texture_destroy(R.gpu->user, h);
    else R.gpu->terrain_destroy(R.gpu->user, h);
}

static void meta_free(ResSlot *s) {
    if (!s->meta) return;
    for (u32 i = 0; i < s->meta->dep_count; i++)
        if (s->meta->deps[i]) osk_res_release(s->meta->deps[i]);
    oskshim_heap_free(R.meta_heap, s->meta);
    s->meta = NULL;
}

/* Cancel the outstanding read of a slot. Returns 1 if fully cancelled (allocation returned). */
static int cancel_read(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (!s->stream) return 1;
    int r = osk_stream_cancel(s->stream);
    if (r == 0) return 0; /* callback will run with OSK_STREAM_CANCELLED */
    s->stream = 0;
    R.in_flight--;
    if (!(s->flags & F_HDR_PENDING)) {
        gpu_alloc_cancel(s->type, s->cookie);
        R.stats.type[s->type].in_flight_bytes -= s->pend_bytes;
    }
    s->cookie = s->dst = NULL;
    s->pend_bytes = 0;
    s->flags &= (u8)~(F_HDR_PENDING | F_UPGRADING);
    return 1;
}

static void unload_resident(u32 idx) {
    ResSlot *s = &R.slots[idx];
    OskResTypeStats *ts = &R.stats.type[s->type];
    gpu_destroy(s->type, s->gpu);
    if (s->type == OSK_RES_TEXTURE && (s->flags & F_TAIL)) R.stats.tex_tail_resident--;
    ts->resident_bytes -= s->bytes;
    ts->resident_count--;
    s->gpu = 0;
    s->bytes = 0;
    s->flags &= (u8)~(F_TAIL | F_DIRTY);
    with_deps_remove(idx);
    meta_free(s);
}

void osk_res_release(OskResHandle h) {
    u32 idx;
    ResSlot *s = slot_of(h, &idx);
    if (!s || s->refcount == 0) return;
    if (--s->refcount) return;
    switch (s->state) {
    case OSK_RES_RESIDENT:
        pending_remove(idx);
        if (!(s->flags & F_UPGRADING) || cancel_read(idx)) lru_push(idx); /* else pushed by the cancel callback */
        break;
    case OSK_RES_UNLOADED:
    case OSK_RES_FAILED: slot_free(idx); break;
    case OSK_RES_QUEUED:
        if (cancel_read(idx)) slot_free(idx);
        else s->state = OSK_RES_EVICTING;
        break;
    case OSK_RES_LOADING:
        waiting_remove(idx);
        gpu_alloc_cancel(s->type, s->cookie);
        R.stats.type[s->type].in_flight_bytes -= s->pend_bytes;
        meta_free(s);
        slot_free(idx);
        break;
    default: break;
    }
}

void osk_res_touch(OskResHandle h, f32 priority) {
    u32 idx;
    ResSlot *s = slot_of(h, &idx);
    if (!s) return;
    if (s->touch_frame == R.frame && priority <= s->priority) return;
    s->priority = (s->touch_frame == R.frame && s->priority > priority) ? s->priority : priority;
    s->touch_frame = R.frame;
    if (s->stream && s->state == OSK_RES_QUEUED) {
        f32 p = s->priority * 16.0f;
        osk_stream_set_priority(s->stream, R.cfg.stream_priority_base + (p > 1e7f ? 10000000u : (u32)p));
    }
    if (s->type == OSK_RES_TEXTURE && s->state == OSK_RES_RESIDENT && s->refcount && (s->flags & F_TAIL) &&
        !(s->flags & F_UPGRADING) && s->priority >= R.cfg.tex_upgrade_priority)
        pending_add(idx);
    if (s->meta) {
        static const f32 kind_w[4] = {1.0f, 0.5f, 0.5f, 0.25f};
        for (u32 i = 0; i < s->meta->dep_count; i++)
            if (s->meta->deps[i])
                osk_res_touch(s->meta->deps[i], s->priority * (s->type == OSK_RES_MESH ? kind_w[i & 3] : 1.0f));
    }
}

/* ---------------- queries ---------------- */
static u32 gpu_if_resident(OskResHandle h, u32 type) {
    ResSlot *s = slot_of(h, NULL);
    return (s && s->type == type && s->state == OSK_RES_RESIDENT) ? s->gpu : 0;
}
OskGpuMesh osk_res_mesh_gpu(OskResMesh h) { return gpu_if_resident(h, OSK_RES_MESH); }
OskGpuTexture osk_res_texture_gpu(OskResTexture h) { return gpu_if_resident(h, OSK_RES_TEXTURE); }
OskGpuMesh osk_res_terrain_gpu(OskResTerrain h) { return gpu_if_resident(h, OSK_RES_TERRAIN); }

OskGpuMesh osk_res_mesh_draw_info(OskResMesh h, const OskResSubmeshInfo **subs, u32 *count, f32 sphere[4]) {
    ResSlot *s = slot_of(h, NULL);
    if (!s || s->type != OSK_RES_MESH || s->state != OSK_RES_RESIDENT || !s->meta) {
        if (count) *count = 0;
        return 0;
    }
    if (subs) *subs = s->meta->subs;
    if (count) *count = s->meta->submesh_count;
    if (sphere) memcpy(sphere, s->meta->sphere, sizeof(f32) * 4);
    return s->gpu;
}

OskResState osk_res_state(OskResHandle h) {
    ResSlot *s = slot_of(h, NULL);
    return s ? (OskResState)s->state : OSK_RES_FAILED;
}

u32 osk_res_texture_first_mip(OskResTexture h) {
    ResSlot *s = slot_of(h, NULL);
    return s ? s->first_mip : 0;
}

/* ---------------- dependency binding ---------------- */
static u32 dep_ready(u32 h) {
    ResSlot *d = slot_of(h, NULL);
    return !d || d->state == OSK_RES_RESIDENT || d->state == OSK_RES_FAILED;
}

static void build_mesh_textures(const ResMeta *m) {
    for (u32 i = 0; i < m->material_count; i++) {
        OskMaterialTextures *t = &R.mat_scratch[i];
        t->diffuse = osk_res_texture_gpu(m->deps[i * 4 + 0]);
        t->normal = osk_res_texture_gpu(m->deps[i * 4 + 1]);
        t->glow = osk_res_texture_gpu(m->deps[i * 4 + 2]);
        t->env = osk_res_texture_gpu(m->deps[i * 4 + 3]);
    }
}

static void build_terrain_textures(const ResMeta *m, OskGpuTexture out[4][5]) {
    for (u32 q = 0; q < 4; q++)
        for (u32 l = 0; l < 5; l++) out[q][l] = osk_res_texture_gpu(m->deps[q * 5 + l]);
}

static void mark_dirty(u32 idx) {
    ResSlot *s = &R.slots[idx];
    if (s->flags & F_DIRTY) return;
    s->flags |= F_DIRTY;
    R.dirty[R.dirty_count++] = idx;
}

static void mark_failed(u32 idx, const char *why) {
    ResSlot *s = &R.slots[idx];
    OSK_LOGW("res: %016llx (type %d) failed: %s", (unsigned long long)s->key, s->type, why);
    s->state = OSK_RES_FAILED;
    pending_remove(idx);
    R.stats.failures++;
    if (s->refcount == 0) slot_free(idx);
}

static void finish_resident(u32 idx, u32 gpu) {
    ResSlot *s = &R.slots[idx];
    OskResTypeStats *ts = &R.stats.type[s->type];
    ts->in_flight_bytes -= s->pend_bytes;
    if (!gpu) {
        gpu_alloc_cancel(s->type, s->cookie);
        s->cookie = s->dst = NULL;
        s->pend_bytes = 0;
        meta_free(s);
        mark_failed(idx, "gpu create");
        return;
    }
    s->gpu = gpu;
    s->bytes = s->pend_bytes;
    s->pend_bytes = 0;
    s->cookie = s->dst = NULL;
    s->state = OSK_RES_RESIDENT;
    ts->resident_bytes += s->bytes;
    ts->resident_count++;
    ts->loads++;
    if (s->meta && s->meta->dep_count) list_add(R.with_deps, &R.with_deps_count, &s->res_pos, idx);
    if (s->refcount == 0) lru_push(idx);
}

static void create_with_deps(u32 idx) {
    ResSlot *s = &R.slots[idx];
    waiting_remove(idx);
    u32 gpu;
    if (s->type == OSK_RES_MESH) {
        build_mesh_textures(s->meta);
        gpu = R.gpu->mesh_create(R.gpu->user, s->cookie, R.mat_scratch);
    } else {
        OskGpuTexture lt[4][5];
        build_terrain_textures(s->meta, lt);
        gpu = R.gpu->terrain_create(R.gpu->user, s->cookie, (const OskGpuTexture(*)[5])lt);
    }
    finish_resident(idx, gpu);
}

static int late_binding(u32 type) {
    return type == OSK_RES_MESH ? R.cfg.ext.mesh_set_textures != NULL : R.cfg.ext.terrain_set_textures != NULL;
}

static u8 pass_for(u32 flags) {
    if (flags & OSK_MAT_SKY) return OSK_PASS_SKY;
    if (flags & OSK_MAT_WATER) return OSK_PASS_WATER;
    if (flags & OSK_MAT_ALPHA_BLEND) return OSK_PASS_TRANSLUCENT;
    if (flags & OSK_MAT_ALPHA_TEST) return OSK_PASS_ALPHA_TEST;
    return OSK_PASS_OPAQUE;
}

/* Mesh payload resident: validate, cache draw info, acquire textures. Returns 0 on bad payload. */
static int on_mesh_payload(u32 idx) {
    ResSlot *s = &R.slots[idx];
    const u8 *p = (const u8 *)s->dst;
    u32 size = s->pend_bytes;
    const OskMeshHeader *h = (const OskMeshHeader *)p;
    if (size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION || !h->submesh_count ||
        h->material_count > MESH_MAX_MATERIALS ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > size)
        return 0;
    u32 nsub = h->submesh_count, nmat = h->material_count;
    size_t bytes = sizeof(ResMeta) + nsub * sizeof(OskResSubmeshInfo) + nmat * 4 * sizeof(u32);
    ResMeta *m = (ResMeta *)oskshim_heap_alloc(R.meta_heap, bytes);
    if (!m) {
        OSK_LOGE("res: meta heap exhausted (%u used)", (u32)oskshim_heap_used(R.meta_heap));
        return 0;
    }
    memset(m, 0, bytes);
    m->submesh_count = (u16)nsub;
    m->material_count = (u16)nmat;
    m->dep_count = (u16)(nmat * 4);
    memcpy(m->sphere, h->sphere, sizeof m->sphere);
    m->subs = (OskResSubmeshInfo *)(m + 1);
    m->deps = (u32 *)(m->subs + nsub);
    s->meta = m;
    const OskMaterial *mats = (const OskMaterial *)(p + h->material_offset);
    for (u32 i = 0; i < nmat; i++) {
        /* slot 3: palette texture (env_mask_key) for greyscale-to-palette effects (contract v1.3, E3), else env */
        const u64 slot3 = (mats[i].flags & (OSK_MAT_PALETTE_COLOR | OSK_MAT_PALETTE_ALPHA)) ? mats[i].env_mask_key
                                                                                            : mats[i].env_key;
        const u64 keys[4] = {mats[i].diffuse_key, mats[i].normal_key, mats[i].glow_key, slot3};
        for (u32 k = 0; k < 4; k++)
            m->deps[i * 4 + k] = keys[k] ? osk_res_texture_acquire(keys[k], s->priority) : 0;
    }
    const OskSubmesh *subs = (const OskSubmesh *)(p + h->submesh_offset);
    for (u32 i = 0; i < nsub; i++) {
        u32 mi = subs[i].material < nmat ? subs[i].material : 0;
        const OskMaterial *mt = nmat ? &mats[mi] : NULL;
        u32 tex = nmat ? (m->deps[mi * 4] & IDX_MASK) : IDX_MASK;
        m->subs[i].submesh = (u16)i;
        m->subs[i].pass = mt ? pass_for(mt->flags) : OSK_PASS_OPAQUE;
        m->subs[i].shader = mt ? mt->shader_class : OSK_SHADER_LIT;
        m->subs[i].material_sort = ((tex & 0xFFFFFu) << 10) | (idx & 0x3FFu);
    }
    return 1;
}

static int on_terrain_payload(u32 idx) {
    ResSlot *s = &R.slots[idx];
    const OskTerrainHeader *h = (const OskTerrainHeader *)s->dst;
    if (s->pend_bytes < sizeof *h || h->magic != OSK_TERRAIN_MAGIC || h->version != OSK_WORLD_VERSION) return 0;
    size_t bytes = sizeof(ResMeta) + TERRAIN_DEPS * sizeof(u32);
    ResMeta *m = (ResMeta *)oskshim_heap_alloc(R.meta_heap, bytes);
    if (!m) return 0;
    memset(m, 0, bytes);
    m->dep_count = TERRAIN_DEPS;
    m->deps = (u32 *)(m + 1);
    s->meta = m;
    for (u32 q = 0; q < 4; q++)
        for (u32 l = 0; l < 5; l++) {
            u64 k = h->quad[q].layer_keys[l];
            m->deps[q * 5 + l] = k ? osk_res_texture_acquire(k, s->priority) : 0;
        }
    return 1;
}

static int deps_all_ready(const ResMeta *m) {
    for (u32 i = 0; i < m->dep_count; i++)
        if (m->deps[i] && !dep_ready(m->deps[i])) return 0;
    return 1;
}

/* ---------------- stream completion ---------------- */
static void on_read_done(void *user, OskStreamId id, OskResult result, void *dst, u32 size) {
    OskResHandle h = (OskResHandle)(uintptr_t)user;
    u32 idx;
    ResSlot *s = slot_of(h, &idx);
    if (!s || s->stream != id) return; /* cannot happen: slots with reads in flight are never freed */
    s->stream = 0;
    R.in_flight--;
    int hdr = (s->flags & F_HDR_PENDING) != 0;
    int upgrade = (s->flags & F_UPGRADING) != 0;
    s->flags &= (u8)~(F_HDR_PENDING | F_UPGRADING);

    if (result == OSK_STREAM_CANCELLED || s->state == OSK_RES_EVICTING) {
        if (!hdr) {
            gpu_alloc_cancel(s->type, s->cookie);
            R.stats.type[s->type].in_flight_bytes -= s->pend_bytes;
        }
        s->cookie = s->dst = NULL;
        s->pend_bytes = 0;
        if (s->state == OSK_RES_RESIDENT) {
            if (s->refcount == 0) lru_push(idx); /* upgrade cancelled by release */
        } else if (s->state == OSK_RES_EVICTING || s->state == OSK_RES_QUEUED) {
            if (s->refcount) {
                s->state = OSK_RES_UNLOADED;
                pending_add(idx);
            } else {
                slot_free(idx);
            }
        }
        return;
    }
    if (result != OSK_OK) {
        if (!hdr) {
            gpu_alloc_cancel(s->type, s->cookie);
            R.stats.type[s->type].in_flight_bytes -= s->pend_bytes;
        }
        s->cookie = s->dst = NULL;
        s->pend_bytes = 0;
        if (upgrade) return; /* keep the tail */
        mark_failed(idx, "read error");
        return;
    }
    if (hdr) {
        const OskTextureHeader *th = &R.tex_headers[s->tex_hdr - 1];
        if (th->magic != OSK_TEXTURE_MAGIC || th->version != OSK_TEXTURE_VERSION || th->mip_count == 0 ||
            th->mip_count > OSK_TEXTURE_MAX_MIPS) {
            mark_failed(idx, "bad texture header");
            return;
        }
        s->flags |= F_HDR_KNOWN;
        s->state = OSK_RES_UNLOADED;
        pending_add(idx);
        return;
    }
    switch (s->type) {
    case OSK_RES_TEXTURE: {
        const OskTextureHeader *th = (const OskTextureHeader *)s->dst;
        if (th->magic != OSK_TEXTURE_MAGIC) {
            gpu_alloc_cancel(s->type, s->cookie);
            R.stats.type[s->type].in_flight_bytes -= s->pend_bytes;
            s->cookie = s->dst = NULL;
            s->pend_bytes = 0;
            if (!upgrade) mark_failed(idx, "bad texture payload");
            return;
        }
        u32 gpu = R.gpu->texture_create(R.gpu->user, s->cookie, s->pend_first_mip);
        if (upgrade) {
            OskResTypeStats *ts = &R.stats.type[OSK_RES_TEXTURE];
            ts->in_flight_bytes -= s->pend_bytes;
            if (!gpu) {
                gpu_alloc_cancel(s->type, s->cookie);
            } else {
                gpu_destroy(OSK_RES_TEXTURE, s->gpu); /* renderer defers the real free by frame fences */
                ts->resident_bytes += s->pend_bytes - s->bytes;
                s->gpu = gpu;
                s->bytes = s->pend_bytes;
                s->first_mip = 0;
                s->flags &= (u8)~F_TAIL;
                mark_dirty(idx);
                R.stats.tex_tail_resident--;
                R.stats.tex_upgrades++;
            }
            s->cookie = s->dst = NULL;
            s->pend_bytes = 0;
            return;
        }
        s->first_mip = s->pend_first_mip;
        if (s->first_mip) {
            s->flags |= F_TAIL;
            R.stats.tex_tail_resident++;
        }
        finish_resident(idx, gpu);
        if (gpu) {
            mark_dirty(idx);
        } else if (s->first_mip) {
            R.stats.tex_tail_resident--;
        }
        break;
    }
    case OSK_RES_MESH:
    case OSK_RES_TERRAIN: {
        int ok = s->type == OSK_RES_MESH ? on_mesh_payload(idx) : on_terrain_payload(idx);
        if (!ok) {
            gpu_alloc_cancel(s->type, s->cookie);
            R.stats.type[s->type].in_flight_bytes -= s->pend_bytes;
            s->cookie = s->dst = NULL;
            s->pend_bytes = 0;
            meta_free(s);
            mark_failed(idx, "bad payload");
            return;
        }
        if (late_binding(s->type) || deps_all_ready(s->meta)) {
            create_with_deps(idx);
        } else {
            s->state = OSK_RES_LOADING;
            s->wait_frames = 0;
            list_add(R.waiting, &R.waiting_count, &s->wait_pos, idx);
        }
        break;
    }
    default: break;
    }
    (void)dst;
    (void)size;
}

/* ---------------- budget / issue ---------------- */
static int evict_one(u32 type) {
    u32 idx = R.lru_head[type];
    if (idx == NONE) return 0;
    lru_remove(idx); /* cached slots never have a read in flight (see release / cancel callback) */
    unload_resident(idx);
    R.stats.type[type].evictions++;
    slot_free(idx);
    return 1;
}

/* Frees room for `type`. Cached (unreferenced) meshes and terrain keep their texture dependencies acquired, so once
 * every resident texture is pinned that way the texture LRU is empty and texture requests would block forever while
 * the mesh budget is not under pressure (T-E5: after the routes, 106-160 requests stayed pending at every pose with
 * tex 53099/53248 KB and 6 texture evictions in total). Evicting the oldest cached mesh/terrain releases its textures
 * into the texture LRU. Returns 1 when something was evicted. */
static int evict_for(u32 type) {
    if (evict_one(type)) return 1;
    if (type != OSK_RES_TEXTURE) return 0;
    return evict_one(OSK_RES_MESH) || evict_one(OSK_RES_TERRAIN);
}

static int ensure_budget(u32 type, u32 bytes, u32 *evictions_left) {
    OskResTypeStats *ts = &R.stats.type[type];
    while ((u64)ts->resident_bytes + ts->in_flight_bytes + bytes > R.cfg.budget[type]) {
        if (!*evictions_left || !evict_for(type)) return 0;
        (*evictions_left)--;
    }
    return 1;
}

static void *gpu_alloc(u32 type, u32 size, void **cookie) {
    if (type == OSK_RES_MESH) return R.gpu->mesh_alloc(R.gpu->user, size, cookie);
    if (type == OSK_RES_TEXTURE) return R.gpu->texture_alloc(R.gpu->user, size, cookie);
    return R.gpu->terrain_alloc(R.gpu->user, size, cookie);
}

static u32 stream_prio(const ResSlot *s) {
    f32 p = s->priority * 16.0f;
    return R.cfg.stream_priority_base + (p <= 0 ? 0u : p > 1e7f ? 10000000u : (u32)p);
}

static int tex_tail_enabled(void) { return R.cfg.tex_tail_max_dim && R.cfg.ext.mesh_set_textures; }

/* Returns 1 issued, 0 blocked by budget/alloc (stop issuing this type), -1 failed/skipped. */
static int issue(u32 idx, u32 *evictions_left) {
    ResSlot *s = &R.slots[idx];
    OskPak *pak;
    const OskPakEntry *e = osk_assets_find(s->key, &pak);
    static const u16 want_type[OSK_RES_TYPE_COUNT] = {OSK_ASSET_MESH, OSK_ASSET_TEXTURE, OSK_ASSET_TERRAIN};
    if (!e || e->type != want_type[s->type]) {
        pending_remove(idx);
        mark_failed(idx, e ? "wrong asset type" : "not found in any pak");
        return -1;
    }
    int upgrade = s->state == OSK_RES_RESIDENT;
    u32 offset = 0, read_size = e->size, alloc_size = e->size, first_mip = 0, prefix = 0;
    if (s->type == OSK_RES_TEXTURE && !upgrade && tex_tail_enabled() && !(s->flags & F_HDR_KNOWN)) {
        if (!s->tex_hdr && R.tex_hdr_free_count) s->tex_hdr = (u16)(R.tex_hdr_free[--R.tex_hdr_free_count] + 1);
        if (s->tex_hdr) {
            /* stage 1: read the 128-byte header into CPU memory to plan a mip-tail read */
            OskStreamId id = osk_stream_request_entry(pak, e, 0, &R.tex_headers[s->tex_hdr - 1],
                                                      sizeof(OskTextureHeader), stream_prio(s), on_read_done,
                                                      (void *)(uintptr_t)make_handle(idx));
            if (!id) return 0;
            pending_remove(idx);
            s->stream = id;
            s->state = OSK_RES_QUEUED;
            s->flags |= F_HDR_PENDING;
            R.in_flight++;
            return 1;
        }
    }
    if (s->type == OSK_RES_TEXTURE && !upgrade && (s->flags & F_HDR_KNOWN)) {
        const OskTextureHeader *th = &R.tex_headers[s->tex_hdr - 1];
        u32 k = 0;
        if (!(th->flags & OSK_TEXF_CUBE) && th->mip_count > 1 && s->priority < R.cfg.tex_upgrade_priority) {
            while (k + 1 < th->mip_count &&
                   ((u32)th->width >> k > R.cfg.tex_tail_max_dim || (u32)th->height >> k > R.cfg.tex_tail_max_dim))
                k++;
        }
        if (k > 0 && th->mip_offset[k] < th->data_size && (u64)th->data_offset + th->data_size <= e->size) {
            first_mip = k;
            prefix = th->data_offset;
            offset = th->data_offset + th->mip_offset[k];
            read_size = th->data_size - th->mip_offset[k];
            alloc_size = prefix + read_size;
        }
    }
    if (!ensure_budget(s->type, alloc_size, evictions_left)) {
        if (!(s->flags & F_PENDING)) return -1; /* freed by a mesh eviction (its last reference) */
        R.stats.budget_stalls++;
        return 0;
    }
    if (!(s->flags & F_PENDING)) return -1; /* evict_for released this slot's last reference */
    void *cookie = NULL;
    void *dst = gpu_alloc(s->type, alloc_size, &cookie);
    if (!dst) {
        /* renderer heap exhausted: free something of this type for next time */
        if (*evictions_left && evict_for(s->type)) (*evictions_left)--;
        R.stats.budget_stalls++;
        R.stats.gpu_alloc_failures++;
        return 0;
    }
    if (prefix) {
        /* mip-tail layout: [header region (data_offset bytes)][levels first_mip..] so the renderer
         * finds level first_mip at payload + data_offset */
        memset(dst, 0, prefix);
        memcpy(dst, &R.tex_headers[s->tex_hdr - 1], sizeof(OskTextureHeader));
    }
    OskStreamId id = osk_stream_request_entry(pak, e, offset, (u8 *)dst + prefix, read_size, stream_prio(s),
                                              on_read_done, (void *)(uintptr_t)make_handle(idx));
    if (!id) {
        gpu_alloc_cancel(s->type, cookie);
        return 0;
    }
    pending_remove(idx);
    s->stream = id;
    s->dst = dst;
    s->cookie = cookie;
    s->pend_bytes = alloc_size;
    s->pend_first_mip = (u8)first_mip;
    R.stats.type[s->type].in_flight_bytes += alloc_size;
    R.in_flight++;
    if (upgrade) s->flags |= F_UPGRADING;
    else s->state = OSK_RES_QUEUED;
    return 1;
}

/* ---------------- update ---------------- */
static void rebind_dirty(void) {
    for (u32 i = 0; i < R.with_deps_count; i++) {
        ResSlot *s = &R.slots[R.with_deps[i]];
        if (!late_binding(s->type) || !s->meta) continue;
        int dirty = 0;
        for (u32 d = 0; d < s->meta->dep_count && !dirty; d++) {
            ResSlot *t = s->meta->deps[d] ? slot_of(s->meta->deps[d], NULL) : NULL;
            dirty = t && (t->flags & F_DIRTY);
        }
        if (!dirty) continue;
        if (s->type == OSK_RES_MESH) {
            build_mesh_textures(s->meta);
            R.cfg.ext.mesh_set_textures(R.gpu->user, s->gpu, R.mat_scratch);
        } else {
            OskGpuTexture lt[4][5];
            build_terrain_textures(s->meta, lt);
            R.cfg.ext.terrain_set_textures(R.gpu->user, s->gpu, (const OskGpuTexture(*)[5])lt);
        }
        R.stats.rebinds++;
    }
    for (u32 i = 0; i < R.dirty_count; i++) R.slots[R.dirty[i]].flags &= (u8)~F_DIRTY;
    R.dirty_count = 0;
}

void osk_res_update(void) {
    if (!R.initialized) return;
    R.stats.budget_stalls = 0;

    /* 1. meshes/terrain waiting for textures (v1 binding) */
    for (u32 i = 0; i < R.waiting_count;) {
        u32 idx = R.waiting[i];
        ResSlot *s = &R.slots[idx];
        if (deps_all_ready(s->meta) || ++s->wait_frames > R.cfg.tex_wait_frames) {
            create_with_deps(idx); /* removes from waiting (swap) */
            continue;
        }
        i++;
    }

    /* 2. late binding: push changed texture handles to dependents */
    if (R.dirty_count) rebind_dirty();

    /* 3. issue the highest-priority pending requests */
    u32 evictions_left = R.cfg.max_evict_per_update;
    u32 slots_free = R.cfg.max_in_flight > R.in_flight ? R.cfg.max_in_flight - R.in_flight : 0;
    u32 k = slots_free < R.cfg.max_issue_per_update ? slots_free : R.cfg.max_issue_per_update;
    if (k && R.pending_count) {
        u32 top[MAX_ISSUE];
        f32 topp[MAX_ISSUE];
        u32 n = 0;
        for (u32 i = 0; i < R.pending_count; i++) {
            u32 idx = R.pending[i];
            f32 p = R.slots[idx].priority;
            if (n == k && p <= topp[n - 1]) continue;
            u32 j = n < k ? n++ : n - 1;
            while (j > 0 && topp[j - 1] < p) {
                top[j] = top[j - 1];
                topp[j] = topp[j - 1];
                j--;
            }
            top[j] = idx;
            topp[j] = p;
        }
        u32 blocked = 0;
        for (u32 i = 0; i < n; i++) {
            /* an earlier issue may have evicted a mesh whose release freed this pending slot */
            if (!(R.slots[top[i]].flags & F_PENDING)) continue;
            u32 type = R.slots[top[i]].type;
            if (blocked & (1u << type)) continue;
            if (issue(top[i], &evictions_left) == 0) blocked |= 1u << type;
        }
    }
    R.frame++;
}

const OskResStats *osk_res_stats(void) {
    R.stats.pending = R.pending_count;
    R.stats.in_flight = R.in_flight;
    R.stats.waiting_deps = R.waiting_count;
    R.stats.meta_heap_used = (u32)oskshim_heap_used(R.meta_heap);
    for (u32 t = 0; t < OSK_RES_TYPE_COUNT; t++) R.stats.type[t].budget_bytes = R.cfg.budget[t];
    return &R.stats;
}

/* ---------------- init / shutdown ---------------- */
void osk_res_default_config(OskResConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->max_resources = 8192;
    cfg->budget[OSK_RES_MESH] = 48u << 20;
    cfg->budget[OSK_RES_TEXTURE] = 96u << 20;
    cfg->budget[OSK_RES_TERRAIN] = 16u << 20;
    cfg->max_in_flight = 16;
    cfg->max_issue_per_update = 8;
    cfg->max_evict_per_update = 32;
    cfg->meta_heap_bytes = 2u << 20;
    cfg->max_tex_headers = 2048;
    cfg->tex_tail_max_dim = 64;
    cfg->tex_upgrade_priority = 24.0f;
    cfg->tex_wait_frames = 60;
    cfg->stream_priority_base = 0;
}

OskResult osk_res_init(const OskResConfig *cfg) {
    if (R.initialized) return OSK_ERR_BUSY;
    if (!cfg || !cfg->gpu) return OSK_ERR_GENERIC;
    memset(&R, 0, sizeof R);
    R.cfg = *cfg;
    R.gpu = cfg->gpu;
    /* OskGpuApi v2 late binding takes effect unless the caller overrides it via cfg->ext. */
    if (R.gpu && !R.cfg.ext.mesh_set_textures) R.cfg.ext.mesh_set_textures = R.gpu->mesh_set_textures;
    if (R.gpu && !R.cfg.ext.terrain_set_textures) R.cfg.ext.terrain_set_textures = R.gpu->terrain_set_textures;
    if (R.cfg.max_resources == 0 || R.cfg.max_resources > (1u << IDX_BITS)) R.cfg.max_resources = 8192;
    if (R.cfg.max_issue_per_update > MAX_ISSUE) R.cfg.max_issue_per_update = MAX_ISSUE;
    if (R.cfg.max_tex_headers > 0xFFFE) R.cfg.max_tex_headers = 0xFFFE;
    u32 n = R.cfg.max_resources;
    u32 hcap = 1;
    while (hcap < n * 2) hcap <<= 1;
    R.slots = (ResSlot *)oskshim_alloc(sizeof(ResSlot) * n);
    R.hash = (u32 *)oskshim_alloc(sizeof(u32) * hcap);
    R.pending = (u32 *)oskshim_alloc(sizeof(u32) * n * 4);
    R.tex_headers = (OskTextureHeader *)oskshim_alloc(sizeof(OskTextureHeader) * (R.cfg.max_tex_headers + 1));
    R.tex_hdr_free = (u16 *)oskshim_alloc(sizeof(u16) * (R.cfg.max_tex_headers + 1));
    R.meta_mem = oskshim_alloc(R.cfg.meta_heap_bytes);
    R.meta_heap = R.meta_mem ? oskshim_heap_create(R.meta_mem, R.cfg.meta_heap_bytes) : NULL;
    if (!R.slots || !R.hash || !R.pending || !R.tex_headers || !R.tex_hdr_free || !R.meta_heap) {
        oskshim_free(R.slots);
        oskshim_free(R.hash);
        oskshim_free(R.pending);
        oskshim_free(R.tex_headers);
        oskshim_free(R.tex_hdr_free);
        oskshim_free(R.meta_mem);
        memset(&R, 0, sizeof R);
        return OSK_ERR_NOMEM;
    }
    R.with_deps = R.pending + n;
    R.waiting = R.pending + 2 * n;
    R.dirty = R.pending + 3 * n;
    R.hash_mask = hcap - 1;
    R.free_head = NONE;
    for (u32 i = n; i-- > 0;) {
        R.slots[i].gen = 1;
        R.slots[i].refcount = 0xFFFFFFFFu;
        R.slots[i].lru_next = R.free_head;
        R.free_head = i;
    }
    for (u32 i = 0; i < R.cfg.max_tex_headers; i++) R.tex_hdr_free[R.tex_hdr_free_count++] = (u16)i;
    for (u32 t = 0; t < OSK_RES_TYPE_COUNT; t++) R.lru_head[t] = R.lru_tail[t] = NONE;
    R.initialized = 1;
    return OSK_OK;
}

void osk_res_shutdown(void) {
    if (!R.initialized) return;
    /* 1. cancel everything in flight; drain cancelled callbacks */
    for (u32 i = 0; i < R.cfg.max_resources; i++) {
        ResSlot *s = &R.slots[i];
        if (s->refcount == 0xFFFFFFFFu || !s->stream) continue;
        if (cancel_read(i)) {
            if (s->state == OSK_RES_QUEUED) s->state = OSK_RES_UNLOADED;
        } else if (s->state != OSK_RES_RESIDENT) {
            s->state = OSK_RES_EVICTING;
        }
    }
    for (int spin = 0; R.in_flight && spin < 100000; spin++) {
        osk_stream_pump(1000);
        if (R.in_flight) oskshim_sleep_us(100);
    }
    /* 2. destroy dependents before their textures, then everything else */
    for (u32 pass = 0; pass < 2; pass++)
        for (u32 i = 0; i < R.cfg.max_resources; i++) {
            ResSlot *s = &R.slots[i];
            if (s->refcount == 0xFFFFFFFFu) continue;
            if (pass == 0 && s->type == OSK_RES_TEXTURE) continue;
            if (s->state == OSK_RES_RESIDENT) unload_resident(i);
            else if (s->state == OSK_RES_LOADING) {
                gpu_alloc_cancel(s->type, s->cookie);
                meta_free(s);
            }
        }
    oskshim_free(R.slots);
    oskshim_free(R.hash);
    oskshim_free(R.pending);
    oskshim_free(R.tex_headers);
    oskshim_free(R.tex_hdr_free);
    oskshim_free(R.meta_mem);
    memset(&R, 0, sizeof R);
}
