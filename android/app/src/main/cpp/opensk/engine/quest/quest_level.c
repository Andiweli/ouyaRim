/* Levels and stats of actors: which entry of a levelled list somebody is at the player's level (and the encounter zone's),
 * and the health, magicka, stamina and skills that NPC_ has.
 *
 * With osk_quest_people_follow the rest of it is that entry's as well: face, name, gear, loot (osk_quest_person).
 *
 * Health of Skyrim.esm's NPC_ (checked on all 5,118, and with known values: giant 591, Wispmother 600, frost dragon 1860):
 *   race's starting health + ACBS offset, and with "auto calc stats" for every level after the first fNPCHealthLevelBonus
 *   + iAVDhmsLevelUp times the class's share of health. DNAM's number has the offset in it already, and is left over from
 *   the editor where the stats are not calculated (Wispmother: 231). */
#include "core/profile.h"
#include "quest/quest_internal.h"

#include <osk/actor_values.h>
#include <osk/actors.h>
#include <osk/records_ext.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define F_AUTO_CALC 0x10u
#define F_PC_LEVEL 0x80u
#define LEAVES 64

static const OskRecNpc *npc_row(const OskQuestSys *qs, u32 f) { return f && qs->t.npc ? (const OskRecNpc *)osk_rec_find(qs->t.npc, f) : NULL; }
static const OskRecRace *race_row(const OskQuestSys *qs, u32 f) { return f && qs->t.race ? (const OskRecRace *)osk_rec_find(qs->t.race, f) : NULL; }

/* ---- the level ---- */
/* KV_ZONELVL (ECZN, 0): level | the hour somebody of the zone was last met << 8. A zone keeps the level the player first
 * came with until its cells reset. */
static s32 zone_level(OskQuestSys *qs, const OskRecActorLevel *z, s32 player, int met) {
    const u32 hour = (u32)(qs->game_days * 24.0) & 0xFFFFFFu;
    u32 *kept = osk_q_kv(qs, KV_ZONELVL, z->zone, 0, 0);
    if (kept && !(z->zone_flags & OSK_ECZN_F_NEVER_RESETS) && hour - (*kept >> 8) > (u32)osk_quest_game_setting_f(qs, "iHoursToRespawnCell", 240.f) &&
        hour >= *kept >> 8)
        kept = NULL;
    s32 l = kept ? (s32)(*kept & 0xFFu) : player;
    if (!kept) {
        if (l < z->min_level && !(z->zone_flags & OSK_ECZN_F_MATCH_PC_BELOW_MIN)) l = z->min_level;
        if (z->max_level && l > z->max_level) l = z->max_level;
        l = l < 1 ? 1 : l > 255 ? 255 : l;
    }
    if (met) {
        u32 *k = osk_q_kv(qs, KV_ZONELVL, z->zone, 0, 1);
        if (k) *k = (u32)l | hour << 8;
    }
    return l;
}
s32 osk_q_encounter_level(OskQuestSys *qs, u32 actor, int met) {
    static const char *const gm[4] = {"fLeveledActorMultEasy", "fLeveledActorMultMedium", "fLeveledActorMultHard", "fLeveledActorMultVeryHard"};
    static const f32 def[4] = {0.33f, 0.67f, 1.f, 1.25f};
    const OskRecActorLevel *z = qs->t.alvl ? (const OskRecActorLevel *)osk_rec_find(qs->t.alvl, actor) : NULL;
    const u32 *placed = z ? NULL : osk_q_kv(qs, KV_XSTATE, actor, OSK_QX_LEVEL_MOD, 0); /* PlaceActorAtMe's */
    const u32 mod = z ? z->mod : placed ? *placed : 0;
    s32 l = osk_q_actor_level(qs, OSK_PLAYER_REF);
    if (l < 1) l = 1;
    if (z && z->zone) l = zone_level(qs, z, l, met);
    if (mod && mod <= 4) l = (s32)((f32)l * osk_quest_game_setting_f(qs, gm[mod - 1], def[mod - 1]) + 1e-3f);
    return l < 1 ? 1 : l;
}
u32 osk_quest_encounter_level(OskQuestSys *qs, u32 ref) { return qs ? (u32)osk_q_encounter_level(qs, ref, 1) : 1u; }

