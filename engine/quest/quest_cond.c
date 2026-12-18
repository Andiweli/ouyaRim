/* Condition (CTDA) evaluator and condition-based alias fill. Owner: Q2.
 * Data: 'CNDP' condition pool + 'QCND' quest blocks (osk/records_dialogue.h). Semantics follow Skyrim:
 *   - conditions are evaluated in order; a condition with the OR flag is OR-ed with the next one, the groups
 *     formed that way are AND-ed ("OR binds tighter than AND");
 *   - run on subject / target / reference / linked ref / quest alias / event data; SWAP exchanges subject and target;
 *   - USE_GLOBAL compares against a global's current value; USE_ALIASES turns reference parameters into alias ids.
 * Functions the evaluator does not know follow cfg.cond_unknown_pass (default: the condition passes). */
#include <stdlib.h>
#include "quest/quest_internal.h"

#include "core/log.h"
#include "core/profile.h"

#include <osk/actor_values.h>

#include <math.h>
#include <stddef.h>
#include <string.h>

static int cmp_pair(const void *a, const void *b) { /* (ref type, ref) */
    const u32 *x = (const u32 *)a, *y = (const u32 *)b;
    if (x[0] != y[0]) return x[0] < y[0] ? -1 : 1;
    return x[1] < y[1] ? -1 : x[1] > y[1];
}
/* HasRefType index: (ref type, ref) pairs of every location's LCSR list, sorted. Built while the game loads
 * (osk_quest_sys_create): the sort of ~all location refs took one frame when the first HasRefType search ran. */
void osk_q2_lcrt_build(OskQuestSys *qs) {
    if (qs->lcrt_built || !qs->nlcrt || !qs->t.lctn) return;
    const OskRecTableHeader *h = (const OskRecTableHeader *)qs->t.lctn;
    const OskRecLctn *rows = (const OskRecLctn *)((const u8 *)qs->t.lctn + h->rows_offset);
    u32 n = 0;
    for (u32 i = 0; i < h->count; i++) {
        const u32 *e = osk_rec_list(qs->t.lctn, rows[i].refs, 2);
        for (u32 k = 0; k < rows[i].refs.count && n < qs->nlcrt; k++, n++) {
            qs->lcrt[2 * n] = e[2 * k];
            qs->lcrt[2 * n + 1] = e[2 * k + 1];
        }
    }
    qsort(qs->lcrt, n, 8, cmp_pair);
    qs->nlcrt = n;
    qs->lcrt_built = 1;
}
/* First pair index with type >= `type` (and ref >= `ref`). */
static u32 lcrt_lower(const OskQuestSys *qs, u32 type, u32 ref) {
    u32 lo = 0, hi = qs->nlcrt;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        const u32 *m = &qs->lcrt[2 * mid];
        if (m[0] < type || (m[0] == type && m[1] < ref)) lo = mid + 1; else hi = mid;
    }
    return lo;
}
static const OskRecTableHeader *hdr(const void *t) { return (const OskRecTableHeader *)t; }
static int tab_ok(const void *t, u32 fourcc, u32 row) {
    return t && hdr(t)->magic == OSK_RECORDS_MAGIC && hdr(t)->rec_type == fourcc && hdr(t)->row_size == row;
}

void osk_q2_init(OskQuestSys *qs) {
    OskQuestTables *t = &qs->t;
    if (t->cndp && !tab_ok(t->cndp, OSK_FOURCC('C', 'N', 'D', 'P'), sizeof(OskRecCond))) t->cndp = NULL;
    if (t->qcnd && !tab_ok(t->qcnd, OSK_FOURCC('Q', 'C', 'N', 'D'), sizeof(OskRecQcnd))) t->qcnd = NULL;
    if (t->dial && !tab_ok(t->dial, OSK_FOURCC('D', 'I', 'A', 'L'), sizeof(OskRecDial))) t->dial = NULL;
    if (t->info && !tab_ok(t->info, OSK_FOURCC('I', 'N', 'F', 'O'), sizeof(OskRecInfo))) t->info = NULL;
    if (t->scen && !tab_ok(t->scen, OSK_FOURCC('S', 'C', 'E', 'N'), sizeof(OskRecScen))) t->scen = NULL;
    if (t->smnd && !tab_ok(t->smnd, OSK_FOURCC('S', 'M', 'N', 'D'), sizeof(OskRecSmnd))) t->smnd = NULL;
    if (t->vtyp && !tab_ok(t->vtyp, OSK_FOURCC('V', 'T', 'Y', 'P'), sizeof(OskRecVtyp))) t->vtyp = NULL;
    if (t->strd && !tab_ok(t->strd, OSK_FOURCC('S', 'T', 'R', 'D'), 1)) t->strd = NULL;
    if (t->flst && !tab_ok(t->flst, OSK_FOURCC('F', 'L', 'S', 'T'), sizeof(OskRecFlst))) t->flst = NULL;
    if (t->cndp) {
        qs->ncond = hdr(t->cndp)->count;
        qs->conds = (const OskRecCond *)((const u8 *)t->cndp + hdr(t->cndp)->rows_offset);
    }
    qs->rng = 0x2545F491u;
    if (!qs->cfg.player_race) qs->cfg.player_race = 0x00013746u; /* NordRace */
}

const OskRecCond *osk_quest_cond_at(const OskQuestSys *qs, u32 i) { return i < qs->ncond ? &qs->conds[i] : NULL; }
void osk_quest_set_player_race(OskQuestSys *qs, u32 race, int female) {
    if (!qs) return;
    qs->cfg.player_race = race ? race : 0x00013746u;
    qs->cfg.player_female = female ? 1 : 0;
}
void osk_quest_sys_set_player_location(OskQuestSys *qs, u32 loc) { qs->player_location = loc; }
u32 osk_quest_player_location(const OskQuestSys *qs) { return qs->player_location; }
void osk_quest_q2_stats(const OskQuestSys *qs, OskQuestQ2Stats *out) { *out = qs->q2; }

const OskRecQcnd *osk_q2_qcnd(const OskQuestSys *qs, u32 quest) {
    return qs->t.qcnd ? (const OskRecQcnd *)osk_rec_find(qs->t.qcnd, quest) : NULL;
}

/* NPC_ row of a reference's base. Levelled actors (base = LVLN, not in the NPC_ table) fall back to the NPC_ the
 * game resolved for them (world fns actor_traits_npc, Q3) so name / keyword / essential checks see a real NPC_. */
static const OskRecNpc *npc_of(const OskQuestSys *qs, u32 ref) {
    u32 base = osk_q_ref_base(qs, ref);
    const OskRecNpc *n = base && qs->t.npc ? (const OskRecNpc *)osk_rec_find(qs->t.npc, base) : NULL;
    return n ? n : osk_q_traits_npc(qs, ref);
}

/* Q3: traits (race, sex, voice type) come from the traits NPC_: osk_actors_traits_npc through the world fns
 * (levelled actors such as guards, LVLN traits templates), else the base NPC_ with its TPLT "use traits" chain. */
u32 osk_quest_voice_type(const OskQuestSys *qs, u32 ref) {
    if (ref == OSK_PLAYER_REF && qs->t.race && hdr(qs->t.race)->row_size >= offsetof(OskRecRace, voice) + sizeof(u32) * 2) {
        /* issue #4: the player speaks (shouts) with the default voice of their race and sex, as in the original */
        const OskRecRace *r = (const OskRecRace *)osk_rec_find(qs->t.race, qs->cfg.player_race);
        if (r && r->voice[qs->cfg.player_female ? 1 : 0]) return r->voice[qs->cfg.player_female ? 1 : 0];
    }
    const OskRecNpc *n = osk_q_traits_npc(qs, ref);
    if (n) return n->voice;
    const OskRecActv *a = osk_q_actv(qs, ref); /* T-QUEST8: a talking activator's own voice */
    return a ? a->voice : 0;
}
const char *osk_q_aist(const OskQuestSys *qs, u32 off) {
    return off && qs->t.aist && off < hdr(qs->t.aist)->count ? (const char *)qs->t.aist + hdr(qs->t.aist)->rows_offset + off : "";
}

const char *osk_quest_ref_name(const OskQuestSys *qs, u32 ref) {
    const OskRecNpc *n = npc_of(qs, ref);
    for (int d = 0; n && d < 8; d++) {
        if (n->name) return osk_q_str(qs, n->name);
        if (!n->template_form || !qs->t.npc) break;
        n = (const OskRecNpc *)osk_rec_find(qs->t.npc, n->template_form);
    }
    const OskRecActv *a = n ? NULL : osk_q_actv(qs, ref); /* T-QUEST8 */
    if (a && a->name) return osk_q_aist(qs, a->name);
    return "";
}

static int is_lctn(const OskQuestSys *qs, u32 f);
/* Where a reference is; a location (a location alias's) is where it is itself. */
static u32 ref_location(const OskQuestSys *qs, u32 ref) {
    const u32 l = osk_q_ref_location(qs, ref);
    return l ? l : is_lctn(qs, ref) ? ref : 0;
}
static u32 editor_location(const OskQuestSys *qs, u32 ref) {
    const OskRecRefLoc *l = ref == OSK_PLAYER_REF ? NULL : osk_q_refl(qs, ref);
    return l ? l->location : ref == OSK_PLAYER_REF ? qs->player_location : 0;
}
static int loc_is_or_child(const OskQuestSys *qs, u32 loc, u32 anc) {
    for (int d = 0; loc && d < 16; d++) {
        if (loc == anc) return 1;
        const OskRecLctn *l = qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, loc) : NULL;
        if (!l) break;
        loc = l->parent;
    }
    return 0;
}
int osk_quest_location_in(const OskQuestSys *qs, u32 location, u32 of) { return loc_is_or_child(qs, location, of); }
/* T-QUEST3: a location subject, and a location taken up to its first ancestor (itself included) with keyword kw */
static int is_lctn(const OskQuestSys *qs, u32 f) { return f && osk_q_fdir(qs, f) == OSK_FOURCC('L', 'C', 'T', 'N'); }
static u32 loc_up_kw(const OskQuestSys *qs, u32 loc, u32 kw) {
    if (!kw) return loc;
    for (int d = 0; loc && d < 16; d++) {
        const OskRecLctn *l = qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, loc) : NULL;
        if (!l) return 0;
        const u32 *k = osk_rec_list(qs->t.lctn, l->keywords, 1);
        for (u32 i = 0; i < l->keywords.count; i++) if (k[i] == kw) return loc;
        loc = l->parent;
    }
    return 0;
}

