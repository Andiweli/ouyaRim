/* Content-addressed refcounted block pool (see gfx_matpool.h). */
#include "gfx/gfx_matpool.h"

#include <stdlib.h>
#include <string.h>

#define NONE GFX_MATPOOL_NONE

/* Four independent FNV-style lanes (one serial multiply chain per word took ~4x the latency on the Cortex-A9), combined
 * and finished with murmur3's fmix32 so the low bits the buckets use depend on every input bit. */
u32 gfx_matpool_hash(const void *data, u32 bytes) {
    const u32 *w = (const u32 *)data;
    const u32 n = bytes / 4;
    u32 h0 = 2166136261u, h1 = 0x9E3779B9u, h2 = 0x85EBCA6Bu, h3 = 0xC2B2AE35u, i = 0;
    for (; i + 4 <= n; i += 4) {
        h0 = (h0 ^ w[i]) * 16777619u;
        h1 = (h1 ^ w[i + 1]) * 16777619u;
        h2 = (h2 ^ w[i + 2]) * 16777619u;
        h3 = (h3 ^ w[i + 3]) * 16777619u;
    }
    for (; i < n; i++) h0 = (h0 ^ w[i]) * 16777619u;
    u32 h = h0 ^ ((h1 << 8) | (h1 >> 24)) ^ ((h2 << 16) | (h2 >> 16)) ^ ((h3 << 24) | (h3 >> 8)) ^ bytes;
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return h;
}

void gfx_matpool_init(GfxMatPool *p, u32 block_size, u32 page_blocks, u32 max_pages, u8 **pages, GfxMatSlot *slots,
                      u32 *buckets, u32 bucket_count, void *(*page_alloc)(void *user, u32 bytes), void *user) {
    memset(p, 0, sizeof *p);
    p->block_size = block_size;
    p->page_blocks = page_blocks;
    p->max_pages = max_pages;
    p->pages = pages;
    p->slots = slots;
    p->buckets = buckets;
    p->bucket_mask = bucket_count - 1;
    p->page_alloc = page_alloc;
    p->user = user;
    p->zero_head = p->zero_tail = NONE;
    for (u32 i = 0; i < bucket_count; i++) buckets[i] = NONE;
}

void *gfx_matpool_ptr(const GfxMatPool *p, u32 slot) {
    return p->pages[slot / p->page_blocks] + (size_t)(slot % p->page_blocks) * p->block_size;
}

void gfx_matpool_set_cpu_shadow(GfxMatPool *p, u8 **cpu_pages) {
    p->cpu_pages = cpu_pages;
    if (!cpu_pages) return;
    const u32 bytes = p->page_blocks * p->block_size;
    for (u32 i = 0; i < p->max_pages; i++) cpu_pages[i] = NULL;
    for (u32 i = 0; i < p->page_count; i++) { /* pages made before the shadow: copy them once */
        cpu_pages[i] = (u8 *)malloc(bytes);
        if (cpu_pages[i]) memcpy(cpu_pages[i], p->pages[i], bytes);
    }
}

void gfx_matpool_free_cpu_shadow(GfxMatPool *p) {
    if (!p->cpu_pages) return;
    for (u32 i = 0; i < p->max_pages; i++) {
        free(p->cpu_pages[i]);
        p->cpu_pages[i] = NULL;
    }
    p->cpu_pages = NULL;
}

const void *gfx_matpool_cpu_ptr(const GfxMatPool *p, u32 slot) {
    const u32 pg = slot / p->page_blocks;
    if (p->cpu_pages && p->cpu_pages[pg]) return p->cpu_pages[pg] + (size_t)(slot % p->page_blocks) * p->block_size;
    return gfx_matpool_ptr(p, slot);
}

