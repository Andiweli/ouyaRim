/* Procedural grass, see grass.h. Expansion = tools/oskview draw_grass (B6 reference), seeds and point coordinates
 * identical so the two agree instance for instance (except the water grasses: the runtime evaluates the GRAS
 * units-from-water rule against the cell water height, water_ok; oskview skips them). */
#include "grass/grass.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <osk/hash.h>
#include <osk/landscape.h>
#include <osk/world.h>

#include "asset/asset_shim.h"
#include "core/frame.h"
#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "world/synth_mesh.h"
#include "world/world.h" /* osk_world_ready_cells: the water height of the cell a chunk is built in */

#define G_MAX_TYPES 64
#define G_MAX_CHUNKS 96
#define G_CHUNK_U 1024.f           /* a chunk: a sixteenth of a cell (q: x in the low 2 bits, y above) */
#define G_BLOCK_U 256.f            /* Skyrim's planting block: two terrain squares a side */
#define G_BLOCKS 4u                /* blocks a side of a chunk */
#define G_MAX_SUBS 32     /* chunk submeshes: (type, source submesh) groups */
#define G_MAX_MATS 4      /* source materials per grass mesh */
#define G_TCACHE 4        /* cached terrain payloads (cells) */
#define G_PI 3.14159265f

typedef struct GType {
    const OskGrassType *t;
    u8 *mesh_mem;          /* CPU copy of the OSKM payload */
    const OskMeshHeader *mh;
    OskResTexture tex[G_MAX_MATS];
    OskGpuTexture gpu[G_MAX_MATS]; /* GPU handle the chunks were last bound with (mip upgrade / eviction changes it) */
    f32 radius;            /* object-space bounding radius */
    u8 ok;
} GType;

typedef struct Chunk {
    u8 used, built, empty;
    s16 gx, gy;
    u8 q;
    u32 cell;              /* index into the OSKG cell table */
    OskGpuMesh mesh;
    u32 bytes;
    u32 instances, tris;
    u32 instances_far, tris_far; /* density LOD: tier-0 blades only */
    u16 nsub;               /* 2 per group: [tier 0 | tier 1] */
    f32 bmin[3], bmax[3];
    u32 last_frame;
    u32 tex_gen;            /* G.tex_gen its textures were bound at */
    u8 grp_type[G_MAX_SUBS]; /* per group (material gi): source type and its material, for texture rebinds */
    u8 grp_mat[G_MAX_SUBS];
} Chunk;

typedef struct TCache {
    u8 state;              /* 0 free, 1 reading, 2 ready, 3 failed */
    s16 gx, gy;
    u8 *mem;
    u32 size;
    OskStreamId id;
    u32 last_frame;
} TCache;

/* Two thirds of a square's plants stood there all at once when the player came within density_lod_distance of it. On the Amiga each
 * plant has a distance of its own at which it fades in (grass_v's fade, blended: android/gles_core.c, k_thin_vs), those two thirds
 * from THIN_FAR to THIN_NEAR, the others over the last part of the radius; and a square is one draw for each kind and not two. */
#define THIN_FAR 0.f
typedef struct Inst { /* expansion scratch */
    u16 type;
    u8 tier;               /* density LOD: 0 = kept at distance, 1 = near only */
    u8 shade;              /* GRAS colour range: vertex rgb * shade / 255 (255 = as authored) */
    u8 cut;                /* Amiga (THIN_NEAR): 1 - how far this one is seen / the radius, * 127 */
    f32 m[12];
} Inst;

static struct {
    int init;
    OskGrassConfig cfg;
    u32 world;
    u8 *table_mem;
    const OskGrassHeader *h;
    const OskGrassType *types;
    const OskGrassSet *sets;
    const OskLeU16 *list;
    const OskGrassCell *cells;
    GType gt[G_MAX_TYPES];
    u32 ntypes;
    u8 need_water;                 /* a type follows the water (units_from_water): chunk builds need the cell's water */
    f32 S, R, k;
    Chunk ch[G_MAX_CHUNKS];
    TCache tc[G_TCACHE];
    u32 near_slice;   /* build_slice_us, fade_band as set up (osk_grass_set_reach) */
    f32 near_fade;
    u8 *heap_mem;
    OskShimHeap *heap;
    u32 frame;
    Inst *inst;
    OskGrassStats st;
    /* T-P4: async open (table, then the type meshes, streamed; was ~27 synchronous reads per world change) */
    u32 gen;                       /* bumped by grass_close: completions of an older open free their buffer */
    u8 loading;                    /* table or meshes in flight */
    u8 parked;                     /* interior: chunks freed, table + meshes kept for the way back out */
    OskStreamId table_req;
    u8 *table_pend;
    u32 table_size;
    OskStreamId mesh_req[G_MAX_TYPES];
    u8 *mesh_pend[G_MAX_TYPES];
    u32 mesh_size[G_MAX_TYPES];
    u32 meshes_pending;
    u32 tex_gen;                   /* bumped when a type texture's GPU handle changes: chunks rebind (mesh_set_textures) */
    OskGpuMesh dead[G_MAX_CHUNKS * 2]; /* T-RT: meshes of freed chunks, destroyed in osk_grass_idle (render thread idle) */
    u32 ndead;
} G;

/* T-SPIKE: a chunk build in progress (one at a time; phase 2 is time-sliced over frames, OskGrassConfig.build_slice_us) */
typedef struct Grp { u16 type, sub; u32 inst_first, inst_count, inst0, vfirst, vcount, ifirst, icount; } Grp;
static Grp s_grp[G_MAX_SUBS];
static OskMaterialTextures s_btex[G_MAX_SUBS];
static struct {
    Chunk *c;                /* NULL = none */
    u8 *mem;
    void *cookie;
    OskSynthLayout lay;
    u32 ngrp;
    Inst *dst;
    f32 bias[3], inv[3], mn[3], mx[3];
    u32 gi, ii, vo, io;      /* next group / instance, output vertex / index cursors */
    u32 tris, inst_total, tris_far, inst_far;
    u32 us, steps;
    u32 phase, row, ni, us_begin; /* phase 0 = expanding (next placement row, instances so far), 1 = vertices */
    int has_water;           /* the chunk's cell has water, at water_z (GRAS units-from-water rule) */
    f32 water_z;
    int vc;                  /* current group: the source material has vertex colours */
    f32 z0, zs;              /* current group (no vertex colours): wind weight = (z - z0) * zs over the source submesh */
} BS;

void osk_grass_default_config(OskGrassConfig *c) {
    memset(c, 0, sizeof *c);
    c->enabled = 1;
    c->radius = 1280.f;
    c->fade_band = 256.f;
    c->far_density = 0.35f;
    c->density_lod_distance = 384.f;
    c->density_scale = 1.f;
    c->max_chunks = 48;
    c->max_instances_per_chunk = 768;
    c->max_verts_per_chunk = 32768;
    c->max_builds_per_frame = 1;
    c->max_tris_drawn = 60000;
    c->staging_bytes = 256u << 10;
    c->build_slice_us = 1500;
}

/* ---------------------------------------------------------------- open / close */
static void tc_drop(TCache *t) {
    if (t->state == 1) {
        if (osk_stream_cancel(t->id) != 1) {
            for (int spin = 0; t->state == 1 && spin < 100000; spin++) {
                osk_stream_pump(1000);
                if (t->state == 1) oskshim_sleep_us(100);
            }
        }
    }
    oskshim_heap_free(G.heap, t->mem);
    memset(t, 0, sizeof *t);
}

static void dead_flush(void) {
    for (u32 i = 0; i < G.ndead; i++)
        if (G.cfg.gpu) G.cfg.gpu->mesh_destroy(G.cfg.gpu->user, G.dead[i]);
    G.ndead = 0;
}

static void chunk_free(Chunk *c) {
    if (BS.c == c) { /* T-SPIKE: sliced build in progress */
        if (BS.phase == 1 && G.cfg.gpu) G.cfg.gpu->mesh_alloc_cancel(G.cfg.gpu->user, BS.cookie);
        BS.c = NULL;
    }
    if (c->mesh && G.cfg.gpu) {
        /* T-RT: a destroy from the game thread waits for the render thread (osk_gfx_rt_sync), which may be drawing this
         * very mesh: park it for osk_grass_idle, after the frame's osk_render_sync (no wait, and never freed under a draw) */
        if (g_osk_render_sync && G.ndead < OSK_ARRAY_COUNT(G.dead)) G.dead[G.ndead++] = c->mesh;
        else G.cfg.gpu->mesh_destroy(G.cfg.gpu->user, c->mesh);
    }
    G.st.gpu_bytes -= c->bytes;
    memset(c, 0, sizeof *c);
}

static void cancel_req(OskStreamId *id, u8 **mem) {
    if (*id && osk_stream_cancel(*id) == 1) oskshim_free(*mem); /* else the callback sees a stale gen and frees */
    *id = 0;
    *mem = NULL;
}

/* chunks + terrain cache only (interiors: the table and the type meshes stay for the way back out) */
static void grass_park(void) {
    for (u32 i = 0; i < G_MAX_CHUNKS; i++)
        if (G.ch[i].used) chunk_free(&G.ch[i]);
    for (u32 i = 0; i < G_TCACHE; i++) tc_drop(&G.tc[i]);
    G.parked = 1;
}

