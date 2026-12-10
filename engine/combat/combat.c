/* engine/combat: see combat.h (Agent G1). */
#include "combat/combat.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static f32 clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------------------ GMST */
void osk_combat_gmst_defaults(OskCombatGmst *g) {
    memset(g, 0, sizeof *g);
    g->damage_skill_min = 1.0f;  /* [ENGINE] not in Skyrim.esm; (1 + skill/200) at min 1.0 / max 1.5 */
    g->damage_skill_max = 1.5f;
    g->power_attack_bonus = 1.0f;
    g->armor_scaling = 0.12f;
    g->armor_max = 80.0f;
    g->armor_base = 0.03f;
    g->fall_min = 600.0f, g->fall_mult = 0.1f, g->fall_exp = 1.45f;
    g->fall_min_npc = 450.0f, g->fall_mult_npc = 0.1f, g->fall_exp_npc = 1.65f;
    g->combat_regen_mult[OSK_AV_HEALTH] = 0.0f;
    g->combat_regen_mult[OSK_AV_MAGICKA] = 0.33f;
    g->combat_regen_mult[OSK_AV_STAMINA] = 0.35f;
    g->damaged_regen_delay[0] = g->damaged_regen_delay[1] = g->damaged_regen_delay[2] = 0.5f;
    g->stamina_regen_delay_max = 5.0f; /* [ENGINE] UESP Skyrim:Stamina */
    g->sprint_drain = 7.0f, g->sprint_weight_base = 1.0f, g->sprint_weight_mult = 0.02f;
    g->stamina_attack_base = 20.0f, g->stamina_attack_mult = 1.0f;
    g->block_max = 0.7f, g->block_weapon_base = 0.3f, g->block_weapon_scaling = 0.2f, g->block_weapon_mult = 1.0f;
    g->block_power_mult = 0.66f;
    g->stamina_block_base = 0.0f, g->stamina_block_mult = 0.25f;
    g->combat_distance = 141.0f;
}

typedef struct GmstField { const char *name; size_t off; } GmstField;
#define F(n, f) {n, offsetof(OskCombatGmst, f)}
static const GmstField kFields[] = {
    F("fDamagePCSkillMin", damage_skill_min), F("fDamagePCSkillMax", damage_skill_max),
    F("fPowerAttackDefaultBonus", power_attack_bonus), F("fArmorScalingFactor", armor_scaling),
    F("fMaxArmorRating", armor_max), F("fArmorBaseFactor", armor_base), F("fJumpFallHeightMin", fall_min),
    F("fJumpFallHeightMult", fall_mult), F("fJumpFallHeightExponent", fall_exp), F("fJumpFallHeightMinNPC", fall_min_npc),
    F("fJumpFallHeightMultNPC", fall_mult_npc), F("fJumpFallHeightExponentNPC", fall_exp_npc),
    F("fCombatHealthRegenRateMult", combat_regen_mult[0]), F("fCombatMagickaRegenRateMult", combat_regen_mult[1]),
    F("fCombatStaminaRegenRateMult", combat_regen_mult[2]), F("fDamagedHealthRegenDelay", damaged_regen_delay[0]),
    F("fDamagedMagickaRegenDelay", damaged_regen_delay[1]), F("fDamagedStaminaRegenDelay", damaged_regen_delay[2]),
    F("fStaminaRegenDelayMax", stamina_regen_delay_max), F("fSprintStaminaDrainMult", sprint_drain),
    F("fSprintStaminaWeightBase", sprint_weight_base), F("fSprintStaminaWeightMult", sprint_weight_mult),
    F("fStaminaAttackWeaponBase", stamina_attack_base), F("fStaminaAttackWeaponMult", stamina_attack_mult),
    F("fBlockMax", block_max), F("fBlockWeaponBase", block_weapon_base), F("fBlockWeaponScaling", block_weapon_scaling),
    F("fBlockAmountWeaponMult", block_weapon_mult), F("fBlockPowerAttackMult", block_power_mult),
    F("fStaminaBlockBase", stamina_block_base), F("fStaminaBlockDmgMult", stamina_block_mult),
    F("fCombatDistance", combat_distance),
};
#undef F

int osk_combat_gmst_set(OskCombatGmst *g, const char *name, f32 value) {
    if (!name || !isfinite(value)) return 0;
    for (size_t i = 0; i < sizeof kFields / sizeof kFields[0]; i++)
        if (!strcmp(kFields[i].name, name)) {
            *(f32 *)((u8 *)g + kFields[i].off) = value;
            g->loaded++;
            return 1;
        }
    return 0;
}

