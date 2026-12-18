/* engine/magic runtime: see magic.h (Agent M1). */
#include "magic/magic.h"

#include "core/profile.h"
#include "game/perks.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* ------------------------------------------------------------------ GMST */
void osk_magic_gmst_defaults(OskMagicGmst *g) {
    memset(g, 0, sizeof *g);
    g->skill_cost_base = 0.0025f;
    g->skill_cost_scale = 0.65f;
    g->max_resist = 85.f;
    g->knockback_time = 0.3f;
    g->light_forward = 13.f;
    g->light_side = -28.f;
    g->light_height = -60.f;
    g->magicka_regen_delay = 0.5f;
    g->dual_cost_mult = 2.8f;
    g->dual_effect_mult = 2.2f;
    g->dual_time_mult = 2.2f;
    g->ward_angle = 120.f;
    g->npc_cost_mult = 0.5f;
    g->npc_cost_base = 0.005f;
    g->npc_cost_scale = 0.5f;
}

typedef struct { const char *name; size_t off; } MGmstField;
static const MGmstField kFields[] = {
    {"fMagicCasterPCSkillCostBase", offsetof(OskMagicGmst, skill_cost_base)},
    {"fMagicPCSkillCostScale", offsetof(OskMagicGmst, skill_cost_scale)},
    {"fPlayerMaxResistance", offsetof(OskMagicGmst, max_resist)},
    {"fKnockbackTime", offsetof(OskMagicGmst, knockback_time)},
    {"fMagicLightForwardOffset", offsetof(OskMagicGmst, light_forward)},
    {"fMagicLightSideOffset", offsetof(OskMagicGmst, light_side)},
    {"fMagicLightHeightOffset", offsetof(OskMagicGmst, light_height)},
    {"fDamagedMagickaRegenDelay", offsetof(OskMagicGmst, magicka_regen_delay)},
    {"fMagicDualCastingCostMult", offsetof(OskMagicGmst, dual_cost_mult)},
    {"fMagicDualCastingEffectivenessMult", offsetof(OskMagicGmst, dual_effect_mult)},
    {"fMagicDualCastingTimeMult", offsetof(OskMagicGmst, dual_time_mult)},
    {"fWardAngleForExplosions", offsetof(OskMagicGmst, ward_angle)},
    {"fMagicCasterSkillCostMult", offsetof(OskMagicGmst, npc_cost_mult)},
    {"fMagicCasterSkillCostBase", offsetof(OskMagicGmst, npc_cost_base)},
    {"fMagicSkillCostScale", offsetof(OskMagicGmst, npc_cost_scale)},
};

int osk_magic_gmst_set(OskMagicGmst *g, const char *name, f32 value) {
    for (u32 i = 0; i < sizeof kFields / sizeof kFields[0]; i++)
        if (strcmp(kFields[i].name, name) == 0) {
            *(f32 *)((u8 *)g + kFields[i].off) = value;
            g->loaded++;
            return 1;
        }
    return 0;
}
u32 osk_magic_gmst_count(void) { return (u32)(sizeof kFields / sizeof kFields[0]); }
const char *osk_magic_gmst_name(u32 i) { return i < osk_magic_gmst_count() ? kFields[i].name : NULL; }

/* ------------------------------------------------------------------ formulas */
f32 osk_magic_effect_cost(f32 base_cost, f32 magnitude, f32 duration, int concentration) {
    f32 m = magnitude < 1.f ? 1.f : magnitude;
    f32 d = concentration ? 1.f : (duration / 10.f < 1.f ? 1.f : duration / 10.f);
    return base_cost * powf(m, 1.1f) * powf(d, 1.1f);
}

static int has_perk(const OskMagic *m, u32 perk) {
    return m && perk && m->hooks.has_perk && m->hooks.has_perk(m->hooks.user, perk);
}

void osk_magic_set_school_cost(OskMagic *m, const f32 pct[5]) {
    if (!m) return;
    if (!pct) { memset(m->school_cost_pct, 0, sizeof m->school_cost_pct); return; }
    memcpy(m->school_cost_pct, pct, sizeof m->school_cost_pct);
}

f32 osk_magic_spell_cost(const OskMagic *m, const OskMagicSpell *s, f32 skill) {
    if (!m || !s) return 0.f;
    f32 cost = osk_magic_skill_cost(s->base_cost, skill, &m->gmst);
    cost *= osk_perk_spell_cost_mult(m->hooks.has_perk, m->hooks.user, s->skill, s->min_skill);
    int sidx = s->skill - OSK_AVI_ALTERATION;
    if (sidx >= 0 && sidx < 5) {
        f32 red = m->school_cost_pct[sidx];
        if (red > 100.f) red = 100.f;
        if (red > 0.f) cost *= (1.f - red * 0.01f);
    }
    return cost < 0.f ? 0.f : cost;
}

f32 osk_magic_skill_cost(f32 base_cost, f32 skill, const OskMagicGmst *g) {
    if (skill < 0.f) skill = 0.f;
    f32 x = skill * g->skill_cost_base;
    f32 k = 1.f - (x > 0.f ? powf(x, g->skill_cost_scale) : 0.f);
    if (k < 0.f) k = 0.f;
    return base_cost * k;
}

f32 osk_magic_npc_skill_cost(f32 base_cost, f32 skill, const OskMagicGmst *g) {
    if (skill < 0.f) skill = 0.f;
    const f32 mult = g && g->npc_cost_mult > 0.f ? g->npc_cost_mult : 0.5f;
    const f32 base = g && g->npc_cost_base > 0.f ? g->npc_cost_base : 0.005f;
    const f32 scale = g && g->npc_cost_scale > 0.f ? g->npc_cost_scale : 0.5f;
    f32 x = skill * base;
    f32 k = 1.f - (x > 0.f ? powf(x, scale) : 0.f);
    if (k < 0.f) k = 0.f;
    return base_cost * mult * k;
}

int osk_magic_resist_index(s32 av) {
    switch (av) {
    case 41: return OSK_MAGIC_RES_FIRE;
    case 42: return OSK_MAGIC_RES_SHOCK;
    case 43: return OSK_MAGIC_RES_FROST;
    case 44: return OSK_MAGIC_RES_MAGIC;
    default: return -1;
    }
}

static f32 one_res(f32 r, f32 max) {
    if (r > max) r = max;
    return 1.f - r / 100.f; /* negative resistance (weakness) increases damage */
}

f32 osk_magic_resist_mult(const f32 resist[OSK_MAGIC_RES_COUNT], s32 resist_av, const OskMagicGmst *g) {
    if (!resist) return 1.f;
    int i = osk_magic_resist_index(resist_av);
    f32 k = i >= 0 && i != OSK_MAGIC_RES_MAGIC ? one_res(resist[i], g->max_resist) : 1.f;
    /* magic resistance applies to every hostile spell effect (UESP Skyrim:Magic Resistance; from memory, the page
     * refused automated access on 2026-12-08) */
    return k * one_res(resist[OSK_MAGIC_RES_MAGIC], g->max_resist);
}

/* ------------------------------------------------------------------ helpers */
static f32 dot3(const f32 a[3], const f32 b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void madd(f32 o[3], const f32 a[3], const f32 d[3], f32 t) {
    o[0] = a[0] + d[0] * t, o[1] = a[1] + d[1] * t, o[2] = a[2] + d[2] * t;
}
static int av_index(s32 av) {
    return av == OSK_AVI_HEALTH ? OSK_AV_HEALTH : av == OSK_AVI_MAGICKA ? OSK_AV_MAGICKA : av == OSK_AVI_STAMINA ? OSK_AV_STAMINA : -1;
}

void osk_magic_init(OskMagic *m, const OskMagicHooks *hooks, const OskMagicGmst *g) {
    memset(m, 0, sizeof *m);
    if (hooks) m->hooks = *hooks;
    if (g) m->gmst = *g;
    else osk_magic_gmst_defaults(&m->gmst);
    m->words_known = 1;
    m->dual_sync_hand = -1;
    m->rng = 0x6D2B79F5u;
}

static void stop_loop(OskMagic *m, OskMagicCaster *c) {
    if (c->loop_voice && m->hooks.sound_stop) m->hooks.sound_stop(m->hooks.user, c->loop_voice);
    c->loop_voice = 0;
}

int osk_magic_equip(OskMagic *m, int hand, const OskMagicSpell *s) {
    if (hand < 0 || hand >= OSK_MAGIC_HANDS) return 0;
    if (s) {
        if (s->type == OSK_SPEL_VOICE || s->equip == OSK_EQUP_VOICE) return 0;
        if (s->equip == OSK_EQUP_LEFT_HAND && hand != OSK_MAGIC_HAND_LEFT) return 0;
        if (s->equip == OSK_EQUP_RIGHT_HAND && hand != OSK_MAGIC_HAND_RIGHT) return 0;
    }
    OskMagicCaster *c = &m->hand[hand];
    stop_loop(m, c);
    memset(c, 0, sizeof *c);
    c->spell = s;
    m->dual_cast = 0;
    m->hand[0].dual = m->hand[1].dual = 0;
    m->dual_sync_hand = -1;
    m->dual_sync_t = 0.f;
    return 1;
}

void osk_magic_set_shout(OskMagic *m, const OskMagicShout *shout, u32 words_known) {
    m->shout = shout;
    m->words_known = words_known > 3 ? 3 : words_known; /* T-QUEST5: 0 = no word unlocked (the shout does not fire) */
    m->shout_hold = 0.f;
}

void osk_magic_set_targets(OskMagic *m, const OskCombatCapsule *caps, const u32 *ids, u32 n) {
    if (n > OSK_MAGIC_MAX_TARGETS) n = OSK_MAGIC_MAX_TARGETS;
    memcpy(m->caps, caps, n * sizeof *caps);
    memcpy(m->cap_ids, ids, n * sizeof *ids);
    m->cap_n = n;
}

void osk_magic_cancel(OskMagic *m) {
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        OskMagicCaster *c = &m->hand[h];
        stop_loop(m, c);
        c->state = OSK_MAGIC_ST_IDLE;
        c->want_cast = 0;
        c->dual = 0;
        c->t = c->cast_t = 0.f;
        c->stream_len = 0.f;
        c->beam_flash_t = 0.f;
        c->last_target = 0;
    }
    m->dual_cast = 0;
    m->dual_sync_hand = -1;
    m->dual_sync_t = 0.f;
    m->shout_hold = 0.f;
    m->ward_active = 0;
    m->ward_power = m->ward_max = 0.f;
}

static u32 play(OskMagic *m, u32 sndr, const f32 pos[3], int loop) {
    if (!sndr || !m->hooks.sound) return 0;
    return m->hooks.sound(m->hooks.user, sndr, pos, loop);
}

static void flash(OskMagic *m, const OskMagicSpell *s, const f32 pos[3]) {
    const u8 fx = s->fx;
    if (fx >= OSK_MAGIC_FX_COUNT || (s->art & OSK_MAGIC_ART_ON)) return; /* the app draws the spell's own impact */
    m->flash[fx] = 1;
    memcpy(m->flash_pos[fx], pos, sizeof m->flash_pos[fx]);
}

static f32 dual_eff_mult(const OskMagic *m);
static f32 dual_time_mult(const OskMagic *m);
static f32 dual_cost_mult(const OskMagic *m);

static u32 magic_rand(OskMagic *m) {
    u32 x = m->rng ? m->rng : 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m->rng = x;
    return x;
}

static void emit_special(OskMagic *m, u32 id, OskMagicSpecialKind kind, u32 spell, u32 mgef, u32 assoc,
                         u8 archetype, u8 active, u8 dual, f32 mag, f32 dur, f32 area, const f32 pos[3]) {
    if (!m->hooks.special) return;
    OskMagicSpecialEvent se;
    memset(&se, 0, sizeof se);
    se.kind = kind;
    se.spell = spell;
    se.mgef = mgef;
    se.assoc = assoc;
    se.archetype = archetype;
    se.active = active;
    se.dual = dual;
    se.magnitude = mag;
    se.duration = dur;
    se.area = area;
    if (pos) memcpy(se.pos, pos, sizeof se.pos);
    m->hooks.special(m->hooks.user, id, &se);
}