static void grass_close(void) {
    G.gen++;
    cancel_req(&G.table_req, &G.table_pend);
    for (u32 i = 0; i < G_MAX_TYPES; i++) cancel_req(&G.mesh_req[i], &G.mesh_pend[i]);
    G.meshes_pending = 0;
    G.loading = 0;
    grass_park();
    dead_flush(); /* close (world change / shutdown): the GPU side goes now, nothing may outlive G */
    G.parked = 0;
    for (u32 i = 0; i < G.ntypes; i++) {
        for (u32 m = 0; m < G_MAX_MATS; m++)
            if (G.gt[i].tex[m]) osk_res_release(G.gt[i].tex[m]);
        oskshim_free(G.gt[i].mesh_mem);
    }
    memset(G.gt, 0, sizeof G.gt);
    G.ntypes = 0;
    oskshim_free(G.table_mem);
    G.table_mem = NULL;
    G.h = NULL;
    G.world = 0;
    G.st.types = G.st.cells = 0;
}

/* stream request of a whole entry into a new buffer; user = (gen << 8) | slot.
 * Priority: grass tier (just above its terrain cache, below cells, above textures); grass is cosmetic and must not
 * delay what makes cells drawable (S1 ordering). */
static OskStreamId request_entry(u64 key, u32 type, u32 min_size, u32 slot, OskStreamCallback cb, u8 **mem, u32 *size) {
    OskPak *pak;
    const OskPakEntry *e = osk_assets_find(key, &pak);
    *mem = NULL;
    if (!e || e->type != type || e->size < min_size) return 0;
    u8 *m = (u8 *)oskshim_alloc(e->size);
    if (!m) return 0;
    OskStreamId id = osk_stream_request_entry(pak, e, 0, m, e->size, 0x30000100u, cb, (void *)(uintptr_t)((G.gen << 8) | slot));
    if (!id) {
        oskshim_free(m);
        return 0;
    }
    *mem = m;
    *size = e->size;
    return id;
}

/* all type meshes arrived (or failed): validate them, acquire textures, start drawing */
static void open_finish(void) {
    G.loading = 0;
    const OskGrassHeader *h = G.h;
    u32 ok = 0;
    for (u32 i = 0; i < G.ntypes; i++) {
        GType *g = &G.gt[i];
        if (!g->mesh_mem) continue;
        u32 ms = G.mesh_size[i];
        const OskMeshHeader *mh = (const OskMeshHeader *)g->mesh_mem;
        u32 stride = osk_vertex_stride(mh->vertex_format);
        if (ms < sizeof(OskMeshHeader) || mh->magic != OSK_MESH_MAGIC ||
            (mh->vertex_format != OSK_VF_STATIC && mh->vertex_format != OSK_VF_STATIC_NM) ||
            stride != mh->vertex_stride || (u64)mh->vertex_offset + (u64)mh->vertex_count * stride > ms ||
            (u64)mh->index_offset + (u64)mh->index_count * 2 > ms ||
            (u64)mh->submesh_offset + (u64)mh->submesh_count * sizeof(OskSubmesh) > ms ||
            (u64)mh->material_offset + (u64)mh->material_count * sizeof(OskMaterial) > ms || !mh->material_count) {
            oskshim_free(g->mesh_mem);
            g->mesh_mem = NULL;
            continue;
        }
        g->mh = mh;
        const OskMaterial *mat = (const OskMaterial *)(g->mesh_mem + mh->material_offset);
        for (u32 m = 0; m < mh->material_count && m < G_MAX_MATS; m++)
            if (mat[m].diffuse_key) g->tex[m] = osk_res_texture_acquire(mat[m].diffuse_key, 500.0f);
        f32 r = 0;
        for (int a = 0; a < 3; a++) {
            f32 e = fabsf(mh->bounds_min[a]) > fabsf(mh->bounds_max[a]) ? fabsf(mh->bounds_min[a]) : fabsf(mh->bounds_max[a]);
            r += e * e;
        }
        g->radius = sqrtf(r);
        g->ok = 1;
        ok++;
    }
    G.st.types = G.ntypes;
    G.st.cells = h->cell_count;
    G.need_water = 0;
    for (u32 i = 0; i < G.ntypes; i++) G.need_water |= G.types[i].units_from_water != 0;
    OSK_LOGI("grass: world %08x: %u types (%u meshes ok), %u cells, radius %.0f k %.2f", (unsigned)G.world,
             G.ntypes, ok, h->cell_count, (double)G.R, (double)G.k);
}

static void on_mesh(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)size;
    u32 u = (u32)(uintptr_t)user, slot = u & 0xFF;
    if ((u >> 8) != (G.gen & 0xFFFFFFu) || slot >= G_MAX_TYPES || G.mesh_req[slot] != id) {
        oskshim_free(dst);
        return;
    }
    G.mesh_req[slot] = 0;
    G.mesh_pend[slot] = NULL;
    if (r == OSK_OK) G.gt[slot].mesh_mem = (u8 *)dst;
    else oskshim_free(dst);
    if (G.meshes_pending && --G.meshes_pending == 0) open_finish();
}

static void on_table(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    u32 u = (u32)(uintptr_t)user;
    if ((u >> 8) != (G.gen & 0xFFFFFFu) || G.table_req != id) {
        oskshim_free(dst);
        return;
    }
    G.table_req = 0;
    G.table_pend = NULL;
    u8 *mem = (u8 *)dst;
    u32 n = size;
    const OskGrassHeader *h = (const OskGrassHeader *)mem;
#define SEC_OK(cnt, off, sz) ((u64)(off) + (u64)(cnt) * (sz) <= n && ((off) & 1u) == 0)
    if (r != OSK_OK || n < sizeof(OskGrassHeader) || h->magic != OSK_GRASS_MAGIC || h->version != OSK_GRASS_VERSION ||
        !SEC_OK(h->type_count, h->type_offset, sizeof(OskGrassType)) || !SEC_OK(h->set_count, h->set_offset, sizeof(OskGrassSet)) ||
        !SEC_OK(h->list_count, h->list_offset, 2) || !SEC_OK(h->cell_count, h->cell_offset, sizeof(OskGrassCell))) {
        OSK_LOGW("grass: bad OSKG table for %08x", (unsigned)G.world);
        oskshim_free(mem);
        G.loading = 0;
        return;
    }
#undef SEC_OK
    G.table_mem = mem;
    G.h = h;
    G.types = (const OskGrassType *)(mem + h->type_offset);
    G.sets = (const OskGrassSet *)(mem + h->set_offset);
    G.list = (const OskLeU16 *)(mem + h->list_offset);
    G.cells = (const OskGrassCell *)(mem + h->cell_offset);
    G.R = G.cfg.radius > 0 ? G.cfg.radius : (h->recommended_radius > 0.f ? h->recommended_radius : 2048.f);
    G.k = G.cfg.density_scale > 0 ? G.cfg.density_scale : 1.f;
    G.ntypes = h->type_count < G_MAX_TYPES ? h->type_count : G_MAX_TYPES;
    G.meshes_pending = 0;
    for (u32 i = 0; i < G.ntypes; i++) {
        G.gt[i].t = &G.types[i];
        G.mesh_req[i] = request_entry(G.types[i].mesh_key, OSK_ASSET_MESH, sizeof(OskMeshHeader), i, on_mesh, &G.mesh_pend[i],
                                      &G.mesh_size[i]);
        if (G.mesh_req[i]) G.meshes_pending++;
    }
    if (!G.meshes_pending) open_finish();
}

static void grass_open(u32 world) {
    grass_close();
    G.world = world;
    G.table_req = request_entry(osk_grass_table_key(world), OSK_ASSET_WORLD, sizeof(OskGrassHeader), 0, on_table, &G.table_pend,
                                &G.table_size);
    G.loading = G.table_req != 0;
}

/* ---------------------------------------------------------------- terrain cache */
static void on_terrain(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)id;
    (void)dst;
    (void)size;
    TCache *t = &G.tc[(u32)(uintptr_t)user];
    t->state = r == OSK_OK ? 2 : 3;
}

/* Returns the terrain payload of a cell when resident; requests it otherwise. */
static const OskTerrainHeader *terrain_get(s32 gx, s32 gy) {
    TCache *free_slot = NULL, *lru = NULL;
    for (u32 i = 0; i < G_TCACHE; i++) {
        TCache *t = &G.tc[i];
        if (t->state && t->gx == gx && t->gy == gy) {
            t->last_frame = G.frame;
            if (t->state != 2) return NULL;
            const OskTerrainHeader *th = (const OskTerrainHeader *)t->mem;
            if (t->size < sizeof *th || th->magic != OSK_TERRAIN_MAGIC || !osk_terrain_sound(th, t->size)) return NULL;
            return th;
        }
        if (!t->state) free_slot = t;
        else if (t->state != 1 && (!lru || t->last_frame < lru->last_frame)) lru = t;
    }
    TCache *t = free_slot ? free_slot : lru;
    if (!t) return NULL;
    if (t->state) tc_drop(t);
    OskPak *pak;
    const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_TERRAIN, G.h->terrain_world_form_id, (u32)gx, (u32)gy), &pak);
    if (!e || e->type != OSK_ASSET_TERRAIN) return NULL;
    t->mem = (u8 *)oskshim_heap_alloc(G.heap, e->size);
    if (!t->mem) return NULL;
    t->size = e->size;
    t->gx = (s16)gx;
    t->gy = (s16)gy;
    t->last_frame = G.frame;
    t->state = 1;
    t->id = osk_stream_request_entry(pak, e, 0, t->mem, e->size, 0x30000000u, on_terrain, (void *)(uintptr_t)(t - G.tc));
    if (!t->id) {
        oskshim_heap_free(G.heap, t->mem);
        memset(t, 0, sizeof *t);
    }
    return NULL;
}

