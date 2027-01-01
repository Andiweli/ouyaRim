/* What scripts make a body's own model do (Actor.PlaySubGraphAnimation), and where the art of a VisualEffect hangs on somebody.
 *
 * A dragon's skin has the sequence "SkinFadeOut": its alpha test's limit climbs, and the holes in its texture's alpha grow until
 * nothing is left. The skeleton under it has "UnderSkinFadeOut": it glows, white at the height of it. Shadowmere, ice wraiths,
 * spriggans, the dragon priests and the blood on a wounded dragon work the same way.
 *
 * File: one entry of magicfx.osk (optional): key osk_path_key(OSK_BODYFX_KEY_PATH), type OSK_ASSET_RAW, little-endian, every
 * section 8-byte aligned:
 *   OskBodyFxHeader
 *   OskBodyFxModel[model_count]   ascending key: meshes with clips, art models with a node
 *   OskBodyFxClip[clip_count]     a model's are contiguous
 *   OskBodyFxTrack[track_count]   a clip's are contiguous
 *   f32[key_count][4]             time, value x 3; piecewise linear
 * Built by osk-bodyfx. */
#ifndef OSK_BODYFX_H
#define OSK_BODYFX_H

#include <osk/types.h>
#include <osk/le.h>
#include <osk/le_begin.h>

#define OSK_BODYFX_KEY_PATH "fx/bodyfx.bin"
#define OSK_BODYFX_MAGIC OSK_FOURCC('O', 'S', 'B', 'F')
#define OSK_BODYFX_VERSION 1u

typedef struct OskBodyFxHeader {
    u32 magic;
    u16 version, reserved;
    u32 model_count, model_offset;
    u32 clip_count, clip_offset;
    u32 track_count, track_offset;
    u32 key_count, key_offset;
    u32 pad[2];
} OskBodyFxHeader; /* 48 B */
OSK_STATIC_ASSERT(sizeof(OskBodyFxHeader) == 48, "OskBodyFxHeader size");

#define OSK_BODYFX_NODE_NONE 0xFFFFFFFFu /* its art does not hang on one bone: its parts "MODEL@0", "@1" .. do, or it is a skin */
typedef struct OskBodyFxModel {
    u64 key;                    /* osk_path_key of the model */
    u32 node;                   /* osk_anim_name_hash of the bone its art hangs on ("NamedNode&..."), 0 = the root, or OSK_BODYFX_NODE_NONE */
    u32 clip_first, clip_count;
    u32 reserved;
} OskBodyFxModel; /* 24 B */
OSK_STATIC_ASSERT(sizeof(OskBodyFxModel) == 24, "OskBodyFxModel size");

typedef struct OskBodyFxClip {
    u32 name;                   /* osk_bodyfx_name of the event a script sends: "SkinFadeOut", "HeadBleed01" */
    u32 after;                  /* only from this clip (a wound that never bled does not close), 0 = from any */
    u32 track_first, track_count;
    f32 stop;                   /* the sequence's end (s); it stays there */
    u32 reserved;
} OskBodyFxClip; /* 24 B */
OSK_STATIC_ASSERT(sizeof(OskBodyFxClip) == 24, "OskBodyFxClip size");

enum { /* OskBodyFxTrack.target */
    OSK_BODYFX_CUT = 0,         /* the alpha test's limit, 0..255 */
    OSK_BODYFX_GLOW = 1,        /* emissive multiple, */
    OSK_BODYFX_GLOW_COLOR = 2,  /* and colour: a part has both or neither */
    OSK_BODYFX_ALPHA = 3
};
enum { OSK_BODYFX_SOLID = 0, OSK_BODYFX_CUTOUT, OSK_BODYFX_BLENDED }; /* OskBodyFxTrack.part: the pieces drawn that way */
typedef struct OskBodyFxTrack {
    u8 target, part;
    u16 key_count;              /* 1.. */
    u32 key_first;
} OskBodyFxTrack; /* 8 B */
OSK_STATIC_ASSERT(sizeof(OskBodyFxTrack) == 8, "OskBodyFxTrack size");