static OskMagicSpecialKind special_kind_for_arch(u8 arch) {
    switch (arch) {
    case OSK_MGEF_ARCH_SUMMON: return OSK_MSPEC_SUMMON;
    case OSK_MGEF_ARCH_REANIMATE: return OSK_MSPEC_REANIMATE;
    case OSK_MGEF_ARCH_BOUND_WEAPON: return OSK_MSPEC_BOUND_WEAPON;
    case OSK_MGEF_ARCH_PARALYSIS: return OSK_MSPEC_PARALYZE;
    case OSK_MGEF_ARCH_INVISIBILITY: return OSK_MSPEC_INVISIBILITY;
    case OSK_MGEF_ARCH_ETHEREALIZE: return OSK_MSPEC_ETHEREALIZE;
    case OSK_MGEF_ARCH_SOUL_TRAP: return OSK_MSPEC_SOUL_TRAP;
    case OSK_MGEF_ARCH_CALM: case OSK_MGEF_ARCH_DEMORALIZE:
    case OSK_MGEF_ARCH_FRENZY: case OSK_MGEF_ARCH_RALLY: return OSK_MSPEC_ILLUSION;
    case OSK_MGEF_ARCH_TURN_UNDEAD: return OSK_MSPEC_TURN_UNDEAD;
    case OSK_MGEF_ARCH_BANISH: return OSK_MSPEC_BANISH;
    case OSK_MGEF_ARCH_DETECT_LIFE: return OSK_MSPEC_DETECT_LIFE;
    case OSK_MGEF_ARCH_SLOW_TIME: return OSK_MSPEC_SLOW_TIME;
    default: return OSK_MSPEC_NONE;
    }
}

static void end_active_slot(OskMagic *m, OskMagicActive *a) {
    if (a->remaining <= 0.f && a->rate == 0.f && a->kind != OSK_MAGIC_ACT_STATUS) return;
    if (a->kind == OSK_MAGIC_ACT_RECOVER && a->rate != 0.f) {
        int avi = av_index(a->skyrim_av);
        if (avi >= 0 && m->hooks.target) {
            OskMagicTargetInfo ti;
            memset(&ti, 0, sizeof ti);
            if (m->hooks.target(m->hooks.user, a->target, &ti) && ti.av) {
                ti.av->base[avi] -= a->rate;
                if (ti.av->base[avi] < 1.f) ti.av->base[avi] = 1.f;
                if (ti.av->cur[avi] > ti.av->base[avi]) ti.av->cur[avi] = ti.av->base[avi];
            }
        }
        if (m->hooks.av_mod) m->hooks.av_mod(m->hooks.user, a->target, a->skyrim_av, -a->rate);
        a->rate = 0.f;
    } else if (a->kind == OSK_MAGIC_ACT_STATUS) {
        OskMagicSpecialKind sk = special_kind_for_arch(a->archetype);
        if (sk != OSK_MSPEC_NONE)
            emit_special(m, a->target, sk, a->spell, a->mgef, a->assoc, a->archetype, 0, 0, a->rate, 0.f, a->area, NULL);
    }
    a->remaining = 0.f;
}

static f32 mage_armor_mult(const OskMagic *m, const OskMagicTargetInfo *ti, const OskMagicSpell *s, s32 skyrim_av) {
    if (skyrim_av != 39 || s->skill != OSK_AV_ALTERATION) return 1.f; /* AV 39 = DamageResist */
    if (!(ti->type_flags & OSK_MTGT_UNARMORED)) return 1.f;
    static const u32 kMA[3] = {OSK_PERK_MAGE_ARMOR_1, OSK_PERK_MAGE_ARMOR_2, OSK_PERK_MAGE_ARMOR_3};
    const int r = osk_perk_rank_count(m->hooks.has_perk, m->hooks.user, kMA, 3);
    return r >= 3 ? 3.f : r == 2 ? 2.5f : r == 1 ? 2.f : 1.f;
}

f32 osk_magic_ward_absorb_dir(OskMagic *m, f32 incoming_damage, const f32 travel_dir[3], int *ward_broke, f32 *magicka_restored) {
    if (ward_broke) *ward_broke = 0;
    if (magicka_restored) *magicka_restored = 0.f;
    if (!m || !m->ward_active || m->ward_power <= 0.f || incoming_damage <= 0.f) return incoming_damage;
    /* Enforce fWardAngleForExplosions facing cone when incoming direction is supplied. */
    if (travel_dir) {
        f32 hlen = sqrtf(travel_dir[0] * travel_dir[0] + travel_dir[1] * travel_dir[1]);
        if (hlen > 1e-4f) {
            f32 fwd_x = sinf(m->caster_heading), fwd_y = cosf(m->caster_heading);
            /* Incoming spell travels along travel_dir, so direction from player toward source is -travel_dir. */
            f32 dot = (fwd_x * (-travel_dir[0]) + fwd_y * (-travel_dir[1])) / hlen;
            f32 half_deg = (m->gmst.ward_angle > 0.f ? m->gmst.ward_angle : 120.f) * 0.5f;
            if (dot < cosf(half_deg * 0.017453293f)) return incoming_damage;
        }
    }
    if (has_perk(m, OSK_PERK_WARD_ABSORB) && magicka_restored) {
        *magicka_restored = incoming_damage * 0.25f;
    }
    if (incoming_damage <= m->ward_power) {
        m->ward_power -= incoming_damage;
        m->st.ward_blocks++;
        if (m->hooks.skill_use) m->hooks.skill_use(m->hooks.user, OSK_AVI_RESTORATION, incoming_damage);
        return 0.f;
    }
    f32 absorbed = m->ward_power;
    f32 residual = incoming_damage - m->ward_power;
    m->ward_power = 0.f;
    m->ward_active = 0;
    m->ward_broken = 1;
    m->st.ward_breaks++;
    if (m->hooks.skill_use && absorbed > 0.f) m->hooks.skill_use(m->hooks.user, OSK_AVI_RESTORATION, absorbed);
    if (ward_broke) *ward_broke = 1;
    /* Shatter stops active ward casting hands. */
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        if (m->hand[h].spell && m->hand[h].spell->is_ward) {
            stop_loop(m, &m->hand[h]);
            m->hand[h].state = OSK_MAGIC_ST_IDLE;
            m->hand[h].t = 0.f;
        }
    }
    return residual;
}

f32 osk_magic_ward_absorb(OskMagic *m, f32 incoming_damage, int *ward_broke, f32 *magicka_restored) {
    return osk_magic_ward_absorb_dir(m, incoming_damage, NULL, ward_broke, magicka_restored);
}

f32 osk_magic_av_bonus(const OskMagic *m, u32 target, s32 skyrim_av) {
    if (!m) return 0.f;
    f32 sum = 0.f;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        const OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->kind == OSK_MAGIC_ACT_RECOVER && a->target == target && a->skyrim_av == skyrim_av)
            sum += a->rate;
    }
    if (target == 0 && skyrim_av == 39 && m->ward_active) sum += m->ward_power; /* Ward grants armor rating */
    return sum;
}

int osk_magic_has_status(const OskMagic *m, u32 target, u8 archetype) {
    if (!m) return 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        const OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->target == target &&
            ((a->kind == OSK_MAGIC_ACT_STATUS && a->archetype == archetype) ||
             (a->kind == OSK_MAGIC_ACT_CLOAK && archetype == OSK_MGEF_ARCH_CLOAK)))
            return 1;
    }
    return 0;
}

f32 osk_magic_time_scale(const OskMagic *m) {
    if (!m) return 1.f;
    f32 best = 1.f;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        const OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->kind == OSK_MAGIC_ACT_STATUS && a->archetype == OSK_MGEF_ARCH_SLOW_TIME) {
            if (a->rate > 0.f && a->rate < best) best = a->rate;
        }
    }
    return best;
}

void osk_magic_break_invisibility(OskMagic *m, u32 target) {
    if (!m) return;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->target == target && a->kind == OSK_MAGIC_ACT_STATUS &&
            a->archetype == OSK_MGEF_ARCH_INVISIBILITY) {
            end_active_slot(m, a);
        }
    }
}

u32 osk_magic_dispel(OskMagic *m, u32 target, f32 max_mag) {
    if (!m) return 0;
    u32 n = 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        OskMagicActive *a = &m->active[i];
        if (a->remaining <= 0.f || a->target != target) continue;
        if (max_mag > 0.f && fabsf(a->rate) > max_mag) continue;
        end_active_slot(m, a);
        n++;
    }
    return n;
}

static int spell_is_invisibility(const OskMagicSpell *s) {
    for (u32 k = 0; s && k < s->effect_count; k++)
        if (!s->effects[k].skipped && s->effects[k].archetype == OSK_MGEF_ARCH_INVISIBILITY) return 1;
    return 0;
}

/* ------------------------------------------------------------------ effect application */
static OskMagicActive *active_find_or_alloc(OskMagic *m, u32 target, u32 mgef, u8 kind) {
    OskMagicActive *free_slot = NULL;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->target == target && a->mgef == mgef && a->kind == kind) return a;
        if (!free_slot && a->remaining <= 0.f) free_slot = a;
    }
    if (free_slot) memset(free_slot, 0, sizeof *free_slot);
    return free_slot;
}

/* Damage `amount` of AV index `avi` on a target; returns health removed (0 for other AVs) and sets *killed. */
static f32 hurt(OskMagicTargetInfo *ti, int avi, f32 amount, u8 *killed) {
    if (amount <= 0.f || avi < 0) return 0.f;
    f32 before = ti->av->cur[avi];
    f32 after = before - amount;
    if (after < 0.f) after = 0.f;
    if (avi == OSK_AV_HEALTH && ti->essential && after < 1.f) after = before < 1.f ? before : 1.f;
    ti->av->cur[avi] = after;
    if (ti->av->delay[avi] < 0.5f) ti->av->delay[avi] = 0.5f; /* fDamaged<AV>RegenDelay (combat GMST default) */
    if (avi == OSK_AV_HEALTH && before > 0.f && after <= 0.f && killed) *killed = 1;
    return avi == OSK_AV_HEALTH ? before - after : 0.f;
}
static f32 heal(OskMagicTargetInfo *ti, int avi, f32 amount) {
    if (amount <= 0.f || avi < 0) return 0.f;
    f32 before = ti->av->cur[avi], after = before + amount;
    if (after > ti->av->base[avi]) after = ti->av->base[avi];
    ti->av->cur[avi] = after;
    return after - before;
}