/* ---------------------------------------------------------------- expansion */
static u32 ghash(u32 a, u32 b, u32 c) {
    const OskLeU32 v[3] = {{a}, {b}, {c}};
    return (u32)osk_fnv1a64(v, sizeof v, OSK_FNV64_OFFSET);
}
static f32 gfrac(u32 h) { return (f32)(h & 0xFFFFFF) / 16777216.f; }

typedef struct TerrSample {
    const OskTerrainHeader *th;
    const u8 *vb, *wb;
    int ix, iy;
    f32 fx, fy;
    u8 layers;
    u8 checker;            /* terr_checker(th), set by the caller once per cell (terr_height) */
} TerrSample;

static void terr_at(TerrSample *s, const OskTerrainHeader *th, f32 lx, f32 ly, int *q_out) {
    if (lx < 0) lx = 0;
    if (ly < 0) ly = 0;
    if (lx > 4095.f) lx = 4095.f;
    if (ly > 4095.f) ly = 4095.f;
    int q = (lx >= 2048.f ? 1 : 0) + (ly >= 2048.f ? 2 : 0);
    f32 qx = (lx - (f32)(q & 1) * 2048.f) / 128.f, qy = (ly - (f32)(q >> 1) * 2048.f) / 128.f;
    s->th = th;
    s->ix = qx < 15.f ? (int)qx : 15;
    s->iy = qy < 15.f ? (int)qy : 15;
    s->fx = qx - (f32)s->ix;
    s->fy = qy - (f32)s->iy;
    s->vb = (const u8 *)th + th->quad[q].vertex_offset;
    s->wb = (const u8 *)th + th->quad[q].weight_offset;
    s->layers = th->quad[q].layer_count;
    if (q_out) *q_out = q;
}

static f32 bil(const TerrSample *s, f32 a, f32 b, f32 c, f32 d) {
    return (a * (1 - s->fx) + b * s->fx) * (1 - s->fy) + (c * (1 - s->fx) + d * s->fx) * s->fy;
}
#define TV(s, x, y) ((s)->vb + (((y) * 17 + (x)) * 16))
static void terr_normal(const TerrSample *s, f32 n[3]) {
    int x = s->ix, y = s->iy;
    for (int a = 0; a < 3; a++) {
#define N(xx, yy) ((f32)((const s8 *)(TV(s, xx, yy) + 8))[a] / 127.f)
        n[a] = bil(s, N(x, y), N(x + 1, y), N(x, y + 1), N(x + 1, y + 1));
#undef N
    }
    f32 l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l > 1e-6f) n[0] /= l, n[1] /= l, n[2] /= l;
    else n[0] = n[1] = 0, n[2] = 1;
}
/* 1 when the terrain's own indices split quad (1,0) SE-NW, i.e. the pak uses Skyrim's checkerboard diagonals. */
static int terr_checker(const OskTerrainHeader *th) {
    if (th->index_count < 12u || (th->index_offset & 1u)) return 0;
    const u16 *pi = (const u16 *)((const u8 *)th + th->index_offset) + 6;
    int sw = 0, ne = 0;
    for (int k = 0; k < 6; k++) sw |= pi[k] == 1u, ne |= pi[k] == 19u;
    return !(sw && ne);
}
/* Height on the drawn triangle (not bilinear), so a blade's root sits on the rendered and collision surface. */
static f32 terr_height(const TerrSample *s) {
    int x = s->ix, y = s->iy;
    const OskTerrainHeader *th = s->th;
#define Z(xx, yy) ((f32)((const s16 *)TV(s, xx, yy))[2] * th->pos_scale[2] + th->pos_bias[2])
    const f32 sw = Z(x, y), se = Z(x + 1, y), nw = Z(x, y + 1), ne = Z(x + 1, y + 1);
#undef Z
    const f32 fx = s->fx, fy = s->fy;
    if (((x + y) & 1) && s->checker) { /* SE-NW diagonal */
        if (fx + fy <= 1.0f) return sw + (se - sw) * fx + (nw - sw) * fy;
        return ne - (ne - nw) * (1.0f - fx) - (ne - se) * (1.0f - fy);
    }
    if (fx >= fy) return sw + (se - sw) * fx + (ne - se) * fy; /* SW-NE diagonal */
    return sw + (ne - nw) * fx + (nw - sw) * fy;
}

/* Rotation taking +Z to n (Rodrigues), times the turn about z (its cosine c rolled evenly in -1..1, the sine positive: as
 * Skyrim, 0x46256e), times the scale 1 + grow (all axes, or the height alone): m = Tilt * Rz * S. */
static void inst_matrix(f32 m[12], f32 c, f32 grow, int uniform, const f32 n[3], int tilt, f32 px, f32 py, f32 pz) {
    const f32 s = sqrtf(1.f - c * c);
    const f32 sz = 1.f + grow, sx = uniform ? sz : 1.f;
    f32 rz[9] = {c, -s, 0, s, c, 0, 0, 0, 1};
    f32 t[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    if (tilt && n[2] < 0.9999f) {
        /* axis = z x n = (-n.y, n.x, 0), angle cos = n.z */
        f32 ax = -n[1], ay = n[0], sl = sqrtf(ax * ax + ay * ay);
        if (sl > 1e-6f) { /* n straight down (or degenerate): no defined axis, keep the blade upright */
            ax /= sl, ay /= sl;
            f32 cs = n[2], sn = sl, ic = 1 - cs;
            t[0] = cs + ax * ax * ic; t[1] = ax * ay * ic;      t[2] = ay * sn;
            t[3] = ax * ay * ic;      t[4] = cs + ay * ay * ic; t[5] = -ax * sn;
            t[6] = -ay * sn;          t[7] = ax * sn;           t[8] = cs;
        }
    }
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 3; k++) m[r * 4 + k] = (t[r * 3 + 0] * rz[0 + k] + t[r * 3 + 1] * rz[3 + k] + t[r * 3 + 2] * rz[6 + k]) * (k < 2 ? sx : sz);
    }
    m[3] = px;
    m[7] = py;
    m[11] = pz;
}

/* GRAS "units from water" (DATA@4) with its water type (DATA@8), d = ground height - water height (> 0 above):
 * 0 above at least, 1 above at most, 2 below at least, 3 below at most, 4 either at least, 5 either at most,
 * 6 either at most above (anything below, above by at most U), 7 either at most below. A cell without water is
 * infinitely far above it. */
static int water_ok(u32 mode, f32 units, int has_water, f32 water_z, f32 z) {
    if (!has_water) return mode == 0 || mode == 4 || mode == 7;
    const f32 d = z - water_z;
    switch (mode) {
    case 0: return d >= units;
    case 1: return d >= 0.f && d <= units;
    case 2: return d <= -units;
    case 3: return d <= 0.f && d >= -units;
    case 4: return d >= units || d <= -units;
    case 5: return d <= units && d >= -units;
    case 6: return d <= units;
    case 7: return d >= -units;
    default: return 1;
    }
}

/* Water height of the exterior cell (gx, gy) from the world's ready cells: 1 = has water (*z), 0 = none, -1 = the cell is
 * not ready (its header unknown yet). */
static int cell_water(s32 gx, s32 gy, f32 *z) {
    const OskWorldCell *cells[96];
    const u32 n = osk_world_ready_cells(cells, 96);
    for (u32 i = 0; i < n; i++) {
        const OskWorldCell *c = cells[i];
        if (c->interior || c->grid_x != gx || c->grid_y != gy || !c->hdr) continue;
        if (!(c->hdr->flags & OSK_CELLF_HAS_WATER) || !(c->hdr->water_height < 1e6f)) return 0;
        *z = c->hdr->water_height;
        return 1;
    }
    return -1;
}

/* The land's own colour as grey (Skyrim's weights, TESV.exe 0x462466) at the terrain vertex nearest to the sample. */
static f32 terr_grey(const TerrSample *s) {
    const u8 *c = TV(s, s->ix + (s->fx >= 0.5f), s->iy + (s->fy >= 0.5f)) + 12;
    return ((f32)c[0] * 0.31f + (f32)c[1] * 0.37f + (f32)c[2] * 0.32f) / 255.f;
}

/* One texture slot's presence at the 9 terrain vertices of a block (its centre vertex cx, cy of quadrant q): Skyrim plants a
 * texture's grass at full density where the texture has any weight at all and lets it run out towards the vertices without
 * it (0x4ba010); a layer (not the base) counts when one of the nine has more than a tenth of it. Returns 0 = none. */
