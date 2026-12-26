/* See av_stack.h. */
#include "game/av_stack.h"

#include <math.h>
#include <string.h>

OSK_STATIC_ASSERT(sizeof(OskAvNode) == 20, "OskAvNode");
OSK_STATIC_ASSERT(sizeof(OskAvStack) == 80, "OskAvStack");

/* clang-format off */
static const u32 kFlags[OSK_AV_TOTAL] = {
    0x044100, 0x004100, 0x000000, 0x044100, 0x004100, 0x044100, 0x0C0010, 0x0C0010, 0x0C0010, 0x0C0010,
    0x0C0010, 0x0C0010, 0x0C0010, 0x0C0010, 0x0C0010, 0x0C0010, 0x0C0010, 0x0C0010, 0x0C0012, 0x0C0012,
    0x0C0012, 0x0C0012, 0x0C0012, 0x0C0010, 0x0C0000, 0x1C0020, 0x0C0020, 0x040800, 0x040800, 0x040800,
    0x040800, 0x000000, 0x040800, 0x000800, 0x000800, 0x000800, 0x000800, 0x0C0000, 0x040800, 0x000800,
    0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x022820, 0x022820, 0x022820, 0x022820,
    0x022820, 0x022820, 0x022820, 0x048000, 0x048000, 0x008000, 0x008000, 0x008000, 0x008000, 0x00A000,
    0x008000, 0x008000, 0x008000, 0x048000, 0x140000, 0x008000, 0x008000, 0x048000, 0x000000, 0x000000,
    0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000800, 0x008000,
    0x008000, 0x008000, 0x140000, 0x048000, 0x008000, 0x048000, 0x010200, 0x088000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x010200, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x048000, 0x008000, 0x248000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x008000, 0x008000, 0x050000, 0x060000, 0x060000, 0x060000, 0x008000, 0x008000,
    0x008000, 0x008000, 0x002000, 0x008000,
};
static const u8 kType[OSK_AV_TOTAL] = {
    2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 1, 1, 6, 6, 6, 6,
};
/* clang-format on */
static const u8 kEnum[6] = {4, 5, 0, 4, 9, 3}; /* Aggression, Confidence, (Energy), Morality, Mood, Assistance */

static int ok(int av) { return av >= 0 && av < OSK_AV_TOTAL; }
u32 osk_av_flags(int av) { return ok(av) ? kFlags[av] : 0u; }
int osk_av_type(int av) { return ok(av) ? kType[av] : -1; }
int osk_av_enum_count(int av) { return av >= 0 && av < 6 ? kEnum[av] : 0; }
int osk_av_set_valid(int av, f32 v) {
    if (!ok(av)) return 0;
    const int n = osk_av_enum_count(av);
    return !n || (v >= 0.f && v < (f32)n && v == floorf(v));
}

/* ------------------------------------------------------------------ pool */
void osk_avpool_init(OskAvPool *p, OskAvNode *storage, u32 cap) {
    if (cap >= OSK_AVPOOL_NONE) cap = OSK_AVPOOL_NONE - 1u;
    memset(p, 0, sizeof *p);
    p->node = storage;
    p->cap = (u16)cap;
    p->free_head = cap ? 0 : OSK_AVPOOL_NONE;
    for (u32 i = 0; i < cap; i++) storage[i].next = (u16)(i + 1 < cap ? i + 1 : OSK_AVPOOL_NONE);
}

static int vital_of(int av) { return av >= OSK_AV_IDX_HEALTH && av <= OSK_AV_IDX_STAMINA ? av - OSK_AV_IDX_HEALTH : av == OSK_AV_VOICE_POINTS ? 3 : -1; }

static OskAvNode *node_of(const OskAvStack *s, const OskAvPool *p, int av) {
    if (!(s->has[av >> 5] >> (av & 31) & 1u)) return NULL;
    for (u16 i = s->head; i != OSK_AVPOOL_NONE; i = p->node[i].next)
        if (p->node[i].av == av) return &p->node[i];
    return NULL;
}

static OskAvNode *node_make(OskAvStack *s, OskAvPool *p, int av) {
    OskAvNode *n = node_of(s, p, av);
    if (n) return n;
    if (p->free_head == OSK_AVPOOL_NONE) { p->refused++; return NULL; }
    const u16 i = p->free_head;
    n = &p->node[i];
    p->free_head = n->next;
    if (++p->used > p->high) p->high = p->used;
    u16 *at = &s->head;
    while (*at != OSK_AVPOOL_NONE && p->node[*at].av < av) at = &p->node[*at].next;
    memset(n, 0, sizeof *n);
    n->av = (u8)av;
    n->next = *at;
    *at = i;
    s->has[av >> 5] |= 1u << (av & 31);
    s->count++;
    return n;
}

