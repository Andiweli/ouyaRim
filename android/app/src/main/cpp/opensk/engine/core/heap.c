#include "core/heap.h"
#include "core/log.h"

#include <string.h>

#define ALIGN 16u
#define HDR 16u
#define MIN_PAYLOAD 16u
#define SL_LOG2 4
#define SL_COUNT (1 << SL_LOG2)
#define FL_SHIFT (SL_LOG2 + 4) /* sizes below 256 are linearly binned in fl 0 */
#define SMALL_SIZE (1u << FL_SHIFT)
#define FL_COUNT (32 - FL_SHIFT + 1)
#define FREE_BIT ((size_t)1)

/* The header is padded to HDR (16) bytes; free-list links live at the start of the payload. */
typedef struct Block {
    struct Block *prev_phys;
    size_t size; /* payload bytes (multiple of 16) | FREE_BIT */
} Block;

typedef struct Links {
    Block *next_free, *prev_free;
} Links;

OSK_STATIC_ASSERT(sizeof(Block) <= HDR, "header");
OSK_STATIC_ASSERT(sizeof(Links) <= MIN_PAYLOAD, "links");

struct OskHeap {
    u32 fl_bitmap;
    u32 sl_bitmap[FL_COUNT];
    Block *lists[FL_COUNT][SL_COUNT];
    Block *first;
    size_t capacity, used, peak_used, free_bytes;
    u32 alloc_count, free_blocks, failed_allocs;
};

static inline size_t b_size(const Block *b) { return b->size & ~FREE_BIT; }
static inline int b_free(const Block *b) { return (int)(b->size & FREE_BIT); }
static inline void *b_ptr(Block *b) { return (u8 *)b + HDR; }
static inline Block *b_from(const void *p) { return (Block *)((u8 *)(uintptr_t)p - HDR); }
static inline Block *b_next(Block *b) { return (Block *)((u8 *)b + HDR + b_size(b)); }
static inline Links *b_links(Block *b) { return (Links *)b_ptr(b); }

static inline int msb(u32 v) { return 31 - __builtin_clz(v); }

static void mapping(size_t size, int *fl, int *sl)
{
    if (size < SMALL_SIZE) {
        *fl = 0;
        *sl = (int)(size / ALIGN);
    } else {
        int m = msb((u32)size);
        *sl = (int)((size >> (m - SL_LOG2)) ^ SL_COUNT);
        *fl = m - FL_SHIFT + 1;
    }
}

static void list_insert(OskHeap *h, Block *b)
{
    int fl, sl;
    mapping(b_size(b), &fl, &sl);
    Block *head = h->lists[fl][sl];
    b_links(b)->next_free = head;
    b_links(b)->prev_free = NULL;
    if (head)
        b_links(head)->prev_free = b;
    h->lists[fl][sl] = b;
    h->fl_bitmap |= 1u << fl;
    h->sl_bitmap[fl] |= 1u << sl;
    h->free_bytes += b_size(b);
    h->free_blocks++;
}

static void list_remove(OskHeap *h, Block *b)
{
    int fl, sl;
    mapping(b_size(b), &fl, &sl);
    Block *next = b_links(b)->next_free, *prev = b_links(b)->prev_free;
    if (next)
        b_links(next)->prev_free = prev;
    if (prev)
        b_links(prev)->next_free = next;
    else {
        h->lists[fl][sl] = next;
        if (!next) {
            h->sl_bitmap[fl] &= ~(1u << sl);
            if (!h->sl_bitmap[fl])
                h->fl_bitmap &= ~(1u << fl);
        }
    }
    h->free_bytes -= b_size(b);
    h->free_blocks--;
}

/* Smallest non-empty class guaranteed to hold `size`. */
static Block *find_block(OskHeap *h, size_t size)
{
    if (size >= SMALL_SIZE)
        size += ((size_t)1 << (msb((u32)size) - SL_LOG2)) - 1;
    int fl, sl;
    mapping(size, &fl, &sl);
    if (fl >= FL_COUNT)
        return NULL;
    u32 sl_map = h->sl_bitmap[fl] & (~0u << sl);
    if (!sl_map) {
        u32 fl_map = fl + 1 < 32 ? h->fl_bitmap & (~0u << (fl + 1)) : 0;
        if (!fl_map)
            return NULL;
        fl = __builtin_ctz(fl_map);
        sl_map = h->sl_bitmap[fl];
    }
    return h->lists[fl][__builtin_ctz(sl_map)];
}

OskHeap *osk_heap_create(void *mem, size_t size)
{
    if (!mem || size > 0x7fffffffu)
        return NULL;
    uintptr_t start = ((uintptr_t)mem + ALIGN - 1) & ~(uintptr_t)(ALIGN - 1);
    uintptr_t end = ((uintptr_t)mem + size) & ~(uintptr_t)(ALIGN - 1);
    uintptr_t first = (start + sizeof(OskHeap) + ALIGN - 1) & ~(uintptr_t)(ALIGN - 1);
    if (end < first + 2 * HDR + MIN_PAYLOAD)
        return NULL;
    OskHeap *h = (OskHeap *)start;
    memset(h, 0, sizeof *h);

    Block *b = (Block *)first;
    size_t payload = (size_t)(end - first) - 2 * HDR; /* header + end sentinel */
    b->prev_phys = NULL;
    b->size = payload | FREE_BIT;
    Block *sentinel = b_next(b);
    sentinel->prev_phys = b;
    sentinel->size = 0; /* used, size 0 */
    h->first = b;
    h->capacity = payload;
    list_insert(h, b);
    return h;
}