u32 osk_combat_gmst_count(void) { return (u32)(sizeof kFields / sizeof kFields[0]); }
const char *osk_combat_gmst_name(u32 i) { return i < osk_combat_gmst_count() ? kFields[i].name : NULL; }

/* ------------------------------------------------------------------ actor values */
void osk_av_init(OskActorValues *v, f32 health, f32 magicka, f32 stamina) {
    memset(v, 0, sizeof *v);
    v->cur[0] = v->base[0] = health;
    v->cur[1] = v->base[1] = magicka;
    v->cur[2] = v->base[2] = stamina;
    v->rate[0] = 0.7f;
    v->rate[1] = 3.0f;
    v->rate[2] = 5.0f;
}

void osk_av_regen(OskActorValues *v, int in_combat, f32 dt, const OskCombatGmst *g) {
    for (int i = 0; i < OSK_AV_COUNT; i++) {
        if (v->delay[i] > 0.f) {
            v->delay[i] -= dt;
            if (v->delay[i] > 0.f) continue;
            dt = -v->delay[i]; /* regen only for the part of the step after the delay */
            v->delay[i] = 0.f;
        }
        if (i == OSK_AV_HEALTH && v->cur[i] <= 0.f) continue; /* dead stays dead */
        f32 r = v->rate[i] * 0.01f * v->base[i];
        if (in_combat) r *= g->combat_regen_mult[i];
        v->cur[i] = clampf(v->cur[i] + r * dt, 0.f, v->base[i]);
    }
}

int osk_av_damage(OskActorValues *v, int av, f32 amount, const OskCombatGmst *g) {
    if (amount <= 0.f) return v->cur[av] <= 0.f;
    v->cur[av] -= amount;
    int empty = v->cur[av] <= 0.f;
    if (empty) v->cur[av] = 0.f;
    f32 d = g->damaged_regen_delay[av];
    if (av == OSK_AV_STAMINA && empty) d = g->stamina_regen_delay_max;
    if (d > v->delay[av]) v->delay[av] = d;
    return empty;
}

/* ------------------------------------------------------------------ formulas */
f32 osk_combat_weapon_damage(f32 base, f32 skill, int power, const OskCombatGmst *g) {
    f32 s = clampf(skill, 0.f, 100.f) * 0.01f;
    f32 skill_mult = g->damage_skill_min + (g->damage_skill_max - g->damage_skill_min) * s;
    return base * skill_mult * (1.f + (power ? g->power_attack_bonus : 0.f));
}

f32 osk_combat_armor_reduction(f32 ar, u32 pieces, const OskCombatGmst *g) {
    f32 pct = (ar > 0.f ? ar : 0.f) * g->armor_scaling + (f32)pieces * g->armor_base * 100.f;
    return clampf(pct, 0.f, g->armor_max) * 0.01f;
}

f32 osk_combat_fall_damage(f32 h, int npc, const OskCombatGmst *g) {
    f32 mn = npc ? g->fall_min_npc : g->fall_min, mu = npc ? g->fall_mult_npc : g->fall_mult;
    f32 ex = npc ? g->fall_exp_npc : g->fall_exp;
    if (!(h > mn)) return 0.f;
    return powf((h - mn) * mu, ex);
}

f32 osk_combat_sprint_drain(f32 w, const OskCombatGmst *g) {
    return g->sprint_drain * (g->sprint_weight_base + g->sprint_weight_mult * (w > 0.f ? w : 0.f));
}

f32 osk_combat_power_attack_cost(f32 w, const OskCombatGmst *g) {
    return g->stamina_attack_base + (w > 0.f ? w : 0.f) * g->stamina_attack_mult;
}

f32 osk_combat_block_fraction(f32 skill, int shield, int power_hit, const OskCombatGmst *g) {
    f32 s = clampf(skill, 0.f, 100.f) * 0.01f, f;
    if (shield) f = 0.3f + 0.4f * s; /* [ASSUMED] */
    else f = (g->block_weapon_base + g->block_weapon_scaling * s) * g->block_weapon_mult;
    f = clampf(f, 0.f, g->block_max);
    if (power_hit) f *= g->block_power_mult;
    return f;
}

f32 osk_difficulty_dealt = 1.f, osk_difficulty_taken = 1.f;

