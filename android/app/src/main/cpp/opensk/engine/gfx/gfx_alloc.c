#include "gfx/gfx_alloc.h"

/* ------------------------------------------------------------------------------------------------ */
/* GfxRange                                                                                          */

static u32 node_take(GfxRange *r) {
    u32 n = r->spare;
    if (n != GFX_NONE) r->spare = r->nodes[n].free_next;
    return n;
}

static void node_give(GfxRange *r, u32 n) {
    r->nodes[n].used = 2; /* dead */
    r->nodes[n].free_next = r->spare;
    r->spare = n;
}

static inline u32 range_bucket(u32 size) {
    return size ? (31u - (u32)__builtin_clz(size)) : 0u;
}

static void free_link(GfxRange *r, u32 n) {
    GfxRangeNode *x = &r->nodes[n];
    const u32 b = range_bucket(x->size);
    x->used = 0;
    x->free_prev = GFX_NONE;
    x->free_next = r->free_heads[b];
    if (r->free_heads[b] != GFX_NONE) r->nodes[r->free_heads[b]].free_prev = n;
    r->free_heads[b] = n;
    r->free_mask |= 1u << b;
}

static void free_unlink(GfxRange *r, u32 n) {
    GfxRangeNode *x = &r->nodes[n];
    const u32 b = range_bucket(x->size);
    if (x->free_prev != GFX_NONE) {
        r->nodes[x->free_prev].free_next = x->free_next;
    } else {
        r->free_heads[b] = x->free_next;
        if (x->free_next == GFX_NONE) r->free_mask &= ~(1u << b);
    }
    if (x->free_next != GFX_NONE) r->nodes[x->free_next].free_prev = x->free_prev;
    x->free_prev = x->free_next = GFX_NONE;
}

void gfx_range_init(GfxRange *r, u32 size, GfxRangeNode *nodes, u32 node_cap) {
    r->nodes = nodes;
    r->node_cap = node_cap;
    r->size = size;
    r->used_bytes = r->peak_bytes = r->alloc_count = 0;
    r->spare = GFX_NONE;
    for (u32 i = 0; i < 32u; i++) r->free_heads[i] = GFX_NONE;
    r->free_mask = 0;
    for (u32 i = node_cap; i-- > 1;) node_give(r, i);
    GfxRangeNode *n0 = &nodes[0];
    n0->offset = 0;
    n0->size = size;
    n0->prev = n0->next = GFX_NONE;
    free_link(r, 0);
}

u32 gfx_range_alloc(GfxRange *r, u32 size, u32 align, u32 *offset) {
    if (!size) size = 1;
    if (align < 1) align = 1;
    const u32 b0 = range_bucket(size);
    u32 mask = r->free_mask & (~0u << b0);
    u32 best = GFX_NONE, best_size = 0xFFFFFFFFu;
    while (mask && best == GFX_NONE) {
        const u32 b = (u32)__builtin_ctz(mask);
        mask &= mask - 1u;
        u32 lim = (b == b0) ? 32u : 16u;
        for (u32 n = r->free_heads[b]; n != GFX_NONE && lim; n = r->nodes[n].free_next, lim--) {
            const GfxRangeNode *x = &r->nodes[n];
            if (x->size < size || x->size >= best_size) continue;
            u32 start = (x->offset + align - 1) & ~(align - 1);
            u32 pad = start - x->offset;
            if ((u64)pad + size > x->size) continue;
            best = n;
            best_size = x->size;
            if (x->size == size && pad == 0) break;
        }
    }
    /* Rare fallback when the pool is nearly full and the only fitting block in b0 sat past entry 32. */
    if (best == GFX_NONE && (r->free_mask & (1u << b0))) {
        for (u32 n = r->free_heads[b0]; n != GFX_NONE; n = r->nodes[n].free_next) {
            const GfxRangeNode *x = &r->nodes[n];
            if (x->size < size || x->size >= best_size) continue;
            u32 start = (x->offset + align - 1) & ~(align - 1);
            u32 pad = start - x->offset;
            if ((u64)pad + size > x->size) continue;
            best = n;
            best_size = x->size;
            if (x->size == size && pad == 0) break;
        }
    }
    if (best == GFX_NONE) return GFX_NONE;

    GfxRangeNode *b = &r->nodes[best];
    u32 start = (b->offset + align - 1) & ~(align - 1);
    u32 pad = start - b->offset;
    u32 tail = b->size - pad - size;
    /* Need up to two new nodes; fail cleanly if the node table is exhausted. */
    u32 need = (pad ? 1u : 0u) + (tail ? 1u : 0u);
    u32 a0 = GFX_NONE, a1 = GFX_NONE;
    if (need >= 1 && (a0 = node_take(r)) == GFX_NONE) return GFX_NONE;
    if (need == 2 && (a1 = node_take(r)) == GFX_NONE) { node_give(r, a0); return GFX_NONE; }

    free_unlink(r, best);
    if (pad) {
        /* new free node before `best` covering the alignment pad */
        u32 p = a0;
        a0 = a1;
        GfxRangeNode *pn = &r->nodes[p];
        pn->offset = b->offset;
        pn->size = pad;
        pn->prev = b->prev;
        pn->next = best;
        if (b->prev != GFX_NONE) r->nodes[b->prev].next = p;
        b->prev = p;
        b->offset = start;
        b->size -= pad;
        free_link(r, p);
    }
    if (tail) {
        u32 t = a0;
        GfxRangeNode *tn = &r->nodes[t];
        tn->offset = b->offset + size;
        tn->size = tail;
        tn->prev = best;
        tn->next = b->next;
        if (b->next != GFX_NONE) r->nodes[b->next].prev = t;
        b->next = t;
        b->size = size;
        free_link(r, t);
    }
    b->used = 1;
    r->used_bytes += b->size;
    if (r->used_bytes > r->peak_bytes) r->peak_bytes = r->used_bytes;
    r->alloc_count++;
    *offset = b->offset;
    return best;
}

