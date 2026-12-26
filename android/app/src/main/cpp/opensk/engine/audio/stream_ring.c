#include "audio/stream_ring.h"

#include <string.h>

int osk_stream_ring_init(OskStreamRing *r, u8 *buf, u32 chunk_bytes, u32 chunk_count, u32 group_bytes,
                         u32 total_blocks, int loop, u32 loop_first_block, u32 loop_end_block)
{
    if (!group_bytes || chunk_bytes < group_bytes || chunk_count < 2 || chunk_count > OSK_STREAM_MAX_CHUNKS ||
        !total_blocks)
        return 0;
    r->buf = buf;
    r->chunk_bytes = chunk_bytes;
    r->chunk_count = chunk_count;
    r->group_bytes = group_bytes;
    r->blocks_per_chunk = chunk_bytes / group_bytes;
    r->total_blocks = total_blocks;
    if (loop_end_block > total_blocks)
        loop_end_block = total_blocks;
    r->loop = loop && loop_first_block < loop_end_block;
    r->loop_first_block = loop_first_block;
    r->loop_end_block = loop_end_block;
    r->loops_left = 0;
    atomic_store_explicit(&r->head, 0, memory_order_relaxed);
    atomic_store_explicit(&r->tail, 0, memory_order_relaxed);
    atomic_store_explicit(&r->ended, 0, memory_order_relaxed);
    r->next_block = 0;
    r->read_block = 0;
    return 1;
}

void osk_stream_ring_set_loop_count(OskStreamRing *r, u32 count) { r->loops_left = count; }

int osk_stream_ring_fill(OskStreamRing *r, OskStreamReadFn read, void *user)
{
    if (atomic_load_explicit(&r->ended, memory_order_relaxed))
        return 0;
    u32 head = atomic_load_explicit(&r->head, memory_order_relaxed);
    if (head - atomic_load_explicit(&r->tail, memory_order_acquire) >= r->chunk_count)
        return 0;
    u32 slot = head % r->chunk_count;
    u8 *dst = r->buf + (size_t)slot * r->chunk_bytes;
    u32 filled = 0;
    int end = 0;
    while (filled < r->blocks_per_chunk && !end) {
        u32 limit = r->loop ? r->loop_end_block : r->total_blocks;
        u32 run = limit - r->next_block;
        if (run > r->blocks_per_chunk - filled)
            run = r->blocks_per_chunk - filled;
        if (!read(user, r->next_block * r->group_bytes, dst + (size_t)filled * r->group_bytes,
                  run * r->group_bytes))
            return -1;
        filled += run;
        r->next_block += run;
        if (r->next_block >= limit) {
            if (r->loop && r->loops_left && --r->loops_left == 0)
                r->loop = 0; /* last pass: carry on into the outro */
            if (r->loop)
                r->next_block = r->loop_first_block;
            else
                end = r->next_block >= r->total_blocks;
        }
    }
    r->chunk_blocks[slot] = filled;
    atomic_store_explicit(&r->head, head + 1, memory_order_release);
    if (end)
        atomic_store_explicit(&r->ended, 1, memory_order_release);
    return 1;
}

int osk_stream_ring_pop(OskStreamRing *r, u8 *dst)
{
    u32 tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    if (tail == atomic_load_explicit(&r->head, memory_order_acquire))
        return 0;
    u32 slot = tail % r->chunk_count;
    memcpy(dst, r->buf + (size_t)slot * r->chunk_bytes + (size_t)r->read_block * r->group_bytes, r->group_bytes);
    if (++r->read_block >= r->chunk_blocks[slot]) {
        r->read_block = 0;
        atomic_store_explicit(&r->tail, tail + 1, memory_order_release);
    }
    return 1;
}

int osk_stream_ring_finished(const OskStreamRing *r)
{
    OskStreamRing *m = (OskStreamRing *)r;
    return atomic_load_explicit(&m->ended, memory_order_acquire) &&
           atomic_load_explicit(&m->tail, memory_order_acquire) == atomic_load_explicit(&m->head, memory_order_acquire);
}