u32 osk_magic_apply_spell_from(OskMagic *m, const OskMagicSpell *s, u32 caster_id, u32 id, f32 scale,
                               const f32 pos[3], const f32 dir[3], int first) {
    if (!s || !m->hooks.target) return 0;
    OskMagicTargetInfo ti;
    memset(&ti, 0, sizeof ti);
    if (!m->hooks.target(m->hooks.user, id, &ti) || !ti.av || ti.dead) return 0;
    const int caster_is_player = (caster_id == 0);

    /* Etherealize immunity against hostile spells. */
    int any_hostile = 0;
    for (u32 k = 0; k < s->effect_count; k++)
        if (!s->effects[k].skipped && (s->effects[k].flags & OSK_MGEF_F_HOSTILE)) any_hostile = 1;
    if (any_hostile && osk_magic_has_status(m, id, OSK_MGEF_ARCH_ETHEREALIZE)) return 0;

    /* Spell Absorption (AV AbsorbChance): negate incoming spell and restore Magicka by unreduced base_cost. */
    if (s->delivery != OSK_DELIVERY_SELF && !(s->flags & OSK_SPEL_F_NO_ABSORB) && ti.absorb_chance > 0.f) {
        f32 chance = ti.absorb_chance > 100.f ? 100.f : ti.absorb_chance;
        if (chance >= 100.f || (f32)(magic_rand(m) % 10000u) * 0.01f < chance) {
            f32 mp_gain = heal(&ti, OSK_AV_MAGICKA, s->base_cost > 0.f ? s->base_cost : 10.f);
            m->st.absorbed++;
            if (m->hooks.hit) {
                OskMagicHitEvent aev;
                memset(&aev, 0, sizeof aev);
                aev.spell = s->form_id;
                aev.first = (u8)first;
                aev.absorbed = 1;
                aev.restored = mp_gain;
                if (pos) memcpy(aev.pos, pos, sizeof aev.pos);
                m->hooks.hit(m->hooks.user, id, &aev);
            }
            return 0;
        }
    }

    if (first && m->hooks.effect)
        for (u32 k = 0; k < s->effect_count; k++)
            if (!s->effects[k].skipped) m->hooks.effect(m->hooks.user, id, s->form_id, s->effects[k].mgef);
    OskMagicHitEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.spell = s->form_id;
    ev.first = (u8)first;
    if (pos) memcpy(ev.pos, pos, sizeof ev.pos);
    const u8 is_dual = scale > 1.5f ? 1 : 0;
    u32 applied = 0;
    for (u32 k = 0; k < s->effect_count; k++) {
        const OskMagicEffect *e = &s->effects[k];
        if (e->skipped) { m->st.effects_skipped++; continue; }
        const int fire_forget = s->cast_type != OSK_CAST_CONCENTRATION;
        /* Only apply player perks when the caster is the player (never when an enemy casts at the player!). */
        const f32 dur_mult = (caster_is_player && s->skill == OSK_AV_ALTERATION && has_perk(m, OSK_PERK_STABILITY)) ? 1.5f : 1.f;
        switch (e->archetype) {
        case OSK_MGEF_ARCH_VALUE_MOD:
        case OSK_MGEF_ARCH_PEAK_VALUE_MOD:
        case OSK_MGEF_ARCH_DUAL_VALUE_MOD:
        case OSK_MGEF_ARCH_ABSORB: {
            const int avi = av_index(e->av);
            const int avi2 = e->archetype == OSK_MGEF_ARCH_DUAL_VALUE_MOD ? av_index(e->second_av) : -1;
            const int is_recover = (e->flags & OSK_MGEF_F_RECOVER) != 0;
            /* Recover (Armor Flesh, Fortify AV, Weakness/Drain) OR non-vital AV (DamageResist, Resist*, SpeedMult, etc.) */
            if (is_recover || (avi < 0 && e->av >= 0)) {
                if (e->av < 0) { m->st.unsupported++; continue; }
                const int det = (e->flags & OSK_MGEF_F_DETRIMENTAL) != 0;
                /* Dual-casting Flesh/Fortify/duration-based spells scales duration by fMagicDualCastingTimeMult (2.2x), NOT magnitude. */
                const int dual_dur = is_dual && fire_forget && e->duration > 0.f && !det;
                f32 mag = e->magnitude * ((fire_forget && !dual_dur) ? scale : 1.f);
                if (!det && caster_is_player) mag *= mage_armor_mult(m, &ti, s, e->av);
                const f32 delta = det ? -mag : mag;
                const f32 base_dur = e->duration > 0.f ? e->duration : (fire_forget ? 60.f : 0.25f);
                OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_RECOVER);
                if (a) {
                    if (a->remaining > 0.f && a->rate != 0.f) end_active_slot(m, a); /* reverse old before refresh */
                    a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_RECOVER;
                    a->av = (u8)(avi < 0 ? 255 : avi), a->second_av = 255;
                    a->skyrim_av = e->av;
                    a->archetype = e->archetype;
                    a->rate = delta;
                    a->remaining = base_dur * dur_mult * (dual_dur ? dual_time_mult(m) : 1.f);
                    a->hostile = (u8)((e->flags & OSK_MGEF_F_HOSTILE) != 0);
                    if (avi >= 0) {
                        ti.av->base[avi] += delta;
                        if (ti.av->base[avi] < 1.f) ti.av->base[avi] = 1.f;
                        if (delta > 0.f) ti.av->cur[avi] += delta;
                        if (ti.av->cur[avi] > ti.av->base[avi]) ti.av->cur[avi] = ti.av->base[avi];
                    }
                    if (m->hooks.av_mod) m->hooks.av_mod(m->hooks.user, id, e->av, delta);
                }
                if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
                if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
                applied++;
                break;
            }
            if (avi < 0) { m->st.unsupported++; continue; }
            if (e->flags & OSK_MGEF_F_DETRIMENTAL) {
                f32 mult = (s->flags & OSK_SPEL_F_IGNORE_RESIST) ? 1.f : osk_magic_resist_mult(ti.resist, e->resist_av, &m->gmst);
                const f32 elem_mult = caster_is_player ? osk_perk_element_mult(m->hooks.has_perk, m->hooks.user, e->resist_av) : 1.f;
                if (fire_forget && e->duration > 0.f && e->archetype != OSK_MGEF_ARCH_ABSORB) { /* damage over time */
                    OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_VALUE);
                    if (a) {
                        a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_VALUE;
                        a->av = (u8)avi, a->second_av = (u8)(avi2 < 0 ? 255 : avi2), a->second_w = e->second_av_weight;
                        a->rate = -e->magnitude * scale * elem_mult * mult, a->remaining = e->duration * dur_mult;
                        a->hostile = (u8)((e->flags & OSK_MGEF_F_HOSTILE) != 0);
                    }
                } else {
                    f32 amt = e->magnitude * scale * elem_mult * mult;
                    if (id == 0 && (e->flags & OSK_MGEF_F_HOSTILE) && m->ward_active && m->ward_power > 0.f) {
                        int wb = 0;
                        f32 ward_mp = 0.f;
                        amt = osk_magic_ward_absorb_dir(m, amt, dir, &wb, &ward_mp);
                        if (wb) {
                            ev.ward_broke = 1;
                            if (ev.magnitude < 1.2f) ev.magnitude = 1.2f; /* ward shatter staggers the caster */
                        }
                        if (ward_mp > 0.f) heal(&ti, OSK_AV_MAGICKA, ward_mp);
                    }
                    f32 dealt_hp = hurt(&ti, avi, amt, &ev.killed);
                    ev.damage += dealt_hp;
                    if (avi2 >= 0) hurt(&ti, avi2, amt * e->second_av_weight, NULL);
                    /* Absorb archetype: restore caster's matching AV (Health/Magicka/Stamina) by absorbed amount. */
                    if (e->archetype == OSK_MGEF_ARCH_ABSORB && id != caster_id && amt > 0.f) {
                        OskMagicTargetInfo caster_ti;
                        memset(&caster_ti, 0, sizeof caster_ti);
                        if (m->hooks.target(m->hooks.user, caster_id, &caster_ti) && caster_ti.av && !caster_ti.dead) {
                            f32 absorbed_amt = (avi == OSK_AV_HEALTH) ? dealt_hp : amt;
                            f32 restored = heal(&caster_ti, avi, absorbed_amt);
                            ev.restored += restored;
                            if (avi == OSK_AV_HEALTH) m->st.healed += restored;
                        }
                    }
                    if (e->taper_weight > 0.f && e->taper_duration > 0.f && amt > 0.f) { /* lingering "burn" */
                        OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_TAPER);
                        if (a) {
                            a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_TAPER;
                            a->av = (u8)avi, a->second_av = 255;
                            a->rate += amt * e->taper_weight;
                            a->remaining = e->taper_duration;
                            a->hostile = 1;
                        }
                    }
                    m->st.damage_dealt += amt;
                }
            } else {
                const f32 rest_bless = (caster_is_player && s->skill == OSK_AV_RESTORATION && m->restoration_mag_pct != 0.f)
                                           ? (1.f + m->restoration_mag_pct * 0.01f) : 1.f;
                const f32 heal_mult = ((caster_is_player && avi == OSK_AV_HEALTH && s->skill == OSK_AV_RESTORATION &&
                                        has_perk(m, OSK_PERK_REGENERATION)) ? 1.5f : 1.f) * rest_bless;
                if (fire_forget && e->duration > 0.f) {
                    OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_VALUE);
                    if (a) {
                        a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_VALUE;
                        a->av = (u8)avi, a->second_av = 255, a->rate = e->magnitude * scale * heal_mult, a->remaining = e->duration * dur_mult;
                    }
                } else {
                    const f32 raw = e->magnitude * scale * heal_mult;
                    f32 h = heal(&ti, avi, raw);
                    ev.restored += h;
                    if (avi == OSK_AV_HEALTH) {
                        m->st.healed += h;
                        /* Respite perk: healing spells also restore Stamina by the same amount. */
                        if (caster_is_player && s->skill == OSK_AV_RESTORATION && has_perk(m, OSK_PERK_RESPITE))
                            heal(&ti, OSK_AV_STAMINA, raw);
                    }
                }
            }
            if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_LIGHT: {
            OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_LIGHT);
            if (a) {
                const f32 base_dur = e->duration > 0.f ? e->duration : 60.f;
                a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_LIGHT;
                a->av = a->second_av = 255;
                a->remaining = base_dur * (scale > 1.01f ? scale : 1.f) * dur_mult;
                a->light = s->effect_light;
                if (id == 0) m->light_pos[0] = m->light_pos[1] = m->light_pos[2] = -1e9f; /* orb snaps next update */
            }
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_STAGGER: {
            ev.magnitude = e->magnitude > ev.magnitude ? e->magnitude : ev.magnitude;
            if (dir) { /* knockback: magnitude * PROJ impact force * 8 units/s, horizontal, for fKnockbackTime */
                f32 h = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
                f32 v = e->magnitude * (s->proj.impact_force > 0.f ? s->proj.impact_force : 10.f) * 8.f;
                if (h > 1e-4f) ev.push[0] = dir[0] / h * v, ev.push[1] = dir[1] / h * v;
            }
            if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
            ev.archetype = OSK_MGEF_ARCH_STAGGER;
            if (!ev.mgef) ev.mgef = e->mgef;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_ACCUMULATE_MAGNITUDE: { /* Functional Wards: build protective ward pool up to magnitude */
            const f32 max_w = e->magnitude > 0.f ? e->magnitude * (is_dual ? dual_eff_mult(m) : 1.f) : 40.f;
            if (id == 0) {
                m->ward_active = 1;
                if (max_w > m->ward_max) m->ward_max = max_w;
                /* Accumulate to full strength in ~0.5s while held; scale = dt for concentration. */
                f32 step = max_w * 2.0f * (scale > 0.f ? scale : 0.033f);
                m->ward_power += step;
                if (m->ward_power > m->ward_max) m->ward_power = m->ward_max;
            }
            ev.magnitude = m->ward_power;
            ev.archetype = OSK_MGEF_ARCH_ACCUMULATE_MAGNITUDE;
            if (!ev.mgef) ev.mgef = e->mgef;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_CLOAK: {
            OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_CLOAK);
            if (a) {
                const f32 base_dur = e->duration > 0.f ? e->duration : 60.f;
                a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->assoc = e->assoc;
                a->kind = OSK_MAGIC_ACT_CLOAK;
                a->archetype = OSK_MGEF_ARCH_CLOAK;
                a->av = OSK_AV_HEALTH, a->second_av = 255;
                a->resist_av = e->resist_av;
                a->rate = (e->magnitude > 0.f ? e->magnitude : 8.f) * (is_dual ? dual_eff_mult(m) : 1.f);
                a->area = e->area > 0 ? (f32)e->area * 24.f : 256.f;
                a->remaining = base_dur * dur_mult;
                a->hostile = 1;
            }
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_PARALYSIS:
        case OSK_MGEF_ARCH_INVISIBILITY:
        case OSK_MGEF_ARCH_ETHEREALIZE:
        case OSK_MGEF_ARCH_SOUL_TRAP:
        case OSK_MGEF_ARCH_DETECT_LIFE:
        case OSK_MGEF_ARCH_SLOW_TIME: {
            const f32 base_dur = e->duration > 0.f ? e->duration : (e->archetype == OSK_MGEF_ARCH_PARALYSIS ? 5.f : 30.f);
            const f32 final_dur = base_dur * dur_mult * (fire_forget && scale > 1.01f ? scale : 1.f);
            const f32 val = (e->archetype == OSK_MGEF_ARCH_SLOW_TIME)
                                ? (e->magnitude > 0.f && e->magnitude < 1.f ? e->magnitude : 0.25f)
                                : e->magnitude;
            OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_STATUS);
            if (a) {
                a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->assoc = e->assoc;
                a->kind = OSK_MAGIC_ACT_STATUS;
                a->archetype = e->archetype;
                a->av = a->second_av = 255;
                a->rate = val;
                a->area = (f32)e->area;
                a->remaining = final_dur;
                a->hostile = (u8)((e->flags & OSK_MGEF_F_HOSTILE) != 0);
            }
            emit_special(m, id, special_kind_for_arch(e->archetype), s->form_id, e->mgef, e->assoc, e->archetype, 1,
                         is_dual, val, final_dur, (f32)e->area, pos);
            if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_SUMMON:
        case OSK_MGEF_ARCH_REANIMATE:
        case OSK_MGEF_ARCH_BOUND_WEAPON: {
            const f32 base_dur = e->duration > 0.f ? e->duration : 60.f;
            f32 mult = fire_forget && scale > 1.01f ? scale : 1.f;
            if (caster_is_player && e->archetype == OSK_MGEF_ARCH_SUMMON && has_perk(m, OSK_PERK_ATROMANCY)) mult *= 2.f;
            const f32 final_dur = base_dur * mult;
            OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_STATUS);
            if (a) {
                a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->assoc = e->assoc;
                a->kind = OSK_MAGIC_ACT_STATUS;
                a->archetype = e->archetype;
                a->av = a->second_av = 255;
                a->rate = e->magnitude;
                a->remaining = final_dur;
            }
            emit_special(m, id, special_kind_for_arch(e->archetype), s->form_id, e->mgef, e->assoc, e->archetype, 1,
                         is_dual, e->magnitude * (fire_forget ? scale : 1.f), final_dur, (f32)e->area, pos);
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_CALM:
        case OSK_MGEF_ARCH_DEMORALIZE:
        case OSK_MGEF_ARCH_FRENZY:
        case OSK_MGEF_ARCH_RALLY:
        case OSK_MGEF_ARCH_TURN_UNDEAD:
        case OSK_MGEF_ARCH_BANISH: {
            f32 ill_bless = (caster_is_player && s->skill == OSK_AV_ILLUSION && m->illusion_mag_pct != 0.f)
                                ? (1.f + m->illusion_mag_pct * 0.01f) : 1.f;
            const f32 max_lv = (e->magnitude > 0.f ? e->magnitude : 6.f) * (fire_forget ? scale : 1.f) * ill_bless;
            const f32 tgt_lv = ti.level > 0.f ? ti.level : 1.f;
            int type_ok = 1;
            if (ti.type_flags & OSK_MTGT_TYPED) {
                if (e->archetype == OSK_MGEF_ARCH_TURN_UNDEAD && !(ti.type_flags & OSK_MTGT_UNDEAD)) type_ok = 0;
                if (e->archetype == OSK_MGEF_ARCH_BANISH && !(ti.type_flags & OSK_MTGT_SUMMONED)) type_ok = 0;
            }
            if (type_ok && tgt_lv <= max_lv) {
                const f32 final_dur = (e->duration > 0.f ? e->duration : 30.f) * dur_mult;
                if (e->archetype != OSK_MGEF_ARCH_BANISH) {
                    OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_STATUS);
                    if (a) {
                        a->target = id, a->spell = s->form_id, a->mgef = e->mgef;
                        a->kind = OSK_MAGIC_ACT_STATUS;
                        a->archetype = e->archetype;
                        a->av = a->second_av = 255;
                        a->rate = max_lv;
                        a->remaining = final_dur;
                        a->hostile = (u8)((e->flags & OSK_MGEF_F_HOSTILE) != 0);
                    }
                }
                emit_special(m, id, special_kind_for_arch(e->archetype), s->form_id, e->mgef, e->assoc, e->archetype, 1,
                             is_dual, max_lv, final_dur, (f32)e->area, pos);
                if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
                if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
                applied++;
            } else {
                ev.resisted = 1;
            }
            break;
        }
        case OSK_MGEF_ARCH_DISPEL: {
            osk_magic_dispel(m, id, e->magnitude);
            emit_special(m, id, OSK_MSPEC_DISPEL, s->form_id, e->mgef, 0, e->archetype, 1, is_dual, e->magnitude, 0.f, 0.f, pos);
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_CURE_DISEASE:
        case OSK_MGEF_ARCH_CURE_POISON:
        case OSK_MGEF_ARCH_CURE_PARALYSIS: {
            if (e->archetype == OSK_MGEF_ARCH_CURE_PARALYSIS) {
                for (u32 ai = 0; ai < OSK_MAGIC_MAX_ACTIVE; ai++)
                    if (m->active[ai].remaining > 0.f && m->active[ai].target == id &&
                        m->active[ai].archetype == OSK_MGEF_ARCH_PARALYSIS)
                        end_active_slot(m, &m->active[ai]);
            }
            emit_special(m, id, OSK_MSPEC_CURE, s->form_id, e->mgef, 0, e->archetype, 1, is_dual, e->magnitude, 0.f, 0.f, pos);
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_SPAWN_HAZARD: {
            emit_special(m, id, OSK_MSPEC_HAZARD, s->form_id, e->mgef, e->assoc, e->archetype, 1, is_dual,
                         e->magnitude * scale, e->duration, (f32)e->area, pos);
            if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_SCRIPT: {
            emit_special(m, id, OSK_MSPEC_SCRIPT, s->form_id, e->mgef, e->assoc, e->archetype, 1, is_dual,
                         e->magnitude * scale, e->duration, (f32)e->area, pos);
            if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        default: m->st.unsupported++; break;
        }
    }
    /* Impact perk: dual-cast Destruction spells stagger hostile targets on impact. */
    if (caster_is_player && applied && id != 0 && ev.hostile && ev.damage > 0.f && s->skill == OSK_AV_DESTRUCTION &&
        s->cast_type == OSK_CAST_FIRE_AND_FORGET && scale > 1.5f && has_perk(m, OSK_PERK_IMPACT)) {
        ev.archetype = OSK_MGEF_ARCH_STAGGER;
        if (ev.magnitude < 0.5f) ev.magnitude = 0.5f;
    }
    /* Restoration XP: award on actual healing (ev.restored > 0) or hitting a valid non-player target (e.g. Turn Undead). */
    if (caster_is_player && applied && m->hooks.skill_use && s->skill == OSK_AVI_RESTORATION && !s->is_ward) {
        if (ev.restored > 0.f || (id != 0 && !ev.resisted)) {
            const f32 xp_s = s->cast_type == OSK_CAST_CONCENTRATION
                                 ? (is_dual ? scale * dual_cost_mult(m) / dual_eff_mult(m) : scale)
                                 : (is_dual ? dual_cost_mult(m) : 1.f);
            m->hooks.skill_use(m->hooks.user, s->skill, s->base_cost * xp_s);
        }
    }
    m->st.effects_applied += applied;
    if (applied && m->hooks.hit) m->hooks.hit(m->hooks.user, id, &ev);
    return applied;
}

u32 osk_magic_apply_spell(OskMagic *m, const OskMagicSpell *s, u32 id, f32 scale, const f32 pos[3], const f32 dir[3],
                          int first) {
    u32 inferred_caster = 0;
    if (id == 0 && s && s->delivery != OSK_DELIVERY_SELF) {
        for (u32 k = 0; k < s->effect_count; k++)
            if (!s->effects[k].skipped && (s->effects[k].flags & OSK_MGEF_F_HOSTILE)) { inferred_caster = 1u; break; }
    }
    return osk_magic_apply_spell_from(m, s, inferred_caster, id, scale, pos, dir, first);
}

/* ------------------------------------------------------------------ targeting */
/* Nearest capsule touched by the segment origin + dir * [0, range] with radius r; static world occludes. */
static int ray_target(const OskMagic *m, const f32 o[3], const f32 dir[3], f32 range, f32 r, f32 *dist) {
    f32 b[3];
    madd(b, o, dir, range);
    int best = -1;
    f32 bd = range;
    for (u32 i = 0; i < m->cap_n; i++) {
        const OskCombatCapsule *c = &m->caps[i];
        f32 q0[3] = {c->feet[0], c->feet[1], c->feet[2] + c->radius};
        f32 q1[3] = {c->feet[0], c->feet[1], c->feet[2] + (c->height > 2.f * c->radius ? c->height - c->radius : c->radius)};
        f32 s, t;
        f32 d2 = osk_combat_seg_seg_dist2(o, b, q0, q1, &s, &t);
        f32 rr = r + c->radius;
        if (d2 > rr * rr) continue;
        f32 along = s * range;
        if (along < bd) bd = along, best = (int)i;
    }
    if (best >= 0 && m->hooks.raycast) {
        f32 t;
        if (m->hooks.raycast(m->hooks.user, o, dir, bd, &t) && t < bd - 8.f) { *dist = t; return -2; } /* blocked */
    }
    if (best < 0 && m->hooks.raycast) {
        f32 t;
        if (m->hooks.raycast(m->hooks.user, o, dir, range, &t)) { *dist = t; return -2; }
    }
    *dist = bd;
    return best;
}

/* magicka spent casting: regen pauses fDamagedMagickaRegenDelay (Skyrim.esm 0.5 s) */
static void drain(OskActorValues *av, f32 amount, const OskMagicGmst *g) {
    av->cur[OSK_AV_MAGICKA] -= amount;
    if (av->cur[OSK_AV_MAGICKA] < 0.f) av->cur[OSK_AV_MAGICKA] = 0.f;
    if (av->delay[OSK_AV_MAGICKA] < g->magicka_regen_delay) av->delay[OSK_AV_MAGICKA] = g->magicka_regen_delay;
}

static f32 skill_of(const OskMagicSpell *s, const OskMagicFrameIn *in) {
    int i = s->skill - OSK_AVI_ALTERATION;
    return i >= 0 && i < 5 ? in->skill[i] : 0.f;
}

static void spawn_projectile_ex(OskMagic *m, const OskMagicSpell *s, const f32 o[3], const f32 dir[3], int wave, int dual) {
    OskMagicProjectile *p = NULL;
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ && !p; i++)
        if (!m->proj[i].live) p = &m->proj[i];
    if (!p) { /* pool full: recycle the oldest */
        p = &m->proj[0];
        for (u32 i = 1; i < OSK_MAGIC_MAX_PROJ; i++)
            if (m->proj[i].age > p->age) p = &m->proj[i];
    }
    memset(p, 0, sizeof *p);
    p->spell = s;
    p->live = 1;
    p->kind = (u8)wave;
    p->fx = s->fx;
    p->dual = (u8)(dual != 0);
    memcpy(p->pos, o, sizeof p->pos);
    memcpy(p->origin, o, sizeof p->origin);
    memcpy(p->dir, dir, sizeof p->dir);
    f32 v = s->proj.speed > 0.f ? s->proj.speed : 1500.f;
    madd(p->vel, (f32[3]){0, 0, 0}, dir, v);
    p->range = s->proj.range > 0.f ? s->proj.range : 4096.f;
    if (!wave && p->range > 6000.f) p->range = 6000.f; /* slice budget: missiles live <= 6000 units */
    m->st.projectiles_fired++;
    play(m, s->proj.sound, o, 0);
}
static void spawn_projectile(OskMagic *m, const OskMagicSpell *s, const f32 o[3], const f32 dir[3], int wave) {
    spawn_projectile_ex(m, s, o, dir, wave, 0);
}

#define DUAL_SYNC_WINDOW 0.15f /* Skyrim dual-cast simultaneous press window */

static f32 dual_cost_mult(const OskMagic *m) { return m->gmst.dual_cost_mult > 0.f ? m->gmst.dual_cost_mult : 2.8f; }
static f32 dual_eff_mult(const OskMagic *m) { return m->gmst.dual_effect_mult > 0.f ? m->gmst.dual_effect_mult : 2.2f; }
static f32 dual_time_mult(const OskMagic *m) { return m->gmst.dual_time_mult > 0.f ? m->gmst.dual_time_mult : 2.2f; }

static int magic_in_combat_or_near_target(const OskMagic *m) {
    if (m->in_combat) return 1;
    for (u32 i = 0; i < m->cap_n; i++) {
        f32 dx = m->caps[i].feet[0] - m->caster_pos[0];
        f32 dy = m->caps[i].feet[1] - m->caster_pos[1];
        f32 dz = m->caps[i].feet[2] - m->caster_pos[2];
        if (dx * dx + dy * dy + dz * dz <= 2048.f * 2048.f) return 1;
    }
    return 0;
}

static void award_target_hit_xp(OskMagic *m, const OskMagicSpell *s, f32 xp_scale) {
    if (!m->hooks.skill_use || !s || s->skill < OSK_AVI_ALTERATION || s->skill > OSK_AVI_RESTORATION) return;
    if (s->skill == OSK_AVI_RESTORATION) return; /* Restoration XP awarded on actual heal/ward/turn inside apply_spell/ward_absorb */
    m->hooks.skill_use(m->hooks.user, s->skill, s->base_cost * xp_scale);
}

static void award_self_or_loc_xp(OskMagic *m, const OskMagicSpell *s, f32 xp_scale) {
    if (!m->hooks.skill_use || !s || s->skill < OSK_AVI_ALTERATION || s->skill > OSK_AVI_RESTORATION) return;
    if (s->skill == OSK_AV_DESTRUCTION || s->skill == OSK_AVI_RESTORATION) return;
    if ((s->skill == OSK_AVI_ALTERATION || s->skill == OSK_AV_CONJURATION) && !magic_in_combat_or_near_target(m)) return;
    m->hooks.skill_use(m->hooks.user, s->skill, s->base_cost * xp_scale);
}

/* Fire-and-forget release (single or dual). */
static void cast_release_ex(OskMagic *m, OskMagicCaster *c, const OskMagicFrameIn *in, const f32 origin[3],
                            const f32 dir[3], int dual) {
    const OskMagicSpell *s = c->spell;
    const f32 eff_mult = dual ? dual_eff_mult(m) : 1.f;
    const f32 xp_mult = dual ? dual_cost_mult(m) : 1.f;
    const f32 cost = osk_magic_spell_cost(m, s, skill_of(s, in)) * xp_mult;
    if (in->caster_av) drain(in->caster_av, cost, &m->gmst);
    play(m, s->sounds[OSK_MGEF_SND_RELEASE], origin, 0);
    c->casts++;
    m->st.casts++;
    if (m->hooks.cast) m->hooks.cast(m->hooks.user, s->form_id); /* T-QUEST5 */
    if (!spell_is_invisibility(s)) osk_magic_break_invisibility(m, 0);
    if (s->delivery == OSK_DELIVERY_SELF) {
        if (osk_magic_apply_spell_from(m, s, 0, 0, eff_mult, in->caster_pos, NULL, 1))
            award_self_or_loc_xp(m, s, xp_mult);
        flash(m, s, origin);
        return;
    }
    u16 t = s->proj.form ? s->proj.type : 0;
    if (t & (OSK_PROJ_MISSILE | OSK_PROJ_LOBBER | OSK_PROJ_ARROW) || s->delivery == OSK_DELIVERY_TARGET_LOCATION) {
        spawn_projectile_ex(m, s, origin, dir, 0, dual);
    } else if (t & OSK_PROJ_CONE) {
        spawn_projectile_ex(m, s, origin, dir, 1, dual);
    } else { /* beam / flame / target actor / contact: hitscan */
        f32 range = s->delivery == OSK_DELIVERY_CONTACT ? 192.f : (s->proj.range > 0.f ? s->proj.range : 2048.f), d;
        int i = ray_target(m, origin, dir, range, s->proj.radius > 0.f ? s->proj.radius : 10.f, &d);
        if (i >= 0) {
            f32 hp[3];
            madd(hp, origin, dir, d);
            if (osk_magic_apply_spell_from(m, s, 0, m->cap_ids[i], eff_mult, hp, dir, 1))
                award_target_hit_xp(m, s, xp_mult);
            flash(m, s, hp);
        }
        c->stream_len = d;
        if (t & OSK_PROJ_BEAM) { /* Lightning Bolt / Chain Lightning: keep visible crackling bolt for 0.22 s */
            c->beam_flash_t = 0.22f;
            c->beam_flash_len = d > 1.f ? d : range;
            c->beam_flash_dual = (u8)(dual != 0);
            memcpy(c->beam_flash_origin, origin, sizeof c->beam_flash_origin);
            memcpy(c->beam_flash_dir, dir, sizeof c->beam_flash_dir);
        }
    }
}

/* One concentration frame (single or dual). */
static void cast_concentrate_ex(OskMagic *m, OskMagicCaster *c, const OskMagicFrameIn *in, const f32 origin[3],
                                const f32 dir[3], int dual) {
    const OskMagicSpell *s = c->spell;
    const f32 eff_scale = in->dt * (dual ? dual_eff_mult(m) : 1.f);
    const f32 xp_scale = in->dt * (dual ? dual_cost_mult(m) : 1.f);
    if (m->hooks.cast && c->cast_t <= in->dt) m->hooks.cast(m->hooks.user, s->form_id); /* T-QUEST5: first frame */
    if (!spell_is_invisibility(s)) osk_magic_break_invisibility(m, 0);
    if (s->delivery == OSK_DELIVERY_SELF) {
        if (osk_magic_apply_spell_from(m, s, 0, 0, eff_scale, in->caster_pos, NULL, c->cast_t <= in->dt))
            award_self_or_loc_xp(m, s, xp_scale);
        return;
    }
    u16 t = s->proj.form ? s->proj.type : 0;
    f32 range = s->delivery == OSK_DELIVERY_CONTACT ? 192.f : (s->proj.range > 0.f ? s->proj.range : 1024.f);
    /* flames: a widening stream ([ASSUMED] radius + 24 units); beams: the projectile radius */
    f32 r = (s->proj.radius > 0.f ? s->proj.radius : 10.f) + ((t & OSK_PROJ_FLAME) ? 24.f : 0.f) + (dual ? 8.f : 0.f);
    f32 d;
    int i = ray_target(m, origin, dir, range, r, &d);
    c->stream_len = d;
    if (i >= 0) {
        f32 hp[3];
        madd(hp, origin, dir, d);
        u32 id = m->cap_ids[i];
        if (osk_magic_apply_spell_from(m, s, 0, id, eff_scale, hp, dir, id != c->last_target))
            award_target_hit_xp(m, s, xp_scale);
        if (id != c->last_target) flash(m, s, hp);
        c->last_target = id;
    } else {
        c->last_target = 0;
    }
}

static void aim_from(const f32 origin[3], const OskMagicFrameIn *in, f32 out_dir[3]) {
    f32 tgt[3], d[3];
    madd(tgt, in->aim_origin, in->aim_dir, 1500.f);
    d[0] = tgt[0] - origin[0], d[1] = tgt[1] - origin[1], d[2] = tgt[2] - origin[2];
    f32 l = sqrtf(dot3(d, d));
    if (l > 1.f) out_dir[0] = d[0] / l, out_dir[1] = d[1] / l, out_dir[2] = d[2] / l;
    else memcpy(out_dir, in->aim_dir, 12);
}

int osk_magic_can_dual_cast(const OskMagic *m) {
    if (!m) return 0;
    const OskMagicSpell *s0 = m->hand[0].spell, *s1 = m->hand[1].spell;
    if (!s0 || !s1 || s0->form_id != s1->form_id || (s0->flags & OSK_SPEL_F_NO_DUAL_MOD)) return 0;
    const u32 perk = osk_perk_dual_cast_for_skill(s0->skill);
    return perk && has_perk(m, perk);
}

static void update_dual_hands(OskMagic *m, const OskMagicFrameIn *in) {
    OskMagicCaster *c0 = &m->hand[0], *c1 = &m->hand[1];
    const OskMagicSpell *s = c0->spell;
    const int h0 = in->held[0] != 0, h1 = in->held[1] != 0;
    const int p0 = h0 && !c0->held, p1 = h1 && !c1->held;
    c0->held = (u8)h0;
    c1->held = (u8)h1;
    if (p0) c0->want_cast = 1;
    if (p1) c1->want_cast = 1;
    if (!h0) c0->want_cast = 0;
    if (!h1) c1->want_cast = 0;
    c0->fizzled = c1->fizzled = 0;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        memcpy(m->hand[h].origin, in->hand[h], sizeof m->hand[h].origin);
        if (s->delivery != OSK_DELIVERY_SELF) aim_from(m->hand[h].origin, in, m->hand[h].dir);
        else memcpy(m->hand[h].dir, in->aim_dir, sizeof m->hand[h].dir);
    }
    for (int k = 0; k < 3; k++) m->dual_origin[k] = 0.5f * (in->hand[0][k] + in->hand[1][k]);
    if (s->delivery != OSK_DELIVERY_SELF) aim_from(m->dual_origin, in, m->dual_dir);
    else memcpy(m->dual_dir, in->aim_dir, sizeof m->dual_dir);

    f32 cost = osk_magic_spell_cost(m, s, skill_of(s, in)) * dual_cost_mult(m);
    f32 mp = in->caster_av ? in->caster_av->cur[OSK_AV_MAGICKA] : 1e9f;
    const int conc = s->cast_type == OSK_CAST_CONCENTRATION;
    c0->t += in->dt;
    c1->t = c0->t;

    if (!in->ready) {
        stop_loop(m, c0);
        stop_loop(m, c1);
        c0->state = c1->state = OSK_MAGIC_ST_IDLE;
        c0->dual = c1->dual = 0;
        c0->stream_len = c1->stream_len = 0.f;
        m->dual_cast = 0;
        return;
    }

    switch (c0->state) {
    case OSK_MAGIC_ST_CHARGING:
        if (!h0 || !h1) {
            c0->state = c1->state = OSK_MAGIC_ST_IDLE;
            c0->dual = c1->dual = 0;
            m->dual_cast = 0;
            /* If one hand is still held on a concentration spell, let it seamlessly cast single-handed. */
            if (conc) {
                if (h0 && !h1) c0->want_cast = 1;
                if (h1 && !h0) c1->want_cast = 1;
            }
            break;
        }
        if (c0->t < s->charge_time) break;
        if (conc) {
            c0->state = c1->state = OSK_MAGIC_ST_CASTING;
            c0->t = c1->t = 0.f;
            c0->casts++;
            m->st.casts++;
            play(m, s->sounds[OSK_MGEF_SND_RELEASE], m->dual_origin, 0);
            c0->loop_voice = play(m, s->sounds[OSK_MGEF_SND_CAST_LOOP], m->dual_origin, 1);
        } else {
            c0->state = c1->state = OSK_MAGIC_ST_READY;
            c0->t = c1->t = 0.f;
            play(m, s->sounds[OSK_MGEF_SND_READY], m->dual_origin, 0);
            break;
        }
        /* fall through */
    case OSK_MAGIC_ST_CASTING: {
        const int oom = mp < cost * in->dt || (in->caster_av && mp <= 0.f);
        if (!h0 || !h1 || oom) {
            stop_loop(m, c0);
            stop_loop(m, c1);
            c0->state = c1->state = OSK_MAGIC_ST_IDLE;
            c0->dual = c1->dual = 0;
            c0->t = c1->t = 0.f;
            c0->stream_len = c1->stream_len = 0.f;
            c0->last_target = c1->last_target = 0;
            c0->want_cast = c1->want_cast = 0;
            m->dual_cast = 0;
            /* If the player let go of only ONE trigger (not out of magicka), smoothly continue with the still-held hand. */
            if (!oom) {
                if (h0 && !h1) c0->want_cast = 1;
                if (h1 && !h0) c1->want_cast = 1;
            }
            break;
        }
        if (in->caster_av) drain(in->caster_av, cost * in->dt, &m->gmst);
        c0->cast_t += in->dt;
        c1->cast_t = c0->cast_t;
        cast_concentrate_ex(m, c0, in, m->dual_origin, m->dual_dir, 1);
        c1->stream_len = c0->stream_len;
        break;
    }
    case OSK_MAGIC_ST_READY:
        if (!h0 || !h1) {
            if (mp >= cost) cast_release_ex(m, c0, in, m->dual_origin, m->dual_dir, 1);
            else { c0->fizzled = c1->fizzled = 1; m->st.fizzles++; }
            c0->state = c1->state = OSK_MAGIC_ST_RELEASE;
            c0->t = c1->t = 0.f;
            c0->want_cast = c1->want_cast = 0;
        }
        break;
    case OSK_MAGIC_ST_RELEASE:
        if (c0->t >= 0.22f) {
            c0->state = c1->state = OSK_MAGIC_ST_IDLE;
            c0->dual = c1->dual = 0;
            m->dual_cast = 0;
        }
        break;
    default:
        c0->state = c1->state = OSK_MAGIC_ST_IDLE;
        c0->dual = c1->dual = 0;
        m->dual_cast = 0;
        break;
    }
}

