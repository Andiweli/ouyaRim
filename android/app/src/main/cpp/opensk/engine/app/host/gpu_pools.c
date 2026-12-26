/* T-VMEM: osk-sim model of the Vita GPU pools (see gpu_pools.h). HOST only. */
#include "gpu_pools.h"

#include "gfx/gfx_alloc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { P_CDRAM = 0, P_CDRAM2 = 1, P_MAIN = 2, P_COUNT = 3 };
#define HGP_NODES 16384u
#define HGP_BLOCKS 65536u
#define HGP_DEFER 65536u
#define HGP_DEFER_FRAMES 2u /* GFX_FRAMES_IN_FLIGHT - 1: the block is free once the GPU finished the frame that built it */

typedef struct Pool {
    GfxRange r;
    GfxRangeNode *nodes;
    u32 size;
} Pool;

typedef struct Block {
    u32 node, size;
    u8 pool, kind, live;
} Block;

static struct {
    int on;
    Pool pool[P_COUNT];
    Block blk[HGP_BLOCKS];
    u32 free_ids[HGP_BLOCKS], free_count, next_id;
    u32 defer_frame[HGP_DEFER], defer_id[HGP_DEFER], defer_head, defer_count;
    u32 frame;
    u32 held_kb;      /* fixed allocations made by init (budget formula input) */
    u32 ui_kb, ui_pool, matpages_kb;
    /* live and peak bytes per pool x kind; counts of blocks */
    u64 bytes[P_COUNT][HGP_KINDS], bytes_peak[P_COUNT][HGP_KINDS];
    u32 count[P_COUNT][HGP_KINDS], count_peak[P_COUNT][HGP_KINDS];
    u32 used_peak[P_COUNT], total_peak;
    u32 cdram_lf_min, cdram_full_frames;
    u32 allocs, fails, fail_frames, fail_max_size, fail_frame_last, spills;
    u32 table_full;
} H;

static const char *k_pool_name[P_COUNT] = {"CDRAM", "CDRAM2", "main"};
static const char *k_kind_name[HGP_KINDS] = {"mesh", "tex", "terrain"};

static int env_u32(const char *name, u32 *out) {
    const char *v = getenv(name);
    if (!v || !*v) return 0;
    *out = (u32)strtoul(v, NULL, 10);
    return 1;
}

static void pool_init(Pool *p, u32 bytes, u32 nodes) {
    p->size = bytes;
    if (!bytes) return;
    p->nodes = (GfxRangeNode *)calloc(nodes, sizeof(GfxRangeNode));
    gfx_range_init(&p->r, bytes, p->nodes, nodes);
}

/* fixed allocation in one pool (init only); returns 0 on success */
static int fixed(int pool, u32 bytes, u32 align) {
    u32 off;
    if (!H.pool[pool].size || gfx_range_alloc(&H.pool[pool].r, bytes, align, &off) == GFX_NONE) {
        fprintf(stderr, "T-VMEM pools: fixed allocation of %u KB does not fit in %s\n", bytes >> 10, k_pool_name[pool]);
        return -1;
    }
    return 0;
}

int hgp_enabled(void) { return H.on; }

