/* What the model a spell holds in the hand plays (osk/castart.h): the game's behaviour graphs for casting art, which have
 * no time between two states, and where its parts stand meanwhile. Header-only: no state of its own (tests/cast_art_test). */
#ifndef OSK_APP_CAST_ART_H
#define OSK_APP_CAST_ART_H

#include <osk/castart.h>

#include <math.h>
#include <string.h>

typedef struct OskCastTable { /* views into the payload */
    const OskCastModel *model;
    const OskCastClip *clip;
    const OskCastPart *part;
    const OskCastCurve *curve;
    const OskCastKey *key;
    const OskCastEvent *event;
    u32 models, events;
} OskCastTable;

/* What the caster does with the spell (each frame). */
enum {
    OSK_CAST_DO_HOLD = 0, /* nothing: it is in the hand */
    OSK_CAST_DO_CHARGE,   /* it is being charged */
    OSK_CAST_DO_READY,    /* charged, not let go */
    OSK_CAST_DO_STREAM,   /* a spell that goes on is being cast */
    OSK_CAST_DO_END,      /* it goes away (OSK_CAST_GRAPH_LOOP) */
    OSK_CAST_DO_REST      /* a staff's, and the right hand's while both cast as one: mIdleStaff */
};

typedef struct OskCastPlay {
    const OskCastModel *m;
    const OskCastClip *clip; /* of the state it is in; NULL before the first step */
    f32 t;                   /* seconds in it */
} OskCastPlay;