static void update_hand(OskMagic *m, int h, const OskMagicFrameIn *in) {
    OskMagicCaster *c = &m->hand[h];
    const OskMagicSpell *s = c->spell;
    int held = in->held[h] != 0;
    int pressed = held && !c->held;
    c->held = (u8)held;
    if (pressed) c->want_cast = 1;
    if (!held) c->want_cast = 0;
    c->fizzled = 0;
    c->dual = 0;
    memcpy(c->origin, in->hand[h], sizeof c->origin);
    memcpy(c->dir, in->aim_dir, sizeof c->dir);
    if (!s) { c->state = OSK_MAGIC_ST_IDLE; c->want_cast = 0; return; }
    if (s->delivery != OSK_DELIVERY_SELF) aim_from(c->origin, in, c->dir);
    f32 cost = osk_magic_spell_cost(m, s, skill_of(s, in));
    f32 mp = in->caster_av ? in->caster_av->cur[OSK_AV_MAGICKA] : 1e9f;
    int conc = s->cast_type == OSK_CAST_CONCENTRATION;
    c->t += in->dt;
    switch (c->state) {
    case OSK_MAGIC_ST_IDLE:
    case OSK_MAGIC_ST_RELEASE:
        if (c->state == OSK_MAGIC_ST_RELEASE && c->t < 0.22f) break;
        c->state = OSK_MAGIC_ST_IDLE;
        c->stream_len = 0.f;
        if (!c->want_cast || !in->ready) break;
        c->want_cast = 0;
        if (mp < (conc ? cost * 0.1f : cost) || mp <= 0.f) { /* not enough magicka (Skyrim: the bar flashes) */
            c->fizzled = 1;
            m->st.fizzles++;
            break;
        }
        c->state = OSK_MAGIC_ST_CHARGING;
        c->t = 0.f;
        c->cast_t = 0.f;
        c->last_target = 0;
        if (!conc) play(m, s->sounds[OSK_MGEF_SND_CHARGE], c->origin, 0);
        /* zero charge time casts this frame */
        /* fall through */
    case OSK_MAGIC_ST_CHARGING:
        if (!held || !in->ready) { c->state = OSK_MAGIC_ST_IDLE; c->t = 0.f; break; }
        if (c->t < s->charge_time) break;
        if (conc) {
            c->state = OSK_MAGIC_ST_CASTING;
            c->t = 0.f;
            c->casts++;
            m->st.casts++;
            play(m, s->sounds[OSK_MGEF_SND_RELEASE], c->origin, 0);
            c->loop_voice = play(m, s->sounds[OSK_MGEF_SND_CAST_LOOP], c->origin, 1);
        } else {
            c->state = OSK_MAGIC_ST_READY;
            c->t = 0.f;
            play(m, s->sounds[OSK_MGEF_SND_READY], c->origin, 0);
            break;
        }
        /* fallthrough */
    case OSK_MAGIC_ST_CASTING:
        if (!held || !in->ready || mp < cost * in->dt || (in->caster_av && mp <= 0.f)) {
            stop_loop(m, c);
            c->state = OSK_MAGIC_ST_IDLE;
            c->t = 0.f;
            c->stream_len = 0.f;
            c->last_target = 0;
            break;
        }
        if (in->caster_av) drain(in->caster_av, cost * in->dt, &m->gmst);
        c->cast_t += in->dt;
        cast_concentrate_ex(m, c, in, c->origin, c->dir, 0);
        break;
    case OSK_MAGIC_ST_READY:
        if (!in->ready) { c->state = OSK_MAGIC_ST_IDLE; c->t = 0.f; break; }
        if (!held) {
            if (mp >= cost) cast_release_ex(m, c, in, c->origin, c->dir, 0);
            else { c->fizzled = 1; m->st.fizzles++; }
            c->state = OSK_MAGIC_ST_RELEASE;
            c->t = 0.f;
        }
        break;
    default: c->state = OSK_MAGIC_ST_IDLE; break;
    }
}

