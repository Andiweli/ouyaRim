#include "game/entity.h"

#include <string.h>

#define GEN_MAX 0xFFFu

static u32 map_capacity(u32 capacity) {
    u32 n = 16;
    while (n < capacity * 2u) n <<= 1;
    return n;
}

static size_t layout(OskEntityStore *s, u8 *base, u32 cap) {
    size_t off = 0;
    u32 mc = map_capacity(cap);
#define PUT(field, type, n)                                  \
    do {                                                     \
        off = OSK_ALIGN_UP(off, (size_t)8);                  \
        if (s) s->field = (type *)(void *)(base + off);      \
        off += sizeof(type) * (size_t)(n);                   \
    } while (0)
    PUT(gen, u16, cap);
    PUT(transform, OskTransform, cap);
    PUT(world, f32, (size_t)cap * 12);
    PUT(form_id, u32, cap);
    PUT(base_form_id, u32, cap);
    PUT(flags, u32, cap);
    PUT(cell, u32, cap);
    PUT(active, u32, cap);
    PUT(active_pos, u32, cap);
    PUT(free_ring, u32, cap);
    PUT(map_key, u32, mc);
    PUT(map_slot, u32, mc);
#undef PUT
    return off;
}

size_t osk_entity_store_size(u32 capacity) {
    if (!capacity || capacity > OSK_ENTITY_MAX) return 0;
    return layout(NULL, NULL, capacity) + 8; /* +8: base alignment */
}

int osk_entity_store_init(OskEntityStore *s, void *mem, size_t mem_size, u32 capacity) {
    size_t need = osk_entity_store_size(capacity);
    if (!need || !mem || mem_size < need) return OSK_ERR_NOMEM;
    memset(s, 0, sizeof(*s));
    u8 *base = (u8 *)OSK_ALIGN_UP((uintptr_t)mem, (uintptr_t)8);
    memset(base, 0, need - 8);
    layout(s, base, capacity);
    s->capacity = capacity;
    s->map_mask = map_capacity(capacity) - 1;
    for (u32 i = 0; i < capacity; i++) {
        s->gen[i] = 1;
        s->free_ring[i] = i;
        s->active_pos[i] = OSK_ENTITY_NO_SLOT;
    }
    s->free_count = capacity;
    return OSK_OK;
}