/* 0 when the payload is none. */
static inline int osk_cast_table(OskCastTable *t, const void *payload, u32 size) {
    memset(t, 0, sizeof *t);
    if (osk_castart_check(payload, size)) return 0;
    const OskCastHeader *h = (const OskCastHeader *)payload;
    const u8 *b = (const u8 *)payload;
    t->model = (const OskCastModel *)(const void *)(b + h->model_offset), t->models = h->model_count;
    t->clip = (const OskCastClip *)(const void *)(b + h->clip_offset);
    t->part = (const OskCastPart *)(const void *)(b + h->part_offset);
    t->curve = (const OskCastCurve *)(const void *)(b + h->curve_offset);
    t->key = (const OskCastKey *)(const void *)(b + h->key_offset);
    if ((t->events = osk_castart_events(h)) != 0) t->event = (const OskCastEvent *)(const void *)(b + h->event_offset);
    return 1;
}
/* What the sequences of model `key` call out: the first of them, *n in all. */
static inline const OskCastEvent *osk_cast_events(const OskCastTable *t, u64 key, u32 *n) {
    u32 lo = 0, hi = t->events;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        if (t->event[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    *n = 0;
    while (lo + *n < t->events && t->event[lo + *n].key == key) ++*n;
    return *n ? &t->event[lo] : NULL;
}
static inline const OskCastModel *osk_cast_model(const OskCastTable *t, u64 key) {
    u32 lo = 0, hi = t->models;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        if (t->model[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return lo < t->models && t->model[lo].key == key ? &t->model[lo] : NULL;
}

static inline int osk_cast_enter(const OskCastTable *t, OskCastPlay *p, u32 state) {
    for (u32 i = 0; i < p->m->clips; i++) {
        const OskCastClip *c = &t->clip[p->m->clip_first + i];
        if (c->state != state) continue;
        p->clip = c, p->t = 0.f;
        return 1;
    }
    return 0;
}

/* One frame of dt. `fired`: a charged spell has left the hand since the last one. */
static inline void osk_cast_step(const OskCastTable *t, OskCastPlay *p, u32 what, int fired, f32 dt) {
    const int ward = p->m->graph == OSK_CAST_GRAPH_WARD, ritual = p->m->graph == OSK_CAST_GRAPH_RITUAL, basic = p->m->graph == OSK_CAST_GRAPH_BASIC,
              once = p->m->graph == OSK_CAST_GRAPH_ONCE, loop = once || p->m->graph == OSK_CAST_GRAPH_LOOP;
    if (!p->clip && !osk_cast_enter(t, p, loop ? OSK_CAST_BEGIN : OSK_CAST_INTRO) && !osk_cast_enter(t, p, OSK_CAST_IDLE)) p->clip = &t->clip[p->m->clip_first];
    else p->t += dt;
    if (once) return;
    const u32 s = p->clip->state;
    const int over = p->t * p->clip->frequency >= p->clip->stop - p->clip->start - 1e-4f;
    u32 to = s;
    if (loop) to = what == OSK_CAST_DO_END ? OSK_CAST_END : s == OSK_CAST_BEGIN && over ? OSK_CAST_LOOP : s;
    else if (fired) to = OSK_CAST_CAST;
    else if (ward) {
        const int up = s == OSK_CAST_WARD_START || s == OSK_CAST_CAST;
        if (what == OSK_CAST_DO_STREAM) to = !up ? OSK_CAST_WARD_START : s == OSK_CAST_WARD_START && over ? OSK_CAST_CAST : s;
        else to = up ? OSK_CAST_WARD_END : s == OSK_CAST_WARD_END && !over ? s : OSK_CAST_IDLE;
    } else switch (what) {
    case OSK_CAST_DO_CHARGE:
        if (s != OSK_CAST_CHARGE && s != OSK_CAST_READY && s != OSK_CAST_READY_TRANS) to = OSK_CAST_CHARGE;
        else if (s == OSK_CAST_CHARGE && over) to = ritual ? OSK_CAST_READY_TRANS : OSK_CAST_READY;
        else if (s == OSK_CAST_READY_TRANS && over) to = OSK_CAST_READY;
        break;
    case OSK_CAST_DO_READY:
        if (s != OSK_CAST_READY && s != OSK_CAST_READY_TRANS) to = ritual ? OSK_CAST_READY_TRANS : OSK_CAST_READY;
        else if (s == OSK_CAST_READY_TRANS && over) to = OSK_CAST_READY;
        break;
    case OSK_CAST_DO_STREAM:
        if (s == OSK_CAST_READY) break;
        if (ritual) to = s != OSK_CAST_READY_TRANS ? OSK_CAST_READY_TRANS : over ? OSK_CAST_READY : s;
        else if (basic) to = OSK_CAST_READY;
        else to = s != OSK_CAST_CAST_CON ? OSK_CAST_CAST_CON : over ? OSK_CAST_READY : s;
        break;
    case OSK_CAST_DO_REST:
        to = OSK_CAST_IDLE_STAFF;
        break;
    default:
        if (s == OSK_CAST_CAST || s == OSK_CAST_INTRO) to = !over ? s : basic && s == OSK_CAST_CAST ? OSK_CAST_INTRO : OSK_CAST_IDLE;
        else if (s != OSK_CAST_IDLE) to = basic ? OSK_CAST_INTRO : OSK_CAST_IDLE;
        break;
    }
    if (to == s && (loop || !fired)) return;
    if (osk_cast_enter(t, p, to) || loop) return;
    /* a model without that one: what would follow */
    if (to == OSK_CAST_CAST_CON || to == OSK_CAST_READY_TRANS) { if (osk_cast_enter(t, p, OSK_CAST_READY)) return; }
    if (s != OSK_CAST_IDLE && to != OSK_CAST_READY && to != OSK_CAST_CHARGE) (void)osk_cast_enter(t, p, OSK_CAST_IDLE);
}

/* Told to end (OSK_CAST_DO_END): 1 once its mEnd or mCastEnd is over (it has none, or is not up: at once). */
static inline int osk_cast_ended(const OskCastPlay *p) {
    return (p->clip->state != OSK_CAST_END && p->clip->state != OSK_CAST_WARD_END) || p->t * p->clip->frequency >= p->clip->stop - p->clip->start;
}

/* Part i of it now: what is laid over its vertices and how far the node that turns it to the camera has moved. 0 = not seen. */
static inline int osk_cast_part(const OskCastTable *t, const OskCastPlay *p, u32 i, f32 m[12], f32 at[3]) {
    static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    memcpy(m, I, sizeof I);
    at[0] = at[1] = at[2] = 0.f;
    if (!p->clip) return 0;
    const OskCastCurve *v = &t->curve[p->clip->curve_first + i];
    if (!v->key_count) return 1;
    const f32 len = p->clip->stop - p->clip->start;
    f32 x = p->t * p->clip->frequency;
    if (p->clip->cycle == 2 || len < 1e-4f) x = x < len ? x : len;
    else {
        x = fmodf(x, p->clip->cycle == 1 ? 2.f * len : len);
        if (x > len) x = 2.f * len - x;
    }
    x += p->clip->start;
    const OskCastKey *k = &t->key[v->key_first];
    u32 lo = 0, hi = v->key_count; /* the first later than x */
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        if (k[mid].t <= x) lo = mid + 1;
        else hi = mid;
    }
    const OskCastKey *a = &k[lo ? lo - 1 : 0], *b = &k[lo < v->key_count ? lo : v->key_count - 1];
    const int off_a = a->m[0] == 0.f && a->m[1] == 0.f && a->m[2] == 0.f, off_b = b->m[0] == 0.f && b->m[1] == 0.f && b->m[2] == 0.f;
    if (off_a) return 0;
    const f32 u = b->t > a->t && !off_b && x > a->t ? (x - a->t) / (b->t - a->t) : 0.f;
    for (int c = 0; c < 12; c++) m[c] = a->m[c] + (b->m[c] - a->m[c]) * u;
    for (int c = 0; c < 3; c++) at[c] = a->at[c] + (b->at[c] - a->at[c]) * u;
    return 1;
}

#endif
