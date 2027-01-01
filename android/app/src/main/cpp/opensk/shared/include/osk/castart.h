/* The game's casting art, state by state: the model a spell holds in the hand (MGEF casting art, meshes/magic/...hand...nif)
 * has a sequence for each thing the hand does, and a behaviour graph that says which one follows what. One entry of
 * magicfx.osk (OSK_ASSET_RAW, key osk_path_key(OSK_CASTART_KEY_PATH)); written by osk-castart. Owner: lead.
 *
 * The same for models that begin, go on and end (BeginLoopEnd): cloaks, wards, projectiles, hazards, hits.
 *
 * And for those whose one sequence moves their shapes about (SpecialIdle_AreaEffect: explosions; OSK_CAST_ONCE_NAMES).
 *
 * A model is its parts: one mesh a shape, each with its place over time in every state (OskCastCurve: what is laid over the
 * vertices, which are stored as the file has the model at rest) and material tracks of every state (OskMatAnimTrack.state).
 * What its particle systems do in a state is in particles.osk (OskPsysClip, OskPsysDrive), by the sequence's name.
 *
 * What a sequence calls out on its way ("SoundPlay.MAGWardDrop", "Imod.DetectLife01Imod", "PlaceActor") is in the events, those
 * of models that are none of the above too.
 *
 * A part's mesh is there OSK_CAST_COPIES times, under mesh ^ copy: a mesh has one clock, and the left hand is not where the
 * right one is. */
#ifndef OSK_CASTART_H
#define OSK_CASTART_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_CASTART_KEY_PATH "fx/castart.bin"
#define OSK_CASTART_MAGIC OSK_FOURCC('O', 'S', 'C', 'A')
#define OSK_CASTART_VERSION 2u
/* What the graphs of effect models without states start them with, the first there is */
#define OSK_CAST_ONCE_NAMES {"SpecialIdle_AreaEffect", "SpecialIdle_HitEffect", "PlayAnim", "AutoPlay", "mIdle"}
#define OSK_CAST_COPIES 3u /* the player's left hand, the right one, everybody else */
#define OSK_CAST_PARTS 16u /* parts a model has at most */

/* The sequences (1..15: they go with a mesh's clock in four bits) */
enum {
    OSK_CAST_NONE = 0,
    OSK_CAST_INTRO = 1,      /* mIntro */
    OSK_CAST_IDLE = 2,       /* mIdle */
    OSK_CAST_CHARGE = 3,     /* mCharge */
    OSK_CAST_READY_TRANS = 4,/* mReadyTrans (spells for both hands) */
    OSK_CAST_READY = 5,      /* mReady */
    OSK_CAST_CAST = 6,       /* mCast */
    OSK_CAST_CAST_CON = 7,   /* mCastCon: as a spell that goes on begins */
    OSK_CAST_IDLE_STAFF = 8, /* mIdleStaff; also the right hand while both cast as one */
    OSK_CAST_WARD_START = 9, /* mCastStart */
    OSK_CAST_WARD_END = 10,  /* mCastEnd */
    OSK_CAST_BEGIN = 11,     /* mBegin, mLoop, mEnd: what is on somebody, flies or stands somewhere (not in a hand) */
    OSK_CAST_LOOP = 12,
    OSK_CAST_END = 13,
    OSK_CAST_STATES = 14
};
/* Which graph the model has */
enum {
    OSK_CAST_GRAPH_INTRO = 0, /* CastingWithIntro */
    OSK_CAST_GRAPH_BASIC = 1, /* CastingBasic */
    OSK_CAST_GRAPH_RITUAL = 2,/* CastingRitualBody */
    OSK_CAST_GRAPH_WARD = 3,  /* WardInHandFX */
    OSK_CAST_GRAPH_LOOP = 4,  /* BeginLoopEnd */
    OSK_CAST_GRAPH_ONCE = 5   /* one sequence (OSK_CAST_BEGIN), played as it says: explosions, strikes */
};

typedef struct OskCastHeader {
    u32 magic, version;
    u32 model_count, model_offset;
    u32 clip_count, clip_offset;
    u32 part_count, part_offset;
    u32 curve_count, curve_offset;
    u32 key_count, key_offset;
    u32 event_count, event_offset;
} OskCastHeader; /* 56 B */
OSK_STATIC_ASSERT(sizeof(OskCastHeader) == 56, "OskCastHeader size");

typedef struct OskCastModel { /* ascending key */
    u64 key;              /* osk_path_key of the NIF */
    u32 clip_first, part_first;
    u16 clips, parts;     /* parts 0: particles alone */
    u32 graph;            /* OSK_CAST_GRAPH_* */
} OskCastModel; /* 24 B */
OSK_STATIC_ASSERT(sizeof(OskCastModel) == 24, "OskCastModel size");