/* ---- T-QUEST3: form lists ---- */
const u32 *osk_q_flst_entries(const OskQuestSys *qs, u32 list, u32 *count) {
    const OskRecFlst *fl = qs->t.flst && list ? (const OskRecFlst *)osk_rec_find(qs->t.flst, list) : NULL;
    *count = fl ? fl->forms.count : 0;
    return fl ? (const u32 *)osk_rec_list(qs->t.flst, fl->forms, 1) : NULL;
}
static int in_list_d(OskQuestSys *qs, u32 list, u32 form, u32 base, int depth) {
    u32 n = 0;
    const u32 *e = osk_q_flst_entries(qs, list, &n);
    for (u32 i = 0; i < n; i++) {
        if (e[i] == form || (base && e[i] == base)) return 1;
        if (depth < 4 && osk_rec_find(qs->t.flst, e[i]) && in_list_d(qs, e[i], form, base, depth + 1)) return 1;
    }
    const u32 *cnt = osk_q_kv(qs, KV_FLSTIDX, list, 0, 0); /* FormList.AddForm */
    if (cnt && *cnt) {
        const u32 *h = osk_q_kv(qs, KV_FLSTHAS, list, form, 0);
        if (h && *h) return 1;
        if (base && (h = osk_q_kv(qs, KV_FLSTHAS, list, base, 0)) != NULL && *h) return 1;
    }
    return 0;
}
int osk_q_form_in_list(OskQuestSys *qs, u32 list, u32 form) {
    if (!list || !form) return 0;
    u32 base = osk_q_ref_base(qs, form);
    return in_list_d(qs, list, form, base != form ? base : 0, 0);
}
static int is_flst(const OskQuestSys *qs, u32 form) { return qs->t.flst && form && osk_rec_find(qs->t.flst, form) != NULL; }

int osk_q_race_has_keyword(const OskQuestSys *qs, u32 race, u32 kw) {
    const OskRecList *l = qs->t.rakw && race ? (const OskRecList *)osk_rec_find(qs->t.rakw, race) : NULL;
    const u32 *k = l ? osk_rec_list(qs->t.rakw, *l, 1) : NULL;
    for (u32 i = 0; k && i < l->count; i++) if (k[i] == kw) return 1;
    return 0;
}
int osk_q_npc_has_keyword(const OskQuestSys *qs, const OskRecNpc *n, u32 kw) {
    /* T-QUEST8: the race's keywords (ActorTypeNPC / Animal / Undead ...) count as the actor's */
    for (int d = 0; n && d < 8; d++) {
        if (!(n->template_form && (n->template_flags & OSK_TPL_TRAITS)) && osk_q_race_has_keyword(qs, n->race, kw)) return 1;
        const u32 *k = osk_rec_list(qs->t.npc, n->keywords, 1);
        for (u32 i = 0; i < n->keywords.count; i++) if (k[i] == kw) return 1;
        if (!n->template_form) break;
        n = (const OskRecNpc *)osk_rec_find(qs->t.npc, n->template_form);
    }
    return 0;
}
static int ref_dead(OskQuestSys *qs, u32 ref) { return osk_q_ref_dead(qs, ref); }
static u32 event_member(const OskStoryEvent *ev, u32 code) {
    if (!ev) return 0;
    /* event data member ids are two ASCII characters ("R1", "L2", "K1", "V1") in the low bytes */
    char a = (char)(code & 0xFF), b = (char)((code >> 8) & 0xFF);
    if (a == 'R') return b == '2' ? ev->ref2 : ev->ref1;
    if (a == 'L') return b == '2' ? ev->loc2 : ev->loc1;
    if (a == 'K') return ev->keyword;
    if (a == 'V') return (u32)(b == '2' ? ev->value2 : ev->value1);
    return 0;
}
/* T-QUEST8: the location a story event gives a quest's location alias, whose fill may still be to come */
static u32 event_location_alias(const OskQuestSys *qs, u32 quest, u32 alias_id, const OskStoryEvent *ev) {
    const OskRecQcnd *qc = osk_q2_qcnd(qs, quest);
    const OskRecQuestAliasCond *ac = qc ? (const OskRecQuestAliasCond *)osk_rec_list(qs->t.qcnd, qc->aliases, 8) : NULL;
    for (u32 i = 0; ac && i < qc->aliases.count; i++)
        if (ac[i].alias_id == alias_id && ac[i].kind == OSK_QALIAS_LOC)
            return ac[i].event_data && !(ac[i].event_data & 0x80000000u) ? event_member(ev, ac[i].event_data & 0xFFFF) : 0;
    return 0;
}
static u32 alias_of(const OskQuestSys *qs, u32 quest, u32 alias_id) { return osk_quest_alias_ref(qs, quest, alias_id); }

static f32 dist3(const f32 a[3], const f32 b[3]) {
    f32 dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static int location_has_keyword(const OskQuestSys *qs, u32 loc, u32 kw) {
    const OskRecLctn *l = loc && qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, loc) : NULL;
    const u32 *k = l ? osk_rec_list(qs->t.lctn, l->keywords, 1) : NULL;
    for (u32 i = 0; k && i < l->keywords.count; i++) if (k[i] == kw) return 1;
    return 0;
}
/* Package data (run on package data / "use package data" parameters): data input `index` (UNAM) of the package the
 * subject runs now; a reference input names its ref, alias (owning quest) or the subject itself. */
static const OskRecPkaiInput *pkg_input(const OskQuestSys *qs, u32 actor, u32 index, u32 *quest) {
    const u32 pkg = actor ? osk_quest_ai_current_package(qs, actor) : 0;
    const OskRecPkai *p = pkg && qs->t.pkai ? (const OskRecPkai *)osk_rec_find(qs->t.pkai, pkg) : NULL;
    if (!p) return NULL;
    const OskRecPkaiInput *in = (const OskRecPkaiInput *)osk_rec_list(qs->t.pkai, p->inputs, 4);
    if (quest) *quest = p->quest;
    for (u32 i = 0; in && i < p->inputs.count; i++) if (in[i].index == index) return &in[i];
    return NULL;
}
static u32 pkg_ref(const OskQuestSys *qs, u32 actor, u32 index) {
    u32 quest = 0;
    const OskRecPkaiInput *in = pkg_input(qs, actor, index, &quest);
    if (!in) return 0;
    switch (in->kind) {
    case OSK_AIIN_SINGLE_REF: case OSK_AIIN_TARGET_SELECTOR:
        if (in->sub == OSK_AITGT_SELF) return actor;
        if (in->sub == OSK_AITGT_ALIAS) return quest ? osk_quest_alias_ref(qs, quest, in->a) : 0;
        if (in->sub == OSK_AITGT_LINKED_REF) {
            const OskRecRefLoc *l = osk_q_refl(qs, actor);
            const u32 *e = l ? osk_rec_list(qs->t.refl, l->linked, 2) : NULL;
            for (u32 i = 0; e && i < l->linked.count; i++) if (e[2 * i] == in->a) return e[2 * i + 1];
            return 0;
        }
        return in->a;
    case OSK_AIIN_LOCATION: return in->a;
    default: return in->a;
    }
}
static int is_child(const OskQuestSys *qs, u32 ref) {
    switch (osk_quest_voice_type(qs, ref)) { case 0x13ae8u: case 0x13ae9u: return 1; default: return 0; } /* MaleChild, FemaleChild */
}
/* What the rest of the game's conditions come to. First those the game itself answers; then what the quest system can
 * tell; then those about systems there are none of here (crime and arrest, riding, followers' favours): as in a game in
 * which nobody has done the thing. */