int hgp_init(void) {
    const char *v = getenv("OSK_GPU_POOLS");
    if (!v || !*v) return 0;
    u32 cd = 80, mn = 32, cd2 = 0;
    if (sscanf(v, "%u %u %u", &cd, &mn, &cd2) < 2) {
        fprintf(stderr, "OSK_GPU_POOLS: expected \"cdram_mb main_mb [cdram2_mb]\"\n");
        return 0;
    }
    memset(&H, 0, sizeof H);
    pool_init(&H.pool[P_CDRAM], cd << 20, HGP_NODES);
    pool_init(&H.pool[P_CDRAM2], cd2 << 20, 4096);
    pool_init(&H.pool[P_MAIN], mn << 20, HGP_NODES);
    H.ui_kb = 1536; /* hud.osk: 1024x256 RGBA8 + 512x1024 A8 (osk_gfx_ui_image, padded rows) */
    env_u32("OSK_GPU_POOLS_UI_KB", &H.ui_kb);
    u32 ui_cdram = 0;
    env_u32("OSK_GPU_POOLS_UI_CDRAM", &ui_cdram);
    H.ui_pool = ui_cdram ? P_CDRAM : P_MAIN;
    H.matpages_kb = 136;
    env_u32("OSK_GPU_POOLS_MATPAGES_KB", &H.matpages_kb);
    /* gfx_gxm.c init order: CDRAM display buffers (960x544x4, 256 KB aligned), main rings / depth / frame ring / patcher,
     * built-ins (default textures, terrain index buffer, debug font, sky) */
    const u32 fb = 4u * 960u * 544u;
    int bad = 0;
    for (int i = 0; i < 3; i++) bad |= fixed(P_CDRAM, fb, 256u << 10);
    bad |= fixed(P_MAIN, 5248u << 10, 4096);
    bad |= fixed(P_MAIN, 2040u << 10, 4096);
    bad |= fixed(P_MAIN, 768u << 10, 256);
    bad |= fixed(P_MAIN, 256u << 10, 4096);
    bad |= fixed(P_CDRAM, 78u << 10, 256);
    if (bad) return 0;
    for (int i = 0; i < P_COUNT; i++) H.held_kb += H.pool[i].r.used_bytes >> 10;
    /* after init (not gfx-held for the budget formula, as on the Vita): UI images and material block pages */
    if (H.ui_kb) bad |= fixed((int)H.ui_pool, H.ui_kb << 10, 256);
    if (H.matpages_kb) bad |= fixed(P_CDRAM, H.matpages_kb << 10, 16);
    if (bad) return 0;
    H.next_id = 1;
    H.cdram_lf_min = 0xFFFFFFFFu;
    H.on = 1;
    printf("T-VMEM pools: model on: CDRAM %u MB + CDRAM2 %u MB + main %u MB, gfx-held %u KB, UI %u KB in %s, material "
           "pages %u KB\n", cd, cd2, mn, H.held_kb, H.ui_kb, k_pool_name[H.ui_pool], H.matpages_kb);
    return 1;
}

void hgp_budgets(u32 *mesh_mb, u32 *texture_mb, u32 *terrain_mb) {
    /* as osk_gfx_suggest_budgets: CDRAM2 is headroom, not budget (OSK_GPU_POOLS_CDRAM2_BUDGET=1 counts it, like the
     * Vita's gfx_cdram2_budget file) */
    u32 count2 = 0;
    env_u32("OSK_GPU_POOLS_CDRAM2_BUDGET", &count2);
    u32 pools_kb = 0;
    for (int i = 0; i < P_COUNT; i++)
        if (i != P_CDRAM2 || count2) pools_kb += H.pool[i].size >> 10;
    GfxBudgets b;
    /* main_vita calls it before any material page exists */
    gfx_budgets_from_pools(pools_kb, H.held_kb, 2048, H.pool[P_CDRAM2].size >> 10, &b);
    *mesh_mb = b.mesh_mb;
    *texture_mb = b.texture_mb;
    *terrain_mb = b.terrain_mb;
    printf("T-VMEM pools: budgets from pools %u KB, gfx-held %u KB, reserve %u KB (CDRAM2 shortfall %u) -> mesh %u MB, texture %u MB, terrain %u MB\n",
           pools_kb, H.held_kb, b.reserve_kb, b.cdram2_short_kb, b.mesh_mb, b.texture_mb, b.terrain_mb);
}

int hgp_alloc(u32 size, int kind, u32 *id) {
    *id = 0;
    if (!H.on) return 0;
    H.allocs++;
    static const int order[3] = {P_CDRAM, P_CDRAM2, P_MAIN};
    for (int k = 0; k < 3; k++) {
        Pool *p = &H.pool[order[k]];
        if (!p->size) continue;
        u32 off, node = gfx_range_alloc(&p->r, size, 128, &off);
        if (node == GFX_NONE) continue;
        u32 i;
        if (H.free_count) i = H.free_ids[--H.free_count];
        else if (H.next_id <= HGP_BLOCKS) i = H.next_id++;
        else { gfx_range_free(&p->r, node); H.table_full++; break; }
        Block *b = &H.blk[i - 1];
        b->node = node, b->size = size, b->pool = (u8)order[k], b->kind = (u8)kind, b->live = 1;
        H.bytes[b->pool][kind] += size;
        if (H.bytes[b->pool][kind] > H.bytes_peak[b->pool][kind]) H.bytes_peak[b->pool][kind] = H.bytes[b->pool][kind];
        if (++H.count[b->pool][kind] > H.count_peak[b->pool][kind]) H.count_peak[b->pool][kind] = H.count[b->pool][kind];
        if (b->pool == P_MAIN) H.spills++;
        *id = i;
        return 0;
    }
    H.fails++;
    if (size > H.fail_max_size) H.fail_max_size = size;
    if (H.fail_frame_last != H.frame + 1) H.fail_frames++, H.fail_frame_last = H.frame + 1;
    return -1;
}