static void fire_shout(OskMagic *m, u32 level, const OskMagicFrameIn *in) {
    const OskMagicSpell *s = &m->shout->spells[level - 1];
    f32 o[3] = {in->caster_pos[0], in->caster_pos[1], in->caster_pos[2] + (in->caster_height > 0.f ? in->caster_height : 120.f) - 10.f};
    f32 dir[3] = {sinf(in->caster_heading), cosf(in->caster_heading), 0.f};
    if (in->aim_dir[0] * in->aim_dir[0] + in->aim_dir[1] * in->aim_dir[1] > 1e-4f) memcpy(dir, in->aim_dir, sizeof dir);
    f32 cd_mult = in->shout_cooldown_mult > 0.f ? in->shout_cooldown_mult : 1.f;
    m->shout_cooldown = m->shout->recovery[level - 1] * cd_mult;
    m->shout_level_last = (u8)level;
    m->shouts++;
    m->st.casts++;
    if (m->hooks.cast) m->hooks.cast(m->hooks.user, s->form_id); /* T-QUEST5 */
    osk_magic_break_invisibility(m, 0);
    play(m, s->sounds[OSK_MGEF_SND_RELEASE], o, 0);
    if (s->proj.form && (s->proj.type & OSK_PROJ_CONE)) spawn_projectile(m, s, o, dir, 1);
    else if (s->proj.form) spawn_projectile(m, s, o, dir, 0);
    else if (s->delivery == OSK_DELIVERY_SELF) osk_magic_apply_spell(m, s, 0, 1.f, in->caster_pos, NULL, 1);
    else { /* aimed without a projectile: hitscan along the aim, never the caster */
        f32 d;
        int i = ray_target(m, o, dir, s->proj.range > 0.f ? s->proj.range : 1000.f, 32.f, &d);
        if (i >= 0) {
            f32 hp[3];
            madd(hp, o, dir, d);
            osk_magic_apply_spell(m, s, m->cap_ids[i], 1.f, hp, dir, 1);
        }
    }
}