OskHitResult osk_combat_resolve(const OskHit *hit, const OskDefense *def, OskActorValues *t, const OskCombatGmst *g) {
    OskHitResult r;
    memset(&r, 0, sizeof r);
    r.raw = osk_combat_weapon_damage(hit->weapon_damage, hit->skill, hit->power, g);
    f32 d = r.raw;
    if (def && def->blocking) {
        f32 bf = osk_combat_block_fraction(def->block_skill, def->shield, hit->power, g);
        r.blocked = d * bf;
        d -= r.blocked;
        r.block_hit = 1;
        r.stamina = g->stamina_block_base + r.blocked * g->stamina_block_mult;
        osk_av_damage(t, OSK_AV_STAMINA, r.stamina, g);
    }
    if (def) d *= 1.f - osk_combat_armor_reduction(def->armor_rating, def->armor_pieces, g);
    r.damage = d;
    r.killed = (u8)(t->cur[OSK_AV_HEALTH] > 0.f && osk_av_damage(t, OSK_AV_HEALTH, d, g));
    r.stagger = (u8)((hit->power && !r.block_hit) || d >= 0.25f * t->base[OSK_AV_HEALTH]);
    return r;
}

/* ------------------------------------------------------------------ hit detection */
static f32 dot3(const f32 a[3], const f32 b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

f32 osk_combat_seg_seg_dist2(const f32 p0[3], const f32 p1[3], const f32 q0[3], const f32 q1[3], f32 *so, f32 *to) {
    /* Ericson, Real-Time Collision Detection 5.1.9 */
    f32 d1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
    f32 d2[3] = {q1[0] - q0[0], q1[1] - q0[1], q1[2] - q0[2]};
    f32 r[3] = {p0[0] - q0[0], p0[1] - q0[1], p0[2] - q0[2]};
    f32 a = dot3(d1, d1), e = dot3(d2, d2), f = dot3(d2, r);
    f32 s, t;
    const f32 eps = 1e-8f;
    if (a <= eps && e <= eps) {
        s = t = 0.f;
    } else if (a <= eps) {
        s = 0.f;
        t = clampf(f / e, 0.f, 1.f);
    } else {
        f32 c = dot3(d1, r);
        if (e <= eps) {
            t = 0.f;
            s = clampf(-c / a, 0.f, 1.f);
        } else {
            f32 b = dot3(d1, d2), den = a * e - b * b;
            s = den > eps ? clampf((b * f - c * e) / den, 0.f, 1.f) : 0.f;
            t = (b * s + f) / e;
            if (t < 0.f) { t = 0.f; s = clampf(-c / a, 0.f, 1.f); }
            else if (t > 1.f) { t = 1.f; s = clampf((b - c) / a, 0.f, 1.f); }
        }
    }
    f32 c1[3], c2[3], dd[3];
    for (int i = 0; i < 3; i++) {
        c1[i] = p0[i] + d1[i] * s;
        c2[i] = q0[i] + d2[i] * t;
        dd[i] = c1[i] - c2[i];
    }
    if (so) *so = s;
    if (to) *to = t;
    return dot3(dd, dd);
}

int osk_combat_seg_capsule(const f32 a[3], const f32 b[3], f32 r, const OskCombatCapsule *c) {
    f32 q0[3] = {c->feet[0], c->feet[1], c->feet[2] + c->radius};
    f32 q1[3] = {c->feet[0], c->feet[1], c->feet[2] + (c->height > 2.f * c->radius ? c->height - c->radius : c->radius)};
    f32 rr = r + c->radius;
    return osk_combat_seg_seg_dist2(a, b, q0, q1, NULL, NULL) <= rr * rr;
}

u32 osk_combat_sweep_blade(const f32 h0[3], const f32 t0[3], const f32 h1[3], const f32 t1[3], f32 br,
                           const OskCombatCapsule *caps, u32 n, u32 steps, u8 *hit) {
    if (steps < 1) steps = 1;
    u32 count = 0;
    for (u32 k = 0; k <= steps; k++) {
        f32 u = (f32)k / (f32)steps, a[3], b[3];
        for (int i = 0; i < 3; i++) {
            a[i] = h0[i] + (h1[i] - h0[i]) * u;
            b[i] = t0[i] + (t1[i] - t0[i]) * u;
        }
        for (u32 j = 0; j < n; j++) {
            if (hit[j]) continue;
            if (osk_combat_seg_capsule(a, b, br, &caps[j])) { hit[j] = 1; count++; }
        }
    }
    return count;
}

static f32 wrap_pi(f32 a) {
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}

int osk_combat_facing(const f32 from[3], f32 heading, const f32 target[3], f32 half_angle) {
    f32 dx = target[0] - from[0], dy = target[1] - from[1];
    if (dx * dx + dy * dy < 1e-4f) return 1;
    return fabsf(wrap_pi(atan2f(dx, dy) - heading)) <= half_angle;
}

u32 osk_combat_arc_hits(const f32 o[3], f32 heading, f32 reach, f32 half_angle, const OskCombatCapsule *caps, u32 n,
                        u8 *hit) {
    u32 count = 0;
    for (u32 j = 0; j < n; j++) {
        if (hit[j]) continue;
        const OskCombatCapsule *c = &caps[j];
        f32 dx = c->feet[0] - o[0], dy = c->feet[1] - o[1];
        f32 d = sqrtf(dx * dx + dy * dy) - c->radius;
        if (d > reach) continue;
        if (o[2] + 96.f < c->feet[2] || o[2] - 96.f > c->feet[2] + c->height) continue;
        /* angular test against the capsule's silhouette: widen by asin(radius / distance) */
        f32 dist = sqrtf(dx * dx + dy * dy);
        f32 widen = dist > c->radius ? asinf(c->radius / dist) : 3.14159265f;
        if (fabsf(wrap_pi(atan2f(dx, dy) - heading)) > half_angle + widen) continue;
        hit[j] = 1;
        count++;
    }
    return count;
}

/* ------------------------------------------------------------------ registry */
static OskCombatant s_cbt[OSK_COMBATANTS_MAX];

void osk_combatants_reset(void) { memset(s_cbt, 0, sizeof s_cbt); }

static u32 s_tick; /* osk_combatants_update calls */

OskCombatant *osk_combatant_get(u32 ref) {
    if (!ref) return NULL;
    for (u32 i = 0; i < OSK_COMBATANTS_MAX; i++)
        if (s_cbt[i].ref_id == ref) return &s_cbt[i];
    return NULL;
}

OskCombatant *osk_combatant_add(u32 ref) {
    OskCombatant *c = osk_combatant_get(ref);
    if (!ref) return NULL;
    if (c) {
        c->seen = s_tick;
        return c;
    }
    int pick = -1;
    for (u32 i = 0; i < OSK_COMBATANTS_MAX && pick < 0; i++)
        if (!s_cbt[i].ref_id) pick = (int)i;
    /* full: the one not seen for longest among the bystanders gone from this tick, then among all gone, then the bystanders, then all.
     * (Evicting by last hit alone threw out actors standing here and registered them again every frame.) */
    for (int pass = 0; pass < 4 && pick < 0; pass++) {
        u32 best = 0;
        for (u32 i = 0; i < OSK_COMBATANTS_MAX; i++) {
            const OskCombatant *e = &s_cbt[i];
            const u32 age = s_tick - e->seen;
            if (pass < 2 && age < 2) continue;
            if (pass != 1 && pass != 3 && (e->flags & (OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT))) continue;
            if (pick < 0 || age > best) { best = age; pick = (int)i; }
        }
    }
    c = &s_cbt[pick];
    memset(c, 0, sizeof *c);
    c->ref_id = ref;
    c->last_hit_t = 1e9f;
    c->seen = s_tick;
    return c;
}

void osk_combatant_touch(OskCombatant *c) {
    if (c) c->seen = s_tick;
}

void osk_combatants_update(f32 dt, const OskCombatGmst *g) {
    s_tick++;
    for (u32 i = 0; i < OSK_COMBATANTS_MAX; i++) {
        OskCombatant *c = &s_cbt[i];
        if (!c->ref_id) continue;
        if (c->stagger_t > 0.f) c->stagger_t -= dt;
        if (c->last_hit_t < 1e8f) c->last_hit_t += dt;
        if (c->flags & OSK_CBT_F_DEAD) continue;
        if ((c->flags & OSK_CBT_F_IN_COMBAT) && c->last_hit_t > 20.f && !(c->flags & OSK_CBT_F_HOSTILE))
            c->flags &= ~OSK_CBT_F_IN_COMBAT;
        osk_av_regen(&c->av, (c->flags & OSK_CBT_F_IN_COMBAT) || c->foe || c->last_hit_t < 10.f, dt, g);
    }
}

u32 osk_combatants_count(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_COMBATANTS_MAX; i++) n += s_cbt[i].ref_id != 0;
    return n;
}

OskCombatant *osk_combatant_at(u32 i) { return i < OSK_COMBATANTS_MAX && s_cbt[i].ref_id ? &s_cbt[i] : NULL; }