static int more_value(OskQuestSys *qs, const OskRecCond *c, u32 subj, const OskCondCtx *ctx, f32 *v) {
    const u32 quest = ctx ? ctx->quest : 0, p1 = c->param1, p2 = c->param2;
    const int use_alias = (c->flags & OSK_COND_F_USE_ALIASES) != 0;
    if (qs->wf.condition && qs->wf.condition(qs->wf.user, c->func, subj, p1, p2, v)) return 1;
    switch (c->func) {
    case OSK_CF_IS_LINKED_TO: {
        const OskRecRefLoc *l = osk_q_refl(qs, subj);
        const u32 to = use_alias ? alias_of(qs, quest, p1) : p1, *e = l ? osk_rec_list(qs->t.refl, l->linked, 2) : NULL;
        *v = 0.f;
        for (u32 i = 0; e && to && i < l->linked.count; i++) if (e[2 * i] == p2 && e[2 * i + 1] == to) *v = 1.f;
        return 1;
    }
    case OSK_CF_GET_KEYWORD_DATA_FOR_CURRENT_LOCATION: {
        const u32 *k = osk_q_kv(qs, KV_LOCKW, ref_location(qs, subj), p1, 0);
        *v = k ? *(const f32 *)k : 0.f;
        return 1;
    }
    case OSK_CF_LOC_ALIAS_HAS_KEYWORD: *v = (f32)location_has_keyword(qs, alias_of(qs, quest, p1), p2); return 1;
    case OSK_CF_GET_IN_CURRENT_LOC_FORM_LIST: {
        u32 n = 0;
        const u32 *e = osk_q_flst_entries(qs, p1, &n), loc = ref_location(qs, subj);
        *v = 0.f;
        for (u32 i = 0; e && i < n; i++) if (loc_is_or_child(qs, loc, e[i])) *v = 1.f;
        return 1;
    }
    case OSK_CF_IS_GUARD: *v = (f32)(subj && osk_q_faction_rank(qs, subj, 0x86EEEu) >= 0); return 1; /* IsGuardFaction */
    case OSK_CF_GET_IN_SHARED_CRIME_FACTION: {
        const u32 o = use_alias ? alias_of(qs, quest, p1) : p1, f = subj ? osk_q_crime_faction(qs, subj) : 0;
        *v = (f32)(f && o && osk_q_crime_faction(qs, o) == f);
        return 1;
    }
    case OSK_CF_GET_CRIME_GOLD: case OSK_CF_GET_CRIME_GOLD_VIOLENT: case OSK_CF_GET_CRIME_GOLD_NONVIOLENT:
    case OSK_CF_CAN_PAY_CRIME_GOLD: {
        const u32 f = p1 ? p1 : subj ? osk_q_crime_faction(qs, subj) : 0;
        const s32 quiet = osk_q_bounty(qs, f, 0), violent = osk_q_bounty(qs, f, 1);
        *v = c->func == OSK_CF_GET_CRIME_GOLD ? (f32)(quiet + violent) : c->func == OSK_CF_GET_CRIME_GOLD_VIOLENT ? (f32)violent
           : c->func == OSK_CF_GET_CRIME_GOLD_NONVIOLENT ? (f32)quiet
           : (f32)(osk_q_item_count(qs, OSK_PLAYER_REF, 0xF) >= quiet + violent);
        return 1;
    }
    case OSK_CF_IS_UNIQUE: { const OskRecNpc *n = npc_of(qs, subj); *v = (f32)(n && (n->acbs_flags & 0x20)); return 1; }
    case OSK_CF_IS_PROTECTED: *v = (f32)(subj && (osk_quest_actor_protection(qs, subj) & OSK_QACT_PROTECTED)); return 1;
    case OSK_CF_GET_IS_GHOST: *v = (f32)(subj && (osk_quest_actor_protection(qs, subj) & OSK_QACT_GHOST)); return 1;
    case OSK_CF_IS_ACTOR: *v = (f32)(subj == OSK_PLAYER_REF || npc_of(qs, subj) != NULL); return 1;
    case OSK_CF_GET_COMBAT_TARGET_HAS_KEYWORD: {
        const u32 *k = subj ? osk_q_kv(qs, KV_COMBAT, subj, 0, 0) : NULL;
        const OskRecNpc *n = k && *k ? npc_of(qs, *k) : NULL;
        *v = (f32)(n && osk_q_npc_has_keyword(qs, n, p1));
        return 1;
    }
    case OSK_CF_IS_COMBAT_TARGET: {
        const u32 *k = subj ? osk_q_kv(qs, KV_COMBAT, subj, 0, 0) : NULL;
        *v = (f32)(k && *k && *k == (use_alias ? alias_of(qs, quest, p1) : p1));
        return 1;
    }
    case OSK_CF_GET_FACTION_RELATION: { /* 0 neutral, 1 enemy, 2 ally, 3 friend */
        const u32 o = use_alias ? alias_of(qs, quest, p1) : p1;
        *v = subj ? (f32)osk_q_actor_relation(qs, subj, o ? o : OSK_PLAYER_REF) : 0.f;
        return 1;
    }
    case OSK_CF_GET_ALLOW_WORLD_INTERACTIONS: case OSK_CF_IS_ALLOWED_TO_FLY: case OSK_CF_IS_SMALL_BUMP: *v = 1.f; return 1;
    case OSK_CF_GET_EQUIPPED_SHOUT: { /* issue #4: the shout it has in its voice slot (VoicePowers lines pick by it) */
        const u32 eq = ctx && ctx->shout && (subj == ctx->subject) ? ctx->shout : osk_quest_equipped_shout(qs, subj);
        *v = (f32)(p1 && eq == p1);
        return 1;
    }
    case OSK_CF_GET_OPEN_STATE: *v = subj && osk_quest_door_open(qs, subj) ? 1.f : 3.f; return 1; /* 1 open, 3 closed */
    case OSK_CF_IS_MOVING: {
        int mv = 0;
        osk_q_ai_cond_state(qs, subj, &mv, NULL, NULL);
        *v = (f32)mv;
        return 1;
    }
    case OSK_CF_GET_SITTING: {
        int sit = 0;
        osk_q_ai_cond_state(qs, subj, NULL, &sit, NULL);
        *v = (f32)sit;
        return 1;
    }
    case OSK_CF_GET_IS_FLYING: {
        int fly = 0;
        osk_q_ai_cond_state(qs, subj, NULL, NULL, &fly);
        *v = (f32)(fly != 0 && fly != 5);
        return 1;
    }
    case OSK_CF_GET_FLYING_STATE: {
        int fly = 0;
        osk_q_ai_cond_state(qs, subj, NULL, NULL, &fly);
        *v = (f32)fly;
        return 1;
    }
    case OSK_CF_IS_TALKING:
        *v = (f32)(subj && qs->talking == subj);
        return 1;
    case OSK_CF_IS_BRIBED_BY_PLAYER: { const u32 *k = subj ? osk_q_kv(qs, KV_SPEECH, subj, 1, 0) : NULL; *v = (f32)(k && *k == 1); return 1; }
    case OSK_CF_IS_KILLER: { const u32 o = use_alias ? alias_of(qs, quest, p1) : p1; *v = (f32)(subj && o && osk_quest_ref_killer(o) == subj); return 1; }
    case OSK_CF_GET_DESTRUCTION_STAGE: *v = subj ? (f32)osk_q_destruction_stage(qs, subj) : 0.f; return 1;
    case OSK_CF_GET_DESTROYED: *v = (f32)(subj && osk_q_destruction_stage(qs, subj) > 0 && ref_dead(qs, subj)); return 1;
    case OSK_CF_IS_BLEEDING_OUT: *v = (f32)(subj && osk_quest_actor_bleeding(qs, subj)); return 1;
    case OSK_CF_GET_TALKED_TO_PC_PARAM: { const u32 o = use_alias ? alias_of(qs, quest, p1) : p1; *v = (f32)(o && osk_q_kv(qs, KV_TALKED, o, 0, 0) != NULL); return 1; }
    case OSK_CF_GET_DISEASE: case OSK_CF_GET_ALARMED: case OSK_CF_GET_SHOULD_ATTACK: case OSK_CF_GET_QUEST_VARIABLE:
    case OSK_CF_GET_TRESPASS_WARNING_LEVEL: case OSK_CF_IS_TRESPASSING: case OSK_CF_IS_SPELL_TARGET:
    case OSK_CF_GET_FRIEND_HIT: case OSK_CF_IS_ACTOR_A_VICTIM: case OSK_CF_IS_RIDING_MOUNT: case OSK_CF_IS_PLAYERS_LAST_RIDDEN_MOUNT:
    case OSK_CF_IS_PLAYER_MOVING_INTO_NEW_SPACE:
    case OSK_CF_GET_GROUP_MEMBER_COUNT: case OSK_CF_GET_DAYS_IN_JAIL: case OSK_CF_SPELL_HAS_KEYWORD:
    case OSK_CF_IS_CASTING: case OSK_CF_IS_IN_FAVOR_STATE: case OSK_CF_IS_IN_FRIEND_STATE_WITH_PLAYER:
    case OSK_CF_GET_ARRESTED_STATE: case OSK_CF_GET_ARRESTING_ACTOR: case OSK_CF_IS_COMMANDED_ACTOR: case OSK_CF_IS_SNEAKING:
    case OSK_CF_IS_WEAPON_OUT: case OSK_CF_IS_WEAPON_MAGIC_OUT: case OSK_CF_GET_SLEEPING:
        *v = 0.f;
        return 1;
    default: return 0;
    }
}