static void node_drop_if_empty(OskAvStack *s, OskAvPool *p, int av) {
    for (u16 *at = &s->head; *at != OSK_AVPOOL_NONE; at = &p->node[*at].next) {
        OskAvNode *n = &p->node[*at];
        if (n->av != av) continue;
        if (n->has_base || n->mod[0] != 0.f || n->mod[1] != 0.f || n->mod[2] != 0.f) return;
        const u16 i = *at;
        *at = n->next;
        n->next = p->free_head;
        p->free_head = i;
        p->used--;
        s->has[av >> 5] &= ~(1u << (av & 31));
        s->count--;
        return;
    }
}

void osk_avs_init(OskAvStack *s, u32 actor) {
    memset(s, 0, sizeof *s);
    s->actor = actor;
    s->head = OSK_AVPOOL_NONE;
}

void osk_avs_clear(OskAvStack *s, OskAvPool *p) {
    while (s->head != OSK_AVPOOL_NONE) {
        const u16 i = s->head;
        s->head = p->node[i].next;
        p->node[i].next = p->free_head;
        p->free_head = i;
        p->used--;
    }
    osk_avs_init(s, s->actor);
}

/* ------------------------------------------------------------------ reading */
f32 osk_avs_get_base(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av) {
    if (!ok(av)) return 0.f;
    const OskAvNode *n = node_of(s, p, av);
    if (n && n->has_base) return n->base;
    const u32 f = kFlags[av];
    if (f & OSK_AVF_DEFAULT_0) return 0.f;
    if (f & OSK_AVF_DEFAULT_1) return 1.f;
    if (f & OSK_AVF_DEFAULT_100) return 100.f;
    f32 v = 0.f;
    if (!src) return 0.f;
    if ((f & OSK_AVF_DERIVED) && src->derived && src->derived(src->user, s->actor, av, &v) && !(f & OSK_AVF_ADD_DERIVED)) return v;
    f32 r = 0.f;
    if (src->record && src->record(src->user, s->actor, av, &r)) v += r;
    return v;
}

f32 osk_avs_modifier(const OskAvStack *s, const OskAvPool *p, int av, OskAvLayer layer) {
    if (!ok(av) || (u32)layer >= OSK_AVL_COUNT) return 0.f;
    const int k = vital_of(av);
    if (k >= 0) return s->vital[k][layer];
    const OskAvNode *n = node_of(s, p, av);
    return n ? n->mod[layer] : 0.f;
}

f32 osk_avs_get_permanent(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av) {
    return osk_avs_get_base(s, p, src, av) + osk_avs_modifier(s, p, av, OSK_AVL_PERMANENT);
}

f32 osk_avs_get(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av) {
    if (!ok(av)) return 0.f;
    const f32 base = osk_avs_get_base(s, p, src, av);
    const int k = vital_of(av);
    const f32 *m;
    if (k >= 0) m = s->vital[k];
    else {
        const OskAvNode *n = node_of(s, p, av);
        if (!n) return base;
        m = n->mod;
    }
    return base + (m[OSK_AVL_PERMANENT] + m[OSK_AVL_TEMPORARY] + m[OSK_AVL_DAMAGE]);
}

f32 osk_avs_percent(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av) {
    const f32 full = osk_avs_get_permanent(s, p, src, av);
    return full != 0.f ? osk_avs_get(s, p, src, av) / full : 1.f;
}

/* ------------------------------------------------------------------ changing */
int osk_avs_mod_layer(OskAvStack *s, OskAvPool *p, const OskAvSource *src, int av, OskAvLayer layer, f32 amount) {
    if (!ok(av) || (u32)layer >= OSK_AVL_COUNT) return 0;
    if (!isfinite(amount)) return 0;
    if (amount == 0.f) return 1;
    const u32 f = kFlags[av];
    if (layer == OSK_AVL_DAMAGE && amount < 0.f && (f & OSK_AVF_NO_OVERDAMAGE)) {
        const f32 cur = osk_avs_get(s, p, src, av);
        if (cur <= 0.f) return 1;
        if (-amount > cur) amount = -cur;
    }
    const int k = vital_of(av);
    f32 *m;
    if (k >= 0) m = s->vital[k];
    else {
        if (layer == OSK_AVL_DAMAGE && !node_of(s, p, av) && ((f & OSK_AVF_INVERTED) ? amount < 0.f : amount > 0.f))
            return 1; /* nothing was lost */
        OskAvNode *n = node_make(s, p, av);
        if (!n) return 0;
        m = n->mod;
    }
    f32 v = m[layer] + amount;
    if (layer == OSK_AVL_DAMAGE) {
        if ((f & OSK_AVF_INVERTED) ? v < 0.f : v > 0.f) v = 0.f;
        if (fabsf(v) < 0.0001f) v = 0.f;
    }
    m[layer] = v;
    if (k < 0) node_drop_if_empty(s, p, av);
    return 1;
}