/* Cuts `b` (not in any list) so its payload is `size`; the remainder becomes a free block. */
static void split_tail(OskHeap *h, Block *b, size_t size)
{
    size_t total = b_size(b);
    if (total < size + HDR + MIN_PAYLOAD)
        return;
    b->size = size | (b->size & FREE_BIT);
    Block *rest = b_next(b);
    rest->prev_phys = b;
    rest->size = (total - size - HDR) | FREE_BIT;
    b_next(rest)->prev_phys = rest;
    list_insert(h, rest);
}

void *osk_heap_alloc(OskHeap *h, size_t size, size_t align)
{
    if (!align)
        align = ALIGN;
    if (size > h->capacity || align > h->capacity || (align & (align - 1))) {
        h->failed_allocs++;
        return NULL;
    }
    size = size < MIN_PAYLOAD ? MIN_PAYLOAD : OSK_ALIGN_UP(size, (size_t)ALIGN);
    size_t want = size;
    if (align > ALIGN)
        want += align + HDR + MIN_PAYLOAD; /* room to carve an aligned block out of the middle */

    Block *b = find_block(h, want);
    if (!b) {
        h->failed_allocs++;
        return NULL;
    }
    list_remove(h, b);

    if (align > ALIGN) {
        uintptr_t p = (uintptr_t)b_ptr(b);
        uintptr_t aligned = (p + align - 1) & ~(uintptr_t)(align - 1);
        if (aligned != p) {
            if (aligned - p < HDR + MIN_PAYLOAD)
                aligned = (p + HDR + MIN_PAYLOAD + align - 1) & ~(uintptr_t)(align - 1);
            size_t gap = (size_t)(aligned - p);
            Block *nb = b_from((void *)aligned);
            size_t total = b_size(b);
            nb->prev_phys = b;
            nb->size = total - gap;
            b_next(nb)->prev_phys = nb;
            b->size = (gap - HDR) | FREE_BIT;
            list_insert(h, b);
            b = nb;
        }
    }

    b->size &= ~FREE_BIT;
    split_tail(h, b, size);
    h->used += b_size(b) + HDR;
    if (h->used > h->peak_used)
        h->peak_used = h->used;
    h->alloc_count++;
    return b_ptr(b);
}

void osk_heap_free(OskHeap *h, void *ptr)
{
    if (!ptr)
        return;
    Block *b = b_from(ptr);
    OSK_ASSERT(!b_free(b) && b_size(b)); /* double free or bad pointer */
    h->used -= b_size(b) + HDR;
    h->alloc_count--;

    Block *next = b_next(b);
    if (b_free(next)) {
        list_remove(h, next);
        b->size = b_size(b) + HDR + b_size(next);
    }
    Block *prev = b->prev_phys;
    if (prev && b_free(prev)) {
        list_remove(h, prev);
        prev->size = b_size(prev) + HDR + b_size(b);
        b = prev;
    }
    b->size = b_size(b) | FREE_BIT;
    b_next(b)->prev_phys = b;
    list_insert(h, b);
}

size_t osk_heap_block_size(const void *ptr)
{
    return ptr ? b_size(b_from(ptr)) : 0;
}

void osk_heap_stats(const OskHeap *h, OskHeapStats *out)
{
    out->capacity = h->capacity;
    out->used = h->used;
    out->peak_used = h->peak_used;
    out->free = h->free_bytes;
    out->alloc_count = h->alloc_count;
    out->free_blocks = h->free_blocks;
    out->failed_allocs = h->failed_allocs;
    out->largest_free = 0;
    if (h->fl_bitmap) {
        int fl = msb(h->fl_bitmap);
        int sl = msb(h->sl_bitmap[fl]);
        for (Block *b = h->lists[fl][sl]; b; b = b_links(b)->next_free)
            if (b_size(b) > out->largest_free)
                out->largest_free = b_size(b);
    }
    out->fragmentation = out->free ? 1.0f - (f32)out->largest_free / (f32)out->free : 0.0f;
}

int osk_heap_check(const OskHeap *h)
{
    size_t used = 0, free_bytes = 0;
    u32 allocs = 0, frees = 0;
    Block *prev = NULL;
    Block *b = h->first;
    while (b_size(b) || b_free(b)) {
        if (b->prev_phys != prev || (b_size(b) & (ALIGN - 1)) || b_size(b) < MIN_PAYLOAD)
            return 0;
        if (b_free(b)) {
            if (prev && b_free(prev))
                return 0; /* uncoalesced neighbours */
            free_bytes += b_size(b);
            frees++;
        } else {
            used += b_size(b) + HDR;
            allocs++;
        }
        prev = b;
        b = b_next(b);
    }
    return b->prev_phys == prev && used == h->used && free_bytes == h->free_bytes &&
           allocs == h->alloc_count && frees == h->free_blocks;
}
