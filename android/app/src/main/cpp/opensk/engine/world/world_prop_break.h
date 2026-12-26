/* What a thing looks like once it is broken. Its destruction stages (DEST, DSTD) swap the model for another one (DMDL); the
 * records tables have the stages but not those models, so they are named here, by the model that breaks: every web, hanging
 * oil lamp, barricade .. of the game goes by these rows. A model the paks do not have: the thing is gone, or (`stays`) it
 * looks as before. What is in its place is nothing to bump into. */
#ifndef OSK_WORLD_PROP_BREAK_H
#define OSK_WORLD_PROP_BREAK_H

#include <math.h>
#include <string.h>

#include <osk/hash.h>

#include "world/prop_clip.h"

typedef struct OskPropBreak {
    const char *model, *into; /* into NULL: nothing is left */
    u8 stage;                 /* from this stage on: its place among the base's DSTD */
    u8 stays, solid;
} OskPropBreak;
static const OskPropBreak kOskPropBreak[] = {
    {"furniture/fxspiderwebkitdoorspecial.nif", "furniture/fxspiderwebkitdoorspecialdest.nif", 1, 0, 0},
    {"effects/fxspiderwebhitstrip01.nif", "effects/fxspiderwebhitstrip01dest.nif", 0, 0, 0},
    {"traps/oiltrap/oiltrap01.nif", "traps/oiltrap/oiltrapdestroyed.nif", 0, 0, 0},
    {"traps/oiltrap/oiltrap01.nif", NULL, 1, 0, 0},
    {"traps/oiltrap/trapoilropeextender01.nif", "traps/oiltrap/oiltrapdestroyed.nif", 0, 0, 0},
    {"clutter/stockade/stockadebarricade/stockadebarricade01.nif", "clutter/stockade/stockadebarricade/stockadebarricade01stage04.nif", 3, 0, 0},
    {"architecture/sovengarde/sovngardestatue01.nif", "architecture/sovengarde/sovngardestatue01stump.nif", 0, 0, 1},
    {"clutter/dwemer/tg01/tg01dwemerurn.nif", "clutter/dwemer/tg01/tg01dwemerurn_ds01.nif", 2, 0, 0},
    {"clutter/skullpedestal/skullpedestal.nif", "clutter/skullpedestal/skullpedestalempty.nif", 0, 1, 1},
    {"clutter/beehive/beehive01.nif", "clutter/beehive/beehive01burned.nif", 3, 1, 1},
};
#define OSK_PROP_BREAKS (sizeof kOskPropBreak / sizeof kOskPropBreak[0])
#define OSK_PROP_BREAK_SEQ "@broken" /* and the row's number */

static inline u64 osk_prop_break_key(const char *model) {
    char p[160] = "meshes/";
    if (!model || strlen(model) + 8u > sizeof p) return 0;
    strcat(p, model);
    return osk_path_key(p);
}
/* The first row of a mesh, -1 = it does not break. */
static inline int osk_prop_break_find(u64 mesh) {
    static u64 key[OSK_PROP_BREAKS];
    for (u32 i = 0; !key[OSK_PROP_BREAKS - 1u] && i < OSK_PROP_BREAKS; i++) key[i] = osk_prop_break_key(kOskPropBreak[i].model);
    for (u32 i = 0; mesh && i < OSK_PROP_BREAKS; i++) if (key[i] == mesh) return (int)i;
    return -1;
}
/* The row for what has reached `stage` (-1 = whole), -1 = as it was. `first`: osk_prop_break_find. */
static inline int osk_prop_break_at(int first, int stage) {
    int at = -1;
    for (u32 i = first < 0 ? OSK_PROP_BREAKS : (u32)first; i < OSK_PROP_BREAKS && !strcmp(kOskPropBreak[i].model, kOskPropBreak[first].model); i++)
        if (stage >= (int)kOskPropBreak[i].stage) at = (int)i;
    return at;
}
/* `old` (the model's own sequences, or NULL) and one more for each row from `first` on. has: what the paks have of the rows'
 * models (bit 0 = the first row's). radius: of the sphere the new model is drawn by. Returns the size; mem NULL: only that. */