static u32 hash_u32(u32 x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/* Position of key in the map, or the empty position where it would go. */
static u32 map_probe(const OskEntityStore *s, u32 key) {
    u32 i = hash_u32(key) & s->map_mask;
    while (s->map_key[i] && s->map_key[i] != key) i = (i + 1) & s->map_mask;
    return i;
}

static void map_remove(OskEntityStore *s, u32 key) {
    u32 i = map_probe(s, key);
    if (!s->map_key[i]) return;
    u32 j = i;
    for (;;) { /* backward-shift deletion keeps probe chains intact without tombstones */
        j = (j + 1) & s->map_mask;
        if (!s->map_key[j]) break;
        u32 home = hash_u32(s->map_key[j]) & s->map_mask;
        if (((j - home) & s->map_mask) >= ((j - i) & s->map_mask)) {
            s->map_key[i] = s->map_key[j];
            s->map_slot[i] = s->map_slot[j];
            i = j;
        }
    }
    s->map_key[i] = 0;
}

OskEntity osk_entity_create(OskEntityStore *s, const OskEntityDesc *desc) {
    if (!s->free_count) return 0;
    u32 mpos = 0;
    if (desc->form_id) {
        mpos = map_probe(s, desc->form_id);
        if (s->map_key[mpos]) return 0;
    }
    u32 slot = s->free_ring[s->free_head];
    s->free_head = (s->free_head + 1) % s->capacity;
    s->free_count--;
    s->count++;

    s->transform[slot] = desc->transform;
    if (s->transform[slot].scale == 0.0f) s->transform[slot].scale = 1.0f;
    f32 *w = &s->world[(size_t)slot * 12];
    if (desc->world) {
        memcpy(w, desc->world, 12 * sizeof(f32));
    } else {
        memset(w, 0, 12 * sizeof(f32));
        w[0] = w[5] = w[10] = s->transform[slot].scale;
        w[3] = desc->transform.pos[0];
        w[7] = desc->transform.pos[1];
        w[11] = desc->transform.pos[2];
    }
    s->form_id[slot] = desc->form_id;
    s->base_form_id[slot] = desc->base_form_id;
    s->flags[slot] = (desc->flags & OSK_ENTF_REF_MASK) | OSK_ENTF_ALIVE;
    s->cell[slot] = desc->cell;
    if (desc->form_id) {
        s->map_key[mpos] = desc->form_id;
        s->map_slot[mpos] = slot;
    }
    return ((u32)s->gen[slot] << OSK_ENTITY_INDEX_BITS) | slot;
}

u32 osk_entity_slot(const OskEntityStore *s, OskEntity e) {
    u32 slot = osk_entity_slot_of(e);
    if (slot >= s->capacity || s->gen[slot] != osk_entity_gen_of(e) || !(s->flags[slot] & OSK_ENTF_ALIVE))
        return OSK_ENTITY_NO_SLOT;
    return slot;
}

OskEntity osk_entity_handle(const OskEntityStore *s, u32 slot) {
    if (slot >= s->capacity || !(s->flags[slot] & OSK_ENTF_ALIVE)) return 0;
    return ((u32)s->gen[slot] << OSK_ENTITY_INDEX_BITS) | slot;
}

OskEntity osk_entity_find_form(const OskEntityStore *s, u32 form_id) {
    if (!form_id) return 0;
    u32 i = map_probe(s, form_id);
    return s->map_key[i] ? osk_entity_handle(s, s->map_slot[i]) : 0;
}

static void deactivate_slot(OskEntityStore *s, u32 slot) {
    u32 pos = s->active_pos[slot];
    if (pos == OSK_ENTITY_NO_SLOT) return;
    u32 last = s->active[--s->active_count];
    s->active[pos] = last;
    s->active_pos[last] = pos;
    s->active_pos[slot] = OSK_ENTITY_NO_SLOT;
    s->flags[slot] &= ~OSK_ENTF_ACTIVE;
}

void osk_entity_set_active(OskEntityStore *s, OskEntity e, int active) {
    u32 slot = osk_entity_slot(s, e);
    if (slot == OSK_ENTITY_NO_SLOT) return;
    if (!active) {
        deactivate_slot(s, slot);
    } else if (s->active_pos[slot] == OSK_ENTITY_NO_SLOT) {
        s->active_pos[slot] = s->active_count;
        s->active[s->active_count++] = slot;
        s->flags[slot] |= OSK_ENTF_ACTIVE;
    }
}

static void destroy_slot(OskEntityStore *s, u32 slot) {
    deactivate_slot(s, slot);
    if (s->form_id[slot]) map_remove(s, s->form_id[slot]);
    s->flags[slot] = 0;
    s->gen[slot] = (u16)(s->gen[slot] >= GEN_MAX ? 1 : s->gen[slot] + 1);
    s->free_ring[(s->free_head + s->free_count) % s->capacity] = slot;
    s->free_count++;
    s->count--;
}

void osk_entity_destroy(OskEntityStore *s, OskEntity e) {
    u32 slot = osk_entity_slot(s, e);
    if (slot != OSK_ENTITY_NO_SLOT) destroy_slot(s, slot);
}

u32 osk_entity_destroy_cell(OskEntityStore *s, u32 cell) {
    u32 n = 0;
    for (u32 i = 0; i < s->capacity; i++) {
        if ((s->flags[i] & OSK_ENTF_ALIVE) && s->cell[i] == cell) {
            destroy_slot(s, i);
            n++;
        }
    }
    return n;
}

void osk_entity_set_position(OskEntityStore *s, OskEntity e, const f32 pos[3]) {
    u32 slot = osk_entity_slot(s, e);
    if (slot == OSK_ENTITY_NO_SLOT) return;
    memcpy(s->transform[slot].pos, pos, 3 * sizeof(f32));
    f32 *w = &s->world[(size_t)slot * 12];
    w[3] = pos[0];
    w[7] = pos[1];
    w[11] = pos[2];
}
