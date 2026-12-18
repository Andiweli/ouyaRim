/* Host tests: content-addressed material block pool (engine/gfx/gfx_matpool.c, Agent E4). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx/gfx_matpool.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define BS 128
#define PB 4
#define MAXP 3
static int s_page_allocs;
static void *page_alloc(void *u, u32 bytes) { (void)u; s_page_allocs++; return malloc(bytes); }

static void block(u32 *b, u32 v) { for (int i = 0; i < BS / 4; i++) b[i] = v * 31u + (u32)i; }

int main(void) {
    static u8 *pages[MAXP];
    static GfxMatSlot slots[MAXP * PB];
    static u32 buckets[16];
    GfxMatPool p;
    gfx_matpool_init(&p, BS, PB, MAXP, pages, slots, buckets, 16, page_alloc, NULL);
    u32 b[BS / 4], c[BS / 4];

    /* identical content -> same slot, refcounted */
    block(b, 1);
    u32 s1 = gfx_matpool_acquire(&p, b, 1, 0);
    u32 s1b = gfx_matpool_acquire(&p, b, 1, 0);
    CHECK(s1 != GFX_MATPOOL_NONE && s1 == s1b);
    CHECK(p.unique_live == 1 && p.refs_live == 2 && p.hits == 1);
    CHECK(!memcmp(gfx_matpool_ptr(&p, s1), b, BS));
    CHECK(gfx_matpool_slot_of(&p, gfx_matpool_ptr(&p, s1)) == s1);
    CHECK(gfx_matpool_slot_of(&p, b) == GFX_MATPOOL_NONE);
    block(c, 2);
    u32 s2 = gfx_matpool_acquire(&p, c, 1, 0);
    CHECK(s2 != s1 && p.unique_live == 2);

    /* released block stays findable (revived without a copy) */
    gfx_matpool_release(&p, s2, 5);
    CHECK(p.unique_live == 1 && p.zero_cached == 1);
    CHECK(gfx_matpool_acquire(&p, c, 6, 0) == s2);
    CHECK(p.zero_cached == 0 && p.unique_live == 2);

    /* fill every page */
    u32 got[MAXP * PB];
    u32 n = 0;
    for (u32 v = 100; n < MAXP * PB - 2; v++) { block(b, v); got[n++] = gfx_matpool_acquire(&p, b, 6, 0); }
    for (u32 i = 0; i < n; i++) CHECK(got[i] != GFX_MATPOOL_NONE);
    CHECK(s_page_allocs == MAXP);
    block(b, 999);
    CHECK(gfx_matpool_acquire(&p, b, 6, 0) == GFX_MATPOOL_NONE); /* full, nothing released */

    /* a released block is reused only once its frame has completed */
    gfx_matpool_release(&p, got[0], 10);
    CHECK(gfx_matpool_acquire(&p, b, 10, 9) == GFX_MATPOOL_NONE);
    u32 r = gfx_matpool_acquire(&p, b, 11, 10);
    CHECK(r == got[0]);
    CHECK(!memcmp(gfx_matpool_ptr(&p, r), b, BS));
    /* the evicted content is gone from the table: acquiring it again fails (pool full) */
    block(c, 100);
    CHECK(gfx_matpool_acquire(&p, c, 11, 10) == GFX_MATPOOL_NONE);

    /* random churn: refcounts stay consistent */
    u32 live[64], nl = 0;
    unsigned rng = 7;
    for (int it = 0; it < 20000; it++) {
        rng = rng * 1664525u + 1013904223u;
        if (nl < 64 && ((rng >> 9) & 1)) {
            block(b, 2000 + ((rng >> 12) % 6));
            u32 s = gfx_matpool_acquire(&p, b, (u32)it, (u32)it);
            if (s != GFX_MATPOOL_NONE) { CHECK(!memcmp(gfx_matpool_ptr(&p, s), b, BS)); live[nl++] = s; }
        } else if (nl) {
            u32 k = (rng >> 12) % nl;
            gfx_matpool_release(&p, live[k], (u32)it);
            live[k] = live[--nl];
        }
    }
    u32 total = 0;
    for (u32 s = 0; s < p.fresh; s++) total += slots[s].refs;
    CHECK(total == p.refs_live);
    for (u32 i = 0; i < MAXP; i++) free(pages[i]);

    /* cached CPU shadow: compares and CPU reads use the copy, never the (uncached) GPU page */
    {
        static u8 *pages2[MAXP], *cpu2[MAXP];
        static GfxMatSlot slots2[MAXP * PB];
        static u32 buckets2[16];
        GfxMatPool q;
        gfx_matpool_init(&q, BS, PB, MAXP, pages2, slots2, buckets2, 16, page_alloc, NULL);
        gfx_matpool_set_cpu_shadow(&q, cpu2);
        block(b, 77);
        u32 a = gfx_matpool_acquire(&q, b, 1, 0);
        CHECK(a != GFX_MATPOOL_NONE && cpu2[0] != NULL);
        CHECK(!memcmp(gfx_matpool_ptr(&q, a), b, BS));
        CHECK(!memcmp(gfx_matpool_cpu_ptr(&q, a), b, BS));
        CHECK(gfx_matpool_cpu_ptr(&q, a) != gfx_matpool_ptr(&q, a));
        memset(gfx_matpool_ptr(&q, a), 0xEE, BS); /* the GPU page is write-only for the pool: a hit must not read it */
        u32 a2 = gfx_matpool_acquire(&q, b, 1, 0);
        CHECK(a2 == a);
        /* page growth allocates the copy too */
        for (u32 i = 0; i < PB + 1; i++) { block(c, 300 + i); CHECK(gfx_matpool_acquire(&q, c, 1, 0) != GFX_MATPOOL_NONE); }
        CHECK(q.page_count >= 2 && cpu2[1] != NULL);
        block(c, 300 + PB);
        CHECK(!memcmp(gfx_matpool_cpu_ptr(&q, gfx_matpool_acquire(&q, c, 1, 0)), c, BS));
        gfx_matpool_free_cpu_shadow(&q);
        CHECK(cpu2[0] == NULL && q.cpu_pages == NULL);
        gfx_matpool_free_cpu_shadow(&q); /* idempotent */
        for (u32 i = 0; i < MAXP; i++) free(pages2[i]);
    }
    if (fails) return 1;
    printf("test_gfx_matpool: OK\n");
    return 0;
}