typedef struct OskCastClip {
    u32 state;            /* OSK_CAST_*, ascending within a model */
    u32 name;             /* low word of osk_path_key(sequence), as OskPsysClip.name */
    u32 cycle;            /* 0 loops, 1 there and back, 2 stays at its end */
    f32 frequency, start, stop;
    u32 curve_first;      /* one a part */
    u32 reserved;
} OskCastClip; /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskCastClip) == 32, "OskCastClip size");

typedef struct OskCastPart {
    u64 mesh;             /* copy 0 */
    f32 sphere[4];        /* at rest */
} OskCastPart; /* 24 B */
OSK_STATIC_ASSERT(sizeof(OskCastPart) == 24, "OskCastPart size");

typedef struct OskCastCurve {
    u32 key_first, key_count; /* 0 keys: as at rest */
} OskCastCurve;

typedef struct OskCastKey { /* linear between two */
    f32 t;                /* the sequence's time */
    f32 m[12];            /* laid over the vertices (3x4, row-major); all 0 = not seen */
    f32 at[3];            /* a part that faces the camera: how far the node that turns it has moved */
} OskCastKey; /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskCastKey) == 64, "OskCastKey size");

typedef struct OskCastEvent { /* ascending key, clip, t */
    u64 key;              /* the model's */
    u32 clip;             /* OskCastClip.name */
    f32 t;                /* seconds after the sequence's start */
    u32 form;             /* the IMAD of an "Imod.", else 0 */
    char name[44];        /* the SNDR (perhaps without its "SD"), or "PlaceActor" */
} OskCastEvent; /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskCastEvent) == 64, "OskCastEvent size");
#define OSK_CAST_PLACE_ACTOR "PlaceActor" /* the one that is conjured stands there from now on */

/* Version 1 (data of before 1.3) is the same without events: its header ends before event_count. */
static inline u32 osk_castart_events(const OskCastHeader *h) { return h->version >= 2u ? h->event_count : 0u; }

/* NULL when all is in its place, else what is not. */
static inline const char *osk_castart_check(const void *p, u32 size) {
    const OskCastHeader *h = (const OskCastHeader *)p;
    if (!p || size < sizeof *h || h->magic != OSK_CASTART_MAGIC || !h->version || h->version > OSK_CASTART_VERSION) return "header";
    const u32 events = osk_castart_events(h);
#define OSK_CAST_IN(n, o, T) (((o) & 3u) == 0 && (u64)(o) + (u64)(n) * sizeof(T) <= size)
    if (!OSK_CAST_IN(h->model_count, h->model_offset, OskCastModel) || !OSK_CAST_IN(h->clip_count, h->clip_offset, OskCastClip) ||
        !OSK_CAST_IN(h->part_count, h->part_offset, OskCastPart) || !OSK_CAST_IN(h->curve_count, h->curve_offset, OskCastCurve) ||
        !OSK_CAST_IN(h->key_count, h->key_offset, OskCastKey) || (events && !OSK_CAST_IN(events, h->event_offset, OskCastEvent)))
        return "tables";
#undef OSK_CAST_IN
    const u8 *b = (const u8 *)p;
    const OskCastModel *m = (const OskCastModel *)(const void *)(b + h->model_offset);
    const OskCastClip *c = (const OskCastClip *)(const void *)(b + h->clip_offset);
    const OskCastCurve *v = (const OskCastCurve *)(const void *)(b + h->curve_offset);
    for (u32 i = 0; i < h->model_count; i++) {
        if (i && m[i].key <= m[i - 1].key) return "model order";
        if (!m[i].clips || m[i].parts > OSK_CAST_PARTS || (u64)m[i].clip_first + m[i].clips > h->clip_count ||
            (u64)m[i].part_first + m[i].parts > h->part_count)
            return "model";
        for (u32 k = 0; k < m[i].clips; k++) {
            const OskCastClip *x = &c[m[i].clip_first + k];
            if (!x->state || x->state >= OSK_CAST_STATES || !(x->frequency > 0.f) || (u64)x->curve_first + m[i].parts > h->curve_count) return "clip";
        }
    }
    const OskCastEvent *w = (const OskCastEvent *)(const void *)(b + (events ? h->event_offset : 0u));
    for (u32 i = 0; i < events; i++)
        if ((i && w[i].key < w[i - 1].key) || w[i].name[sizeof w[i].name - 1]) return "event";
    for (u32 i = 0; i < h->curve_count; i++)
        if ((u64)v[i].key_first + v[i].key_count > h->key_count) return "curve";
    return 0;
}

#include <osk/le_end.h>
#endif
