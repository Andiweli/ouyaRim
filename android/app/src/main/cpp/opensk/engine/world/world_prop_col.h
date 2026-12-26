/* The collision of moving props on the game's collision world (game/collision.h), for osk_world_prop_set_collider.
 * Header only: engine/world does not link engine/game. Include it in one place (the app, a test).
 *
 * Owners are the app's: (cell id << 16) | reference index, its static instances are in group `cell id`. What this puts in
 * is in group `cell id` | OSK_PROP_COL_GROUP, so that neither takes the other's out. */
#ifndef OSK_WORLD_PROP_COL_H
#define OSK_WORLD_PROP_COL_H

#include <osk/collision.h>

#include "game/collision.h"
#include "world/world_prop.h"

#define OSK_PROP_COL_GROUP 0x80000000u
#define OSK_PROP_COL_IDS 24 /* instances of one prop (each part of each payload) */

typedef struct OskWorldPropCol {
    OskCollisionWorld *col;
    void *user;
    /* OSKH payload of a mesh, NULL = none. *pending = 1: it has one which is not in memory yet (start loading it). A
     * payload given out must stay until the reference is back at rest or its cell has gone. */
    const OskColShape *(*shape)(void *user, u64 mesh, int *pending);
    /* The reference stands where it was placed again: put its static collision in (the app's scol_ref_sync). NULL = the
     * mesh's shapes go in as they are. */
    void (*restore)(void *user, u32 cell_id, u32 ref_index);
    struct { u32 n, id[OSK_PROP_COL_IDS]; } slot[OSK_WORLD_PROPS];
} OskWorldPropCol;

static inline void osk_prop_col_out(OskWorldPropCol *c, u32 slot) {
    for (u32 i = 0; i < c->slot[slot].n; i++) osk_collision_remove_instance(c->col, c->slot[slot].id[i]);
    c->slot[slot].n = 0;
}
static inline void osk_prop_col_in(OskWorldPropCol *c, u32 slot, const OskColShape *s, const f32 world[12], u32 group, u32 owner) {
    const u8 *part = (const u8 *)s;
    for (u32 guard = 0; guard < 64; guard++) {
        const OskColShape *shape = (const OskColShape *)(const void *)part;
        if (slot >= OSK_WORLD_PROPS) { /* a static one */
            osk_collision_add_instance(c->col, shape, world, group, owner);
        } else if (c->slot[slot].n < OSK_PROP_COL_IDS) {
            const u32 id = osk_collision_add_instance(c->col, shape, world, group, owner);
            if (id) c->slot[slot].id[c->slot[slot].n++] = id;
        }
        const OskColShapeExt *x = shape->ext_offset ? (const OskColShapeExt *)(const void *)(part + shape->ext_offset) : NULL;
        if (!x || x->magic != OSK_COLEXT_MAGIC || !x->next_part_offset) break;
        part += x->next_part_offset;
    }
}
static inline int osk_prop_col_place(void *u, u32 slot, u32 cell, u32 ref, const OskWorldPropPart *p, u32 n) {
    OskWorldPropCol *c = (OskWorldPropCol *)u;
    const OskColShape *s[OSK_PROP_TRACKS];
    if (n > OSK_PROP_TRACKS) n = OSK_PROP_TRACKS;
    for (u32 i = 0; i < n; i++) {
        int pending = 0;
        s[i] = c->shape(c->user, p[i].mesh, &pending);
        if (pending) return 0;
    }
    const u32 owner = (cell << 16) | ref;
    if (!c->slot[slot].n) osk_collision_remove_owner(c->col, cell, owner); /* the placement's */
    osk_prop_col_out(c, slot);
    for (u32 i = 0; i < n; i++)
        if (s[i]) osk_prop_col_in(c, slot, s[i], p[i].world, cell | OSK_PROP_COL_GROUP, owner);
    return 1;
}
static inline void osk_prop_col_release(void *u, u32 slot, u32 cell, u32 ref, int at_rest, u64 mesh, const f32 world[12]) {
    OskWorldPropCol *c = (OskWorldPropCol *)u;
    osk_prop_col_out(c, slot);
    if (!at_rest) return;
    if (c->restore) {
        c->restore(c->user, cell, ref);
        return;
    }
    int pending = 0;
    const OskColShape *s = c->shape(c->user, mesh, &pending);
    if (s) osk_prop_col_in(c, OSK_WORLD_PROPS, s, world, cell, (cell << 16) | ref);
}
static inline int osk_prop_col_ray(void *u, const f32 o[3], const f32 d[3], f32 max_dist, OskWorldPropSolid *hit) {
    OskWorldPropCol *c = (OskWorldPropCol *)u;
    OskRayHit h;
    if (!osk_collision_raycast(c->col, o, d, max_dist, &h)) return 0;
    hit->dist = h.distance;
    for (int a = 0; a < 3; a++) hit->normal[a] = h.normal[a];
    const int mine = !h.terrain && h.owner != OSK_COL_OWNER_NONE;
    hit->cell_id = mine ? h.owner >> 16 : 0;
    hit->ref_index = mine ? h.owner & 0xFFFFu : 0;
    return 1;
}
static inline int osk_prop_col_solid(void *u, u64 mesh) {
    OskWorldPropCol *c = (OskWorldPropCol *)u;
    int pending = 0;
    return c->shape(c->user, mesh, &pending) != NULL && !pending;
}
/* c->col, shape and (optionally) user, restore are set; c stays where it is. Call again after osk_collision_world_clear
 * or _init: the instances it knew are gone. */
static inline void osk_world_prop_col_bind(OskWorldPropCol *c) {
    OskWorldPropCollider k;
    for (u32 i = 0; i < OSK_WORLD_PROPS; i++) c->slot[i].n = 0;
    k.user = c;
    k.place = osk_prop_col_place;
    k.release = osk_prop_col_release;
    k.ray = osk_prop_col_ray;
    k.solid = osk_prop_col_solid;
    osk_world_prop_set_collider(&k);
}
#endif