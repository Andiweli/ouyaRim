/* Marks an editor laid on the ground and walls: a REFR of a TXST with decal data (2,535 in the game: old blood, burns, the glow
 * of Falmer fungus, giants' paintings, puddles, shadowmarks). snow.osk, key OSK_MARKS_KEY_PATH, written by osk-snow (effects
 * v21), drawn by engine/app/app_placed_marks.inc.h out of the pool of decals.
 *
 * The picture is thrown along `ahead` (the ref's local +Y) from `pos`, which hangs up to 1000 units before the surface; its top is
 * `up` (local +Z). Sizes are the full width and height; between the least and the most of them a ref has its own by its number
 * (osk_mark_size). As in the original it lies on the triangles that are seen: the converter cuts them out of the models and the
 * land under it (OskMarkVert); where it found none (index_count 0) the engine lays it by rays on what it can touch. */
#ifndef OSK_PLACED_MARKS_H
#define OSK_PLACED_MARKS_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_MARKS_KEY_PATH "env/marks.bin"
#define OSK_MARKS_MAGIC OSK_FOURCC('O', 'S', 'K', 'M')
#define OSK_MARKS_VERSION 2u

enum { OSK_MARKF_PARALLAX = 1u, OSK_MARKF_BLEND = 2u, OSK_MARKF_TEST = 4u, OSK_MARKF_WHOLE = 8u /* else one of the picture's four quarters */ };

typedef struct OskMarkType {
    u64 texture, relief, glow; /* osk_path_key, 0 none */
    f32 w[2], h[2];            /* least and most */
    f32 depth;
    f32 gloss;                 /* the power of its specular light, 0 none */
    u8 color[3], flags;        /* OSK_MARKF_* */
    u32 form_id;               /* TXST */
} OskMarkType;                 /* 56 B */
OSK_STATIC_ASSERT(sizeof(OskMarkType) == 56, "OskMarkType size");

enum { OSK_MARKR_OFF = 1u, OSK_MARKR_OPPOSITE = 2u, OSK_MARKR_PARENT_OFF = 4u };
typedef struct OskMarkRef { /* sorted by space, then ref */
    u32 space;                 /* interior CELL or WRLD */
    u32 ref;
    u32 parent;                /* enable parent, 0 none */
    u16 type;
    u16 flags;                 /* OSK_MARKR_* */
    f32 pos[3];
    f32 ahead[3], up[3];
    f32 center[3];             /* where it lies; its vertices are relative to it */
    u32 vert_first, index_first;
    u16 vert_count, index_count;
    u32 reserved;
} OskMarkRef;                  /* 80 B */
OSK_STATIC_ASSERT(sizeof(OskMarkRef) == 80, "OskMarkRef size");

#define OSK_MARK_MAX_VERTS 1500u
#define OSK_MARK_VERT_SCALE (1.0f / 32.0f)
typedef struct OskMarkVert {
    s16 pos[3];                /* * OSK_MARK_VERT_SCALE, world axes */
    u16 uv[2];                 /* half floats, of the texture (the quarter is in it) */
    s8 nrm[3];                 /* the surface's own */
    u8 pad[3];
} OskMarkVert;                 /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskMarkVert) == 16, "OskMarkVert size");

/* Its full width and height, how deep it reaches to either side, and 0 for the whole picture or 1..4 for one of its quarters. */
static inline u32 osk_mark_size(const OskMarkType *t, u32 ref, f32 *w, f32 *h, f32 *deep) {
    const u32 own = ref * 0x9E3779B1u; /* its own chance, the same whenever he comes */
    *w = t->w[0] + (t->w[1] - t->w[0]) * (f32)(own >> 24) / 255.f;
    *h = t->h[0] + (t->h[1] - t->h[0]) * (f32)(own >> 8 & 0xffu) / 255.f;
    *deep = t->depth < 24.f ? 24.f : t->depth > 64.f ? 64.f : t->depth;
    return t->flags & OSK_MARKF_WHOLE ? 0u : 1u + (own >> 16 & 3u);
}

typedef struct OskMarksHeader {
    u32 magic, version;
    u32 type_count, type_offset;
    u32 ref_count, ref_offset;
    u32 vert_count, vert_offset;
    u32 index_count, index_offset; /* u16, relative to the ref's first vertex */
    u32 reserved[2];
} OskMarksHeader;              /* 48 B */
OSK_STATIC_ASSERT(sizeof(OskMarksHeader) == 48, "OskMarksHeader size");

#include <osk/le_end.h>
#endif
