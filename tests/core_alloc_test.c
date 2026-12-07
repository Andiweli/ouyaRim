/* mem budgets, arena, frame allocator, pool, TLSF heap (fuzzed). */
#include "core_check.h"
#include "core/arena.h"
#include "core/frame.h"
#include "core/heap.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/pool.h"

#include <string.h>

static void test_mem(void)
{
    osk_mem_reset();
    osk_mem_set_budget(OSK_MEM_TEXTURE, 1000);
    CHECK(osk_mem_track(OSK_MEM_TEXTURE, 600) == OSK_OK);
    CHECK(osk_mem_try_reserve(OSK_MEM_TEXTURE, 500) == OSK_ERR_NOMEM);
    CHECK(osk_mem_used(OSK_MEM_TEXTURE) == 600);
    CHECK(osk_mem_try_reserve(OSK_MEM_TEXTURE, 400) == OSK_OK);
    CHECK(osk_mem_track(OSK_MEM_TEXTURE, 1) == OSK_ERR_NOMEM); /* recorded anyway */
    CHECK(osk_mem_used(OSK_MEM_TEXTURE) == 1001);
    osk_mem_track(OSK_MEM_TEXTURE, -1001);
    CHECK(osk_mem_used(OSK_MEM_TEXTURE) == 0);
    CHECK(osk_mem_peak(OSK_MEM_TEXTURE) == 1001);
    CHECK(osk_mem_try_reserve(OSK_MEM_AUDIO, 1u << 30) == OSK_OK); /* no budget = no limit */
    osk_mem_report();
    osk_mem_reset();
}

static void test_arena(void)
{
    static _Alignas(64) u8 mem[4096];
    OskArena a;
    osk_arena_init(&a, mem + 1, sizeof mem - 1);
    void *p = osk_arena_alloc(&a, 10, 64);
    CHECK(p && ((uintptr_t)p % 64) == 0);
    size_t mark = osk_arena_mark(&a);
    void *q = osk_arena_alloc(&a, 100, 16);
    CHECK(q && ((uintptr_t)q % 16) == 0 && (u8 *)q >= (u8 *)p + 10);
    osk_arena_rewind(&a, mark);
    CHECK(osk_arena_alloc(&a, 100, 16) == q);
    CHECK(osk_arena_alloc(&a, 100000, 8) == NULL);
    CHECK(osk_arena_alloc(&a, (size_t)-1, 8) == NULL);
    CHECK(a.peak >= a.used);
    osk_arena_reset(&a);
    CHECK(a.used == 0);
}

static void test_frame(void)
{
    static _Alignas(16) u8 mem[2048];
    osk_frame_init(mem, sizeof mem);
    CHECK(osk_frame_capacity() == 1024);
    u8 *a = osk_frame_alloc(100, 0);
    CHECK(a && ((uintptr_t)a % 16) == 0);
    memset(a, 0xAA, 100);
    osk_frame_next();
    u8 *b = osk_frame_alloc(100, 32);
    CHECK(b && ((uintptr_t)b % 32) == 0);
    memset(b, 0xBB, 100);
    CHECK(a[99] == 0xAA); /* previous frame still intact */
    CHECK(osk_frame_alloc(2000, 0) == NULL);
    CHECK(osk_frame_failures() == 1);
    osk_frame_next();
    CHECK(osk_frame_alloc(100, 0) == a); /* buffers alternate */
    CHECK(osk_frame_peak() >= 100);
    osk_frame_shutdown();
    CHECK(osk_frame_alloc(1, 0) == NULL);
}

static void test_pool(void)
{
    static u8 mem[64 * 100 + 64];
    OskPool p;
    u32 cap = osk_pool_init(&p, mem + 3, 64 * 100, 50, 64);
    CHECK(cap >= 99 && cap <= 100 && p.block_size == 64);
    void *blocks[100];
    for (u32 i = 0; i < cap; i++) {
        blocks[i] = osk_pool_alloc(&p);
        CHECK(blocks[i] && ((uintptr_t)blocks[i] % 64) == 0);
        memset(blocks[i], (int)i, 64);
    }
    CHECK(osk_pool_alloc(&p) == NULL);
    for (u32 i = 0; i < cap; i++)
        CHECK(((u8 *)blocks[i])[63] == (u8)i); /* no overlap */
    for (u32 n = 0; n < 20000; n++) {
        u32 i = rnd_below(cap);
        if (blocks[i]) {
            osk_pool_free(&p, blocks[i]);
            blocks[i] = NULL;
        } else {
            blocks[i] = osk_pool_alloc(&p);
            CHECK(blocks[i] && osk_pool_owns(&p, blocks[i]));
        }
        u32 live = 0;
        for (u32 k = 0; k < cap; k++)
            live += blocks[k] != NULL;
        CHECK(live == p.used);
    }
    CHECK(p.peak == cap);
}