static void update_shout(OskMagic *m, const OskMagicFrameIn *in) {
    if (m->shout_cooldown > 0.f) m->shout_cooldown -= in->dt;
    if (m->shout_cooldown < 0.f) m->shout_cooldown = 0.f;
    if (!m->shout || !m->shout->word_count) return;
    u32 maxl = m->words_known < m->shout->word_count ? m->words_known : m->shout->word_count;
    if (!maxl) { m->shout_hold = 0.f; return; } /* T-QUEST5: no word of it unlocked yet */
    if (in->shout_held) {
        m->shout_hold += in->dt;
        if (m->shout_hold < 1.2f || maxl < 3) return; /* Skyrim: hold longer for more words; full shout fires itself */
    } else if (m->shout_hold <= 0.f) {
        return;
    }
    u32 level = 1 + (m->shout_hold >= OSK_MAGIC_SHOUT_WORD2_S) + (m->shout_hold >= OSK_MAGIC_SHOUT_WORD3_S);
    if (level > maxl) level = maxl;
    m->shout_hold = in->shout_held ? -1e9f : 0.f; /* fired: ignore the rest of this hold */
    if (m->shout_cooldown > 0.f) { m->st.fizzles++; return; }
    fire_shout(m, level, in);
}

/* ------------------------------------------------------------------ projectiles */
static void update_projectiles(OskMagic *m, f32 dt) {
    for (u32 pi = 0; pi < OSK_MAGIC_MAX_PROJ; pi++) {
        OskMagicProjectile *p = &m->proj[pi];
        if (!p->live) continue;
        const OskMagicSpell *s = p->spell;
        p->age += dt;
        f32 v = s->proj.speed > 0.f ? s->proj.speed : 1500.f;
        if (p->kind == 1) { /* cone wave: hits every capsule the front passes inside the cone */
            f32 front = p->travelled + v * dt;
            f32 half = (s->proj.cone_spread > 0.f ? s->proj.cone_spread : 15.f) * 0.0174533f;
            for (u32 i = 0; i < m->cap_n && p->hit_n < OSK_MAGIC_WAVE_HITS; i++) {
                const OskCombatCapsule *c = &m->caps[i];
                f32 to[3] = {c->feet[0] - p->origin[0], c->feet[1] - p->origin[1], c->feet[2] + c->height * 0.5f - p->origin[2]};
                f32 d = sqrtf(dot3(to, to));
                if (d > front || d > p->range || d < 1.f) continue;
                f32 cosang = dot3(to, p->dir) / d, widen = asinf(c->radius < d ? c->radius / d : 1.f);
                if (cosang < cosf(half + widen)) continue;
                int seen = 0;
                for (u32 k = 0; k < p->hit_n; k++) seen |= p->hit_ids[k] == m->cap_ids[i];
                if (seen) continue;
                p->hit_ids[p->hit_n++] = m->cap_ids[i];
                f32 t;
                f32 n[3] = {to[0] / d, to[1] / d, to[2] / d};
                if (m->hooks.raycast && m->hooks.raycast(m->hooks.user, p->origin, n, d - c->radius, &t)) continue; /* behind a wall */
                f32 hp[3] = {c->feet[0], c->feet[1], c->feet[2] + c->height * 0.5f};
                if (osk_magic_apply_spell_from(m, s, 0, m->cap_ids[i], p->dual ? dual_eff_mult(m) : 1.f, hp, n, 1)) {
                    if (p->hit_n == 1) award_target_hit_xp(m, s, p->dual ? dual_cost_mult(m) : 1.f);
                }
                m->st.wave_hits++;
                play(m, s->sounds[OSK_MGEF_SND_HIT], hp, 0);
            }
            p->travelled = front;
            madd(p->pos, p->origin, p->dir, front);
            if (front >= p->range) p->live = 0;
            continue;
        }
        /* missile (with gravity arc for OSK_PROJ_LOBBER) */
        const int is_lobber = (s->proj.type & OSK_PROJ_LOBBER) != 0;
        f32 step_dir[3] = {p->dir[0], p->dir[1], p->dir[2]};
        f32 step = v * dt;
        if (is_lobber) {
            const f32 grav = (s->proj.gravity > 0.f ? s->proj.gravity : 1.0f) * 980.f;
            p->vel[2] -= grav * dt;
            const f32 sp = sqrtf(dot3(p->vel, p->vel));
            step = sp * dt;
            if (sp > 1e-3f) {
                step_dir[0] = p->vel[0] / sp;
                step_dir[1] = p->vel[1] / sp;
                step_dir[2] = p->vel[2] / sp;
                memcpy(p->dir, step_dir, sizeof p->dir);
            }
        }
        f32 r = s->proj.radius > 0.f ? s->proj.radius : 10.f, d;
        int i = ray_target(m, p->pos, step_dir, step, r, &d);
        if (i != -1) { /* actor (>= 0) or static (-2) */
            f32 hp[3];
            madd(hp, p->pos, step_dir, d);
            const f32 sc = p->dual ? dual_eff_mult(m) : 1.f;
            const f32 xp_s = p->dual ? dual_cost_mult(m) : 1.f;
            int any_actor_hit = 0;
            if (i >= 0) {
                if (osk_magic_apply_spell_from(m, s, 0, m->cap_ids[i], sc, hp, step_dir, 1)) any_actor_hit = 1;
                m->st.projectile_hits++;
            } else if (i == -2 && s->delivery == OSK_DELIVERY_TARGET_LOCATION) {
                /* TargetLocation / Rune / Summon / Hazard placement on ground/wall impact. */
                for (u32 k = 0; k < s->effect_count; k++) {
                    const OskMagicEffect *e = &s->effects[k];
                    if (e->skipped) continue;
                    if (e->archetype == OSK_MGEF_ARCH_SUMMON) {
                        const f32 dur = (e->duration > 0.f ? e->duration : 60.f) * sc * (has_perk(m, OSK_PERK_ATROMANCY) ? 2.f : 1.f);
                        emit_special(m, 0, OSK_MSPEC_SUMMON, s->form_id, e->mgef, e->assoc, e->archetype, 1, p->dual,
                                     e->magnitude * sc, dur, (f32)e->area, hp);
                        m->st.effects_applied++;
                    } else {
                        emit_special(m, 0, OSK_MSPEC_HAZARD, s->form_id, e->mgef, e->assoc, e->archetype, 1, p->dual,
                                     e->magnitude * sc, e->duration, (f32)e->area, hp);
                        m->st.effects_applied++;
                    }
                }
                award_self_or_loc_xp(m, s, xp_s);
            }
            /* AoE splash damage on impact (Fireball, Ice Storm, Chain Lightning) — applies on BOTH actor and floor/wall impacts! */
            f32 max_area_u = 0.f;
            for (u32 k = 0; k < s->effect_count; k++) {
                if (!s->effects[k].skipped && s->effects[k].area > 0u) {
                    f32 au = (f32)s->effects[k].area * 24.f;
                    if (au > max_area_u) max_area_u = au;
                }
            }
            if (max_area_u > 0.f && s->delivery != OSK_DELIVERY_TARGET_LOCATION) {
                for (u32 ci = 0; ci < m->cap_n; ci++) {
                    if ((int)ci == i) continue;
                    const OskCombatCapsule *c = &m->caps[ci];
                    f32 cc[3] = {c->feet[0], c->feet[1], c->feet[2] + c->height * 0.5f};
                    f32 to[3] = {cc[0] - hp[0], cc[1] - hp[1], cc[2] - hp[2]};
                    f32 dist = sqrtf(dot3(to, to));
                    if (dist > max_area_u + c->radius) continue;
                    f32 sdir[3] = {0.f, 0.f, 0.f};
                    if (dist > 1e-3f) sdir[0] = to[0] / dist, sdir[1] = to[1] / dist, sdir[2] = to[2] / dist;
                    else memcpy(sdir, step_dir, sizeof sdir);
                    if (m->hooks.raycast && dist > c->radius + 8.f) {
                        f32 wt = 0.f;
                        if (m->hooks.raycast(m->hooks.user, hp, sdir, dist - c->radius, &wt)) continue;
                    }
                    if (osk_magic_apply_spell_from(m, s, 0, m->cap_ids[ci], sc, cc, sdir, 1)) {
                        any_actor_hit = 1;
                        if (i < 0) m->st.projectile_hits++;
                    }
                }
            }
            if (any_actor_hit) award_target_hit_xp(m, s, xp_s);
            play(m, s->sounds[OSK_MGEF_SND_HIT], hp, 0);
            flash(m, s, hp);
            memcpy(p->pos, hp, sizeof p->pos);
            p->live = 0;
            p->struck = 1;
            continue;
        }
        madd(p->pos, p->pos, step_dir, step);
        p->travelled += step;
        if (p->travelled >= p->range || p->age > 8.f) p->live = 0;
    }
}