static inline u32 osk_prop_break_build(const void *old, int first, u32 has, f32 radius, void *mem, u32 cap) {
    const OskPropAnimHeader none = {OSK_PROP_ANIM_MAGIC, OSK_PROP_ANIM_VERSION, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, *o = old ? (const OskPropAnimHeader *)old : &none;
    u32 rows = 0;
    while (first >= 0 && (u32)first + rows < OSK_PROP_BREAKS && !strcmp(kOskPropBreak[(u32)first + rows].model, kOskPropBreak[first].model)) rows++;
    if (!rows) return 0;
    const u32 room = 12u, on = old ? o->names_size : 4u;
    OskPropAnimHeader h = *o;
    h.seq_count += rows, h.track_count += rows, h.key_count += rows, h.names_size = on + rows * room;
    h.seq_offset = (u32)sizeof h;
    h.track_offset = h.seq_offset + h.seq_count * (u32)sizeof(OskPropSeq);
    h.key_offset = h.track_offset + h.track_count * (u32)sizeof(OskPropTrack);
    h.text_offset = h.key_offset + h.key_count * (u32)sizeof(OskPropKey);
    h.names_offset = h.text_offset + h.text_count * (u32)sizeof(OskPropTextKey);
    h.total_size = h.names_offset + ((h.names_size + 3u) & ~3u);
    if (!mem) return h.total_size;
    if (cap < h.total_size) return 0;
    u8 *b = (u8 *)mem;
    const u8 *a = (const u8 *)old;
    memset(b, 0, h.total_size);
    memcpy(b, &h, sizeof h);
    if (a) {
        memcpy(b + h.seq_offset, a + o->seq_offset, o->seq_count * sizeof(OskPropSeq));
        memcpy(b + h.track_offset, a + o->track_offset, o->track_count * sizeof(OskPropTrack));
        memcpy(b + h.key_offset, a + o->key_offset, o->key_count * sizeof(OskPropKey));
        memcpy(b + h.text_offset, a + o->text_offset, o->text_count * sizeof(OskPropTextKey));
        memcpy(b + h.names_offset, a + o->names_offset, o->names_size);
    }
    for (u32 i = 0; i < rows; i++) {
        const OskPropBreak *r = &kOskPropBreak[(u32)first + i];
        const int shown = r->into && (has >> i & 1u);
        OskPropSeq *q = (OskPropSeq *)(void *)(b + h.seq_offset) + o->seq_count + i;
        OskPropTrack *t = (OskPropTrack *)(void *)(b + h.track_offset) + o->track_count + i;
        OskPropKey *k = (OskPropKey *)(void *)(b + h.key_offset) + o->key_count + i;
        char *n = (char *)b + h.names_offset + on + i * room;
        memcpy(n, OSK_PROP_BREAK_SEQ, sizeof OSK_PROP_BREAK_SEQ - 1u);
        n[sizeof OSK_PROP_BREAK_SEQ - 1u] = (char)('a' + first + (int)i);
        q->name = on + i * room, q->duration = 0.01f, q->track_count = 1, q->track_first = o->track_count + i, q->text_first = h.text_count;
        t->key_first = o->key_count + i, t->key_count = 1, t->flags = r->solid ? 0 : OSK_PROP_TRACK_PASSABLE;
        k->rot[3] = 1.f;
        if (!shown) continue; /* (scale 0) */
        const u64 key = osk_prop_break_key(r->into);
        t->mesh[0] = (u32)key, t->mesh[1] = (u32)(key >> 32), t->sphere[3] = radius;
        k->scale = 1.f, k->pos[2] = 0.02f; /* not quite the placement, which would be drawn instead */
    }
    return h.total_size;
}
#endif