/* Returns 1 and sets *v when the function is known. */
static int func_value(OskQuestSys *qs, const OskRecCond *c, u32 subj, const OskCondCtx *ctx, f32 *v) {
    u32 quest = ctx ? ctx->quest : 0;
    u32 p1 = c->param1, p2 = c->param2;
    int use_alias = (c->flags & OSK_COND_F_USE_ALIASES) != 0;
    const int use_pack = (c->flags & OSK_COND_F_USE_PACKDATA) != 0;
    /* reference parameter: an alias id of the owning quest, a package data index of the subject's package, or a form */
#define RP(p) (use_alias ? alias_of(qs, quest, (p)) : use_pack ? pkg_ref(qs, ctx ? ctx->subject : subj, (p)) : (p))
    switch (c->func) {
    case OSK_CF_GET_IS_ID: *v = (f32)(subj && (osk_q_ref_base(qs, subj) == p1 || subj == p1)); return 1;
    case OSK_CF_GET_IS_REFERENCE: *v = (f32)(subj && subj == RP(p1)); return 1;
    case OSK_CF_GET_IS_ALIAS_REF: *v = (f32)(subj && subj == alias_of(qs, quest, p1)); return 1;
    case OSK_CF_EXISTS: *v = (f32)(RP(p1) != 0); return 1;
    case OSK_CF_GET_STAGE: *v = (f32)osk_quest_get_stage(qs, p1); return 1;
    case OSK_CF_GET_STAGE_DONE: *v = (f32)osk_quest_stage_done(qs, p1, p2); return 1;
    case OSK_CF_GET_QUEST_RUNNING: *v = (f32)osk_quest_is_running(qs, p1); return 1;
    case OSK_CF_GET_QUEST_COMPLETED: *v = (f32)osk_quest_is_completed(qs, p1); return 1;
    case OSK_CF_GET_GLOBAL_VALUE: *v = osk_quest_global(qs, p1); return 1;
    case OSK_CF_GET_IN_FACTION: *v = (f32)(subj && osk_q_faction_rank(qs, subj, p1) >= 0); return 1;
    case OSK_CF_GET_FACTION_RANK: {
        int r = subj ? osk_q_faction_rank(qs, subj, p1) : -2;
        *v = (f32)(r < -1 ? -1 : r);
        return 1;
    }
    case OSK_CF_GET_PC_IN_FACTION: *v = (f32)(osk_q_faction_rank(qs, OSK_PLAYER_REF, p1) >= 0); return 1;
    case OSK_CF_GET_IS_VOICE_TYPE: {
        if (p1 != qs->vt_memo_form) {
            qs->vt_memo_form = p1;
            qs->vt_memo_list = osk_q_fdir(qs, p1) != OSK_FOURCC('V', 'T', 'Y', 'P') && qs->t.vtyp && !osk_rec_find(qs->t.vtyp, p1);
        }
        if (qs->vt_memo_list && is_flst(qs, p1)) { /* T-QUEST3: FLST of voice types */
            u32 vt = subj ? osk_quest_voice_type(qs, subj) : 0;
            *v = (f32)(vt && osk_q_form_in_list(qs, p1, vt));
            return 1;
        }
        if (qs->vt_memo_list) { /* FLST of voice types: unknown, except that a non-actor reference has no voice type */
            const OskRecRefLoc *l = subj && subj != OSK_PLAYER_REF ? osk_q_refl(qs, subj) : NULL;
            if (subj && (!l || (l->flags & OSK_REFL_ACTOR))) return 0;
            *v = 0;
            return 1;
        }
        *v = (f32)(subj && osk_quest_voice_type(qs, subj) == p1);
        return 1;
    }
    case OSK_CF_GET_IS_RACE: {
        u32 race = subj == OSK_PLAYER_REF ? qs->cfg.player_race : 0u;
        if (!race) {
            const OskRecNpc *n = osk_q_traits_npc(qs, subj);
            race = n ? n->race : 0u;
        }
        *v = (f32)(race == p1);
        return 1;
    }
    case OSK_CF_GET_IS_CLASS: { const OskRecNpc *n = npc_of(qs, subj); *v = (f32)(n && n->klass == p1); return 1; }
    case OSK_CF_GET_IS_SEX: {
        const OskRecNpc *n = osk_q_traits_npc(qs, subj);
        int female = subj == OSK_PLAYER_REF ? qs->cfg.player_female : (n ? (int)(n->acbs_flags & 1) : 0);
        *v = (f32)(female == (int)p1);
        return 1;
    }
    case OSK_CF_GET_PC_IS_SEX: *v = (f32)(qs->cfg.player_female == (int)p1); return 1;
    case OSK_CF_GET_PC_IS_RACE: *v = (f32)(qs->cfg.player_race == p1); return 1;
    case OSK_CF_GET_PC_IS_CLASS: *v = 0; return 1;
    case OSK_CF_IS_ESSENTIAL: {
        const OskRecNpc *n = npc_of(qs, subj);
        const u32 *k = osk_q_kv(qs, KV_BASEFLAG, osk_q_ref_base(qs, subj), 0, 0); /* T-QUEST7: ActorBase.SetEssential */
        *v = (f32)(k && (*k & OSK_QACT_ESSENTIAL * OSK_Q_BF_SET) ? (*k & OSK_QACT_ESSENTIAL) != 0 : n && (n->acbs_flags & 2));
        return 1;
    }
    case OSK_CF_GET_DEAD: *v = (f32)(subj && ref_dead(qs, subj)); return 1;
    case OSK_CF_GET_DISABLED: *v = (f32)(subj && osk_quest_ref_disabled(qs, subj)); return 1;
    case OSK_CF_GET_DEAD_COUNT: { u32 *k = osk_q_kv(qs, KV_ITEM, 0xDEADu, p1, 0); *v = k ? (f32)*k : 0.f; return 1; }
    case OSK_CF_GET_IN_CELL: { u32 cell = 0; osk_q_ref_loc(qs, subj, NULL, NULL, NULL, &cell); *v = (f32)(cell && cell == p1); return 1; }
    case OSK_CF_GET_IN_WORLDSPACE: { u32 w = 0; osk_q_ref_loc(qs, subj, NULL, NULL, &w, NULL); *v = (f32)(w && w == p1); return 1; }
    case OSK_CF_IS_IN_INTERIOR: { u32 cell = 0; osk_q_ref_loc(qs, subj, NULL, NULL, NULL, &cell); *v = (f32)(cell != 0); return 1; }
    case OSK_CF_GET_IN_CURRENT_LOC: *v = (f32)loc_is_or_child(qs, ref_location(qs, subj), p1); return 1;
    case OSK_CF_GET_IN_CURRENT_LOC_ALIAS: {
        u32 l = alias_of(qs, quest, p1);
        *v = (f32)(l && loc_is_or_child(qs, ref_location(qs, subj), l));
        return 1;
    }
    case OSK_CF_GET_IS_EDITOR_LOCATION: *v = (f32)(editor_location(qs, subj) == p1 && p1); return 1;
    case OSK_CF_GET_IS_EDITOR_LOC_ALIAS: { u32 l = alias_of(qs, quest, p1); *v = (f32)(l && editor_location(qs, subj) == l); return 1; }
    case OSK_CF_LOC_ALIAS_IS_LOCATION: *v = (f32)(alias_of(qs, quest, p1) == p2 && p2); return 1;
    case OSK_CF_HAS_SAME_EDITOR_LOC_AS_REF_ALIAS: case OSK_CF_IS_IN_SAME_CURRENT_LOC_AS_REF_ALIAS: {
        /* T-QUEST3: (RefAlias, Keyword): both locations, each taken up to its first ancestor with the keyword (the Favor
         * quests' Dungeon: a bandit camp in the quest giver's hold, LocTypeHold). A location subject (location alias
         * fill) is its own location. */
        u32 r = alias_of(qs, quest, p1);
        u32 (*lf)(const OskQuestSys *, u32) = c->func == OSK_CF_HAS_SAME_EDITOR_LOC_AS_REF_ALIAS ? editor_location : ref_location;
        u32 a = loc_up_kw(qs, is_lctn(qs, subj) ? subj : lf(qs, subj), p2), b = r ? loc_up_kw(qs, is_lctn(qs, r) ? r : lf(qs, r), p2) : 0;
        *v = (f32)(r && a && a == b);
        return 1;
    }
    case OSK_CF_IS_IN_SAME_CURRENT_LOC_AS_REF: {
        u32 o = RP(p1);
        u32 a = loc_up_kw(qs, is_lctn(qs, subj) ? subj : ref_location(qs, subj), p2), b = o ? loc_up_kw(qs, is_lctn(qs, o) ? o : ref_location(qs, o), p2) : 0;
        *v = (f32)(a && a == b);
        return 1;
    }
    case OSK_CF_LOCATION_HAS_KEYWORD: { /* subject is a location (run on a location alias) or a ref's location */
        u32 loc = osk_q_fdir(qs, subj) == OSK_FOURCC('L', 'C', 'T', 'N') ? subj : ref_location(qs, subj);
        const OskRecLctn *l = loc && qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, loc) : NULL;
        int has = 0;
        if (l) { const u32 *k = osk_rec_list(qs->t.lctn, l->keywords, 1); for (u32 i = 0; i < l->keywords.count; i++) has |= k[i] == p1; }
        *v = (f32)has;
        return 1;
    }
    case OSK_CF_GET_LOCATION_CLEARED: *v = (f32)(osk_q_kv(qs, KV_CLEARED, p1, 0, 0) != NULL); return 1;
    case OSK_CF_GET_LOCATION_ALIAS_CLEARED: { u32 l = alias_of(qs, quest, p1); *v = (f32)(l && osk_q_kv(qs, KV_CLEARED, l, 0, 0)); return 1; }
    case OSK_CF_GET_KEYWORD_DATA_FOR_LOCATION: { u32 *k = osk_q_kv(qs, KV_LOCKW, p1, p2, 0); *v = k ? *(f32 *)k : 0.f; return 1; }
    case OSK_CF_HAS_MAGIC_EFFECT: *v = (f32)(subj && osk_quest_has_magic_effect(qs, subj, p1, 0)); return 1; /* T-QUEST6 */
    case OSK_CF_HAS_MAGIC_EFFECT_KEYWORD: *v = (f32)(subj && osk_quest_has_magic_effect(qs, subj, 0, p1)); return 1;
    case OSK_CF_HAS_KEYWORD: {
        const u32 *mk = NULL; /* T-QUEST6: run on a magic effect / spell (event data) */
        u32 mn = 0;
        if (subj && osk_q_form_keywords_magic(qs, subj, &mk, &mn)) {
            *v = 0.f;
            for (u32 i = 0; i < mn; i++) if (mk[i] == p1) *v = 1.f;
            return 1;
        }
        if (!subj) { *v = 0.f; return 1; }
        *v = (f32)osk_q_form_has_keyword(qs, subj, p1);
        return 1;
    }
    case OSK_CF_HAS_LINKED_REF: {
        const OskRecRefLoc *l = osk_q_refl(qs, subj);
        int has = 0;
        if (l) { const u32 *e = osk_rec_list(qs->t.refl, l->linked, 2); for (u32 i = 0; i < l->linked.count; i++) has |= e[2 * i] == p1; }
        *v = (f32)has;
        return 1;
    }
    case OSK_CF_GET_REF_TYPE_DEAD_COUNT: *v = (f32)osk_q_reftype_count(qs, p1, p2, 1); return 1;
    case OSK_CF_GET_REF_TYPE_ALIVE_COUNT: *v = (f32)osk_q_reftype_count(qs, p1, p2, 0); return 1;
    case OSK_CF_GET_LOC_ALIAS_REF_TYPE_DEAD_COUNT: case OSK_CF_GET_LOC_ALIAS_REF_TYPE_ALIVE_COUNT: {
        const u32 loc = ctx && ctx->event ? event_location_alias(qs, quest, p1, ctx->event) : 0;
        *v = (f32)osk_q_reftype_count(qs, loc ? loc : alias_of(qs, quest, p1), p2, c->func == OSK_CF_GET_LOC_ALIAS_REF_TYPE_DEAD_COUNT);
        return 1;
    }
    case OSK_CF_HAS_REF_TYPE: case OSK_CF_LOCATION_HAS_REF_TYPE: {
        int has = 0;
        if (c->func == OSK_CF_HAS_REF_TYPE && qs->nlcrt) { /* sorted (type, ref) index: binary search */
            osk_q2_lcrt_build(qs);
            u32 k = lcrt_lower(qs, p1, subj);
            has = k < qs->nlcrt && qs->lcrt[2 * k] == p1 && qs->lcrt[2 * k + 1] == subj;
            *v = (f32)has;
            return 1;
        }
        if (qs->t.lctn) {
            const OskRecTableHeader *h = hdr(qs->t.lctn);
            const OskRecLctn *rows = (const OskRecLctn *)((const u8 *)qs->t.lctn + h->rows_offset);
            u32 loc = c->func == OSK_CF_LOCATION_HAS_REF_TYPE ? subj : 0;
            for (u32 i = 0; i < h->count && !has; i++) {
                const u32 *keys = (const u32 *)((const u8 *)qs->t.lctn + h->keys_offset);
                if (loc && keys[i] != loc) continue;
                const u32 *e = osk_rec_list(qs->t.lctn, rows[i].refs, 2);
                for (u32 k = 0; k < rows[i].refs.count; k++)
                    if (e[2 * k] == p1 && (loc || e[2 * k + 1] == subj)) { has = 1; break; }
            }
        }
        *v = (f32)has;
        return 1;
    }
    case OSK_CF_GET_DISTANCE: {
        f32 a[3], b[3];
        u32 other = RP(p1), w1 = 0, w2 = 0, c1 = 0, c2 = 0;
        if (!subj || !other || !osk_q_ref_loc(qs, subj, a, NULL, &w1, &c1) || !osk_q_ref_loc(qs, other, b, NULL, &w2, &c2)) {
            *v = 1e9f;
            return 1;
        }
        /* not in the same space (another interior, another worldspace, an interior and outside): out of reach */
        if ((c1 || c2) ? c1 != c2 : (w1 && w2 && w1 != w2)) { *v = 1e9f; return 1; }
        *v = dist3(a, b);
        return 1;
    }
    case OSK_CF_GET_IN_SAME_CELL: {
        u32 c1 = 0, c2 = 0, w1 = 0, w2 = 0;
        osk_q_ref_loc(qs, subj, NULL, NULL, &w1, &c1);
        osk_q_ref_loc(qs, RP(p1), NULL, NULL, &w2, &c2);
        *v = (f32)(c1 ? c1 == c2 : (w1 && w1 == w2));
        return 1;
    }
    case OSK_CF_GET_RANDOM_PERCENT:
        qs->rng = qs->rng * 1664525u + 1013904223u;
        *v = (f32)((qs->rng >> 8) % 100u);
        return 1;
    case OSK_CF_GET_CURRENT_TIME: {
        double h = (qs->game_days - floor(qs->game_days)) * 24.0;
        *v = (f32)h;
        return 1;
    }
    case OSK_CF_GET_DAY_OF_WEEK: *v = (f32)(((u32)qs->game_days + 1u) % 7u); return 1; /* new game: Morndas, 17 Last Seed */
    case OSK_CF_GET_ITEM_COUNT: { /* I1: real inventory for the player; T-QUEST3: a FLST counts all its items */
        u32 n = 0;
        const u32 *e = osk_q_flst_entries(qs, p1, &n);
        if (!e) { *v = (f32)osk_q_item_count(qs, subj, p1); return 1; }
        s32 sum = 0;
        for (u32 i = 0; i < n; i++) sum += osk_q_item_count(qs, subj, e[i]);
        *v = (f32)sum;
        return 1;
    }
    case OSK_CF_IS_IN_LIST: /* T-QUEST3: the subject (or its base) is in the FLST */
        if (!qs->t.flst) return 0;
        *v = (f32)(subj && osk_q_form_in_list(qs, p1, subj));
        return 1;
    case OSK_CF_GET_IN_CONTAINER: /* T-QUEST4: the subject reference is in container p1 */
        *v = (f32)(subj && RP(p1) && osk_q_ref_container(qs, subj) == RP(p1));
        return 1;
    case OSK_CF_GET_GOLD: *v = (f32)osk_q_item_count(qs, subj, 0xF); return 1;
    case OSK_CF_GET_RELATIONSHIP_RANK: {
        /* a null target (raw 0 in many INFOs: MQ102A's friend greetings, Alvor's lines) is the player (T-QUEST2) */
        u32 tgt = RP(p1);
        u32 *k = osk_q_kv(qs, KV_REL, subj, tgt ? tgt : OSK_PLAYER_REF, 0);
        *v = k ? (f32)((s32)*k - 1000) : 0.f;
        return 1;
    }
    case OSK_CF_GET_TALKED_TO_PC: *v = (f32)(osk_q_kv(qs, KV_TALKED, subj, 0, 0) != NULL); return 1;
    case OSK_CF_GET_LEVEL: {
        s32 l = qs->avf.level ? qs->avf.level(qs->avf.user, subj) : -1; /* T-SKILLS: the player's level */
        if (l >= 0) { *v = (f32)l; return 1; }
        const OskRecNpc *n = npc_of(qs, subj);
        *v = subj == OSK_PLAYER_REF ? 1.f : (n ? (f32)(n->level > 0 ? n->level : 1) : 1.f);
        return 1;
    }
    case OSK_CF_HAS_PERK: *v = (f32)osk_q_has_perk(qs, subj, RP(p1)); return 1;
    case OSK_CF_GET_BRIBE_SUCCESS: *v = (f32)(osk_q_item_count(qs, OSK_PLAYER_REF, 0xF) >= osk_q_bribe_amount(qs, subj)); return 1;
    case OSK_CF_GET_INTIMIDATE_SUCCESS: {
        /* the game weighs the player's speech and level against the actor's level and confidence; ours: a player of the
         * actor's level, or a good speaker (Intimidation perk 0x105F29 doubles intimidation effectiveness) */
        f32 sp = 15.f;
        osk_quest_actor_value(qs, OSK_PLAYER_REF, 17, 0, &sp);
        const int intim = osk_q_has_perk(qs, OSK_PLAYER_REF, 0x00105F29u);
        const s32 plv = osk_q_actor_level(qs, OSK_PLAYER_REF) * (intim ? 2 : 1);
        *v = (f32)((sp * (intim ? 2.f : 1.f)) >= 50.f || plv >= osk_q_actor_level(qs, subj));
        return 1;
    }
    case OSK_CF_HAS_SPELL: { /* T-QUEST8: the spells scripts gave, the player's starting spells, an NPC's own list */
        if (!subj) return 0;
        *v = (f32)osk_quest_has_spell(qs, subj, RP(p1));
        return 1;
    }
    case OSK_CF_GET_ACTOR_VALUE: case OSK_CF_GET_BASE_ACTOR_VALUE: {
        /* T-SKILLS: p1 = actor value index. Game-owned values (player skills) through the hook, then values scripts
         * set (SetActorValue store), then the NPC_ record default (levelled actors resolved as npc_of does). Was
         * unknown (cond_unknown_pass). */
        if (!subj) return 0;
        int av = (int)p1, base = c->func == OSK_CF_GET_BASE_ACTOR_VALUE;
        if (av == OSK_Q_AV_WARD && !base && osk_quest_ward_up(qs, subj)) { *v = 40.f; return 1; } /* T-QUEST8 */
        if (qs->avf.get && qs->avf.get(qs->avf.user, subj, av, base, v)) return 1;
        if (av < 0 || av >= OSK_AV_NAMED_COUNT) return 0;
        u32 h = osk_rec_edid_hash(osk_av_names[av]);
        u32 *k = base ? osk_q_kv(qs, KV_AVBASE, subj, h, 0) : osk_q_kv(qs, KV_AV, subj, h, 0);
        if (!k && !base) k = osk_q_kv(qs, KV_AVBASE, subj, h, 0);
        if (k) { memcpy(v, k, 4); return 1; }
        const OskRecNpc *n = osk_q_actor_npc_part(qs, subj, av >= OSK_AV_AGGRESSION && av <= OSK_AV_MOOD ? OSK_TPL_AI_DATA : OSK_TPL_STATS);
        osk_q_av_record_default(n ? n : npc_of(qs, subj), av, v);
        return 1;
    }
    case OSK_CF_IS_IN_DIALOGUE_WITH_PLAYER: *v = (f32)(ctx && subj && subj == ctx->dialogue_actor); return 1;
    case OSK_CF_IS_SCENE_PLAYING: *v = (f32)osk_quest_scene_playing(qs, p1); return 1;
    case OSK_CF_IS_IN_SCENE: *v = (f32)osk_quest_actor_in_scene(qs, subj); return 1;
    case OSK_CF_IS_SCENE_ACTION_COMPLETE: *v = (f32)osk_quest_scene_action_done(qs, p1, p2); return 1;
    case OSK_CF_GET_EVENT_DATA: {
        /* T-QUEST3: CTDA p1 = event data member in the high u16 ("L2", "R1", "K1", "V1", same byte order as ALFD) and
         * the test in the low u16: 0 GetIsID (member == p2, or a ref's base == p2), 1 IsInList (FLST p2), 2 value (V1 /
         * V2 against the comparison value), 3 HasKeyword (location keywords, or the actor's keywords). The member used
         * to be read from the low bytes, so every story-manager node test with event data failed (Favor CLOC nodes,
         * keyword-filtered SCPT nodes). */
        if (!ctx || !ctx->event) return 0;
        u32 sub = p1 & 0xFFFFu, mem = p1 >> 16;
        u32 m = event_member(ctx->event, mem);
        switch (sub) {
        case 0: *v = (f32)(m == p2 || (m && p2 && osk_q_ref_base(qs, m) == p2)); return 1;
        case 1: *v = (f32)(m && p2 && osk_q_form_in_list(qs, p2, m)); return 1;
        case 2: *v = (char)(mem & 0xFF) == 'V' ? (f32)((char)(mem >> 8) == '2' ? ctx->event->value2 : ctx->event->value1) : (f32)m; return 1;
        case 3: {
            if (!m || !p2) { *v = 0; return 1; }
            if (osk_q_fdir(qs, m) == OSK_FOURCC('L', 'C', 'T', 'N')) {
                const OskRecLctn *l = qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, m) : NULL;
                int has = 0;
                if (l) { const u32 *k = osk_rec_list(qs->t.lctn, l->keywords, 1); for (u32 i = 0; i < l->keywords.count; i++) has |= k[i] == p2; }
                *v = (f32)has;
                return 1;
            }
            const OskRecNpc *n = npc_of(qs, m);
            if (n) { *v = (f32)osk_q_npc_has_keyword(qs, n, p2); return 1; }
            return 0; /* item / other form keywords: not in the tables (unknown) */
        }
        default: return 0;
        }
    }
    case OSK_CF_GET_VM_SCRIPT_VARIABLE: /* T-QUEST7: a variable of a script on reference p1 (the Blackreach lock's isOpen_var) */
    case OSK_CF_GET_VM_QUEST_VARIABLE: {
        const u32 obj = c->func == OSK_CF_GET_VM_SCRIPT_VARIABLE ? RP(p1) : p1;
        const char *name = NULL;
        if (c->str & OSK_AI_STR) { /* a package condition (quest_ai.osk) */
            const u32 o = c->str & ~OSK_AI_STR;
            if (qs->t.aist && o < hdr(qs->t.aist)->count) name = (const char *)qs->t.aist + hdr(qs->t.aist)->rows_offset + o;
        } else if (c->str && qs->t.strd) name = (const char *)qs->t.strd + hdr(qs->t.strd)->rows_offset + c->str;
        if (!name || !qs->vm) return 0;
        /* "::bFoo_var" names the auto property's backing variable; compiled classes keep the "::" prefix (try both) */
        OskScriptValue val;
        u32 id = osk_script_name(qs->vm, name);
        int ok = id != OSK_SCR_NONE && osk_script_form_get_var(qs->vm, obj, 0, id, &val) == OSK_OK;
        if (!ok && name[0] == ':' && name[1] == ':') {
            id = osk_script_name(qs->vm, name + 2);
            ok = id != OSK_SCR_NONE && osk_script_form_get_var(qs->vm, obj, 0, id, &val) == OSK_OK;
        }
        if (!ok) { *v = 0; return 1; }
        *v = val.type == OSK_SCR_T_FLOAT ? val.v.f : val.type == OSK_SCR_T_OBJECT ? (f32)(val.v.u != 0) : (f32)val.v.i;
        return 1;
    }
    case OSK_CF_GET_IS_CURRENT_PACKAGE: *v = (f32)(subj && p1 && osk_quest_ai_current_package(qs, subj) == p1); return 1;
    case OSK_CF_GET_PLAYER_TEAMMATE: { const u32 *k = osk_q_kv(qs, KV_TEAMMATE, subj, 0, 0); *v = (f32)(k && *k); return 1; }
    case OSK_CF_GET_EQUIPPED: { /* T-QUEST8: an item, or any of a form list */
        u32 n = 0;
        const u32 *e = subj ? osk_q_flst_entries(qs, p1, &n) : NULL;
        *v = subj && !e ? (f32)osk_q_is_equipped(qs, subj, p1) : 0.f;
        for (u32 i = 0; e && i < n; i++) if (osk_q_is_equipped(qs, subj, e[i])) *v = 1.f;
        return 1;
    }
    case OSK_CF_IS_IN_COMBAT: { /* T-QUEST8 */
        const u32 *k = subj ? osk_q_kv(qs, KV_COMBAT, subj, 0, 0) : NULL;
        *v = (f32)(k && *k && !osk_q_ref_dead(qs, subj) && !osk_q_ref_dead(qs, *k));
        return 1;
    }
    case OSK_CF_GET_LOCKED: *v = (f32)(subj && osk_q_ref_is_locked(qs, subj)); return 1; /* T-QUEST8 */
    case OSK_CF_IS_CHILD: *v = (f32)(subj && is_child(qs, subj)); return 1;
    default: return more_value(qs, c, subj, ctx, v);
    }