/* ------------------------------------------------------------------ active effects */
static void update_active(OskMagic *m, const OskMagicFrameIn *in) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        OskMagicActive *a = &m->active[i];
        if (a->remaining <= 0.f) continue;
        f32 dt = in->dt < a->remaining ? in->dt : a->remaining;
        if (a->kind == OSK_MAGIC_ACT_LIGHT) {
            a->remaining -= in->dt;
            if (a->target == 0) { /* Candlelight orb: beside and above the caster's head ([ASSUMED] eye + 30 units) */
                f32 fx = sinf(in->caster_heading), fy = cosf(in->caster_heading);
                f32 eye = in->caster_height > 0.f ? in->caster_height : 120.f;
                f32 want[3] = {in->caster_pos[0] + fx * m->gmst.light_forward + fy * m->gmst.light_side,
                               in->caster_pos[1] + fy * m->gmst.light_forward - fx * m->gmst.light_side,
                               in->caster_pos[2] + eye + 30.f};
                f32 k = in->dt * 6.f > 1.f ? 1.f : in->dt * 6.f;
                f32 dx = want[0] - m->light_pos[0], dy = want[1] - m->light_pos[1], dz = want[2] - m->light_pos[2];
                if (dx * dx + dy * dy + dz * dz > 400.f * 400.f) k = 1.f; /* teleport / first frame */
                m->light_pos[0] += dx * k, m->light_pos[1] += dy * k, m->light_pos[2] += dz * k;
            }
            n++;
            continue;
        }
        if (a->kind == OSK_MAGIC_ACT_RECOVER) {
            a->remaining -= in->dt;
            if (a->remaining <= 0.f) end_active_slot(m, a);
            else n++;
            continue;
        }
        if (a->kind == OSK_MAGIC_ACT_STATUS) {
            a->remaining -= in->dt;
            if (a->remaining <= 0.f) end_active_slot(m, a);
            else n++;
            continue;
        }
        if (a->kind == OSK_MAGIC_ACT_CLOAK) {
            a->remaining -= in->dt;
            if (a->target == 0 && a->rate > 0.f && dt > 0.f) {
                emit_special(m, 0, OSK_MSPEC_CLOAK_TICK, a->spell, a->mgef, a->assoc, a->archetype, 1, 0,
                             a->rate, dt, a->area, in->caster_pos);
                const f32 r2 = a->area * a->area;
                for (u32 ci = 0; ci < m->cap_n; ci++) {
                    const f32 dx = m->caps[ci].feet[0] - in->caster_pos[0];
                    const f32 dy = m->caps[ci].feet[1] - in->caster_pos[1];
                    const f32 dz = m->caps[ci].feet[2] - in->caster_pos[2];
                    if (dx * dx + dy * dy + dz * dz > r2) continue;
                    OskMagicTargetInfo cti;
                    memset(&cti, 0, sizeof cti);
                    if (!m->hooks.target || !m->hooks.target(m->hooks.user, m->cap_ids[ci], &cti) || !cti.av || cti.dead)
                        continue;
                    f32 mult = osk_magic_resist_mult(cti.resist, a->resist_av, &m->gmst);
                    f32 amt = a->rate * dt * mult;
                    OskMagicHitEvent cev;
                    memset(&cev, 0, sizeof cev);
                    cev.spell = a->spell, cev.mgef = a->mgef, cev.hostile = 1, cev.archetype = OSK_MGEF_ARCH_CLOAK;
                    cev.damage = hurt(&cti, OSK_AV_HEALTH, amt, &cev.killed);
                    m->st.damage_dealt += amt;
                    if (m->hooks.hit && (cev.damage > 0.f || cev.killed)) m->hooks.hit(m->hooks.user, m->cap_ids[ci], &cev);
                }
            }
            if (a->remaining > 0.f) n++;
            else a->remaining = 0.f;
            continue;
        }
        OskMagicTargetInfo ti;
        memset(&ti, 0, sizeof ti);
        if (!m->hooks.target || !m->hooks.target(m->hooks.user, a->target, &ti) || !ti.av || ti.dead) {
            a->remaining = 0.f;
            continue;
        }
        OskMagicHitEvent ev;
        memset(&ev, 0, sizeof ev);
        ev.spell = a->spell, ev.mgef = a->mgef, ev.hostile = a->hostile;
        if (a->kind == OSK_MAGIC_ACT_TAPER) {
            f32 amt = a->rate * (dt / a->remaining);
            a->rate -= amt;
            ev.damage = hurt(&ti, a->av, amt, &ev.killed);
            m->st.damage_dealt += amt;
        } else if (a->rate < 0.f) {
            f32 amt = -a->rate * dt;
            ev.damage = hurt(&ti, a->av, amt, &ev.killed);
            if (a->second_av != 255) hurt(&ti, a->second_av, amt * a->second_w, NULL);
            m->st.damage_dealt += amt;
        } else {
            ev.restored = heal(&ti, a->av, a->rate * dt);
            if (a->av == OSK_AV_HEALTH) m->st.healed += ev.restored;
        }
        a->remaining -= in->dt;
        if (m->hooks.hit && (ev.damage > 0.f || ev.killed)) m->hooks.hit(m->hooks.user, a->target, &ev);
        if (a->remaining > 0.f) n++;
    }
    m->st.active = n;
}

void osk_magic_update(OskMagic *m, const OskMagicFrameIn *in) {
    u64 t0 = osk_time_us();
    memset(m->flash, 0, sizeof m->flash);
    m->ready = in->ready;
    m->in_combat = in->in_combat;
    m->caster_heading = in->caster_heading;
    memcpy(m->caster_pos, in->caster_pos, sizeof m->caster_pos);
    m->restoration_mag_pct = in->restoration_mag_pct;
    m->illusion_mag_pct = in->illusion_mag_pct;
    if (in->dt > 0.f) {
        for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
            if (m->hand[h].beam_flash_t > 0.f) {
                m->hand[h].beam_flash_t -= in->dt;
                if (m->hand[h].beam_flash_t < 0.f) m->hand[h].beam_flash_t = 0.f;
            }
        }
        /* Dual-casting detection: same spell in both hands + school Dual Casting perk + both triggers within DUAL_SYNC_WINDOW. */
        if (!m->dual_cast && in->ready && osk_magic_can_dual_cast(m)) {
            const int h0 = in->held[0] != 0, h1 = in->held[1] != 0;
            const int p0 = h0 && !m->hand[0].held, p1 = h1 && !m->hand[1].held;
            if (m->dual_sync_hand >= 0) {
                m->dual_sync_t += in->dt;
                if (m->dual_sync_t > DUAL_SYNC_WINDOW || !in->held[m->dual_sync_hand]) m->dual_sync_hand = -1;
            }
            const int both_fresh = (p0 && p1) || (m->dual_sync_hand == 0 && p1) || (m->dual_sync_hand == 1 && p0) ||
                                   (h0 && h1 && m->hand[0].state == OSK_MAGIC_ST_IDLE && m->hand[1].state == OSK_MAGIC_ST_IDLE &&
                                    (m->hand[0].want_cast || m->hand[1].want_cast));
            if (both_fresh) {
                const OskMagicSpell *s = m->hand[0].spell;
                const int conc = s->cast_type == OSK_CAST_CONCENTRATION;
                const f32 cost = osk_magic_spell_cost(m, s, skill_of(s, in)) * dual_cost_mult(m);
                const f32 mp = in->caster_av ? in->caster_av->cur[OSK_AV_MAGICKA] : 1e9f;
                if (mp >= (conc ? cost * 0.1f : cost) && mp > 0.f) {
                    const int was_casting = conc && (m->hand[0].state == OSK_MAGIC_ST_CASTING || m->hand[1].state == OSK_MAGIC_ST_CASTING);
                    u32 keep_voice = 0;
                    f32 keep_cast_t = 0.f;
                    if (was_casting) {
                        keep_voice = m->hand[0].loop_voice ? m->hand[0].loop_voice : m->hand[1].loop_voice;
                        keep_cast_t = m->hand[0].cast_t > m->hand[1].cast_t ? m->hand[0].cast_t : m->hand[1].cast_t;
                        m->hand[0].loop_voice = m->hand[1].loop_voice = 0;
                    } else {
                        stop_loop(m, &m->hand[0]);
                        stop_loop(m, &m->hand[1]);
                    }
                    m->dual_cast = 1;
                    m->dual_sync_hand = -1;
                    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
                        m->hand[h].state = was_casting ? OSK_MAGIC_ST_CASTING : OSK_MAGIC_ST_CHARGING;
                        m->hand[h].dual = 1;
                        m->hand[h].want_cast = 0;
                        m->hand[h].t = 0.f;
                        m->hand[h].cast_t = was_casting ? keep_cast_t : 0.f;
                        m->hand[h].last_target = 0;
                    }
                    if (was_casting) m->hand[0].loop_voice = keep_voice;
                    else if (!conc) play(m, s->sounds[OSK_MGEF_SND_CHARGE], in->hand[0], 0);
                }
            } else if (p0 && !h1 && (m->hand[0].state == OSK_MAGIC_ST_IDLE || m->hand[0].state == OSK_MAGIC_ST_RELEASE)) {
                m->dual_sync_hand = 0;
                m->dual_sync_t = 0.f;
            } else if (p1 && !h0 && (m->hand[1].state == OSK_MAGIC_ST_IDLE || m->hand[1].state == OSK_MAGIC_ST_RELEASE)) {
                m->dual_sync_hand = 1;
                m->dual_sync_t = 0.f;
            }
        } else if (!osk_magic_can_dual_cast(m)) {
            m->dual_sync_hand = -1;
        }
        m->ward_active = 0;
        m->ward_broken = 0;
        if (m->dual_cast) update_dual_hands(m, in);
        else for (int h = 0; h < OSK_MAGIC_HANDS; h++) update_hand(m, h, in);
        if (!m->ward_active) m->ward_power = m->ward_max = 0.f;
        update_shout(m, in);
        update_projectiles(m, in->dt);
        update_active(m, in);
    }
    u32 live = 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++) live += m->proj[i].live;
    m->st.live_projectiles = live;
    m->st.update_us = (u32)(osk_time_us() - t0);
}