int osk_avs_set(OskAvStack *s, OskAvPool *p, int av, f32 v) {
    OskAvNode *n = ok(av) && isfinite(v) ? node_make(s, p, av) : NULL;
    if (!n) return 0;
    n->has_base = 1;
    n->base = v;
    return 1;
}
int osk_avs_mod(OskAvStack *s, OskAvPool *p, int av, f32 amount) {
    return osk_avs_mod_layer(s, p, NULL, av, OSK_AVL_PERMANENT, amount);
}
int osk_avs_force(OskAvStack *s, OskAvPool *p, const OskAvSource *src, int av, f32 v) {
    return osk_avs_mod_layer(s, p, src, av, OSK_AVL_PERMANENT, v - osk_avs_get(s, p, src, av));
}
int osk_avs_damage(OskAvStack *s, OskAvPool *p, const OskAvSource *src, int av, f32 amount) {
    const f32 a = fabsf(amount);
    return osk_avs_mod_layer(s, p, src, av, OSK_AVL_DAMAGE, (osk_av_flags(av) & OSK_AVF_INVERTED) ? a : -a);
}
int osk_avs_restore(OskAvStack *s, OskAvPool *p, int av, f32 amount) {
    const f32 a = fabsf(amount);
    return osk_avs_mod_layer(s, p, NULL, av, OSK_AVL_DAMAGE, (osk_av_flags(av) & OSK_AVF_INVERTED) ? -a : a);
}

/* ------------------------------------------------------------------ saving: u16 version, u16 entries, OskAvNode each */
#define AVS_VERSION 1u
u32 osk_avs_save(const OskAvStack *s, const OskAvPool *p, void *dst, u32 cap) {
    static const u8 kVital[4] = {OSK_AV_IDX_HEALTH, OSK_AV_IDX_MAGICKA, OSK_AV_IDX_STAMINA, OSK_AV_VOICE_POINTS};
    u8 *o = (u8 *)dst;
    u16 head[2] = {AVS_VERSION, 0};
    u32 at = sizeof head;
    if (cap < at) return 0;
    for (int pass = 0; pass < 2; pass++) /* the nodes (stored bases of the vitals too), then the vitals' modifiers */
        for (u32 i = pass ? 0 : s->head; pass ? i < 4 : i != OSK_AVPOOL_NONE; i = pass ? i + 1 : p->node[i].next) {
            OskAvNode e;
            if (!pass) e = p->node[i];
            else {
                if (s->vital[i][0] == 0.f && s->vital[i][1] == 0.f && s->vital[i][2] == 0.f) continue;
                memset(&e, 0, sizeof e);
                e.av = kVital[i];
                memcpy(e.mod, s->vital[i], sizeof e.mod);
            }
            e.next = 0;
            if (cap - at < sizeof e) return 0;
            memcpy(o + at, &e, sizeof e);
            at += (u32)sizeof e;
            head[1]++;
        }
    memcpy(o, head, sizeof head);
    return at;
}

u32 osk_avs_load(OskAvStack *s, OskAvPool *p, const void *src, u32 size) {
    const u8 *in = (const u8 *)src;
    u16 head[2];
    osk_avs_clear(s, p);
    if (size < sizeof head) return 0;
    memcpy(head, in, sizeof head);
    const u32 need = (u32)sizeof head + head[1] * (u32)sizeof(OskAvNode);
    if (head[0] != AVS_VERSION || size < need) return 0;
    for (u32 i = 0; i < head[1]; i++) {
        OskAvNode e;
        memcpy(&e, in + sizeof head + i * sizeof e, sizeof e);
        const int k = ok(e.av) ? vital_of(e.av) : -1;
        int bad = !ok(e.av) || !isfinite(e.base);
        for (int m = 0; m < OSK_AVL_COUNT; m++) bad |= !isfinite(e.mod[m]);
        OskAvNode *n = NULL;
        if (!bad && (e.has_base || k < 0) && !(n = node_make(s, p, e.av))) bad = 1;
        if (bad) { osk_avs_clear(s, p); return 0; }
        if (n && e.has_base) n->has_base = 1, n->base = e.base;
        if (k >= 0) { if (!e.has_base) memcpy(s->vital[k], e.mod, sizeof e.mod); }
        else memcpy(n->mod, e.mod, sizeof e.mod);
    }
    return need;
}
