/* Host tests: GfxRange allocator, GfxDefer fence queue, GfxHandles (engine/gfx/gfx_alloc.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx/gfx_alloc.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static u32 rng = 12345;
static u32 rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

#define NODES 512
#define LIVE 200

static void test_range(void) {
    static GfxRangeNode nodes[NODES];
    GfxRange r;
    const u32 size = 1u << 20;
    gfx_range_init(&r, size, nodes, NODES);
    CHECK(gfx_range_validate(&r) == 0);
    CHECK(gfx_range_largest_free(&r) == size);

    struct { u32 node, off, size; } live[LIVE];
    u32 n = 0;
    for (int iter = 0; iter < 20000; iter++) {
        if (n < LIVE && (rnd() % 3 != 0 || n == 0)) {
            u32 sz = 1 + rnd() % 8192, al = 1u << (rnd() % 9);
            u32 off;
            u32 node = gfx_range_alloc(&r, sz, al, &off);
            if (node == GFX_NONE) continue;
            CHECK((off & (al - 1)) == 0);
            CHECK(off + sz <= size);
            for (u32 i = 0; i < n; i++) /* no overlap */
                CHECK(off + sz <= live[i].off || live[i].off + live[i].size <= off);
            live[n].node = node; live[n].off = off; live[n].size = sz;
            n++;
        } else if (rnd() % 4 == 0) {
            const u32 k = rnd() % n;
            if (live[k].size > 1) live[k].size = 1 + rnd() % (live[k].size - 1);
            gfx_range_trim(&r, live[k].node, live[k].size);
        } else {
            u32 k = rnd() % n;
            gfx_range_free(&r, live[k].node);
            live[k] = live[--n];
        }
        if ((iter & 255) == 0) CHECK(gfx_range_validate(&r) == 0);
    }
    while (n) gfx_range_free(&r, live[--n].node);
    CHECK(gfx_range_validate(&r) == 0);
    CHECK(r.used_bytes == 0 && r.alloc_count == 0);
    CHECK(gfx_range_largest_free(&r) == size); /* fully coalesced */

    /* exhaustion */
    u32 off;
    u32 a = gfx_range_alloc(&r, size, 16, &off);
    CHECK(a != GFX_NONE && off == 0);
    CHECK(gfx_range_alloc(&r, 1, 1, &off) == GFX_NONE);
    gfx_range_free(&r, a);
    gfx_range_free(&r, a); /* double free is ignored */
    CHECK(gfx_range_validate(&r) == 0);

    /* a block gives back its end: to the free block behind it, or as one of its own */
    u32 oa, ob;
    a = gfx_range_alloc(&r, 1000, 16, &oa);
    const u32 b = gfx_range_alloc(&r, 5000, 16, &ob);
    const u32 used = r.used_bytes;
    gfx_range_trim(&r, b, 6000); /* not longer, not to nothing */
    gfx_range_trim(&r, b, 0);
    CHECK(r.used_bytes == used);
    gfx_range_trim(&r, b, 4000);
    CHECK(gfx_range_validate(&r) == 0 && r.used_bytes == used - 1000 && gfx_range_largest_free(&r) == size - ob - 4000);
    gfx_range_trim(&r, a, 100);
    CHECK(gfx_range_validate(&r) == 0 && r.used_bytes == used - 1900);
    const u32 c = gfx_range_alloc(&r, 800, 16, &off);
    CHECK(c != GFX_NONE && off > oa && off < ob); /* it fits in between */
    gfx_range_free(&r, a), gfx_range_free(&r, b), gfx_range_free(&r, c);
    CHECK(gfx_range_validate(&r) == 0 && r.used_bytes == 0 && gfx_range_largest_free(&r) == size);

    /* node-table exhaustion fails cleanly */
    static GfxRangeNode few[4];
    GfxRange r2;
    gfx_range_init(&r2, 4096, few, 4);
    u32 got = 0;
    for (int i = 0; i < 10; i++) if (gfx_range_alloc(&r2, 16, 16, &off) != GFX_NONE) got++;
    CHECK(got >= 3 && got <= 4);
    CHECK(gfx_range_validate(&r2) == 0);
}