static int slot_presence(const OskTerrainHeader *th, u32 q, u32 slot, int cx, int cy, u8 at[9]) {
    const u8 *wb = (const u8 *)th + th->quad[q].weight_offset;
    const u32 layers = th->quad[q].layer_count;
    int any = 0, strong = slot == 0;
    for (int k = 0; k < 9; k++) {
        const u8 *w = wb + ((cy - 1 + k / 3) * 17 + (cx - 1 + k % 3)) * 4;
        if (slot) {
            at[k] = w[slot - 1] > 0;
            strong |= w[slot - 1] > 25;
        } else { /* the base: what the layers leave (stored in 255ths: up to 2 of rounding is nothing) */
            int rest = 255;
            for (u32 l = 0; l + 1 < layers && l < 4; l++) rest -= w[l];
            at[k] = rest > 2;
        }
        any |= at[k];
    }
    return any && strong;
}

/* Expands chunk qi of a cell into G.inst, blocks *row.. of its 16, appending at *ni. T-SPIKE: stops after a block once
 * budget_us (0 = no limit) has passed since t0 and returns 0; 1 = done. Same plants in the same order however it is sliced.
 *
 * Skyrim's rule (TESV.exe 0x464d40, 0x4ba010, 0x461de0): the land is planted in blocks of 256 units round every second
 * terrain vertex. Each texture of the block sows its first 3 kinds, each kind by itself on its own grid: as many points a
 * side as its position range goes into 256, at most 256 / iMinGrassSize (20) = 12. A point grows a plant with the kind's
 * density as its chance, times the texture's presence there, somewhere within its grid square. */
static int expand(const OskGrassCell *gc, u32 qi, const OskTerrainHeader *th, u32 max_inst, u32 *row, u32 *ni_io,
                  u64 t0, u32 budget_us) {
    const f32 x0 = (f32)gc->grid_x * OSK_CELL_SIZE, y0 = (f32)gc->grid_y * OSK_CELL_SIZE;
    const u8 checker = (u8)terr_checker(th); /* once per cell, not per blade */
    const u32 q = ((qi & 3u) >> 1) | ((qi >> 3) << 1);
    const u32 first = *row;
    u32 ni = *ni_io;
    for (u32 b = first; b < G_BLOCKS * G_BLOCKS; b++) {
        if (budget_us && b > first && (u32)(oskshim_time_us() - t0) >= budget_us) {
            *row = b;
            *ni_io = ni;
            return 0;
        }
        const u32 bx = (qi & 3u) * G_BLOCKS + b % G_BLOCKS, by = (qi >> 2) * G_BLOCKS + b / G_BLOCKS; /* in the cell */
        const int cx = (int)(bx & 7u) * 2 + 1, cy = (int)(by & 7u) * 2 + 1;
        const f32 ox = (f32)bx * G_BLOCK_U, oy = (f32)by * G_BLOCK_U;
        for (u32 slot = 0; slot < 5; slot++) {
            const u16 si = gc->set[q][slot];
            u8 at[9];
            if (si == OSK_GRASS_NONE || si >= G.h->set_count || slot >= th->quad[q].layer_count) continue;
            if (!slot_presence(th, q, slot, cx, cy, at)) continue;
            const OskGrassSet *set = &G.sets[si];
            for (u32 t = 0; t < set->count && t < 3 && (u32)set->first + t < G.h->list_count; t++) {
                const u16 ti = G.list[set->first + t].v;
                if (ti >= G.ntypes || !G.gt[ti].ok) continue;
                const OskGrassType *gt = &G.types[ti];
                u32 n = G_BLOCK_U / OSK_GRASS_SKYRIM_SPACING;
                if (gt->position_range * (f32)n > G_BLOCK_U) n = (u32)(G_BLOCK_U / gt->position_range);
                if (!n) continue;
                const f32 step = G_BLOCK_U / (f32)n, dens = (f32)gt->density / 100.f * G.k;
                const f32 nz_lo = cosf((f32)gt->max_slope * G_PI / 180.f), nz_hi = cosf((f32)gt->min_slope * G_PI / 180.f);
                const u32 hb = ghash(gc->seed, by * 16u + bx, slot * 4u + t);
                for (u32 j = 0; j < n; j++) for (u32 i = 0; i < n; i++) {
                    const u32 hp = ghash(hb, i, j);
                    const f32 roll = gfrac(hp);
                    if (roll >= dens) continue;
                    f32 u = ((f32)i + 0.5f) * 2.f / (f32)n, v = ((f32)j + 0.5f) * 2.f / (f32)n;
                    const u32 iu = u >= 1.f, iv = v >= 1.f, k = iv * 3 + iu;
                    u -= (f32)iu, v -= (f32)iv;
                    const f32 here = ((f32)at[k] * (1 - u) + (f32)at[k + 1] * u) * (1 - v) + ((f32)at[k + 3] * (1 - u) + (f32)at[k + 4] * u) * v;
                    if (roll >= dens * here) continue;
                    const f32 lx = ox + ((f32)i + gfrac(ghash(hp, 1, 2))) * step, ly = oy + ((f32)j + gfrac(ghash(hp, 3, 4))) * step;
                    TerrSample ts;
                    terr_at(&ts, th, lx, ly, NULL);
                    ts.checker = checker;
                    f32 nrm[3];
                    terr_normal(&ts, nrm);
                    if (nrm[2] < nz_lo || nrm[2] > nz_hi + 1e-5f) continue;
                    const f32 z = terr_height(&ts);
                    if (gt->units_from_water && !water_ok(gt->water_mode, (f32)gt->units_from_water, BS.has_water, BS.water_z, z)) {
                        G.st.skipped_water++;
                        continue;
                    }
                    if (ni >= max_inst) {
                        G.st.skipped_budget++;
                        continue;
                    }
                    Inst *in = &G.inst[ni++];
                    in->type = ti;
                    in->tier = gfrac(ghash(hp, 9, 10)) < G.cfg.far_density ? 0 : 1;
                    in->cut = 0;
                    { /* brightness (0x46245f): the land's grey times 1 - colour range, give or take a quarter of the range */
                        const f32 cr = gt->color_range > 0.f ? (gt->color_range < 1.f ? gt->color_range : 1.f) : 0.f;
                        f32 br = terr_grey(&ts) * (1.f - cr + cr * 0.25f * (gfrac(ghash(hp, 11, 12)) * 2.f - 1.f));
                        br = br < 0.f ? 0.f : br > 0.99f ? 0.99f : br;
                        in->shade = (u8)(br * 255.f + 0.5f);
                    }
                    const f32 grow = gt->height_range * (gfrac(ghash(hp, 5, 6)) * 2.f - 1.f);
                    inst_matrix(in->m, gfrac(ghash(hp, 7, 8)) * 2.f - 1.f, grow, (gt->flags & OSK_GRASSF_UNIFORM_SCALE) != 0, nrm,
                                (gt->flags & OSK_GRASSF_FIT_TO_SLOPE) != 0, x0 + lx, y0 + ly, z);
                }
            }
        }
    }
    *row = G_BLOCKS * G_BLOCKS;
    *ni_io = ni;
    return 1;
}

/* ---------------------------------------------------------------- chunk build */
static int types_textures_ready(void) {
    for (u32 i = 0; i < G.ntypes; i++)
        for (u32 m = 0; m < G_MAX_MATS; m++) {
            OskResTexture t = G.gt[i].tex[m];
            if (t && !osk_res_texture_gpu(t) && osk_res_state(t) != OSK_RES_FAILED) return 0;
        }
    return 1;
}

/* T-SPIKE: a chunk build runs in BS over one or more frames (chunk_build_step):
 *   phase 0  expand (terrain sampling per placement point; sliced by rows)
 *   layout   sort, group, bounds, GPU allocation + header (one go, after the last expand row)
 *   phase 1  vertex generation (sliced every 8 instances), then mesh_create.
 * Starts c's build. 0 = not now (terrain or textures not ready), 2 = started. */
static int chunk_build_begin(Chunk *c) {
    const OskGrassCell *gc = &G.cells[c->cell];
    if (!terrain_get(gc->grid_x, gc->grid_y)) return 0;
    if (!types_textures_ready()) return 0;
    BS.has_water = 0;
    BS.water_z = 0.f;
    if (G.need_water) { /* a type of this world follows the water: wait for the cell's header (it is near: ready) */
        const int w = cell_water(gc->grid_x, gc->grid_y, &BS.water_z);
        if (w < 0) return 0;
        BS.has_water = w;
    }
    c->built = 1;
    BS.c = c;
    BS.phase = 0;
    BS.row = BS.ni = 0;
    BS.us = BS.us_begin = BS.steps = 0;
    return 2;
}

/* Layout after the last expand row. 0 = GPU allocation failed (c retried later), 1 = done (empty or no groups),
 * 2 = vertex generation pending (phase 1). */