/* ---- who it is ---- */
/* The level somebody was met at is kept for it (KV_XSTATE, OSK_QX_MET: level | hour it was last met << 8) as a zone's is
 * for everybody in it: who it is, what it wears and carries all follow from the level, and a man must not turn into another
 * one because the player learnt something. A dead body keeps it for good. */
#define MET_MAX 1024u /* so many are remembered, a quarter of the values at most; the ones not seen for longest go first */
static int met_kept(const OskQuestSys *qs, u32 v, u32 hour) {
    return hour >= v >> 8 && (f32)(hour - (v >> 8)) <= osk_quest_game_setting_f(qs, "iHoursToRespawnCell", 240.f);
}
static void met_prune(OskQuestSys *qs, u32 hour) {
    const u32 max = qs->kv_cap / 4u < MET_MAX ? qs->kv_cap / 4u : MET_MAX;
    u32 n = 0;
#define MET(i) (qs->kv[i].kind == KV_XSTATE && qs->kv[i].b == OSK_QX_MET)
    for (u32 i = osk_q_kv_next(qs, 0, KV_XSTATE); i < qs->kv_cap; i = osk_q_kv_next(qs, i + 1, KV_XSTATE)) n += MET(i);
    if (n < max) return;
    for (u32 age = 240u, dead = 0; n > max * 3u / 4u && dead < 2u; age ? (age /= 2u) : dead++)
        for (u32 i = osk_q_kv_next(qs, 0, KV_XSTATE); i < qs->kv_cap; i = osk_q_kv_next(qs, i + 1, KV_XSTATE)) /* (what is removed leaves its slot to another: the same one again) */
            while (MET(i) && n > max * 3u / 4u && hour - (qs->kv[i].val >> 8) >= age && (dead || !osk_q_ref_dead(qs, qs->kv[i].a)))
                osk_q_kv_remove(qs, KV_XSTATE, qs->kv[i].a, OSK_QX_MET), n--;
#undef MET
}
static s32 level_of(OskQuestSys *qs, u32 actor, int met) {
    const u32 hour = (u32)(qs->game_days * 24.0) & 0xFFFFFFu;
    u32 *k = osk_q_kv(qs, KV_XSTATE, actor, OSK_QX_MET, 0);
    const int kept = k && (met_kept(qs, *k, hour) || osk_q_ref_dead(qs, actor));
    const s32 l = kept ? (s32)(*k & 0xFFu) : osk_q_encounter_level(qs, actor, met);
    if (!met || (kept && *k >> 8 == hour)) return l;
    if (kept) osk_q_encounter_level(qs, actor, 1); /* its zone was visited */
    if (!k) met_prune(qs, hour), k = osk_q_kv(qs, KV_XSTATE, actor, OSK_QX_MET, 1);
    if (k) *k = (u32)(l > 255 ? 255 : l) | hour << 8;
    return l;
}
static u32 mix(u32 h) {
    h ^= h >> 16, h *= 0x7feb352du, h ^= h >> 15, h *= 0x846ca68bu;
    return h ^ h >> 16;
}
/* Whom a levelled list gives at the level: one of its entries of the highest level that is not above it (of any level up to
 * it with "all levels"), its lowest when they all come later; a list in it decides in its turn. */
static u32 list_gives(const OskQuestSys *qs, u32 list, s32 level, u32 seed) {
    for (u32 d = 0; list && d < 10; d++) {
        if (npc_row(qs, list)) return list;
        const OskRecLvl *l = qs->t.lvln ? (const OskRecLvl *)osk_rec_find(qs->t.lvln, list) : NULL;
        const OskLeU32 *e = l && l->entries.count ? (const OskLeU32 *)osk_rec_list(qs->t.lvln, l->entries, 3) : NULL;
        if (!e) return 0;
        u32 top = 0, low = ~0u, n = 0;
        for (u32 i = 0; i < l->entries.count; i++) {
            if (e[3 * i].v <= (u32)level && e[3 * i].v > top) top = e[3 * i].v;
            if (e[3 * i].v < low) low = e[3 * i].v;
        }
        const int none = low > (u32)level, any = (l->flags & 1u) != 0;
#define GIVES(i) (none ? e[3 * (i)].v == low : e[3 * (i)].v <= (u32)level && (any || e[3 * (i)].v == top))
        for (u32 i = 0; i < l->entries.count; i++) n += GIVES(i);
        u32 pick = mix(seed + d * 977u) % n;
        list = 0;
        for (u32 i = 0; i < l->entries.count && !list; i++)
            if (GIVES(i) && !pick--) list = e[3 * i + 1].v;
#undef GIVES
    }
    return 0;
}
/* Each game has other people from its lists, always the same ones: a number drawn when it begins and kept in its saves (none in
 * one from before: as it was). The computer's runs repeat, unless OSK_SEED gives a number. */
