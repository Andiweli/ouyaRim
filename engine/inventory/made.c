/* Things the player made (see inventory.h). */
#include "inventory/inventory.h"
#include "inventory/inv_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define ENCH_MAX 128
#define INGR_MAX 192
typedef struct Ingr { u32 form, known; } Ingr;
static struct {
    OskMadeItem m[OSK_MADE_MAX];
    u32 ench[ENCH_MAX];
    Ingr ingr[INGR_MAX];
    u32 n, nench, ningr;
} M;

const OskMadeItem *osk_item_made(u32 form) {
    return form >= OSK_FORM_MADE && form - OSK_FORM_MADE < M.n ? &M.m[form - OSK_FORM_MADE] : NULL;
}
u32 osk_item_base(u32 form) {
    const OskMadeItem *m = osk_item_made(form);
    return m ? m->base : form;
}
u32 osk_items_make(const OskMadeItem *m) {
    for (u32 i = 0; i < M.n; i++)
        if (!memcmp(&M.m[i], m, sizeof *m)) return OSK_FORM_MADE + i;
    if (M.n >= OSK_MADE_MAX) return 0;
    M.m[M.n] = *m;
    return OSK_FORM_MADE + M.n++;
}
void osk_made_reset(void) { M.n = M.nench = M.ningr = 0; }

int osk_ench_known(u32 ench) {
    for (u32 i = 0; i < M.nench; i++)
        if (M.ench[i] == ench) return 1;
    return 0;
}
void osk_ench_learn(u32 ench) {
    if (ench && !osk_ench_known(ench) && M.nench < ENCH_MAX) M.ench[M.nench++] = ench;
}
u32 osk_ench_list(u32 *out, u32 cap) {
    const u32 n = M.nench < cap ? M.nench : cap;
    memcpy(out, M.ench, n * sizeof *out);
    return n;
}
u32 osk_ingr_known(u32 form) {
    for (u32 i = 0; i < M.ningr; i++)
        if (M.ingr[i].form == form) return M.ingr[i].known;
    return 0;
}
void osk_ingr_learn(u32 form, u32 effects) {
    u32 i = 0;
    while (i < M.ningr && M.ingr[i].form != form) i++;
    if (i == INGR_MAX || !effects) return;
    if (i == M.ningr) M.ingr[M.ningr++] = (Ingr){form, 0};
    M.ingr[i].known |= effects;
}

static const char *quality_name(u32 q) {
    static const char *const k[] = {"", "Fine", "Superior", "Exquisite", "Flawless", "Epic", "Legendary"};
    return k[q < 6 ? q : 6];
}
void inv_made_info(const OskMadeItem *m, OskItemInfo *o) {
    const f32 q = m->quality, up = q > 0.f ? 1.8f * q - 0.8f : 0.f;
    char name[sizeof o->name];
    if (m->kind) o->kind = m->kind;
    if (m->name[0]) memcpy(o->name, m->name, sizeof o->name);
    if (m->quality) {
        memcpy(name, o->name, sizeof name);
        snprintf(o->name, sizeof o->name, "%.*s (%s)", (int)sizeof o->name - 13, name, quality_name(m->quality));
    }
    if (o->kind == OSK_ITEM_WEAPON || o->kind == OSK_ITEM_AMMO) o->damage += up;
    if (o->kind == OSK_ITEM_ARMOR) o->armor_rating += o->biped & (1u << 2) ? 2.f * up : up;
    if (m->value) o->value = m->value;
    if (m->n) {
        o->effect_count = m->n;
        memcpy(o->effects, m->fx, sizeof o->effects);
    }
}

void osk_item_preview(const OskMadeItem *m, OskItemInfo *out) {
    osk_items_get(m->base, out);
    inv_made_info(m, out);
}

/* fSkillUse... the original's improvement table: Fine from 14, Legendary from 100 (57 with the metal's perk). */
u32 osk_item_quality(f32 skill, int perk) {
    const f32 eff = perk ? (skill - 13.29f) * 2.f + 13.29f : skill;
    const f32 q = floorf((eff + 38.f) * 3.f / 103.f);
    return q < 1.f ? 0u : q > 200.f ? 200u : (u32)q;
}

#define MADE_VERSION 1u
u32 osk_made_save(void *dst, u32 cap) {
    const u32 head[4] = {MADE_VERSION, M.n, M.nench, M.ningr};
    const u32 a = M.n * (u32)sizeof *M.m, b = M.nench * (u32)sizeof *M.ench, c = M.ningr * (u32)sizeof *M.ingr, size = sizeof head + a + b + c;
    u8 *p = dst;
    if (cap < size) return 0;
    memcpy(p, head, sizeof head);
    memcpy(p + sizeof head, M.m, a);
    memcpy(p + sizeof head + a, M.ench, b);
    memcpy(p + sizeof head + a + b, M.ingr, c);
    return size;
}
OskResult osk_made_load(const void *src, u32 size) {
    const u8 *p = src;
    u32 head[4];
    osk_made_reset();
    if (size < sizeof head) return OSK_ERR_FORMAT;
    memcpy(head, p, sizeof head);
    if (head[0] != MADE_VERSION || head[1] > OSK_MADE_MAX || head[2] > ENCH_MAX || head[3] > INGR_MAX) return OSK_ERR_FORMAT;
    const u32 a = head[1] * (u32)sizeof *M.m, b = head[2] * (u32)sizeof *M.ench, c = head[3] * (u32)sizeof *M.ingr;
    if (size < sizeof head + a + b + c) return OSK_ERR_FORMAT;
    memcpy(M.m, p + sizeof head, a);
    for (u32 i = 0; i < head[1]; i++) {
        OskMadeItem *m = &M.m[i];
        m->name[sizeof m->name - 1] = 0;
        if (m->n > OSK_ITEM_EFFECTS || m->kind >= OSK_ITEM_KIND_COUNT || m->base >= OSK_FORM_MADE) return OSK_ERR_FORMAT;
    }
    memcpy(M.ench, p + sizeof head + a, b);
    memcpy(M.ingr, p + sizeof head + a + b, c);
    M.n = head[1];
    M.nench = head[2];
    M.ningr = head[3];
    return OSK_OK;
}
