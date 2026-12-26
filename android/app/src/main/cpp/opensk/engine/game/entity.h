/* Data-oriented entity store. Handles are index:20 | generation:12 (same layout as core OskHandle),
 * 0 is never a valid handle. Component arrays are indexed by slot and never move, so a slot index is
 * stable for the lifetime of its handle. All storage lives in one caller-provided block; no heap. */
#ifndef OSK_GAME_ENTITY_H
#define OSK_GAME_ENTITY_H

#include <osk/types.h>

typedef u32 OskEntity;

#define OSK_ENTITY_INDEX_BITS 20
#define OSK_ENTITY_INDEX_MASK ((1u << OSK_ENTITY_INDEX_BITS) - 1u)
#define OSK_ENTITY_MAX (1u << OSK_ENTITY_INDEX_BITS)
#define OSK_ENTITY_NO_SLOT 0xFFFFFFFFu

static inline u32 osk_entity_slot_of(OskEntity e) { return e & OSK_ENTITY_INDEX_MASK; }
static inline u32 osk_entity_gen_of(OskEntity e) { return e >> OSK_ENTITY_INDEX_BITS; }

/* flags: low 16 bits mirror OSK_REFF_* from osk/world.h; high bits are runtime state. */
#define OSK_ENTF_REF_MASK 0x0000FFFFu
#define OSK_ENTF_ALIVE (1u << 16)
#define OSK_ENTF_ACTIVE (1u << 17)

typedef struct OskTransform {
    f32 pos[3];
    f32 rot[3];  /* Skyrim Euler radians, traceability only (D-005) */
    f32 scale;
} OskTransform;

typedef struct OskEntityDesc {
    u32 form_id;      /* 0 = runtime-created, not mapped */
    u32 base_form_id;
    u32 flags;        /* OSK_REFF_* */
    u32 cell;         /* owning cell id (CELL form id), caller defined */
    OskTransform transform;
    const f32 *world; /* optional 3x4 object->world; NULL = translation*scale from transform */
} OskEntityDesc;

typedef struct OskEntityStore {
    u32 capacity;
    u32 count;        /* alive */
    u32 active_count;
    /* SoA components, [capacity] */
    u16 *gen;
    OskTransform *transform;
    f32 *world;       /* [capacity*12] */
    u32 *form_id;
    u32 *base_form_id;
    u32 *flags;
    u32 *cell;
    /* sparse activation set: active[0..active_count) are slot indices */
    u32 *active;
    u32 *active_pos;  /* slot -> position in active[], or OSK_ENTITY_NO_SLOT */
    /* FIFO free list: reuse of a slot is as late as possible */
    u32 *free_ring;
    u32 free_head, free_count;
    /* form id -> slot, open addressing */
    u32 *map_key;
    u32 *map_slot;
    u32 map_mask;
} OskEntityStore;

size_t osk_entity_store_size(u32 capacity);
int osk_entity_store_init(OskEntityStore *s, void *mem, size_t mem_size, u32 capacity); /* OskResult */

/* Returns 0 when full, or when desc->form_id is already present. */
OskEntity osk_entity_create(OskEntityStore *s, const OskEntityDesc *desc);
void osk_entity_destroy(OskEntityStore *s, OskEntity e);
u32 osk_entity_destroy_cell(OskEntityStore *s, u32 cell); /* returns number destroyed */

/* Slot for a live handle, else OSK_ENTITY_NO_SLOT. */
u32 osk_entity_slot(const OskEntityStore *s, OskEntity e);
static inline int osk_entity_alive(const OskEntityStore *s, OskEntity e) {
    return osk_entity_slot(s, e) != OSK_ENTITY_NO_SLOT;
}
OskEntity osk_entity_handle(const OskEntityStore *s, u32 slot); /* 0 if the slot is free */
OskEntity osk_entity_find_form(const OskEntityStore *s, u32 form_id);

void osk_entity_set_active(OskEntityStore *s, OskEntity e, int active);
/* Dense active list of slot indices. Order changes on activate/deactivate. */
static inline const u32 *osk_entity_active_slots(const OskEntityStore *s, u32 *count) {
    *count = s->active_count;
    return s->active;
}
void osk_entity_set_position(OskEntityStore *s, OskEntity e, const f32 pos[3]);

#endif