void osk_quest_people_seed(OskQuestSys *qs) {
#ifdef OSK_DEVICE
    const u32 v = mix((u32)osk_time_us() ^ 0x9E3779B9u) | 1u;
#else
    const char *e = getenv("OSK_SEED");
    const u32 v = e ? mix((u32)strtoul(e, NULL, 10)) : 0u;
#endif
    u32 *k = v ? osk_q_kv(qs, KV_XSTATE, 0, OSK_QX_SEED, 1) : NULL;
    if (!k) return;
    *k = v;
    qs->rng ^= mix(v) & ~1u;
    memset(qs->entry_memo, 0, sizeof qs->entry_memo);
}
/* The levelled list an NPC_ takes any of its parts from, 0 = it is itself. */
static u32 list_of(const OskQuestSys *qs, u32 base) {
    for (u32 d = 0; d < 8; d++) {
        const OskRecNpc *n = npc_row(qs, base);
        if (!n) return qs->t.lvln && osk_rec_find(qs->t.lvln, base) ? base : 0;
        if (!n->template_form || !n->template_flags) return 0;
        base = n->template_form;
    }
    return 0;
}
static u32 base_of(const OskQuestSys *qs, u32 actor, u32 npc) {
    u32 base = osk_q_ref_base(qs, actor);
    if (!base && qs->wf.actor_base) base = qs->wf.actor_base(qs->wf.user, actor);
    return base ? base : npc;
}
/* The entry of its levelled list an actor is; asked many times a frame (its factions, its aggression...). */
static u32 entry_of(OskQuestSys *qs, u32 actor, u32 base, int met, s32 *level) {
    const u32 list = list_of(qs, base);
    const s32 player = osk_q_actor_level(qs, OSK_PLAYER_REF), day = (s32)qs->game_days;
    struct OskQEntryMemo *m = &qs->entry_memo[mix(actor) % OSK_Q_STATS_MEMO];
    if (!met && m->actor == actor && m->base == base && m->player == player && m->day == day) {
        if (level) *level = m->level;
        return m->entry;
    }
    m->actor = actor, m->base = base, m->player = player, m->day = day;
    m->level = level_of(qs, actor, met);
    const u32 *own = list ? osk_q_kv(qs, KV_XSTATE, 0, OSK_QX_SEED, 0) : NULL;
    m->entry = list ? list_gives(qs, list, m->level, own ? actor ^ *own : actor) : 0;
    if (level) *level = m->level;
    return m->entry;
}
u32 osk_q_entry(const OskQuestSys *cqs, u32 actor, u32 base) {
    OskQuestSys *qs = (OskQuestSys *)cqs; /* (its memory of the last answers) */
    return actor == OSK_PLAYER_REF || !base ? 0 : entry_of(qs, actor, base, 0, NULL);
}
static u32 part_from(const OskQuestSys *qs, u32 base, u32 entry, u32 tpl) {
    const u32 f = osk_q_npc_part_form(qs, base, tpl);
    const OskRecNpc *n = npc_row(qs, f);
    if (n && !(n->template_form && (n->template_flags & tpl))) return f;
    return entry ? osk_q_npc_part_form(qs, entry, tpl) : n ? f : 0;
}
int osk_quest_person(OskQuestSys *qs, u32 actor, u32 npc, int met, OskQuestPerson *o) {
    memset(o, 0, sizeof *o);
    if (!qs || !qs->t.npc || !actor || actor == OSK_PLAYER_REF || !(o->base = base_of(qs, actor, npc))) return 0;
    o->entry = entry_of(qs, actor, o->base, met, &o->level);
    o->traits = part_from(qs, o->base, o->entry, OSK_TPL_TRAITS);
    o->stats = part_from(qs, o->base, o->entry, OSK_TPL_STATS);
    o->ai = part_from(qs, o->base, o->entry, OSK_TPL_AI_DATA);
    o->inventory = part_from(qs, o->base, o->entry, OSK_TPL_INVENTORY);
    o->named = part_from(qs, o->base, o->entry, OSK_TPL_BASE_DATA);
    o->spells = part_from(qs, o->base, o->entry, OSK_TPL_SPELL_LIST);
    return o->traits != 0;
}
void osk_quest_people_follow(OskQuestSys *qs, int on) {
    qs->people = (u8)(on != 0);
    memset(qs->stats_memo, 0, sizeof qs->stats_memo);
    memset(qs->entry_memo, 0, sizeof qs->entry_memo);
}