static int chunk_build_layout(Chunk *c) {
    u32 ni = BS.ni;
    if (!ni) {
        c->empty = 1;
        G.st.chunks_empty++;
        return 1;
    }
    /* counting sort by type */
    static u32 cnt[G_MAX_TYPES], cnt0[G_MAX_TYPES], start[G_MAX_TYPES];
    memset(cnt, 0, sizeof cnt);
    memset(cnt0, 0, sizeof cnt0);
    for (u32 i = 0; i < ni; i++) {
        cnt[G.inst[i].type]++;
        cnt0[G.inst[i].type] += G.inst[i].tier == 0;
    }
    /* groups = (type, source submesh); vertex budget */
    u32 ngrp = 0, nv = 0, nidx = 0, s = 0;
    for (u32 t = 0; t < G.ntypes; t++) {
        start[t] = s;
        s += cnt[t];
    }
    /* stable reorder into the upper half of the instance scratch: by type, tier-0 blades first within a type */
    Inst *dst = G.inst + G.cfg.max_instances_per_chunk;
    {
        static u32 pos0[G_MAX_TYPES], pos1[G_MAX_TYPES];
        for (u32 t = 0; t < G.ntypes; t++) {
            pos0[t] = start[t];
            pos1[t] = start[t] + cnt0[t];
        }
        for (u32 i = 0; i < ni; i++) {
            const Inst *in = &G.inst[i];
            dst[in->tier ? pos1[in->type]++ : pos0[in->type]++] = *in;
        }
    }
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (u32 t = 0; t < G.ntypes; t++) {
        if (!cnt[t]) continue;
        u32 used = 0; /* instances of t some group draws (the vertex budget may cut the tail): the bounds cover those */
        const OskMeshHeader *mh = G.gt[t].mh;
        const OskSubmesh *sm = (const OskSubmesh *)((const u8 *)mh + mh->submesh_offset);
        for (u32 k = 0; k < mh->submesh_count && ngrp < G_MAX_SUBS / 2; k++) {
            if (sm[k].material >= G_MAX_MATS) continue;
            u32 icount = cnt[t];
            u32 per_v = sm[k].vertex_count;
            if (!per_v || !sm[k].index_count) continue;
            if (icount * per_v > 65535u) icount = 65535u / per_v;
            if (nv + icount * per_v > G.cfg.max_verts_per_chunk)
                icount = nv < G.cfg.max_verts_per_chunk ? (G.cfg.max_verts_per_chunk - nv) / per_v : 0;
            if (!icount) {
                G.st.skipped_budget += cnt[t];
                continue;
            }
            if (icount > used) used = icount;
            Grp *g = &s_grp[ngrp++];
            g->type = (u16)t;
            g->sub = (u16)k;
            g->inst_first = start[t];
            g->inst_count = icount;
            g->inst0 = cnt0[t] < icount ? cnt0[t] : icount;
            g->vfirst = nv;
            g->vcount = icount * per_v;
            g->ifirst = nidx;
            g->icount = icount * sm[k].index_count;
            nv += g->vcount;
            nidx += g->icount;
        }
        for (u32 i = start[t]; i < start[t] + used; i++) {
            const f32 *m = dst[i].m;
            f32 r = G.gt[t].radius * sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
            f32 p[3] = {m[3], m[7], m[11]};
            for (int a = 0; a < 3; a++) {
                if (p[a] - r < mn[a]) mn[a] = p[a] - r;
                if (p[a] + r > mx[a]) mx[a] = p[a] + r;
            }
        }
    }
    if (!ngrp) {
        c->empty = 1;
        G.st.chunks_empty++;
        return 1;
    }
    OskSynthLayout lay = osk_synth_layout(ngrp * 2, ngrp, nv, nidx);
    void *cookie = NULL;
    u8 *mem = (u8 *)G.cfg.gpu->mesh_alloc(G.cfg.gpu->user, lay.size, &cookie);
    if (!mem) {
        c->built = 0;
        return 0;
    }
    OskMeshHeader *h = (OskMeshHeader *)mem;
    osk_synth_header(h, &lay, OSK_SYNTH_GRASS, ngrp * 2, ngrp, nv, nidx); /* 2 submeshes (tiers) per group, as laid out (audit #2: was ngrp -> the upper half of the groups never drew) */
    { /* zero the 16-byte alignment gaps between sections (never read; keeps the payload deterministic) */
        u32 ends[4] = {lay.submesh_offset + ngrp * 2 * (u32)sizeof(OskSubmesh), lay.material_offset + ngrp * (u32)sizeof(OskMaterial),
                       lay.vertex_offset + nv * (u32)sizeof(OskSynthVert), lay.index_offset + nidx * 2u};
        u32 next[4] = {lay.material_offset, lay.vertex_offset, lay.index_offset, lay.size};
        for (int k = 0; k < 4; k++)
            if (next[k] > ends[k]) memset(mem + ends[k], 0, next[k] - ends[k]);
    }
    for (int a = 0; a < 3; a++) {
        BS.bias[a] = (mn[a] + mx[a]) * 0.5f;
        f32 half = (mx[a] - mn[a]) * 0.5f + 1.f;
        h->pos_scale[a] = half / 32767.f;
        h->pos_bias[a] = BS.bias[a];
        BS.inv[a] = 32767.f / half;
        h->bounds_min[a] = mn[a];
        h->bounds_max[a] = mx[a];
        h->sphere[a] = BS.bias[a];
    }
    f32 ex = mx[0] - mn[0], ey = mx[1] - mn[1], ez = mx[2] - mn[2];
    h->sphere[3] = 0.5f * sqrtf(ex * ex + ey * ey + ez * ez);
    memcpy(BS.mn, mn, sizeof mn);
    memcpy(BS.mx, mx, sizeof mx);
    BS.mem = mem;
    BS.cookie = cookie;
    BS.lay = lay;
    BS.ngrp = ngrp;
    BS.dst = dst;
    BS.gi = BS.ii = BS.vo = BS.io = 0;
    BS.tris = BS.inst_total = BS.tris_far = BS.inst_far = 0;
    BS.phase = 1;
    return 2;
}

/* Submesh pair + material + textures of group gi (first instance of the group). */
static void chunk_build_group(u32 gi) {
    const Grp *g = &s_grp[gi];
    const GType *gty = &G.gt[g->type];
    const OskMeshHeader *mh = gty->mh;
    const u8 *mb = (const u8 *)mh;
    const OskSubmesh *sm = &((const OskSubmesh *)(mb + mh->submesh_offset))[g->sub];
    const OskMaterial *srcm = &((const OskMaterial *)(mb + mh->material_offset))[sm->material];
    const OskMeshHeader *h = (const OskMeshHeader *)BS.mem;
    OskSubmesh *osm = (OskSubmesh *)(BS.mem + BS.lay.submesh_offset);
    OskMaterial *omat = (OskMaterial *)(BS.mem + BS.lay.material_offset);
    { /* submesh 2gi = tier-0 blades (drawn at every distance), 2gi+1 = tier-1 blades (near chunks only) */
        u32 per_i = g->icount / g->inst_count, per_v = g->vcount / g->inst_count;
        OskSubmesh *a = &osm[2 * gi], *b = &osm[2 * gi + 1];
        memset(a, 0, sizeof *a * 2);
        a->vertex_first = g->vfirst;
        a->vertex_count = g->inst0 * per_v;
        a->index_first = g->ifirst;
        a->index_count = g->inst0 * per_i;
        b->vertex_first = g->vfirst; /* indices are relative to the group's first vertex */
        b->vertex_count = g->vcount;
        b->index_first = g->ifirst + a->index_count;
        b->index_count = g->icount - a->index_count;
        if (THIN_FAR > 0.f) b->index_first = g->ifirst, b->index_count = g->icount; /* both, drawn instead of the first */
        a->material = b->material = (u16)gi;
        memcpy(a->sphere, h->sphere, sizeof a->sphere);
        memcpy(b->sphere, h->sphere, sizeof b->sphere);
        BS.tris_far += a->index_count / 3;
        BS.inst_far += g->inst0;
    }
    omat[gi] = *srcm;
    omat[gi].flags = (srcm->flags & (OSK_MAT_VERTEX_COLOR)) | OSK_MAT_ALPHA_TEST | OSK_MAT_TWO_SIDED;
    if (!omat[gi].alpha_ref) omat[gi].alpha_ref = 128;
    omat[gi].shader_class = OSK_SHADER_FOLIAGE;
    omat[gi].alpha = 1.f;
    omat[gi].env_scale = G.R;
    omat[gi].specular[3] = G.cfg.fade_band;
    memset(&s_btex[gi], 0, sizeof s_btex[gi]);
    s_btex[gi].diffuse = gty->tex[sm->material] ? osk_res_texture_gpu(gty->tex[sm->material]) : 0;
    if (BS.c) {
        BS.c->grp_type[gi] = (u8)g->type;
        BS.c->grp_mat[gi] = (u8)(sm->material < G_MAX_MATS ? sm->material : 0);
    }
    BS.vo = g->vfirst;
    BS.io = g->ifirst;
    /* Wind sway weight (grass_v: vertex alpha squared). Grass with vertex colours carries it in the alpha as authored;
     * without them the weight rises with the height in the blade (0 at the root, 1 at the top): the source submesh's
     * z range, the same for every instance of the group (once here, not per instance). */
    BS.vc = (srcm->flags & OSK_MAT_VERTEX_COLOR) != 0;
    BS.z0 = BS.zs = 0.f;
    if (!BS.vc) {
        const u32 stride = mh->vertex_stride;
        const u8 *sv = mb + mh->vertex_offset + (size_t)sm->vertex_first * stride;
        f32 lo = 1e30f, hi = -1e30f;
        for (u32 v = 0; v < sm->vertex_count; v++) {
            const f32 z = ((const s16 *)(sv + (size_t)v * stride))[2] * mh->pos_scale[2] + mh->pos_bias[2];
            lo = z < lo ? z : lo;
            hi = z > hi ? z : hi;
        }
        BS.z0 = lo;
        BS.zs = hi - lo > 1e-3f ? 1.f / (hi - lo) : 0.f;
    }
}