static void release(u32 id) {
    if (!id || id > HGP_BLOCKS) return;
    Block *b = &H.blk[id - 1];
    if (!b->live) return;
    gfx_range_free(&H.pool[b->pool].r, b->node);
    H.bytes[b->pool][b->kind] -= b->size;
    H.count[b->pool][b->kind]--;
    b->live = 0;
    H.free_ids[H.free_count++] = id;
}

void hgp_free(u32 id, int deferred) {
    if (!H.on || !id) return;
    if (!deferred || H.defer_count == HGP_DEFER) { release(id); return; }
    u32 slot = (H.defer_head + H.defer_count++) % HGP_DEFER;
    H.defer_frame[slot] = H.frame;
    H.defer_id[slot] = id;
}

u32 hgp_used_kb(void) {
    u32 u = 0;
    for (int i = 0; i < P_COUNT; i++) u += H.pool[i].r.used_bytes;
    return u >> 10;
}

void hgp_frame(void) {
    if (!H.on) return;
    H.frame++;
    while (H.defer_count && H.frame - H.defer_frame[H.defer_head] >= HGP_DEFER_FRAMES) {
        release(H.defer_id[H.defer_head]);
        H.defer_head = (H.defer_head + 1) % HGP_DEFER;
        H.defer_count--;
    }
    u32 total = 0;
    for (int i = 0; i < P_COUNT; i++) {
        if (H.pool[i].r.used_bytes > H.used_peak[i]) H.used_peak[i] = H.pool[i].r.used_bytes;
        total += H.pool[i].r.used_bytes;
    }
    if (total > H.total_peak) H.total_peak = total;
    u32 lf = gfx_range_largest_free(&H.pool[P_CDRAM].r);
    if (lf < H.cdram_lf_min) H.cdram_lf_min = lf;
    if (H.pool[P_CDRAM].size - H.pool[P_CDRAM].r.used_bytes < (1u << 20)) H.cdram_full_frames++;
    if (H.frame % 300 == 0) {
        u64 tm = H.bytes[P_MAIN][HGP_TEX] >> 10, mm = H.bytes[P_MAIN][HGP_MESH] >> 10;
        printf("T-VMEM pools: f%u CDRAM %u KB CDRAM2 %u KB main %u KB (tex in main %llu KB / %u, mesh in main %llu KB / %u), "
               "CDRAM largest free %u KB, failures %u\n",
               H.frame, H.pool[P_CDRAM].r.used_bytes >> 10, H.pool[P_CDRAM2].r.used_bytes >> 10,
               H.pool[P_MAIN].r.used_bytes >> 10, (unsigned long long)tm, H.count[P_MAIN][HGP_TEX], (unsigned long long)mm,
               H.count[P_MAIN][HGP_MESH], lf >> 10, H.fails);
    }
}

void hgp_report(void) {
    if (!H.on) return;
    u32 size_kb = 0;
    for (int i = 0; i < P_COUNT; i++) size_kb += H.pool[i].size >> 10;
    printf("T-VMEM pools: %u frames, peak used %u/%u KB (CDRAM %u/%u, CDRAM2 %u/%u, main %u/%u); now CDRAM %u, CDRAM2 %u, "
           "main %u KB; CDRAM largest free min %u KB, frames with < 1 MB CDRAM free %u\n",
           H.frame, H.total_peak >> 10, size_kb, H.used_peak[P_CDRAM] >> 10, H.pool[P_CDRAM].size >> 10,
           H.used_peak[P_CDRAM2] >> 10, H.pool[P_CDRAM2].size >> 10, H.used_peak[P_MAIN] >> 10, H.pool[P_MAIN].size >> 10,
           H.pool[P_CDRAM].r.used_bytes >> 10, H.pool[P_CDRAM2].r.used_bytes >> 10, H.pool[P_MAIN].r.used_bytes >> 10,
           H.cdram_lf_min == 0xFFFFFFFFu ? 0 : H.cdram_lf_min >> 10, H.cdram_full_frames);
    for (int p = 0; p < P_COUNT; p++) {
        if (!H.pool[p].size) continue;
        printf("T-VMEM pools: %-6s peak KB", k_pool_name[p]);
        for (int k = 0; k < HGP_KINDS; k++)
            printf(" %s %llu (%u items, now %llu)", k_kind_name[k], (unsigned long long)(H.bytes_peak[p][k] >> 10),
                   H.count_peak[p][k], (unsigned long long)(H.bytes[p][k] >> 10));
        printf("\n");
    }
    printf("T-VMEM pools: allocations %u, placed in main %u, GPU alloc failures %u in %u frames (largest failed %u KB), "
           "block table full %u, deferred frees pending %u\n",
           H.allocs, H.spills, H.fails, H.fail_frames, H.fail_max_size >> 10, H.table_full, H.defer_count);
}