/* ------------------------------------------------------------------ lights */
static u32 push_light(f32 (*out)[8], u32 n, u32 cap, const f32 p[3], const OskMagicLightDef *l, f32 scale) {
    if (n >= cap || !l || l->radius <= 0.f) return n;
    out[n][0] = p[0], out[n][1] = p[1], out[n][2] = p[2], out[n][3] = l->radius * scale;
    out[n][4] = l->rgb[0], out[n][5] = l->rgb[1], out[n][6] = l->rgb[2], out[n][7] = 0.f;
    return n + 1;
}

u32 osk_magic_lights(const OskMagic *m, f32 (*out)[8], u32 cap) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) /* Light effects first (Candlelight lights the scene) */
        if (m->active[i].remaining > 0.f && m->active[i].kind == OSK_MAGIC_ACT_LIGHT && m->active[i].target == 0) {
            n = push_light(out, n, cap, m->light_pos, &m->active[i].light, 1.f);
            break;
        }
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++)
        if (m->proj[i].live && m->proj[i].kind == 0) n = push_light(out, n, cap, m->proj[i].pos, &m->proj[i].spell->proj.light, 1.f);
    if (m->dual_cast && m->hand[0].spell && m->hand[0].state != OSK_MAGIC_ST_IDLE) {
        const OskMagicCaster *c = &m->hand[0];
        if (c->state == OSK_MAGIC_ST_CASTING && c->stream_len > 0.f && c->spell->proj.light.radius > 0.f) {
            f32 mid[3];
            madd(mid, m->dual_origin, m->dual_dir, c->stream_len * 0.5f);
            n = push_light(out, n, cap, mid, &c->spell->proj.light, 1.15f);
        } else {
            n = push_light(out, n, cap, m->dual_origin, &c->spell->hand_light, 2.2f);
        }
    } else {
        for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
            const OskMagicCaster *c = &m->hand[h];
            if (!c->spell || c->state == OSK_MAGIC_ST_IDLE) continue;
            if (c->state == OSK_MAGIC_ST_CASTING && c->stream_len > 0.f && c->spell->proj.light.radius > 0.f) {
                f32 mid[3]; /* stream light half way along the flames / beam */
                madd(mid, c->origin, c->dir, c->stream_len * 0.5f);
                n = push_light(out, n, cap, mid, &c->spell->proj.light, 1.f);
            } else {
                n = push_light(out, n, cap, c->origin, &c->spell->hand_light, 2.f); /* hand lights are tiny (30-50 u) */
            }
        }
    }
    return n;
}

f32 osk_magic_light_remaining(const OskMagic *m, u32 *spell) {
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++)
        if (m->active[i].remaining > 0.f && m->active[i].kind == OSK_MAGIC_ACT_LIGHT && m->active[i].target == 0) {
            if (spell) *spell = m->active[i].spell;
            return m->active[i].remaining;
        }
    if (spell) *spell = 0;
    return 0.f;
}

void osk_magic_restore_light(OskMagic *m, const OskMagicSpell *s, f32 remaining) {
    if (!s || remaining <= 0.f) return;
    for (u32 k = 0; k < s->effect_count; k++) {
        if (s->effects[k].archetype != OSK_MGEF_ARCH_LIGHT) continue;
        OskMagicActive *a = active_find_or_alloc(m, 0, s->effects[k].mgef, OSK_MAGIC_ACT_LIGHT);
        if (!a) return;
        a->target = 0, a->spell = s->form_id, a->mgef = s->effects[k].mgef, a->kind = OSK_MAGIC_ACT_LIGHT;
        a->av = a->second_av = 255;
        a->remaining = remaining;
        a->light = s->effect_light;
        m->light_pos[0] = m->light_pos[1] = m->light_pos[2] = -1e9f; /* snaps next update */
        return;
    }
}

/* ------------------------------------------------------------------ save blob ('MAGC') */
typedef struct MagicSaveV1 {
    u32 version;
    u32 equipped[OSK_MAGIC_HANDS];
    u32 shout;
    u32 words_known;
    f32 shout_cooldown;
    u32 shout_level_last;
    u32 light_spell;
    f32 light_remaining;
    u32 known_count;
    u32 known[OSK_MAGIC_SAVE_KNOWN_V1];
} MagicSaveV1;

void osk_magic_save_fill(const OskMagic *m, const u32 *known, u32 known_n, OskMagicSave *out) {
    memset(out, 0, sizeof *out);
    out->version = OSK_MAGIC_SAVE_VERSION;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) out->equipped[h] = m->hand[h].spell ? m->hand[h].spell->form_id : 0;
    out->shout = m->shout ? m->shout->form_id : 0;
    out->words_known = m->shout ? m->words_known : 0;
    out->shout_cooldown = m->shout_cooldown > 0.f ? m->shout_cooldown : 0.f;
    out->shout_level_last = m->shout_level_last;
    out->light_remaining = osk_magic_light_remaining(m, &out->light_spell);
    if (known)
        for (u32 i = 0; i < known_n && out->known_count < OSK_MAGIC_SAVE_KNOWN; i++)
            if (known[i]) out->known[out->known_count++] = known[i];
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE && out->active_count < OSK_MAGIC_SAVE_ACTIVE; i++) {
        const OskMagicActive *a = &m->active[i];
        if (a->remaining <= 0.f || a->kind == OSK_MAGIC_ACT_LIGHT) continue;
        OskMagicSavedEffect *se = &out->active[out->active_count++];
        se->target = a->target;
        se->spell = a->spell;
        se->mgef = a->mgef;
        se->assoc = a->assoc;
        se->kind = a->kind;
        se->av = a->av;
        se->second_av = a->second_av;
        se->hostile = a->hostile;
        se->archetype = a->archetype;
        se->skyrim_av = a->skyrim_av;
        se->resist_av = a->resist_av;
        se->rate = a->rate;
        se->second_w = a->second_w;
        se->remaining = a->remaining;
        se->area = a->area;
    }
}

int osk_magic_save_parse(const void *data, u32 size, OskMagicSave *out) {
    if (!data || size < 4u) return 0;
    u32 ver = 0;
    memcpy(&ver, data, 4);
    if (ver == OSK_MAGIC_SAVE_VERSION_V1) {
        if (size < sizeof(MagicSaveV1)) return 0;
        MagicSaveV1 v1;
        memcpy(&v1, data, sizeof v1);
        if (v1.known_count > OSK_MAGIC_SAVE_KNOWN_V1 || v1.words_known > 3 || v1.shout_level_last > 3) return 0;
        if (!(v1.shout_cooldown >= 0.f && v1.shout_cooldown < 1e5f) ||
            !(v1.light_remaining >= 0.f && v1.light_remaining < 1e5f))
            return 0;
        memset(out, 0, sizeof *out);
        out->version = OSK_MAGIC_SAVE_VERSION;
        for (int h = 0; h < OSK_MAGIC_HANDS; h++) out->equipped[h] = v1.equipped[h];
        out->shout = v1.shout;
        out->words_known = v1.words_known;
        out->shout_cooldown = v1.shout_cooldown;
        out->shout_level_last = v1.shout_level_last;
        out->light_spell = v1.light_spell;
        out->light_remaining = v1.light_remaining;
        out->known_count = v1.known_count;
        memcpy(out->known, v1.known, v1.known_count * sizeof(u32));
        return 1;
    }
    if (ver != OSK_MAGIC_SAVE_VERSION || size < sizeof *out) return 0;
    OskMagicSave s;
    memcpy(&s, data, sizeof s);
    if (s.known_count > OSK_MAGIC_SAVE_KNOWN || s.active_count > OSK_MAGIC_SAVE_ACTIVE ||
        s.words_known > 3 || s.shout_level_last > 3)
        return 0;
    if (!(s.shout_cooldown >= 0.f && s.shout_cooldown < 1e5f) ||
        !(s.light_remaining >= 0.f && s.light_remaining < 1e5f))
        return 0;
    for (u32 i = 0; i < s.active_count; i++) {
        const OskMagicSavedEffect *se = &s.active[i];
        if (!(se->remaining > 0.f && se->remaining < 1e6f) || se->kind > OSK_MAGIC_ACT_CLOAK) return 0;
    }
    *out = s;
    return 1;
}

void osk_magic_save_apply(OskMagic *m, const OskMagicSave *s, const OskMagicSpell *light_spell) {
    m->shout_cooldown = 0.f;
    m->shout_level_last = 0;
    m->shout_hold = 0.f;
    if (m->shout && s->shout == m->shout->form_id && s->shout_level_last >= 1 && s->shout_level_last <= 3) {
        f32 rec = m->shout->recovery[s->shout_level_last - 1];
        m->shout_level_last = (u8)s->shout_level_last;
        m->shout_cooldown = s->shout_cooldown < rec ? s->shout_cooldown : rec;
    }
    /* Clear all existing active effects (reversing any active RECOVER modifiers first). */
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        if (m->active[i].remaining > 0.f) end_active_slot(m, &m->active[i]);
        memset(&m->active[i], 0, sizeof m->active[i]);
    }
    if (light_spell && light_spell->form_id == s->light_spell && s->light_remaining > 0.f)
        osk_magic_restore_light(m, light_spell, s->light_remaining);
    for (u32 i = 0; i < s->active_count && i < OSK_MAGIC_SAVE_ACTIVE; i++) {
        const OskMagicSavedEffect *se = &s->active[i];
        if (se->remaining <= 0.f || se->kind == OSK_MAGIC_ACT_LIGHT) continue;
        OskMagicActive *a = active_find_or_alloc(m, se->target, se->mgef, se->kind);
        if (!a) break;
        a->target = se->target;
        a->spell = se->spell;
        a->mgef = se->mgef;
        a->assoc = se->assoc;
        a->kind = se->kind;
        a->av = se->av;
        a->second_av = se->second_av;
        a->hostile = se->hostile;
        a->archetype = se->archetype;
        a->skyrim_av = se->skyrim_av;
        a->resist_av = se->resist_av;
        a->rate = se->rate;
        a->second_w = se->second_w;
        a->remaining = se->remaining;
        a->area = se->area;
        if (a->kind == OSK_MAGIC_ACT_RECOVER && a->rate != 0.f) {
            int avi = av_index(a->skyrim_av);
            if (avi >= 0 && m->hooks.target) {
                OskMagicTargetInfo ti;
                memset(&ti, 0, sizeof ti);
                if (m->hooks.target(m->hooks.user, a->target, &ti) && ti.av) {
                    ti.av->base[avi] += a->rate;
                    if (ti.av->base[avi] < 1.f) ti.av->base[avi] = 1.f;
                }
            }
            if (m->hooks.av_mod) m->hooks.av_mod(m->hooks.user, a->target, a->skyrim_av, a->rate);
        }
    }
}