static void test_defer(void) {
    GfxDeferEntry st[8];
    GfxDefer d;
    gfx_defer_init(&d, st, 8);
    GfxDeferEntry e;
    CHECK(gfx_defer_pop(&d, 100, &e) == 0);
    for (u32 i = 0; i < 8; i++) CHECK(gfx_defer_push(&d, 10 + i / 2, 0, i) == 0);
    CHECK(gfx_defer_push(&d, 20, 0, 99) == -1); /* full */
    CHECK(gfx_defer_pop(&d, 9, &e) == 0);       /* GPU not done with frame 10 yet */
    int popped = 0;
    while (gfx_defer_pop(&d, 11, &e)) { CHECK(e.frame <= 11); popped++; }
    CHECK(popped == 4);
    CHECK(gfx_defer_push(&d, 14, 1, 7) == 0); /* wraps */
    popped = 0;
    while (gfx_defer_pop(&d, 1000, &e)) popped++;
    CHECK(popped == 5 && d.count == 0);
    /* 32-bit frame counter wrap */
    gfx_defer_push(&d, 0xFFFFFFFEu, 0, 1);
    CHECK(gfx_defer_pop(&d, 0xFFFFFFFDu, &e) == 0);
    CHECK(gfx_defer_pop(&d, 2u, &e) == 1);
}

static void test_handles(void) {
    u16 gen[16];
    u32 fl[16];
    GfxHandles h;
    gfx_handles_init(&h, gen, fl, 16);
    u32 a = gfx_handles_alloc(&h), b = gfx_handles_alloc(&h);
    CHECK(a && b && a != b);
    CHECK(gfx_handles_index(&h, a) == 0 && gfx_handles_index(&h, b) == 1);
    gfx_handles_free(&h, a);
    CHECK(gfx_handles_index(&h, a) == -1); /* stale */
    u32 c = gfx_handles_alloc(&h);
    CHECK(gfx_handles_index(&h, c) == 0 && c != a);
    CHECK(gfx_handles_index(&h, 0) == -1);
    u32 all = 2;
    while (gfx_handles_alloc(&h)) all++;
    CHECK(all == 16 && h.live == 16);
}

/* T-VMEM: the budget formula reproduces the HARDWARE log line of the 80 + 32 MB pools
 * ("pools 114688 KB, gfx-held 14510 KB, reserve 9728 KB ... -> mesh 31 MB, texture 52 MB, terrain 5 MB"). */
static void test_budgets(void) {
    GfxBudgets b;
    gfx_budgets_from_pools(114688, 14510, 2048, 10240, &b); /* 80 + 32 MB, 10 MB secondary CDRAM (uncounted) */
    CHECK(b.reserve_kb == 9728 && b.cdram2_short_kb == 0);
    CHECK(b.mesh_mb == 31 && b.texture_mb == 52 && b.terrain_mb == 5);
    gfx_budgets_from_pools(114688, 14510, 2048, 0, &b); /* no secondary CDRAM: 4 MB more reserve */
    CHECK(b.cdram2_short_kb == 4096 && b.reserve_kb == 9728 + 4096);
    CHECK(b.mesh_mb == 29 && b.texture_mb == 50 && b.terrain_mb == 5);
    gfx_budgets_from_pools(114688, 14510, 2048, 2048, &b); /* 2 MB: half the shortfall */
    CHECK(b.cdram2_short_kb == 2048);
    gfx_budgets_from_pools(114688 + 10240, 14510, 2048, 10240, &b); /* secondary CDRAM counted (gfx_cdram2_budget) */
    CHECK(b.mesh_mb + b.texture_mb + b.terrain_mb > 31 + 52 + 5);
    gfx_budgets_from_pools(1024, 4096, 2048, 0, &b); /* pools smaller than what is held: floor, never wraps */
    CHECK(b.avail_kb == 0 && b.mesh_mb + b.texture_mb == 16);
}

int main(void) {
    test_budgets();
    test_range();
    test_defer();
    test_handles();
    if (fails) { printf("%d failures\n", fails); return 1; }
    printf("test_gfx_alloc: OK\n");
    return 0;
}