#undef RP
}

static int eval_one(OskQuestSys *qs, const OskRecCond *c, const OskCondCtx *ctx) {
    u32 subj = 0;
    u32 quest = ctx ? ctx->quest : 0;
    switch (c->run_on) {
    case OSK_COND_RUN_SUBJECT: subj = ctx ? ((c->flags & OSK_COND_F_SWAP) ? ctx->target : ctx->subject) : 0; break;
    case OSK_COND_RUN_TARGET: subj = ctx ? ((c->flags & OSK_COND_F_SWAP) ? ctx->subject : ctx->target) : 0; break;
    case OSK_COND_RUN_REFERENCE: subj = c->reference; break;
    case OSK_COND_RUN_ALIAS: subj = c->param3 >= 0 ? osk_quest_alias_ref(qs, quest, (u32)c->param3) : 0; break;
    case OSK_COND_RUN_LINKED_REF: {
        const OskRecRefLoc *l = ctx ? osk_q_refl(qs, ctx->subject) : NULL;
        if (l && l->linked.count) subj = osk_rec_list(qs->t.refl, l->linked, 2)[1];
        break;
    }
    case OSK_COND_RUN_EVENT_DATA: subj = ctx && ctx->event ? event_member(ctx->event, (u32)c->param3) : 0; break;
    case OSK_COND_RUN_COMBAT_TARGET: { /* the subject's combat target */
        const u32 *k = ctx && ctx->subject ? osk_q_kv(qs, KV_COMBAT, ctx->subject, 0, 0) : NULL;
        subj = k && *k && !osk_q_ref_dead(qs, *k) ? *k : 0;
        break;
    }
    case OSK_COND_RUN_PACKAGE_DATA: subj = ctx && c->param3 >= 0 ? pkg_ref(qs, ctx->subject, (u32)c->param3) : 0; break;
    default: break;
    }
    f32 v = 0;
    qs->q2.cond_evals++;
    if (!func_value(qs, c, subj, ctx, &v)) {
        qs->q2.cond_unknown++;
        for (u32 i = 0; i < 16; i++) {
            if (qs->unknown_funcs[i] == c->func) break;
            if (!qs->unknown_funcs[i]) { qs->unknown_funcs[i] = c->func; qs->q2.cond_unknown_funcs_seen++; break; }
        }
        return ctx && ctx->strict ? 0 : qs->cfg.cond_unknown_pass;
    }
    f32 cmp = (c->flags & OSK_COND_F_USE_GLOBAL) ? osk_quest_global(qs, c->value.glob) : c->value.f;
    switch (c->op) {
    case OSK_COND_EQ: return v == cmp;
    case OSK_COND_NE: return v != cmp;
    case OSK_COND_GT: return v > cmp;
    case OSK_COND_GE: return v >= cmp;
    case OSK_COND_LT: return v < cmp;
    case OSK_COND_LE: return v <= cmp;
    default: return 0;
    }
}