/* One instance of group gi: transformed, re-quantised vertices + rebased indices. */
static void chunk_build_instance(u32 gi, u32 ii) {
    const Grp *g = &s_grp[gi];
    const OskMeshHeader *mh = G.gt[g->type].mh;
    const u8 *mb = (const u8 *)mh;
    const OskSubmesh *sm = &((const OskSubmesh *)(mb + mh->submesh_offset))[g->sub];
    u32 stride = mh->vertex_stride;
    const u8 *sv = mb + mh->vertex_offset + (size_t)sm->vertex_first * stride;
    const u16 *si = (const u16 *)(mb + mh->index_offset) + sm->index_first;
    OskSynthVert *ov = (OskSynthVert *)(BS.mem + BS.lay.vertex_offset);
    u16 *oi = (u16 *)(BS.mem + BS.lay.index_offset);
    f32 ps[3] = {mh->pos_scale[0], mh->pos_scale[1], mh->pos_scale[2]};
    f32 pb[3] = {mh->pos_bias[0], mh->pos_bias[1], mh->pos_bias[2]};
    const f32 *m = BS.dst[g->inst_first + ii].m;
    f32 isc = 1.f / sqrtf(m[2] * m[2] + m[6] * m[6] + m[10] * m[10]);
    u32 vo = BS.vo, io = BS.io;
    u32 local = (vo - g->vfirst);
    /* Skyrim lights grass with the instance's up axis, not the bent blade normals (smooth meadow shading): every
     * vertex gets the instance's local +Z in world space. */
    s8 up[3];
    for (int a = 0; a < 3; a++) {
        f32 w = m[a * 4 + 2] * isc * 127.f;
        up[a] = (s8)(w > 127.f ? 127 : w < -127.f ? -127 : (int)w);
    }
    const int vc = BS.vc;
    const f32 z0 = BS.z0, zs = BS.zs;
    const u32 shade = BS.dst[g->inst_first + ii].shade; /* GRAS colour range (255 = none) */
    const u8 cut = BS.dst[g->inst_first + ii].cut;
    for (u32 v = 0; v < sm->vertex_count; v++) {
        const u8 *s0 = sv + (size_t)v * stride;
        const s16 *q = (const s16 *)s0;
        f32 p[3] = {q[0] * ps[0] + pb[0], q[1] * ps[1] + pb[1], q[2] * ps[2] + pb[2]};
        OskSynthVert *o = &ov[vo++];
        for (int a = 0; a < 3; a++) {
            f32 w = m[a * 4] * p[0] + m[a * 4 + 1] * p[1] + m[a * 4 + 2] * p[2] + m[a * 4 + 3];
            o->pos[a] = osk_synth_q16(w, BS.bias[a], BS.inv[a]);
        }
        o->pos[3] = 0;
        for (int a = 0; a < 3; a++) o->nrm[a] = up[a];
        o->nrm[3] = (s8)cut;
        memcpy(o->uv, s0 + 12, 4);
        memcpy(o->col, s0 + 16, 4);
        if (shade < 255u)
            for (int a = 0; a < 3; a++) o->col[a] = (u8)(((u32)o->col[a] * shade + 127u) / 255u);
        if (!vc) {
            f32 t = (p[2] - z0) * zs;
            o->col[3] = (u8)((t < 0.f ? 0.f : t > 1.f ? 1.f : t) * 255.f + 0.5f);
        }
    }
    for (u32 x = 0; x < sm->index_count; x++) oi[io++] = (u16)(si[x] + local);
    BS.vo = vo;
    BS.io = io;
}

/* T-SPIKE: advances BS's chunk build by up to budget_us (0 = to the end): expand rows (checked per row), then the
 * layout, then vertex generation (checked every 8 instances), then the GPU mesh. Returns 1 when the chunk finished
 * (drawable, empty, or dropped for a retry), 0 = more next frame. */
static int (*s_hidden)(const f32 mn[3], const f32 mx[3]); /* osk_grass_set_occ_test */
static u32 s_logged_step;
/* T-RTIDLE: 0 = the render thread may be working: no GPU object is made or freed (gfx would wait for it) */
static int s_gpu_ok = 1;
static int chunk_build_step(u32 budget_us) {
    Chunk *c = BS.c;
    u64 t0 = oskshim_time_us();
    u32 n = 0;
    BS.steps++;
    if (BS.phase == 0) { /* BS.us gets this step's whole time once, wherever the step ends */
        const OskGrassCell *gc = &G.cells[c->cell];
        const OskTerrainHeader *th = terrain_get(gc->grid_x, gc->grid_y);
        int done = th && expand(gc, c->q, th, G.cfg.max_instances_per_chunk, &BS.row, &BS.ni, t0, budget_us);
        if (!done) {
            u32 us = (u32)(oskshim_time_us() - t0);
            BS.us += us;
            BS.us_begin += us;
            if (us > G.st.max_step_us) G.st.max_step_us = us;
            if (th) return 0;
            c->built = 0; /* terrain dropped from the grass cache mid-build: start over later */
            BS.c = NULL;
            return 1;
        }
        if (!s_gpu_ok) { /* the layout allocates the mesh: osk_grass_idle */
            u32 us0 = (u32)(oskshim_time_us() - t0);
            BS.us += us0;
            BS.us_begin += us0;
            if (us0 > G.st.max_step_us) G.st.max_step_us = us0;
            return 0;
        }
        int r = chunk_build_layout(c);
        u32 us = (u32)(oskshim_time_us() - t0);
        BS.us_begin += us;
        if (BS.us_begin > G.st.max_begin_us) G.st.max_begin_us = BS.us_begin;
        if (r != 2) {
            BS.us += us;
            if (us > G.st.max_step_us) G.st.max_step_us = us;
            BS.c = NULL;
            return 1;
        }
    }
    while (BS.gi < BS.ngrp) {
        const Grp *g = &s_grp[BS.gi];
        if (BS.ii == 0) chunk_build_group(BS.gi);
        chunk_build_instance(BS.gi, BS.ii);
        if (++BS.ii >= g->inst_count) {
            BS.tris += g->icount / 3;
            BS.inst_total += g->inst_count;
            BS.gi++;
            BS.ii = 0;
        }
        if (budget_us && (++n & 7u) == 0 && BS.gi < BS.ngrp && (u32)(oskshim_time_us() - t0) >= budget_us) {
            u32 us = (u32)(oskshim_time_us() - t0);
            BS.us += us;
            if (us > G.st.max_step_us) G.st.max_step_us = us;
            return 0;
        }
    }
    if (!s_gpu_ok) { /* mesh_create: osk_grass_idle */
        u32 us = (u32)(oskshim_time_us() - t0);
        BS.us += us;
        if (us > G.st.max_step_us) G.st.max_step_us = us;
        return 0;
    }
    BS.c = NULL;
#ifndef OSK_DEVICE
    if (getenv("OSK_GRASS_HASH")) { /* T-SPIKE test: sliced builds must produce the same payload as whole builds */
        u64 hh = 1469598103934665603ull;
        for (u32 k = 0; k < BS.lay.size; k++) hh = (hh ^ BS.mem[k]) * 1099511628211ull;
        OSK_LOGI("grass: chunk %d,%d q%u built: %u bytes, hash %016llx, %u steps", c->gx, c->gy, (unsigned)c->q,
                 (unsigned)BS.lay.size, (unsigned long long)hh, (unsigned)BS.steps);
    }
#endif
    OskGpuMesh gm = G.cfg.gpu->mesh_create(G.cfg.gpu->user, BS.cookie, s_btex);
    u32 us = (u32)(oskshim_time_us() - t0);
    if (us > G.st.max_step_us) G.st.max_step_us = us;
    BS.us += us;
    if (!gm) {
        G.cfg.gpu->mesh_alloc_cancel(G.cfg.gpu->user, BS.cookie);
        c->empty = 1;
        return 1;
    }
    c->mesh = gm;
    c->tex_gen = G.tex_gen;
    c->bytes = BS.lay.size;
    c->nsub = (u16)(BS.ngrp * 2);
    c->instances_far = BS.inst_far;
    c->tris_far = BS.tris_far;
    c->instances = BS.inst_total;
    c->tris = BS.tris;
    memcpy(c->bmin, BS.mn, sizeof BS.mn);
    memcpy(c->bmax, BS.mx, sizeof BS.mx);
    G.st.gpu_bytes += BS.lay.size;
    G.st.chunks_built++;
    G.st.last_build_us = BS.us;
    G.st.last_build_steps = BS.steps;
    if (BS.us > G.st.max_build_us || G.st.max_step_us > s_logged_step) { /* new maxima only (rare) */
        s_logged_step = G.st.max_step_us;
        OSK_LOGI("grass: build %u us in %u frame(s) (step max %u us, begin max %u us, slice %u us)", (unsigned)BS.us,
                 (unsigned)BS.steps, (unsigned)G.st.max_step_us, (unsigned)G.st.max_begin_us,
                 (unsigned)G.cfg.build_slice_us);
    }
    if (BS.us > G.st.max_build_us) G.st.max_build_us = BS.us;
    return 1;
}