/* ---- whose stats ---- */
typedef struct Leaves { u32 n, form[LEAVES]; u64 skeleton; } Leaves;
static u64 skeleton_of(const OskQuestSys *qs, const OskRecNpc *n) {
    const OskRecRace *r = n ? race_row(qs, n->race) : NULL;
    return r ? r->skeleton_key[0] : 0;
}
/* The NPC_ holding the stats, from `form` on; *list = the levelled list it ends on instead. */
static u32 stats_walk(const OskQuestSys *qs, u32 form, u32 *list) {
    const u32 f = osk_q_npc_part_form(qs, form, OSK_TPL_STATS);
    const OskRecNpc *n = npc_row(qs, f);
    *list = !n ? form : n->template_form && (n->template_flags & OSK_TPL_STATS) ? n->template_form : 0;
    return n && !*list ? f : 0;
}
/* Everybody a list can give at the level (its lowest entries when they all come later) who is built like the one seen. */
static void leaves(const OskQuestSys *qs, u32 list, s32 level, int depth, Leaves *out) {
    const OskRecLvl *l = qs->t.lvln && depth < 10 ? (const OskRecLvl *)osk_rec_find(qs->t.lvln, list) : NULL;
    const OskLeU32 *e = l && l->entries.count ? (const OskLeU32 *)osk_rec_list(qs->t.lvln, l->entries, 3) : NULL;
    if (!e) return;
    u32 top = 0, low = ~0u;
    for (u32 i = 0; i < l->entries.count; i++) {
        if (e[3 * i].v <= (u32)level && e[3 * i].v > top) top = e[3 * i].v;
        if (e[3 * i].v < low) low = e[3 * i].v;
    }
    const int none = low > (u32)level;
    for (u32 i = 0; i < l->entries.count && out->n < LEAVES; i++) {
        const u32 lv = e[3 * i].v, f = e[3 * i + 1].v;
        if (none ? lv != low : lv > (u32)level || (!(l->flags & 1u) && lv != top)) continue;
        if (!npc_row(qs, f)) { leaves(qs, f, level, depth + 1, out); continue; }
        u32 next;
        const u32 s = stats_walk(qs, f, &next);
        const u64 sk = skeleton_of(qs, osk_q_npc_part(qs, f, OSK_TPL_TRAITS));
        if (out->skeleton && sk && sk != out->skeleton) continue;
        if (s) out->form[out->n++] = s;
        else if (next) leaves(qs, next, level, depth + 1, out);
    }
}
static u32 stats_npc(OskQuestSys *qs, u32 actor, u32 npc, u32 looks, int met) {
    const u32 base = base_of(qs, actor, npc);
    u32 list, l, s;
    if ((s = stats_walk(qs, base, &list)) || actor == OSK_PLAYER_REF) return s ? s : base;
    if (qs->people) { /* what one sees is who it is */
        const u32 e = entry_of(qs, actor, base, met, NULL);
        return e ? osk_q_npc_part_form(qs, e, OSK_TPL_STATS) : osk_q_npc_part_form(qs, base, OSK_TPL_STATS);
    }
    Leaves v;
    v.n = 0, v.skeleton = skeleton_of(qs, npc_row(qs, looks));
    leaves(qs, list, osk_q_encounter_level(qs, actor, met), 0, &v);
    if (v.n) return v.form[mix(actor) % v.n];
    /* nobody like that at this level (the wolf pack's list has come to bears): the one seen, as it is */
    if (npc && (s = stats_walk(qs, npc, &l))) return s;
    if (looks && (s = stats_walk(qs, looks, &l))) return s;
    v.skeleton = 0;
    leaves(qs, list, osk_q_encounter_level(qs, actor, met), 0, &v);
    return v.n ? v.form[mix(actor) % v.n] : osk_q_npc_part_form(qs, base, OSK_TPL_STATS);
}