void gfx_range_free(GfxRange *r, u32 n) {
    if (n == GFX_NONE || n >= r->node_cap || r->nodes[n].used != 1) return;
    GfxRangeNode *x = &r->nodes[n];
    r->used_bytes -= x->size;
    r->alloc_count--;
    /* merge with next */
    u32 nx = x->next;
    if (nx != GFX_NONE && r->nodes[nx].used == 0) {
        GfxRangeNode *y = &r->nodes[nx];
        free_unlink(r, nx);
        x->size += y->size;
        x->next = y->next;
        if (y->next != GFX_NONE) r->nodes[y->next].prev = n;
        node_give(r, nx);
    }
    /* merge with prev */
    u32 pv = x->prev;
    if (pv != GFX_NONE && r->nodes[pv].used == 0) {
        GfxRangeNode *p = &r->nodes[pv];
        free_unlink(r, pv);
        p->size += x->size;
        p->next = x->next;
        if (x->next != GFX_NONE) r->nodes[x->next].prev = pv;
        node_give(r, n);
        free_link(r, pv);
        return;
    }
    free_link(r, n);
}

void gfx_range_trim(GfxRange *r, u32 n, u32 size) {
    if (n == GFX_NONE || n >= r->node_cap || r->nodes[n].used != 1 || !size || size >= r->nodes[n].size) return;
    GfxRangeNode *x = &r->nodes[n];
    const u32 cut = x->size - size, nx = x->next;
    if (nx != GFX_NONE && r->nodes[nx].used == 0) { /* the free block behind it begins earlier */
        free_unlink(r, nx);
        r->nodes[nx].offset -= cut;
        r->nodes[nx].size += cut;
        free_link(r, nx);
    } else {
        const u32 t = node_take(r);
        if (t == GFX_NONE) return;
        r->nodes[t] = (GfxRangeNode){.offset = x->offset + size, .size = cut, .prev = n, .next = nx};
        if (nx != GFX_NONE) r->nodes[nx].prev = t;
        x->next = t;
        free_link(r, t);
    }
    x->size = size;
    r->used_bytes -= cut;
}

u32 gfx_range_largest_free(const GfxRange *r) {
    if (!r->free_mask) return 0;
    const u32 b = 31u - (u32)__builtin_clz(r->free_mask);
    u32 m = 0;
    for (u32 n = r->free_heads[b]; n != GFX_NONE; n = r->nodes[n].free_next)
        if (r->nodes[n].size > m) m = r->nodes[n].size;
    return m;
}