/* ---------------------------------------------------------------- frame */
static f32 rect_dist(f32 x0, f32 y0, f32 size, const f32 cam[3]) {
    f32 dx = cam[0] < x0 ? x0 - cam[0] : cam[0] > x0 + size ? cam[0] - x0 - size : 0;
    f32 dy = cam[1] < y0 ? y0 - cam[1] : cam[1] > y0 + size ? cam[1] - y0 - size : 0;
    return sqrtf(dx * dx + dy * dy);
}
static f32 chunk_dist(const Chunk *c, const f32 cam[3]) {
    return rect_dist((f32)c->gx * OSK_CELL_SIZE + (f32)(c->q & 3) * G_CHUNK_U, (f32)c->gy * OSK_CELL_SIZE + (f32)(c->q >> 2) * G_CHUNK_U,
                     G_CHUNK_U, cam);
}

static int find_cell(s32 gx, s32 gy) {
    u32 lo = 0, hi = G.h->cell_count;
    while (lo < hi) { /* sorted by (grid_y, grid_x) */
        u32 mid = (lo + hi) >> 1;
        const OskGrassCell *c = &G.cells[mid];
        if (c->grid_y < gy || (c->grid_y == gy && c->grid_x < gx)) lo = mid + 1;
        else hi = mid;
    }
    return lo < G.h->cell_count && G.cells[lo].grid_x == gx && G.cells[lo].grid_y == gy ? (int)lo : -1;
}

static void select_chunks(const f32 cam[3]) {
    const f32 R = G.R, keep = G.R + 256.f;
    s32 cx0 = (s32)floorf((cam[0] - R) / OSK_CELL_SIZE), cx1 = (s32)floorf((cam[0] + R) / OSK_CELL_SIZE);
    s32 cy0 = (s32)floorf((cam[1] - R) / OSK_CELL_SIZE), cy1 = (s32)floorf((cam[1] + R) / OSK_CELL_SIZE);
    for (s32 gy = cy0; gy <= cy1; gy++)
        for (s32 gx = cx0; gx <= cx1; gx++) {
            int ci = find_cell(gx, gy);
            if (ci < 0) continue;
            for (u32 q = 0; q < 16; q++) {
                f32 x0 = (f32)gx * OSK_CELL_SIZE + (f32)(q & 3) * G_CHUNK_U, y0 = (f32)gy * OSK_CELL_SIZE + (f32)(q >> 2) * G_CHUNK_U;
                f32 d = rect_dist(x0, y0, G_CHUNK_U, cam);
                if (d > R) continue;
                Chunk *hit = NULL, *free_c = NULL, *far_c = NULL;
                f32 far_d = 0;
                for (u32 i = 0; i < G.cfg.max_chunks && i < G_MAX_CHUNKS; i++) {
                    Chunk *c = &G.ch[i];
                    if (c->used && c->gx == gx && c->gy == gy && c->q == q) { hit = c; break; }
                    if (!c->used) { if (!free_c) free_c = c; continue; }
                    f32 cd = chunk_dist(c, cam);
                    if (cd > far_d) { far_d = cd; far_c = c; }
                }
                if (hit) { hit->last_frame = G.frame; continue; }
                Chunk *c = free_c;
                if (!c && far_c && far_d > d) { chunk_free(far_c); c = far_c; }
                if (!c) continue;
                memset(c, 0, sizeof *c);
                c->used = 1;
                c->gx = (s16)gx;
                c->gy = (s16)gy;
                c->q = (u8)q;
                c->cell = (u32)ci;
                c->last_frame = G.frame;
            }
        }
    for (u32 i = 0; i < G_MAX_CHUNKS; i++) {
        Chunk *c = &G.ch[i];
        if (!c->used || c->last_frame == G.frame) continue;
        f32 cd = chunk_dist(c, cam);
        if (cd > keep) chunk_free(c);
    }
}

static void chunk_builds(const f32 cam[3], u32 slice_us) {
    u32 builds = 0;
    if (BS.c) { /* T-SPIKE: continue the sliced build first */
        chunk_build_step(slice_us);
        builds = G.cfg.max_builds_per_frame; /* one build's time per frame */
    }
    u8 tried[G_MAX_CHUNKS] = {0};
    while (builds < G.cfg.max_builds_per_frame) {
        Chunk *c = NULL; /* the nearest one missing */
        f32 best = 0.f;
        for (u32 i = 0; i < G_MAX_CHUNKS; i++) {
            if (!G.ch[i].used || G.ch[i].built || tried[i]) continue;
            const f32 d = chunk_dist(&G.ch[i], cam);
            if (!c || d < best) c = &G.ch[i], best = d;
        }
        if (!c) break;
        tried[c - G.ch] = 1;
        int r = chunk_build_begin(c);
        if (r == 2) {
            r = chunk_build_step(slice_us);
            if (!r) break; /* more next frame */
        }
        if (r && !c->empty) builds++;
    }
}

/* Type textures whose GPU handle changed (a mip upgrade replaced it, or eviction dropped it): bump G.tex_gen. Touches them
 * too, so textures of drawn grass stay resident at the priority they were acquired with. */
static void tex_scan(int touch) {
    for (u32 i = 0; i < G.ntypes; i++)
        for (u32 m = 0; m < G_MAX_MATS; m++) {
            OskResTexture t = G.gt[i].tex[m];
            if (!t) continue;
            if (touch) osk_res_touch(t, 500.0f);
            const OskGpuTexture g = osk_res_texture_gpu(t);
            if (g != G.gt[i].gpu[m]) {
                G.gt[i].gpu[m] = g;
                G.tex_gen++;
            }
        }
}

/* Built chunks bound with older handles get the current ones (no stale or evicted texture handle is ever drawn). */
static void chunks_rebind(void) {
    if (!G.cfg.gpu || !G.cfg.gpu->mesh_set_textures) return;
    for (u32 i = 0; i < G_MAX_CHUNKS; i++) {
        Chunk *c = &G.ch[i];
        if (!c->used || !c->mesh || c->tex_gen == G.tex_gen) continue;
        OskMaterialTextures tx[G_MAX_SUBS];
        memset(tx, 0, sizeof tx);
        const u32 ngrp = c->nsub / 2u;
        for (u32 gi = 0; gi < ngrp && gi < G_MAX_SUBS; gi++) {
            const u32 ty = c->grp_type[gi];
            if (ty < G.ntypes) tx[gi].diffuse = G.gt[ty].gpu[c->grp_mat[gi]];
        }
        G.cfg.gpu->mesh_set_textures(G.cfg.gpu->user, c->mesh, tx);
        c->tex_gen = G.tex_gen;
    }
}

static f32 s_idle_cam[3];
static int s_idle_due;
/* T-RTIDLE: the GPU side of the chunk builds, after the frame's osk_render_sync. The frame's draw list may still name a
 * chunk freed here: its handle is stale by then, so the draw is skipped. */
void osk_grass_idle(void) {
    if (G.ndead) dead_flush(); /* parked / evicted chunks of earlier frames: the render thread is idle now */
    if (!s_idle_due) return;
    s_idle_due = 0;
    if (!G.init || !G.h || G.loading || G.parked || !G.cfg.enabled) return;
    chunks_rebind();
    select_chunks(s_idle_cam);
    chunk_builds(s_idle_cam, 1u); /* the shortest slice: the bulk of a build runs in osk_grass_frame, beside the render thread */
}