int osk_quest_cond_eval(OskQuestSys *qs, OskRecCondRef ref, const OskCondCtx *ctx) {
    if (!ref.count || !qs->conds) return 1;
    if (ref.first + ref.count > qs->ncond) return 1;
    return osk_quest_cond_eval_list(qs, qs->conds + ref.first, ref.count, ctx);
}

/* T-QUEST: same over any condition array (quest_ai.osk 'AICN' pool). */
int osk_quest_cond_eval_list(OskQuestSys *qs, const OskRecCond *c, u32 n, const OskCondCtx *ctx) {
    if (!n || !c) return 1;
    OskRecCondRef ref = {0, n};
    int all = 1, group = 0, in_group = 0;
    for (u32 i = 0; i < ref.count; i++) {
        int r = eval_one(qs, &c[i], ctx);
        group = in_group ? (group || r) : r;
        in_group = 1;
        if (!(c[i].flags & OSK_COND_F_OR)) {  /* closes the group */
            if (!group) { all = 0; break; }
            in_group = 0;
        }
    }
    if (in_group && !group) all = 0;  /* trailing OR run */
    return all;
}

/* T-QUEST8: a story event cannot start a quest whose required "from event" alias the event's own reference or location does
 * not fit (WIRentRoomWalkTo wants an innkeeper: the crowd event of a sparring match started it, and the crowd's quest
 * never ran; CWFortObserver wants a fort whose defenders are dead: it took Fort Hraggstad after the first three). Conditions on the quest's other aliases, not filled yet, are not asked. An event of a script (SCPT)
 * carries what the script gave it: no reference at all does not fit either. */
