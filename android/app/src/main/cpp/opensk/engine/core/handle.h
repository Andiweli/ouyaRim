/* Generation handles: OskHandle = gen:12 (high) | index:20 (low). 0 is never a valid handle.
 * The pool manages indices only; the caller keeps its data in arrays indexed by
 * osk_handle_index(h). Freed indices are recycled FIFO so a generation is reused as late as
 * possible (after 4095 reuses of the same slot a stale handle could alias). Not thread safe. */
#ifndef OSK_CORE_HANDLE_H
#define OSK_CORE_HANDLE_H

#include <osk/types.h>

typedef u32 OskHandle;

#define OSK_HANDLE_INDEX_BITS 20u
#define OSK_HANDLE_INDEX_MASK ((1u << OSK_HANDLE_INDEX_BITS) - 1u)
#define OSK_HANDLE_GEN_MASK 0xFFFu
#define OSK_HANDLE_MAX_CAPACITY (1u << OSK_HANDLE_INDEX_BITS)

static inline u32 osk_handle_index(OskHandle h) { return h & OSK_HANDLE_INDEX_MASK; }
static inline u32 osk_handle_gen(OskHandle h) { return h >> OSK_HANDLE_INDEX_BITS; }

typedef struct OskHandlePool {
    u16 *state; /* generation | 0x8000 when live */
    u32 *next;  /* free queue links */
    u32 capacity;
    u32 free_head, free_tail; /* index, or capacity when empty */
    u32 live;
} OskHandlePool;

static inline size_t osk_handle_pool_mem_size(u32 capacity)
{
    return (size_t)capacity * sizeof(u32) + (size_t)capacity * sizeof(u16);
}

/* `mem` must hold osk_handle_pool_mem_size(capacity) bytes, 4-byte aligned. */
OskResult osk_handle_pool_init(OskHandlePool *p, void *mem, u32 capacity);
OskHandle osk_handle_alloc(OskHandlePool *p); /* 0 when full */
/* Returns 0 if the handle was stale or invalid (nothing happens), 1 if it was freed. */
int osk_handle_free(OskHandlePool *p, OskHandle h);

static inline int osk_handle_valid(const OskHandlePool *p, OskHandle h)
{
    u32 i = osk_handle_index(h);
    return i < p->capacity && p->state[i] == (u16)(osk_handle_gen(h) | 0x8000u);
}

/* Handle currently live at `index`, or 0. For iteration. */
static inline OskHandle osk_handle_at(const OskHandlePool *p, u32 index)
{
    if (index >= p->capacity || !(p->state[index] & 0x8000u))
        return 0;
    return ((u32)(p->state[index] & OSK_HANDLE_GEN_MASK) << OSK_HANDLE_INDEX_BITS) | index;
}

#endif