void osk_grass_frame(const OskFrameView *v, OskDrawList *out, u32 world_form) {
    if (!G.init || !v || !out) return;
    G.frame++;
    G.st.chunks_drawn = G.st.instances_drawn = G.st.tris_drawn = G.st.draws = G.st.chunks_over_budget = G.st.chunks_far = G.st.chunks_hidden = 0;
    if (!world_form) { /* interior: keep the table + meshes, free the chunks once */
        if (G.world && !G.parked) grass_park();
        return;
    }
    G.parked = 0;
    if (world_form != G.world) grass_open(world_form);
    if (!G.h || G.loading || !G.cfg.enabled) return;
    tex_scan(1);
    if (g_osk_render_sync) { /* T-RTIDLE: the CPU part of a build now, its GPU calls in osk_grass_idle */
        s_gpu_ok = 0;
        if (BS.c) chunk_build_step(G.cfg.build_slice_us);
        s_gpu_ok = 1;
        memcpy(s_idle_cam, v->cam_pos, sizeof s_idle_cam);
        s_idle_due = 1;
    } else {
        chunks_rebind();
        select_chunks(v->cam_pos);
        chunk_builds(v->cam_pos, G.cfg.build_slice_us);
    }
    u32 resident = 0, nvis = 0;
    struct { Chunk *c; f32 pd, t, rd; int far; } vis[G_MAX_CHUNKS];
    /* budget priority: distance from a point 512 units ahead of the camera (view forward = -row 2 of the view
     * matrix, xy), so chunks in front win over chunks behind / beside when several touch the camera */
    f32 fx = -v->view[8], fy = -v->view[9], fl = sqrtf(fx * fx + fy * fy);
    f32 ahead[3] = {v->cam_pos[0], v->cam_pos[1], v->cam_pos[2]};
    if (fl > 1e-4f) {
        ahead[0] += fx / fl * 512.f;
        ahead[1] += fy / fl * 512.f;
    }
    /* frustum planes (left, right, bottom, top, near; D3D z: row 2) of view_proj, normalised once per frame */
    f32 pl[5][4];
    u32 npl = 0;
    {
        const f32 *m = v->view_proj, *r3 = &m[12];
        for (int p = 0; p < 5; p++) {
            f32 a, b, cc, dd;
            if (p < 4) {
                const f32 *r = &m[(p >> 1) * 4];
                f32 sg = (p & 1) ? -1.f : 1.f;
                a = r3[0] + sg * r[0]; b = r3[1] + sg * r[1]; cc = r3[2] + sg * r[2]; dd = r3[3] + sg * r[3];
            } else {
                a = m[8]; b = m[9]; cc = m[10]; dd = m[11];
            }
            f32 l = sqrtf(a * a + b * b + cc * cc);
            if (!(l > 1e-12f)) continue;
            l = 1.f / l;
            pl[npl][0] = a * l, pl[npl][1] = b * l, pl[npl][2] = cc * l, pl[npl][3] = dd * l;
            npl++;
        }
    }
    for (u32 i = 0; i < G_MAX_CHUNKS; i++) {
        Chunk *c = &G.ch[i];
        if (!c->used || !c->mesh) continue;
        resident++;
        f32 dx = (c->bmin[0] + c->bmax[0]) * 0.5f - v->cam_pos[0], dy = (c->bmin[1] + c->bmax[1]) * 0.5f - v->cam_pos[1];
        f32 dz = (c->bmin[2] + c->bmax[2]) * 0.5f - v->cam_pos[2];
        f32 dist = sqrtf(dx * dx + dy * dy + dz * dz);
        f32 rd = chunk_dist(c, v->cam_pos);
        if (rd > G.R) continue;
        /* the chunk's box against the clip planes of view_proj */
        f32 cxy[3] = {(c->bmin[0] + c->bmax[0]) * 0.5f, (c->bmin[1] + c->bmax[1]) * 0.5f, (c->bmin[2] + c->bmax[2]) * 0.5f};
        f32 ex = c->bmax[0] - c->bmin[0], ey = c->bmax[1] - c->bmin[1], ez = c->bmax[2] - c->bmin[2];
        int out_of_view = 0;
        for (u32 p = 0; p < npl && !out_of_view; p++)
            if (pl[p][0] * cxy[0] + pl[p][1] * cxy[1] + pl[p][2] * cxy[2] + pl[p][3] <
                -0.5f * (fabsf(pl[p][0]) * ex + fabsf(pl[p][1]) * ey + fabsf(pl[p][2]) * ez)) out_of_view = 1;
        if (out_of_view) continue;
        if (s_hidden && rd > G_CHUNK_U * 0.25f && s_hidden(c->bmin, c->bmax)) {
            G.st.chunks_hidden++;
            continue;
        }
        f32 range = v->z_far > v->z_near ? v->z_far - v->z_near : 1.f;
        f32 t = (dist - v->z_near) / range;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        /* insertion by priority distance: the tri budget favours chunks near / in front of the camera */
        f32 pd = chunk_dist(c, ahead);
        u32 k = nvis++;
        while (k > 0 && vis[k - 1].pd > pd) { vis[k] = vis[k - 1]; k--; }
        vis[k].c = c;
        vis[k].pd = pd;
        vis[k].t = t;
        vis[k].rd = rd;
    }
    G.st.chunks_resident = resident;
    /* levels: density LOD by distance (a chunk whose nearest point is beyond density_lod_distance draws only its
     * tier-0 blades); over the frame cap, thin the lowest-priority full chunks first, drop chunks only after that */
    u32 total = 0;
    for (u32 n = 0; n < nvis; n++) {
        vis[n].far = G.cfg.density_lod_distance > 0.f && vis[n].rd > (THIN_FAR > 0.f ? THIN_FAR : G.cfg.density_lod_distance);
        total += vis[n].far ? vis[n].c->tris_far : vis[n].c->tris;
    }
    for (u32 n = nvis; G.cfg.max_tris_drawn && total > G.cfg.max_tris_drawn && n-- > 1;)
        if (!vis[n].far) {
            total -= vis[n].c->tris - vis[n].c->tris_far;
            vis[n].far = 1;
        }
    for (u32 n = 0; n < nvis; n++) {
        Chunk *c = vis[n].c;
        f32 t = vis[n].t;
        int far = vis[n].far;
        u32 ctris = far ? c->tris_far : c->tris;
        if (!ctris) continue;
        if (G.cfg.max_tris_drawn && n > 0 && G.st.tris_drawn + ctris > G.cfg.max_tris_drawn) {
            G.st.chunks_over_budget++;
            continue;
        }
        u64 key = ((u64)OSK_PASS_ALPHA_TEST << OSK_SORT_PASS_SHIFT) | (u64)(u32)(t * 16777215.f);
        for (u16 s = THIN_FAR > 0.f && !far; s < c->nsub; s += (u16)(far || THIN_FAR > 0.f ? 2 : 1)) {
            if (out->count >= out->capacity) break;
            OskDrawItem *it = &out->items[out->count++];
            memset(it, 0, sizeof *it); /* every field (tint, actor tint, sun shade, mask, snow, world, bones: none) */
            it->sort_key = key;
            it->mesh = c->mesh;
            it->submesh = s;
            it->pass = OSK_PASS_ALPHA_TEST;
            G.st.draws++;
        }
        G.st.chunks_drawn++;
        G.st.chunks_far += far;
        G.st.instances_drawn += far ? c->instances_far : c->instances;
        G.st.tris_drawn += ctris;
    }
}

const OskGrassStats *osk_grass_stats(void) { return &G.st; }

OskResult osk_grass_init(const OskGrassConfig *cfg) {
    if (G.init) return OSK_ERR_BUSY;
    memset(&G, 0, sizeof G);
    s_logged_step = 0;
    if (cfg) G.cfg = *cfg;
    else osk_grass_default_config(&G.cfg);
    if (G.cfg.max_chunks > G_MAX_CHUNKS) G.cfg.max_chunks = G_MAX_CHUNKS;
    if (!G.cfg.max_instances_per_chunk) G.cfg.max_instances_per_chunk = 768;
    if (!G.cfg.max_verts_per_chunk || G.cfg.max_verts_per_chunk > 65535u * G_MAX_SUBS) G.cfg.max_verts_per_chunk = 32768;
    if (!G.cfg.max_builds_per_frame) G.cfg.max_builds_per_frame = 1;
    if (!G.cfg.staging_bytes) G.cfg.staging_bytes = 256u << 10;
    { /* T-SPIKE A/B: grass build time slice (us; 0 = whole chunk per frame) */
        long v = -1;
#ifndef OSK_DEVICE
        const char *e = getenv("OSK_GRASS_SLICE_US");
        if (e && *e) v = strtol(e, NULL, 10);
#else
        FILE *f = fopen("ux0:data/opensk/grass_slice.txt", "r");
        if (f) {
            if (fscanf(f, "%ld", &v) != 1) v = -1;
            fclose(f);
        }
#endif
        if (v >= 0 && v <= 100000) G.cfg.build_slice_us = (u32)v;
        if (v >= 0) OSK_LOGI("grass: build time slice %u us (override)", (unsigned)G.cfg.build_slice_us);
    }
    if (!G.cfg.gpu) G.cfg.enabled = 0;
    G.inst = (Inst *)oskshim_alloc(sizeof(Inst) * G.cfg.max_instances_per_chunk * 2);
    G.heap_mem = (u8 *)oskshim_alloc(G.cfg.staging_bytes);
    G.heap = G.heap_mem ? oskshim_heap_create(G.heap_mem, G.cfg.staging_bytes) : NULL;
    if (!G.inst || !G.heap) {
        oskshim_free(G.inst);
        oskshim_free(G.heap_mem);
        memset(&G, 0, sizeof G);
        return OSK_ERR_NOMEM;
    }
    G.init = 1;
    return OSK_OK;
}

void osk_grass_set_occ_test(int (*hidden)(const f32 mn[3], const f32 mx[3])) { s_hidden = hidden; }

void osk_grass_set_reach(f32 radius, f32 full, u32 max_tris) {
    if (!G.init) return;
    if (!G.near_slice) G.near_slice = G.cfg.build_slice_us, G.near_fade = G.cfg.fade_band;
    G.cfg.radius = radius, G.cfg.max_tris_drawn = max_tris;
    if (full > 0.f) G.cfg.density_lod_distance = full;
    if (G.R == radius) return;
    G.R = radius;
    const int far = radius > 2100.f; /* more squares, planted faster, and a softer edge */
    G.cfg.max_chunks = far ? G_MAX_CHUNKS : 48;
    G.cfg.build_slice_us = G.near_slice * (far ? 2u : 1u);
    G.cfg.fade_band = far ? radius / 6.f : G.near_fade;
    for (u32 i = 0; i < G_MAX_CHUNKS; i++) /* their materials carry the distance the blades fade at */
        if (G.ch[i].used) chunk_free(&G.ch[i]);
}

void osk_grass_shutdown(void) {
    if (!G.init) return;
    grass_close();
    oskshim_free(G.inst);
    oskshim_free(G.heap_mem);
    memset(&G, 0, sizeof G);
}