static inline u32 osk_bodyfx_name(const char *s) { /* FNV-1a 32 over the lower-case name */
    u32 h = 2166136261u;
    for (; s && *s; s++) h = (h ^ (u8)(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s)) * 16777619u;
    return h;
}

typedef struct OskBodyFxTable {
    const OskBodyFxModel *model;
    const OskBodyFxClip *clip;
    const OskBodyFxTrack *track;
    const OskLeF32 (*key)[4];
    u32 models;
} OskBodyFxTable;

/* NULL and *t filled, or what is wrong with it. `p` 8-byte aligned; it stays in use. */
static inline const char *osk_bodyfx_open(OskBodyFxTable *t, const void *p, u32 size) {
    const OskBodyFxHeader *h = (const OskBodyFxHeader *)p;
    t->models = 0;
    if (size < sizeof *h || h->magic != OSK_BODYFX_MAGIC || h->version != OSK_BODYFX_VERSION) return "not a body effects table";
    const struct { u32 n, off, stride; } s[4] = {{h->model_count, h->model_offset, sizeof(OskBodyFxModel)}, {h->clip_count, h->clip_offset, sizeof(OskBodyFxClip)},
                                                 {h->track_count, h->track_offset, sizeof(OskBodyFxTrack)}, {h->key_count, h->key_offset, 16u}};
    for (int i = 0; i < 4; i++)
        if ((s[i].off & 7u) || (u64)s[i].off + (u64)s[i].n * s[i].stride > size) return "a section lies outside the file";
    const u8 *b = (const u8 *)p;
    t->model = (const OskBodyFxModel *)(const void *)(b + h->model_offset);
    t->clip = (const OskBodyFxClip *)(const void *)(b + h->clip_offset);
    t->track = (const OskBodyFxTrack *)(const void *)(b + h->track_offset);
    t->key = (const OskLeF32(*)[4])(const void *)(b + h->key_offset);
    for (u32 i = 0; i < h->model_count; i++)
        if ((u64)t->model[i].clip_first + t->model[i].clip_count > h->clip_count || (i && t->model[i].key <= t->model[i - 1].key)) return "a bad model";
    for (u32 i = 0; i < h->clip_count; i++)
        if ((u64)t->clip[i].track_first + t->clip[i].track_count > h->track_count) return "a bad clip";
    for (u32 i = 0; i < h->track_count; i++)
        if (!t->track[i].key_count || (u64)t->track[i].key_first + t->track[i].key_count > h->key_count) return "a bad track";
    t->models = h->model_count;
    return NULL;
}
static inline const OskBodyFxModel *osk_bodyfx_model(const OskBodyFxTable *t, u64 key) {
    u32 a = 0, b = t->models;
    while (a < b) {
        const u32 m = (a + b) / 2;
        if (t->model[m].key < key) a = m + 1;
        else b = m;
    }
    return a < t->models && t->model[a].key == key ? &t->model[a] : NULL;
}
/* The clip `m` goes to when the event `name` comes while it plays `now` (NULL = none yet); NULL: it stays as it is. */
static inline const OskBodyFxClip *osk_bodyfx_clip(const OskBodyFxTable *t, const OskBodyFxModel *m, u32 name, const OskBodyFxClip *now) {
    for (u32 i = 0; m && i < m->clip_count; i++) {
        const OskBodyFxClip *c = &t->clip[m->clip_first + i];
        if (c->name == name && (!c->after || (now && now->name == c->after))) return c;
    }
    return NULL;
}
static inline void osk_bodyfx_value(const OskBodyFxTable *t, const OskBodyFxTrack *r, f32 x, f32 out[3]) {
    const OskLeF32(*k)[4] = t->key + r->key_first;
    u32 i = 0;
    while (i + 1 < r->key_count && k[i + 1][0].v <= x) i++;
    const u32 j = i + 1 < r->key_count && x > k[i][0].v ? i + 1 : i;
    const f32 d = k[j][0].v - k[i][0].v, u = d > 0.f ? (x - k[i][0].v) / d : 0.f;
    for (int c = 0; c < 3; c++) out[c] = k[i][1 + c].v + (k[j][1 + c].v - k[i][1 + c].v) * u;
}

#include <osk/le_end.h>
#endif