/* ---- the numbers ---- */
static f32 at_least(f32 v, f32 low) { return v > low ? v : low; }
/* Hands out whole points by weight (TESV.exe 0x561cf0): each gets its weight times what goes round for all; the rest one at
 * a time, the heaviest first (of equal ones the last), none more often than it weighs. What goes over `cap` (0 = none) is
 * shared among the others. */
static void share(s32 *v, const u8 *weight, int n, s32 points, s32 cap) {
    s32 sum = 0, spill = 0;
    u8 at[18], w[18];
    int full = 0, k;
    for (int i = 0; i < n; i++) {
        for (k = 0; k < i && weight[at[k]] > weight[i];) k++;
        memmove(at + k + 1, at + k, (size_t)(i - k));
        at[k] = (u8)i, w[i] = weight[i], sum += w[i];
    }
    if (points <= 0 || sum <= 0) return;
    const s32 round = points / sum;
    s32 left = points - round * sum;
#define GIVE(i, x) do { const s32 x_ = (x); if (x_ > 0) { v[i] += x_; if (cap && v[i] > cap) spill += v[i] - cap, v[i] = cap; full += cap && v[i] >= cap; } } while (0)
    for (k = 0; round && k < n; k++) GIVE(at[k], w[at[k]] * round);
    for (int more = 1; full && spill > 0 && full < n && more;) {
        const s32 each = spill / (n - full);
        more = 0;
        for (k = 0; each && k < n; k++)
            if (w[at[k]] && v[at[k]] < cap) { spill -= each; GIVE(at[k], each); more = 1; }
    }
#undef GIVE
    if (spill > 0) left += spill;
    for (int more = 1; left > 0 && more;) {
        more = 0;
        for (k = 0; k < n && left > 0; k++) {
            const int i = at[k];
            if (!w[i]) continue;
            w[i]--, more = 1;
            if (!cap || v[i] < cap) v[i]++, left--; /* (one at the cap passes its turn) */
        }
    }
}
int osk_q_npc_stats(const OskQuestSys *qs, const OskRecNpc *n, const OskRecRace *race, s32 player_level, OskQuestActorStats *o) {
    if (!n) return 0;
    const OskRecClas *c = qs->t.clas ? (const OskRecClas *)osk_rec_find(qs->t.clas, n->klass) : NULL;
    if (!race) race = race_row(qs, n->race);
    if (!race) { /* (a records.osk without races) what the editor wrote down */
        o->health = (f32)n->health, o->magicka = (f32)n->magicka, o->stamina = (f32)n->stamina;
        o->level = n->acbs_flags & F_PC_LEVEL ? player_level : n->level;
        memcpy(o->skill, n->skill_values, sizeof o->skill);
    } else {
        s32 l = n->level;
        if (n->acbs_flags & F_PC_LEVEL) {
            l = (s32)((f32)player_level * (f32)n->level * 0.001f + 1e-3f);
            if (l < n->calc_min_level) l = n->calc_min_level;
            if (n->calc_max_level && l > n->calc_max_level) l = n->calc_max_level;
            if (l < 1) l = 1;
        }
        o->level = l;
        o->health = race->start_health + (f32)n->health_offset;
        o->magicka = race->start_magicka + (f32)n->magicka_offset;
        o->stamina = race->start_stamina + (f32)n->stamina_offset;
        memcpy(o->skill, n->skill_values, sizeof o->skill);
        if (!(n->acbs_flags & F_AUTO_CALC)) { /* 0x560830 */
            for (int i = 0; i < 18; i++) o->skill[i] = (u8)(o->skill[i] + n->skill_offsets[i] > 255 ? 255 : o->skill[i] + n->skill_offsets[i]);
        } else { /* 0x562d50 */
            const s32 up = l > 1 ? l - 1 : 0;
            s32 v[18];
            o->health += (f32)(s32)((f32)up * osk_quest_game_setting_f(qs, "fNPCHealthLevelBonus", 5.f));
            if (c) {
                const u8 w[3] = {c->health_weight, c->magicka_weight, c->stamina_weight};
                v[0] = v[1] = v[2] = 0;
                share(v, w, 3, up * (s32)osk_quest_game_setting_f(qs, "iAVDhmsLevelUp", 10.f), 0);
                o->health += (f32)v[0], o->magicka += (f32)v[1], o->stamina += (f32)v[2];
            }
            if (n->acbs_flags & F_PC_LEVEL && c) { /* (the record's skills are for the editor's level) */
                for (int i = 0; i < 18; i++) {
                    v[i] = 15;
                    for (int k = 0; k < 7; k++) if (race->skill_boosts[2 * k] == OSK_AV_FIRST_SKILL + i) v[i] += (s8)race->skill_boosts[2 * k + 1];
                }
                share(v, c->skill_weights, 18, up * (s32)osk_quest_game_setting_f(qs, "iAVDSkillsLevelUp", 8.f), 100);
                for (int i = 0; i < 18; i++) o->skill[i] = (u8)(v[i] < 0 ? 0 : v[i] > 255 ? 255 : v[i]);
            }
        }
    }
    if (o->level < 1) o->level = 1;
    o->health = at_least(o->health, 1.f), o->magicka = at_least(o->magicka, 0.f), o->stamina = at_least(o->stamina, 0.f);
    return 1;
}
static int stats_of(OskQuestSys *qs, u32 actor, u32 npc, int met, OskQuestActorStats *out) {
    memset(out, 0, sizeof *out);
    if (!qs || !qs->t.npc || !actor) return 0;
    OskQuestPerson p;
    const u32 looks = qs->people && osk_quest_person(qs, actor, npc, met, &p) ? p.traits : qs->wf.actor_traits_npc && actor != OSK_PLAYER_REF ? qs->wf.actor_traits_npc(qs->wf.user, actor) : 0;
    out->npc = stats_npc(qs, actor, npc, looks, met);
    const OskRecNpc *l = npc_row(qs, looks), *n = npc_row(qs, out->npc);
    return osk_q_npc_stats(qs, n, l ? race_row(qs, l->race) : NULL, actor == OSK_PLAYER_REF ? 1 : osk_q_actor_level(qs, OSK_PLAYER_REF), out);
}
int osk_quest_actor_stats(OskQuestSys *qs, u32 actor, u32 npc, OskQuestActorStats *out) { return stats_of(qs, actor, npc, 1, out); }

/* Conditions ask for a level or an actor value many times a second. */
const OskQuestActorStats *osk_q_stats(OskQuestSys *qs, u32 actor) {
    const s32 player = osk_q_actor_level(qs, OSK_PLAYER_REF);
    struct OskQStatsMemo *m = &qs->stats_memo[mix(actor) % OSK_Q_STATS_MEMO];
    if (m->actor != actor || m->player != player || m->day != (s32)qs->game_days || !m->ok) {
        m->ok = stats_of(qs, actor, 0, 0, &m->s);
        m->actor = actor, m->player = player, m->day = (s32)qs->game_days;
    }
    return m->ok ? &m->s : NULL;
}
int osk_q_stats_av(const OskQuestActorStats *s, int av, f32 *out) {
    switch (av) {
    case OSK_AV_IDX_HEALTH: *out = s->health; return 1;
    case OSK_AV_IDX_MAGICKA: *out = s->magicka; return 1;
    case OSK_AV_IDX_STAMINA: *out = s->stamina; return 1;
    default: break;
    }
    if (!osk_av_is_skill(av)) return 0;
    *out = (f32)s->skill[av - OSK_AV_FIRST_SKILL];
    return 1;
}