typedef struct Live {
    u8 *ptr;
    size_t size;
    u8 fill;
} Live;

static void verify(const Live *l)
{
    for (size_t i = 0; i < l->size; i++)
        CHECK(l->ptr[i] == l->fill);
}

static void test_heap(void)
{
    static u8 mem[4u << 20];
    CHECK(osk_heap_create(mem, 64) == NULL);
    /* odd start address and size */
    OskHeap *h = osk_heap_create(mem + 5, sizeof mem - 11);
    CHECK(h && osk_heap_check(h));
    OskHeapStats s;
    osk_heap_stats(h, &s);
    size_t capacity = s.capacity;
    CHECK(capacity > sizeof mem - 8192 && s.largest_free == capacity && s.fragmentation == 0.0f);

    static Live live[512];
    for (int iter = 0; iter < 60000; iter++) {
        u32 i = rnd_below(512);
        if (live[i].ptr) {
            verify(&live[i]);
            osk_heap_free(h, live[i].ptr);
            live[i].ptr = NULL;
        } else {
            u32 cls = rnd_below(100);
            size_t size = cls < 60 ? rnd_below(256) : (cls < 95 ? rnd_below(8192) : rnd_below(131072));
            size_t align = rnd_below(8) == 0 ? (size_t)32 << rnd_below(8) : 0; /* 32..4096 */
            u8 *p = osk_heap_alloc(h, size, align);
            if (!p)
                continue;
            CHECK(((uintptr_t)p % (align ? align : 16)) == 0);
            CHECK(p >= mem && p + size <= mem + sizeof mem);
            CHECK(osk_heap_block_size(p) >= size);
            live[i].ptr = p;
            live[i].size = size;
            live[i].fill = (u8)rnd();
            memset(p, live[i].fill, size);
        }
        if (iter % 512 == 0) {
            CHECK(osk_heap_check(h));
            osk_heap_stats(h, &s);
            CHECK(s.largest_free <= s.free && s.fragmentation >= 0.0f && s.fragmentation < 1.0f);
            CHECK(s.used + s.free <= capacity + 16 && s.peak_used >= s.used);
        }
    }
    for (u32 i = 0; i < 512; i++)
        if (live[i].ptr) {
            verify(&live[i]);
            osk_heap_free(h, live[i].ptr);
        }
    CHECK(osk_heap_check(h));
    osk_heap_stats(h, &s);
    CHECK(s.used == 0 && s.alloc_count == 0 && s.free_blocks == 1);
    CHECK(s.free == capacity && s.largest_free == capacity && s.fragmentation == 0.0f);

    /* Fragmentation metric: fill the heap with 4 KiB blocks, free every other one. */
    static void *blocks[2048];
    u32 count = 0;
    while (count < 2048 && (blocks[count] = osk_heap_alloc(h, 4096, 0)) != NULL)
        count++;
    CHECK(count > 900 && count < 2048);
    for (u32 i = 0; i < count; i += 2)
        osk_heap_free(h, blocks[i]);
    osk_heap_stats(h, &s);
    CHECK(s.free_blocks >= count / 2 && s.largest_free < 8192 && s.fragmentation > 0.95f);
    CHECK(osk_heap_alloc(h, 8192, 0) == NULL);
    CHECK(osk_heap_alloc(h, (size_t)-8, 0) == NULL);
    for (u32 i = 1; i < count; i += 2)
        osk_heap_free(h, blocks[i]);
    osk_heap_free(h, NULL);
    CHECK(osk_heap_check(h));
    osk_heap_stats(h, &s);
    CHECK(s.free_blocks == 1 && s.fragmentation == 0.0f);

    /* Exhaustion: fill with minimum blocks, then everything is reusable. */
    OskHeap *small = osk_heap_create(mem, 16384);
    CHECK(small);
    void *tiny[1024];
    u32 n = 0;
    while (n < 1024 && (tiny[n] = osk_heap_alloc(small, 1, 0)) != NULL)
        n++;
    CHECK(n > 300 && n < 1024 && osk_heap_check(small));
    while (n)
        osk_heap_free(small, tiny[--n]);
    osk_heap_stats(small, &s);
    CHECK(s.free == s.capacity && s.failed_allocs == 1);
}

int main(void)
{
    test_mem();
    test_arena();
    test_frame();
    test_pool();
    test_heap();
    puts("core_alloc: OK");
    return 0;
}