int gfx_range_validate(const GfxRange *r) {
    /* find the first node in address order: the one with prev == NONE among live nodes */
    u32 first = GFX_NONE;
    for (u32 i = 0; i < r->node_cap; i++)
        if (r->nodes[i].used != 2 && r->nodes[i].prev == GFX_NONE) {
            if (first != GFX_NONE) return 1;
            first = i;
        }
    if (first == GFX_NONE) return 2;
    u32 expect = 0, used = 0, prev = GFX_NONE, prev_free = 0;
    for (u32 n = first; n != GFX_NONE; n = r->nodes[n].next) {
        const GfxRangeNode *x = &r->nodes[n];
        if (x->offset != expect) return 3;
        if (x->prev != prev) return 4;
        if (x->used == 0 && prev_free) return 5; /* uncoalesced neighbours */
        if (x->used == 1) used += x->size;
        prev_free = x->used == 0;
        expect = x->offset + x->size;
        prev = n;
    }
    if (expect != r->size) return 6;
    if (used != r->used_bytes) return 7;
    return 0;
}

/* ------------------------------------------------------------------------------------------------ */
/* GfxDefer                                                                                          */

void gfx_defer_init(GfxDefer *d, GfxDeferEntry *storage, u32 cap) {
    d->e = storage;
    d->cap = cap;
    d->head = d->count = 0;
}

int gfx_defer_push(GfxDefer *d, u32 frame, u32 pool, u32 node) {
    if (d->count == d->cap) return -1;
    GfxDeferEntry *e = &d->e[(d->head + d->count) % d->cap];
    e->frame = frame;
    e->pool = pool;
    e->node = node;
    d->count++;
    return 0;
}

int gfx_defer_pop(GfxDefer *d, u32 completed_frame, GfxDeferEntry *out) {
    if (!d->count) return 0;
    GfxDeferEntry *e = &d->e[d->head];
    /* wrap-safe compare of 32-bit frame counters */
    if ((s32)(completed_frame - e->frame) < 0) return 0;
    *out = *e;
    d->head = (d->head + 1) % d->cap;
    d->count--;
    return 1;
}

/* ------------------------------------------------------------------------------------------------ */
/* GfxHandles                                                                                        */

void gfx_handles_init(GfxHandles *h, u16 *gen, u32 *free_list, u32 cap) {
    if (cap > (1u << 20) - 1) cap = (1u << 20) - 1;
    h->gen = gen;
    h->free_list = free_list;
    h->cap = cap;
    h->live = 0;
    h->free_count = cap;
    for (u32 i = 0; i < cap; i++) {
        gen[i] = 1;
        free_list[i] = cap - 1 - i; /* pop from the end -> low indices first */
    }
}

u32 gfx_handles_alloc(GfxHandles *h) {
    if (!h->free_count) return 0;
    u32 idx = h->free_list[--h->free_count];
    h->live++;
    return ((u32)(h->gen[idx] & 0xFFF) << 20) | (idx + 1);
}

int gfx_handles_index(const GfxHandles *h, u32 handle) {
    u32 idx = (handle & 0xFFFFF);
    if (!idx || idx > h->cap) return -1;
    idx--;
    if ((h->gen[idx] & 0xFFF) != (handle >> 20)) return -1;
    return (int)idx;
}

void gfx_handles_free(GfxHandles *h, u32 handle) {
    int idx = gfx_handles_index(h, handle);
    if (idx < 0) return;
    u16 g = (u16)((h->gen[idx] + 1) & 0xFFF);
    h->gen[idx] = g ? g : 1;
    h->free_list[h->free_count++] = (u32)idx;
    h->live--;
}

void gfx_budgets_from_pools(u32 pools_kb, u32 held_kb, u32 matpages_left_kb, u32 cdram2_kb, GfxBudgets *out) {
    out->headroom_kb = pools_kb / 32;
    out->cdram2_short_kb = cdram2_kb < GFX_BUDGET_CDRAM2_MIN_KB ? GFX_BUDGET_CDRAM2_MIN_KB - cdram2_kb : 0;
    out->reserve_kb = matpages_left_kb + GFX_BUDGET_SYNTH_KB + out->headroom_kb + out->cdram2_short_kb;
    out->avail_kb = pools_kb > held_kb + out->reserve_kb ? pools_kb - held_kb - out->reserve_kb : 0;
    u32 avail_mb = out->avail_kb >> 10;
    u32 terr = GFX_BUDGET_TERRAIN_MB, rest = avail_mb > terr + 16 ? avail_mb - terr : 16;
    out->terrain_mb = terr;
    out->mesh_mb = rest * 3 / 8;
    out->texture_mb = rest - out->mesh_mb;
}