u32 gfx_matpool_slot_of(const GfxMatPool *p, const void *ptr) {
    const u8 *b = (const u8 *)ptr;
    u32 page_bytes = p->page_blocks * p->block_size;
    for (u32 i = 0; i < p->page_count; i++)
        if (b >= p->pages[i] && b < p->pages[i] + page_bytes) {
            u32 off = (u32)(b - p->pages[i]);
            if (off % p->block_size) return NONE;
            return i * p->page_blocks + off / p->block_size;
        }
    return NONE;
}

static void zero_unlink(GfxMatPool *p, u32 s) {
    GfxMatSlot *e = &p->slots[s];
    if (e->zprev != NONE) p->slots[e->zprev].znext = e->znext;
    else p->zero_head = e->znext;
    if (e->znext != NONE) p->slots[e->znext].zprev = e->zprev;
    else p->zero_tail = e->zprev;
    e->zprev = e->znext = NONE;
    p->zero_cached--;
}

static void hash_unlink(GfxMatPool *p, u32 s) {
    u32 *link = &p->buckets[p->slots[s].hash & p->bucket_mask];
    while (*link != NONE && *link != s) link = &p->slots[*link].chain;
    if (*link == s) *link = p->slots[s].chain;
    p->slots[s].chain = NONE;
    p->slots[s].in_hash = 0;
}

u32 gfx_matpool_acquire(GfxMatPool *p, const void *data, u32 frame, u32 completed) {
    (void)frame;
    p->acquires++;
    u32 h = gfx_matpool_hash(data, p->block_size);
    for (u32 s = p->buckets[h & p->bucket_mask]; s != NONE; s = p->slots[s].chain) {
        GfxMatSlot *e = &p->slots[s];
        if (e->hash != h || memcmp(gfx_matpool_cpu_ptr(p, s), data, p->block_size)) continue;
        if (!e->refs) { zero_unlink(p, s); p->unique_live++; }
        e->refs++;
        p->refs_live++;
        p->hits++;
        return s;
    }
    u32 s = NONE;
    if (p->fresh < p->page_count * p->page_blocks) {
        s = p->fresh++;
    } else if (p->zero_head != NONE && (s32)(completed - p->slots[p->zero_head].stamp) >= 0) {
        s = p->zero_head; /* oldest released block whose last frame has retired */
        zero_unlink(p, s);
        hash_unlink(p, s);
    } else if (p->page_count < p->max_pages && p->page_alloc) {
        u8 *page = (u8 *)p->page_alloc(p->user, p->page_blocks * p->block_size);
        if (page) {
            if (p->cpu_pages) p->cpu_pages[p->page_count] = (u8 *)malloc(p->page_blocks * p->block_size);
            p->pages[p->page_count++] = page;
            s = p->fresh++;
        }
    }
    if (s == NONE) {
        p->failures++;
        return NONE;
    }
    GfxMatSlot *e = &p->slots[s];
    memcpy(gfx_matpool_ptr(p, s), data, p->block_size); /* write-only into the GPU page */
    if (p->cpu_pages && p->cpu_pages[s / p->page_blocks])
        memcpy(p->cpu_pages[s / p->page_blocks] + (size_t)(s % p->page_blocks) * p->block_size, data, p->block_size);
    e->hash = h;
    e->refs = 1;
    e->zprev = e->znext = NONE;
    e->chain = p->buckets[h & p->bucket_mask];
    p->buckets[h & p->bucket_mask] = s;
    e->in_hash = 1;
    p->unique_live++;
    p->refs_live++;
    return s;
}

void gfx_matpool_release(GfxMatPool *p, u32 s, u32 frame) {
    if (s >= p->fresh) return;
    GfxMatSlot *e = &p->slots[s];
    if (!e->refs) return;
    p->refs_live--;
    if (--e->refs) return;
    p->unique_live--;
    e->stamp = frame;
    e->znext = NONE;
    e->zprev = p->zero_tail;
    if (p->zero_tail != NONE) p->slots[p->zero_tail].znext = s;
    else p->zero_head = s;
    p->zero_tail = s;
    p->zero_cached++;
}
