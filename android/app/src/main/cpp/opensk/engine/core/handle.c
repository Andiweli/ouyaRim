#include "core/handle.h"

OskResult osk_handle_pool_init(OskHandlePool *p, void *mem, u32 capacity)
{
    if (!mem || !capacity || capacity > OSK_HANDLE_MAX_CAPACITY) {
        p->capacity = 0;
        p->free_head = p->free_tail = p->live = 0;
        return OSK_ERR_GENERIC;
    }
    p->next = (u32 *)mem;
    p->state = (u16 *)(p->next + capacity);
    p->capacity = capacity;
    p->live = 0;
    for (u32 i = 0; i < capacity; i++) {
        p->next[i] = i + 1; /* last one = capacity = end */
        p->state[i] = 1;    /* generation 0 is reserved so that handle 0 is never valid */
    }
    p->free_head = 0;
    p->free_tail = capacity - 1;
    return OSK_OK;
}

OskHandle osk_handle_alloc(OskHandlePool *p)
{
    u32 i = p->free_head;
    if (i >= p->capacity)
        return 0;
    p->free_head = p->next[i];
    if (p->free_head >= p->capacity)
        p->free_tail = p->capacity;
    p->state[i] |= 0x8000u;
    p->live++;
    return ((u32)(p->state[i] & OSK_HANDLE_GEN_MASK) << OSK_HANDLE_INDEX_BITS) | i;
}

int osk_handle_free(OskHandlePool *p, OskHandle h)
{
    if (!osk_handle_valid(p, h))
        return 0;
    u32 i = osk_handle_index(h);
    u32 gen = (osk_handle_gen(h) + 1u) & OSK_HANDLE_GEN_MASK;
    p->state[i] = (u16)(gen ? gen : 1u);
    p->next[i] = p->capacity;
    if (p->free_head >= p->capacity)
        p->free_head = i;
    else
        p->next[p->free_tail] = i;
    p->free_tail = i;
    p->live--;
    return 1;
}