int osk_q2_event_fits(OskQuestSys *qs, int qi, const OskStoryEvent *ev) {
    const OskRecQust *q = &qs->qrows[qi];
    const u32 quest = qs->qkeys[qi];
    const OskRecQcnd *qc = osk_q2_qcnd(qs, quest);
    if (!qc) return 1;
    const OskRecQuestAliasCond *ac = (const OskRecQuestAliasCond *)osk_rec_list(qs->t.qcnd, qc->aliases, 8);
    const OskRecQuestAlias *a = (const OskRecQuestAlias *)osk_q_list(qs->t.qust, q->aliases, 16);
    for (u32 i = 0; i < qc->aliases.count; i++) {
        const u32 ed = ac[i].event_data;
        const int ref = ac[i].kind == OSK_QALIAS_REF;
        if (!ed || (ed & 0x80000000u) || (ed & 0xFF) != (ref ? 'R' : 'L')) continue;
        u32 k = 0;
        while (k < q->aliases.count && (a[k].id != ac[i].alias_id || a[k].kind != ac[i].kind)) k++;
        if (k == q->aliases.count || (a[k].flags & OSK_QALIAS_F_OPTIONAL)) continue;
        const u32 f = event_member(ev, ed & 0xFFFF);
        if (!f) {
            if (ref && ev->type == OSK_FOURCC('S', 'C', 'P', 'T')) return 0;
            continue;
        }
        const OskRecCondRef cr = ac[i].cond;
        int ask = cr.count && cr.first + cr.count <= qs->ncond;
        for (u32 n = 0; ask && n < cr.count; n++) {
            const OskRecCond *c = &qs->conds[cr.first + n];
            ask = !(c->flags & OSK_COND_F_USE_ALIASES) && c->run_on != OSK_COND_RUN_ALIAS;
        }
        OskCondCtx ctx = {quest, f, OSK_PLAYER_REF, ev, 0, 0};
        if (ask && !osk_quest_cond_eval(qs, cr, &ctx)) return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------- condition alias fill */
static int alias_already_used(const OskQuestSys *qs, int qi, u32 form) {
    const OskRecQust *q = &qs->qrows[qi];
    for (u32 i = 0; i < q->aliases.count; i++) if (qs->alias_fill[q->aliases.first + i] == form) return 1;
    return 0;
}

/* 1 when the conditions can only pass for an actor. Evaluates the list three-valued (pass / fail / unknown) for a
 * generic non-actor reference: functions that read actor data (factions, race, sex, voice type, relationship rank,
 * class, essential, level) have a fixed value for any non-actor in func_value; everything else is unknown. If the
 * AND of the OR groups fails, the fill skips the ~45k non-actor rows (T-QSPIKE; was AND-level checks only). */
static int conds_need_actor(OskQuestSys *qs, OskRecCondRef ref) {
    if (!ref.count || ref.first + ref.count > qs->ncond) return 0;
    const OskRecCond *c = qs->conds + ref.first;
    int group = 0, in_group = 0; /* group: 1 pass, 0 fail, -1 unknown */
    for (u32 i = 0; i < ref.count; i++) {
        int r = -1;
        if (c[i].run_on == OSK_COND_RUN_SUBJECT && !(c[i].flags & (OSK_COND_F_SWAP | OSK_COND_F_USE_PACKDATA))) {
            int known = 1;
            f32 v = 0.f;
            switch (c[i].func) {
            case OSK_CF_GET_IN_FACTION: case OSK_CF_GET_IS_RACE: case OSK_CF_GET_IS_VOICE_TYPE: case OSK_CF_GET_IS_CLASS:
            case OSK_CF_IS_ESSENTIAL: case OSK_CF_GET_RELATIONSHIP_RANK: v = 0.f; break;
            case OSK_CF_GET_FACTION_RANK: v = -1.f; break;
            case OSK_CF_GET_LEVEL: v = 1.f; break;
            case OSK_CF_GET_IS_SEX: v = (f32)(c[i].param1 == 0); break; /* no NPC_: "male" */
            default: known = 0; break;
            }
            if (known) {
                f32 k = (c[i].flags & OSK_COND_F_USE_GLOBAL) ? osk_quest_global(qs, c[i].value.glob) : c[i].value.f;
                switch (c[i].op) {
                case OSK_COND_EQ: r = v == k; break;
                case OSK_COND_NE: r = v != k; break;
                case OSK_COND_GT: r = v > k; break;
                case OSK_COND_GE: r = v >= k; break;
                case OSK_COND_LT: r = v < k; break;
                case OSK_COND_LE: r = v <= k; break;
                default: r = 0; break;
                }
            }
        }
        if (!in_group) group = r;
        else if (group == 1 || r == 1) group = 1;
        else if (group == 0 && r == 0) group = 0;
        else group = -1;
        in_group = 1;
        if (!(c[i].flags & OSK_COND_F_OR)) {
            if (group == 0) return 1;
            in_group = 0;
        }
    }
    return in_group && group == 0;
}

/* T-QSPIKE: an AND-level "HasRefType(T) == 1" on the subject limits the candidates to the refs listed with type T in
 * some location: a range of the (type, ref) index, in ref order = REFL table order. Returns T, or 0. */
static u32 conds_reftype(OskQuestSys *qs, OskRecCondRef ref) {
    if (!qs->nlcrt || !ref.count || ref.first + ref.count > qs->ncond) return 0;
    const OskRecCond *c = qs->conds + ref.first;
    for (u32 i = 0; i < ref.count; i++) {
        if ((c[i].flags & (OSK_COND_F_OR | OSK_COND_F_SWAP | OSK_COND_F_USE_GLOBAL | OSK_COND_F_USE_PACKDATA)) ||
            (i && (c[i - 1].flags & OSK_COND_F_OR)))
            continue;
        if (c[i].func != OSK_CF_HAS_REF_TYPE || c[i].run_on != OSK_COND_RUN_SUBJECT || !c[i].param1) continue;
        f32 k = c[i].value.f;
        int p0, p1;
        switch (c[i].op) {
        case OSK_COND_EQ: p0 = 0.f == k; p1 = 1.f == k; break;
        case OSK_COND_NE: p0 = 0.f != k; p1 = 1.f != k; break;
        case OSK_COND_GT: p0 = 0.f > k; p1 = 1.f > k; break;
        case OSK_COND_GE: p0 = 0.f >= k; p1 = 1.f >= k; break;
        case OSK_COND_LT: p0 = 0.f < k; p1 = 1.f < k; break;
        case OSK_COND_LE: p0 = 0.f <= k; p1 = 1.f <= k; break;
        default: p0 = 1; p1 = 1; break;
        }
        if (!p0 && p1) return c[i].param1;
    }
    return 0;
}
/* Cache key of an alias search (0 = not cacheable: a condition reads an alias that is still empty, so the result
 * can change while this quest's aliases fill). */
static u32 fill_key(const OskQuestSys *qs, u32 quest, const OskRecQuestAliasCond *m) {
    if (m->cond.first + m->cond.count > qs->ncond) return 0;
    const OskRecCond *c = qs->conds + m->cond.first;
    u32 h = 2166136261u;
    for (u32 i = 0; i < m->cond.count; i++) {
        if (c[i].run_on == OSK_COND_RUN_ALIAS && (c[i].param3 < 0 || !osk_quest_alias_ref((OskQuestSys *)qs, quest, (u32)c[i].param3))) return 0;
        if ((c[i].flags & OSK_COND_F_USE_ALIASES) &&
            (!osk_quest_alias_ref((OskQuestSys *)qs, quest, c[i].param1) || (c[i].param2 && !osk_quest_alias_ref((OskQuestSys *)qs, quest, c[i].param2))))
            return 0;
        const u8 *b = (const u8 *)&c[i];
        for (u32 k = 0; k < sizeof *c; k++) h = (h ^ b[k]) * 16777619u;
    }
    u32 extra[4] = {m->flags, m->hint, m->hint_form, quest};
    for (u32 k = 0; k < 4; k++) h = (h ^ extra[k]) * 16777619u;
    return h ? h : 1;
}

static void fill_trace(OskQuestSys *qs, u32 quest, const OskRecQuestAlias *a, const OskRecQuestAliasCond *mine, u32 us, u32 found) {
    static s32 trace_us = -2; /* OSK_FILL_TRACE=<us>: log fills slower than that (empty or 1: 3000) */
    if (trace_us == -2) {
        const char *e = getenv("OSK_FILL_TRACE");
        trace_us = e ? (*e ? atoi(e) : 3000) : -1;
        if (trace_us == 1) trace_us = 3000;
    }
    if (trace_us < 0 || us < (u32)trace_us) return;
    const OskRecCond *c0 = qs->conds + mine->cond.first;
    for (u32 k = 0; k < mine->cond.count; k++)
        OSK_LOGW("FILL %s #%u kind %u hint %u/%08x flags %x: cond %u func %u run %u fl %x p1 %x p2 %x op %u v %g", osk_quest_edid(qs, quest),
                 a->id, a->kind, mine->hint, mine->hint_form, mine->flags, k, c0[k].func, c0[k].run_on, c0[k].flags, c0[k].param1,
                 c0[k].param2, c0[k].op, (double)c0[k].value.f);
    OSK_LOGW("FILL %s #%u: %u us found %08x", osk_quest_edid(qs, quest), a->id, us, found);
}

static int fill_end(OskQuestSys *qs, u32 quest, const OskRecQuestAlias *a, QFillScan *sc, u64 t0, u32 found, u32 *out) {
    const OskRecQuestAliasCond *mine = (const OskRecQuestAliasCond *)sc->mine;
    sc->us += (u32)(osk_time_us() - t0);
    fill_trace(qs, quest, a, mine, sc->us, found);
    if (sc->us > qs->q2.alias_fill_us_max) qs->q2.alias_fill_us_max = sc->us;
    if (found) qs->q2.alias_cond_filled++;
    else qs->q2.alias_cond_failed++;
    sc->active = 0;
    *out = found;
    return 1;
}

u32 osk_q2_fill_alias(OskQuestSys *qs, int qi, const OskRecQuestAlias *a) {
    QFillScan sc;
    memset(&sc, 0, sizeof sc);
    u32 f = 0;
    osk_q2_fill_alias_step(qs, qi, a, &sc, 0, &f);
    return f;
}

int osk_q2_fill_alias_step(OskQuestSys *qs, int qi, const OskRecQuestAlias *a, QFillScan *sc, u64 deadline, u32 *out) {
    u32 quest = qs->qkeys[qi];
    *out = 0;
    u64 t0 = osk_time_us();
    OskCondCtx ctx = {quest, 0, OSK_PLAYER_REF, qs->cur_event, 0, 0};
    const OskRecQuestAliasCond *mine = (const OskRecQuestAliasCond *)sc->mine;
    if (!sc->active) {
        memset(sc, 0, sizeof *sc);
        mine = NULL;
        const OskRecQcnd *qc = osk_q2_qcnd(qs, quest);
        if (!qc) return 1;
        const OskRecQuestAliasCond *ac = (const OskRecQuestAliasCond *)osk_rec_list(qs->t.qcnd, qc->aliases, 8);
        for (u32 i = 0; i < qc->aliases.count; i++) if (ac[i].alias_id == a->id && ac[i].kind == a->kind) { mine = &ac[i]; break; }
        if (!mine) return 1;
        sc->mine = mine;
        /* fill from the story event that started the quest */
        if (mine->event_data && qs->cur_event) {
            u32 f = event_member(qs->cur_event, mine->event_data & 0xFFFF);
            if (f) { qs->q2.alias_event_filled++; *out = f; return 1; }
        }
        if (!mine->cond.count) return 1;
        if (mine->cond.first + mine->cond.count <= qs->ncond) { /* an AND-level condition that ignores the subject and
                                                                  * fails fails for every candidate: no scan */
            const OskRecCond *c = qs->conds + mine->cond.first;
            for (u32 i = 0; i < mine->cond.count; i++) {
                if ((c[i].flags & OSK_COND_F_OR) || (i && (c[i - 1].flags & OSK_COND_F_OR))) continue;
                switch (c[i].func) {
                case OSK_CF_GET_GLOBAL_VALUE: case OSK_CF_GET_QUEST_RUNNING: case OSK_CF_GET_STAGE: case OSK_CF_GET_STAGE_DONE:
                case OSK_CF_GET_QUEST_COMPLETED: break;
                default: continue;
                }
                if (c[i].run_on != OSK_COND_RUN_SUBJECT && c[i].run_on != OSK_COND_RUN_REFERENCE) continue;
                if (!eval_one(qs, &c[i], &ctx)) { qs->q2.alias_cond_failed++; return 1; }
            }
        }
        if (a->kind == OSK_QALIAS_LOC) { /* ~640 locations: one pass */
            u32 found = 0;
            if (qs->t.lctn) {
                const OskRecTableHeader *h = hdr(qs->t.lctn);
                const u32 *keys = (const u32 *)((const u8 *)qs->t.lctn + h->keys_offset);
                for (u32 i = 0; i < h->count && !found; i++) {
                    ctx.subject = keys[i];
                    if (osk_quest_cond_eval(qs, mine->cond, &ctx)) found = keys[i];
                }
            }
            return fill_end(qs, quest, a, sc, t0, found, out);
        }
        if (!qs->t.refl) return fill_end(qs, quest, a, sc, t0, 0, out);
        sc->closest = (mine->flags & 0x2000) != 0;
        sc->actors_only = mine->hint == OSK_QAHINT_ACTOR || mine->hint == OSK_QAHINT_KEYWORD || conds_need_actor(qs, mine->cond);
        sc->key = sc->closest ? fill_key(qs, quest, mine) : 0; /* first-match searches stop early: no cache */
        __typeof__(&qs->fill_cache[0]) fc = NULL;
        for (u32 k = 0; sc->key && k < 4; k++)
            if (qs->fill_cache[k].gen == qs->fill_gen && qs->fill_cache[k].key == sc->key) fc = &qs->fill_cache[k];
        if (fc) { /* same search earlier in this start: first candidate no alias took yet */
            u32 found = 0;
            for (u32 k = 0; k < fc->n && !found; k++) if (!alias_already_used(qs, qi, fc->cand[k])) found = fc->cand[k];
            if (found || fc->full) return fill_end(qs, quest, a, sc, t0, found, out);
            /* every cached candidate used and the list was capped: full scan, no new cache entry */
        }
        sc->write_cache = sc->key && !fc;
        sc->best = 1e30f;
        sc->reftype = conds_reftype(qs, mine->cond);
        sc->active = 1;
    }
    /* ---- the reference scan (resumable) */
    const OskRecTableHeader *h = hdr(qs->t.refl);
    const u32 *keys = (const u32 *)((const u8 *)qs->t.refl + h->keys_offset);
    const OskRecRefLoc *rows = (const OskRecRefLoc *)((const u8 *)qs->t.refl + h->rows_offset);
    const int allow_dead = (mine->flags & 0x10) != 0, allow_disabled = (mine->flags & OSK_QALIAS_F_ALLOW_DISABLED) != 0;
    u32 rt_first = 0, rt_n = 0; /* reftype: index range of the type (static data: a suspended scan keeps only cursor) */
    if (sc->reftype) {
        osk_q2_lcrt_build(qs);
        rt_first = lcrt_lower(qs, sc->reftype, 0);
        rt_n = (sc->reftype == 0xFFFFFFFFu ? qs->nlcrt : lcrt_lower(qs, sc->reftype + 1, 0)) - rt_first;
    }
    const u32 n = sc->reftype ? rt_n : sc->actors_only ? qs->nactor_rows : h->count;
    /* forms the quest's aliases hold now (no reuse within a quest) */
    const OskRecQust *q = &qs->qrows[qi];
    u32 used[64], nused = 0;
    int used_all = q->aliases.count <= 64;
    for (u32 i = 0; used_all && i < q->aliases.count; i++) {
        u32 f = qs->alias_fill[q->aliases.first + i];
        if (f) used[nused++] = f;
    }
    const u32 start = sc->cursor;
    for (; sc->cursor < n; sc->cursor++) {
        if (deadline && sc->cursor != start && !(sc->cursor & 15) && osk_time_us() >= deadline) {
            sc->us += (u32)(osk_time_us() - t0);
            return 0;
        }
        u32 row;
        if (sc->reftype) {
            const u32 k = rt_first + sc->cursor, ref = qs->lcrt[2 * k + 1];
            if (sc->cursor && qs->lcrt[2 * k - 1] == ref) continue; /* listed by several locations */
            const OskRecRefLoc *rr = (const OskRecRefLoc *)osk_rec_find(qs->t.refl, ref);
            if (!rr) continue; /* not a script-relevant ref: the table scan would not see it either */
            row = (u32)(rr - rows);
        } else row = sc->actors_only ? qs->actor_rows[sc->cursor] : sc->cursor;
        const OskRecRefLoc *r = &rows[row];
        if (sc->actors_only && !(r->flags & OSK_REFL_ACTOR)) continue;
        if (mine->hint == OSK_QAHINT_BASE && r->base != mine->hint_form) continue;
        if ((mine->hint == OSK_QAHINT_ACTOR || mine->hint == OSK_QAHINT_KEYWORD) && !(r->flags & OSK_REFL_ACTOR)) continue;
        if (mine->hint == OSK_QAHINT_LOCATION && !loc_is_or_child(qs, r->location, mine->hint_form)) continue;
        u32 f = keys[row];
        osk_q_refl_prime(qs, f, r); /* the checks below look the subject up by form: no binary search */
        if (!allow_disabled && osk_quest_ref_disabled(qs, f)) continue;
        if (!allow_dead && (r->flags & OSK_REFL_ACTOR) && ref_dead(qs, f)) continue;
        if (used_all) {
            u32 k = 0;
            while (k < nused && used[k] != f) k++;
            if (k < nused) continue;
        } else if (alias_already_used(qs, qi, f)) continue;
        ctx.subject = f;
        if (!osk_quest_cond_eval(qs, mine->cond, &ctx)) continue;
        if (!sc->closest) { sc->found = f; break; }
        f32 d = dist3(r->pos, qs->player_pos);
        if (sc->write_cache) { /* keep the 32 nearest matches for the next identical alias of this start */
            u32 at = sc->cn < 32 ? sc->cn++ : 32;
            if (at == 32) { if (d >= sc->cd[31]) goto pick; at = 31; }
            while (at > 0 && sc->cd[at - 1] > d) { sc->cd[at] = sc->cd[at - 1]; sc->cand[at] = sc->cand[at - 1]; at--; }
            sc->cd[at] = d;
            sc->cand[at] = f;
        }
    pick:
        if (d < sc->best) { sc->best = d; sc->found = f; }
    }
    if (sc->write_cache) {
        __typeof__(&qs->fill_cache[0]) e = &qs->fill_cache[qs->fill_cache_next];
        qs->fill_cache_next = (qs->fill_cache_next + 1) & 3;
        e->gen = qs->fill_gen;
        e->key = sc->key;
        e->n = sc->cn;
        e->full = sc->cn < 32; /* 1 = the list holds every match */
        memcpy(e->cand, sc->cand, sizeof e->cand);
    }
    return fill_end(qs, quest, a, sc, t0, sc->found, out);
}

void osk_quest_note_dialogue(OskQuestSys *qs, u32 actor, u32 info) {
    if (actor) osk_q_kv(qs, KV_TALKED, actor, 0, 1);
    if (info) osk_q_kv(qs, KV_SAID, info, 0, 1);
}
int osk_quest_info_said(const OskQuestSys *qs, u32 info) { return osk_q_kv((OskQuestSys *)qs, KV_SAID, info, 0, 0) != NULL; }

const OskQuestTables *osk_quest_tables(const OskQuestSys *qs) { return &qs->t; }
OskScriptVM *osk_quest_vm(const OskQuestSys *qs) { return qs->vm; }
const void *osk_quest_bindings(const OskQuestSys *qs) { return qs->bind; }
const char *osk_quest_strp(const OskQuestSys *qs, u32 off) { return osk_q_str(qs, off); }
const char *osk_quest_strd(const OskQuestSys *qs, u32 off) {
    const OskRecTableHeader *h = (const OskRecTableHeader *)qs->t.strd;
    return h && off < h->count ? (const char *)qs->t.strd + h->rows_offset + off : "";
}
u32 osk_quest_priority(const OskQuestSys *qs, u32 quest) {
    int i = osk_q_index(qs, quest);
    return i < 0 ? 0 : qs->qrows[i].priority;
}

/* issue #4: an actor's own NPC_ spell list (SPLO) holds `spell` (e.g. AbDragonFrost: a frost dragon's breath). */
int osk_quest_npc_has_spell(OskQuestSys *qs, u32 ref, u32 spell) {
    const OskRecNpc *n = qs && ref && ref != OSK_PLAYER_REF ? npc_of(qs, ref) : NULL;
    if (!n) return 0;
    const u32 *sp = osk_rec_list(qs->t.npc, n->spells, 1);
    for (u32 i = 0; i < n->spells.count; i++)
        if (sp[i] == spell) return 1;
    return 0;
}
