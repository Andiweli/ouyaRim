/* Crime, Hold Bounties, Witnesses, Guard Arrest, Yield, Jail & Pickpocketing (Skyrim LE). */
#include "game/crime.h"

#include <stdio.h>
#include <string.h>

static const struct {
    const char *name;
    u32 faction_form;
} kHolds[OSK_HOLD_COUNT] = {
    {"Whiterun",   OSK_CRIME_FACTION_WHITERUN},
    {"Falkreath",  OSK_CRIME_FACTION_FALKREATH},
    {"Haafingar",  OSK_CRIME_FACTION_HAAFINGAR},
    {"Eastmarch",  OSK_CRIME_FACTION_EASTMARCH},
    {"The Rift",   OSK_CRIME_FACTION_RIFT},
    {"The Reach",  OSK_CRIME_FACTION_REACH},
    {"Hjaalmarch", OSK_CRIME_FACTION_HJAALMARCH},
    {"The Pale",   OSK_CRIME_FACTION_PALE},
    {"Winterhold", OSK_CRIME_FACTION_WINTERHOLD},
};

static int bad_hold(OskHold hold) { return (u32)hold >= (u32)OSK_HOLD_COUNT; }
static f32 clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

const char *osk_crime_hold_name(OskHold hold) {
    return bad_hold(hold) ? "Unknown" : kHolds[hold].name;
}

u32 osk_crime_hold_faction(OskHold hold) {
    return bad_hold(hold) ? 0u : kHolds[hold].faction_form;
}

int osk_crime_hold_from_faction(u32 faction_form) {
    if (!faction_form) return -1;
    for (int i = 0; i < OSK_HOLD_COUNT; i++)
        if (kHolds[i].faction_form == faction_form) return i;
    return -1;
}

int osk_crime_kind_is_violent(OskCrimeKind kind) {
    return kind == OSK_CRIME_ASSAULT || kind == OSK_CRIME_MURDER || kind == OSK_CRIME_WEREWOLF_TRANSFORM;
}

u32 osk_crime_default_bounty(OskCrimeKind kind, u32 item_value) {
    switch (kind) {
    case OSK_CRIME_THEFT:              return item_value >= 2u ? item_value / 2u : 1u;
    case OSK_CRIME_PICKPOCKET:         return OSK_BOUNTY_PICKPOCKET;
    case OSK_CRIME_TRESPASS:           return OSK_BOUNTY_TRESPASS;
    case OSK_CRIME_ASSAULT:            return OSK_BOUNTY_ASSAULT;
    case OSK_CRIME_HORSE_THEFT:        return OSK_BOUNTY_HORSE_THEFT;
    case OSK_CRIME_MURDER:             return OSK_BOUNTY_MURDER;
    case OSK_CRIME_JAILBREAK:          return OSK_BOUNTY_JAILBREAK;
    case OSK_CRIME_WEREWOLF_TRANSFORM: return OSK_BOUNTY_WEREWOLF_TRANSFORM;
    default:                           return 0u;
    }
}

void osk_crime_init(OskCrimeSys *c) {
    if (!c) return;
    memset(c, 0, sizeof *c);
}

static void clear_hold_incidents(OskCrimeSys *c, OskHold hold) {
    for (u32 i = 0; i < OSK_CRIME_MAX_INCIDENTS; i++) {
        if (c->incidents[i].active && c->incidents[i].hold == (u8)hold) {
            memset(&c->incidents[i], 0, sizeof c->incidents[i]);
        }
    }
}

static int alloc_incident(OskCrimeSys *c) {
    for (u32 i = 0; i < OSK_CRIME_MAX_INCIDENTS; i++) {
        if (!c->incidents[i].active) return (int)i;
    }
    /* Evict oldest slot 0 by shifting left so recent witness tracking stays bounded with zero allocation. */
    memmove(&c->incidents[0], &c->incidents[1], (OSK_CRIME_MAX_INCIDENTS - 1u) * sizeof c->incidents[0]);
    memset(&c->incidents[OSK_CRIME_MAX_INCIDENTS - 1u], 0, sizeof c->incidents[0]);
    return (int)(OSK_CRIME_MAX_INCIDENTS - 1u);
}

int osk_crime_report(OskCrimeSys *c, OskHold hold, OskCrimeKind kind, u32 amount, u32 witness_ref) {
    if (!c || bad_hold(hold) || (u32)kind >= (u32)OSK_CRIME_KIND_COUNT) return -1;
    OskHoldCrime *h = &c->holds[hold];

    /* Update crime counters regardless of witness (matching Skyrim's Crime stats page). */
    switch (kind) {
    case OSK_CRIME_THEFT:       h->stolen_count++; break;
    case OSK_CRIME_TRESPASS:    h->trespasses++; break;
    case OSK_CRIME_ASSAULT:     h->assaults++; break;
    case OSK_CRIME_HORSE_THEFT: h->horse_thefts++; break;
    case OSK_CRIME_MURDER:      h->murders++; break;
    default: break;
    }

    if (witness_ref == 0u) {
        c->rev++;
        return -1; /* unwitnessed: no bounty */
    }

    u32 bounty_add = 0u;
    if (kind == OSK_CRIME_THEFT) {
        bounty_add = osk_crime_default_bounty(OSK_CRIME_THEFT, amount);
    } else {
        bounty_add = amount > 0u ? amount : osk_crime_default_bounty(kind, 0u);
    }
    const u32 violent_add = osk_crime_kind_is_violent(kind) ? bounty_add : 0u;

    h->bounty += bounty_add;
    h->violent_bounty += violent_add;
    h->lifetime_bounty += bounty_add;
    if (kind == OSK_CRIME_MURDER) h->has_active_murder = 1;
    if (h->bounty > c->largest_bounty) c->largest_bounty = h->bounty;

    const int idx = alloc_incident(c);
    OskCrimeIncident *inc = &c->incidents[idx];
    memset(inc, 0, sizeof *inc);
    inc->active = 1;
    inc->hold = (u8)hold;
    inc->kind = (u8)kind;
    inc->bounty_added = bounty_add;
    inc->violent_added = violent_add;
    inc->witnesses[0] = witness_ref;
    inc->witness_count = 1;

    c->rev++;
    return idx;
}

int osk_crime_add_witness(OskCrimeSys *c, int incident_id, u32 witness_ref) {
    if (!c || witness_ref == 0u || incident_id < 0 || (u32)incident_id >= OSK_CRIME_MAX_INCIDENTS) return 0;
    OskCrimeIncident *inc = &c->incidents[incident_id];
    if (!inc->active) return 0;
    for (u8 i = 0; i < inc->witness_count; i++) {
        if (inc->witnesses[i] == witness_ref) return 0; /* already tracked */
    }
    if (inc->witness_count >= OSK_CRIME_MAX_WITNESSES) return 0;
    inc->witnesses[inc->witness_count++] = witness_ref;
    c->rev++;
    return 1;
}

static void refresh_active_murder(OskCrimeSys *c, OskHold hold) {
    OskHoldCrime *h = &c->holds[hold];
    if (h->bounty == 0u || h->violent_bounty < OSK_BOUNTY_MURDER) {
        int any_murder = 0;
        for (u32 i = 0; i < OSK_CRIME_MAX_INCIDENTS; i++) {
            if (c->incidents[i].active && c->incidents[i].hold == (u8)hold && c->incidents[i].kind == OSK_CRIME_MURDER) {
                any_murder = 1;
                break;
            }
        }
        if (!any_murder) h->has_active_murder = 0;
    }
}

u32 osk_crime_witness_killed(OskCrimeSys *c, u32 witness_ref, char *out_msg, size_t out_msg_cap) {
    if (out_msg && out_msg_cap > 0) out_msg[0] = '\0';
    if (!c || witness_ref == 0u) return 0u;

    u32 removed_per_hold[OSK_HOLD_COUNT];
    memset(removed_per_hold, 0, sizeof removed_per_hold);
    u32 total_removed = 0u;

    for (u32 i = 0; i < OSK_CRIME_MAX_INCIDENTS; i++) {
        OskCrimeIncident *inc = &c->incidents[i];
        if (!inc->active || inc->hold >= OSK_HOLD_COUNT) continue;
        int found = -1;
        for (u8 w = 0; w < inc->witness_count; w++) {
            if (inc->witnesses[w] == witness_ref) {
                found = (int)w;
                break;
            }
        }
        if (found < 0) continue;

        /* Remove this witness from the incident. */
        inc->witnesses[found] = inc->witnesses[--inc->witness_count];
        inc->witnesses[inc->witness_count] = 0u;

        /* If no witnesses remain, erase this incident's bounty. */
        if (inc->witness_count == 0) {
            OskHoldCrime *h = &c->holds[inc->hold];
            const u32 rem_b = inc->bounty_added <= h->bounty ? inc->bounty_added : h->bounty;
            const u32 rem_v = inc->violent_added <= h->violent_bounty ? inc->violent_added : h->violent_bounty;
            h->bounty -= rem_b;
            h->violent_bounty -= rem_v;
            if (h->violent_bounty > h->bounty) h->violent_bounty = h->bounty;
            removed_per_hold[inc->hold] += rem_b;
            total_removed += rem_b;
            const OskHold hold = (OskHold)inc->hold;
            memset(inc, 0, sizeof *inc);
            refresh_active_murder(c, hold);
            if (h->bounty == 0u) h->resisted_arrest = 0;
        }
    }

    if (total_removed > 0u) {
        c->last_message[0] = '\0';
        for (int h = 0; h < OSK_HOLD_COUNT; h++) {
            if (removed_per_hold[h] > 0u) {
                snprintf(c->last_message, sizeof c->last_message, "Last witness killed. %u bounty removed from %s.",
                         (unsigned)removed_per_hold[h], kHolds[h].name);
                break;
            }
        }
        if (out_msg && out_msg_cap > 0) snprintf(out_msg, out_msg_cap, "%s", c->last_message);
        c->rev++;
    }
    return total_removed;
}

OskGuardReaction osk_crime_guard_check(const OskCrimeSys *c, OskHold hold) {
    if (!c || bad_hold(hold)) return OSK_GUARD_IGNORE;
    const OskHoldCrime *h = &c->holds[hold];
    if (h->bounty == 0u) return OSK_GUARD_IGNORE;
    if (h->resisted_arrest || h->has_active_murder || h->bounty >= OSK_BOUNTY_MURDER) return OSK_GUARD_ATTACK;
    if (h->bounty >= OSK_BOUNTY_ASSAULT || h->violent_bounty > 0u) return OSK_GUARD_ARREST;
    return OSK_GUARD_WARN;
}

void osk_crime_resist_arrest(OskCrimeSys *c, OskHold hold) {
    if (!c || bad_hold(hold)) return;
    if (c->holds[hold].bounty > 0u) {
        c->holds[hold].resisted_arrest = 1;
        c->rev++;
    }
}

int osk_crime_yield(OskCrimeSys *c, OskHold hold) {
    if (!c || bad_hold(hold)) return 0;
    OskHoldCrime *h = &c->holds[hold];
    if (h->bounty == 0u) return 0;
    /* Skyrim LE: sheathing weapon when guards attack with non-murder bounty yields into arrest dialog;
     * active murder bounty (or >= murder bounty threshold) causes guards to reject yield and keep fighting. */
    if (h->has_active_murder || h->bounty >= OSK_BOUNTY_MURDER) return 0;
    h->resisted_arrest = 0;
    c->rev++;
    return 1;
}

int osk_crime_pay_fine(OskCrimeSys *c, OskHold hold, u32 player_gold, u32 *out_gold_paid, int *out_confiscate_stolen) {
    if (out_gold_paid) *out_gold_paid = 0u;
    if (out_confiscate_stolen) *out_confiscate_stolen = 0;
    if (!c || bad_hold(hold)) return 0;
    OskHoldCrime *h = &c->holds[hold];
    if (h->bounty == 0u || player_gold < h->bounty) return 0;

    const u32 paid = h->bounty;
    h->bounty = 0u;
    h->violent_bounty = 0u;
    h->resisted_arrest = 0;
    h->has_active_murder = 0;
    clear_hold_incidents(c, hold);
    c->fines_paid++;
    c->rev++;

    if (out_gold_paid) *out_gold_paid = paid;
    if (out_confiscate_stolen) *out_confiscate_stolen = 1;
    return 1;
}

int osk_crime_go_to_jail(OskCrimeSys *c, OskHold hold, u32 *out_days_served, f32 *out_skill_xp_lost) {
    if (out_days_served) *out_days_served = 0u;
    if (out_skill_xp_lost) *out_skill_xp_lost = 0.f;
    if (!c || bad_hold(hold)) return 0;
    OskHoldCrime *h = &c->holds[hold];
    if (h->bounty == 0u) return 0;

    /* Skyrim LE: 1 day per 100 gold, clamped to [1, 7] days. */
    u32 days = (h->bounty + 99u) / 100u;
    if (days < 1u) days = 1u;
    if (days > 7u) days = 7u;
    const f32 xp_lost_frac = (f32)days / 7.0f;

    h->bounty = 0u;
    h->violent_bounty = 0u;
    h->resisted_arrest = 0;
    h->has_active_murder = 0;
    clear_hold_incidents(c, hold);
    c->times_jailed++;
    c->days_jailed += days;
    c->rev++;

    if (out_days_served) *out_days_served = days;
    if (out_skill_xp_lost) *out_skill_xp_lost = xp_lost_frac;
    return 1;
}

void osk_crime_apply_jail_xp_loss(OskPlayerSkills *skills, u32 days_served) {
    if (!skills || days_served == 0u) return;
    if (days_served > 7u) days_served = 7u;
    /* Skyrim LE: deduct XP progress from up to `days_served` random skills with progress (never wiping all 18 skills!). */
    int cand[OSK_SKILL_COUNT];
    u32 cand_n = 0u;
    for (int i = 0; i < OSK_SKILL_COUNT; i++) {
        if (skills->xp[i] > 0.f) cand[cand_n++] = i;
    }
    if (cand_n == 0u) return;
    u32 rng = (skills->rev ^ (days_served * 0x9E3779B9u) ^ 0xA511E9B3u);
    if (!rng) rng = 0x51A9C3E7u;
    const u32 count = days_served < cand_n ? days_served : cand_n;
    const f32 keep = 1.0f - ((f32)days_served / 8.0f);
    for (u32 k = 0; k < count; k++) {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        const u32 pick = k + (rng % (cand_n - k));
        const int tmp = cand[k];
        cand[k] = cand[pick];
        cand[pick] = tmp;
        const int sk = cand[k];
        skills->xp[sk] *= keep;
        if (skills->xp[sk] < 0.001f) skills->xp[sk] = 0.f;
    }
    skills->rev++;
}

/* ---- Pickpocketing ---- */
void osk_crime_pickpocket_fill_perks(OskPickpocketParams *p, OskPerkHasFn has_perk, void *user) {
    if (!p) return;
    static const u32 kLightFingers[5] = {
        OSK_PERK_LIGHT_FINGERS_1, OSK_PERK_LIGHT_FINGERS_2, OSK_PERK_LIGHT_FINGERS_3,
        OSK_PERK_LIGHT_FINGERS_4, OSK_PERK_LIGHT_FINGERS_5
    };
    p->light_fingers_rank = (u8)osk_perk_rank_count(has_perk, user, kLightFingers, 5);
    p->perk_night_thief = (u8)(has_perk && has_perk(user, OSK_PERK_NIGHT_THIEF) ? 1 : 0);
    p->perk_cutpurse = (u8)(has_perk && has_perk(user, OSK_PERK_CUTPURSE) ? 1 : 0);
    p->perk_keymaster = (u8)(has_perk && has_perk(user, OSK_PERK_KEYMASTER) ? 1 : 0);
    p->perk_misdirection = (u8)(has_perk && has_perk(user, OSK_PERK_MISDIRECTION) ? 1 : 0);
    p->perk_perfect_touch = (u8)(has_perk && has_perk(user, OSK_PERK_PERFECT_TOUCH) ? 1 : 0);
    p->perk_poisoned = (u8)(has_perk && has_perk(user, OSK_PERK_POISONED) ? 1 : 0);
}

f32 osk_crime_pickpocket_chance(const OskPickpocketParams *p) {
    if (!p) return 0.f;
    /* Hard perk gates */
    if (p->is_equipped_weapon && !p->perk_misdirection) return 0.f;
    if (p->is_equipped_armor && !p->perk_perfect_touch) return 0.f;
    if (p->is_poison_plant && !p->perk_poisoned) return 0.f;

    /* Keymaster: keys are always 100% (bypasses the 90% cap). */
    if (p->is_key && p->perk_keymaster) return 100.f;

    const f32 p_skill = p->player_skill == p->player_skill ? (p->player_skill > 0.f ? p->player_skill : 0.f) : 0.f;
    const f32 t_skill = p->target_skill == p->target_skill ? (p->target_skill > 0.f ? p->target_skill : 0.f) : 0.f;
    const f32 val = p->item_value == p->item_value && p->item_value > 0.f ? p->item_value : 0.f;
    const f32 wt = p->item_weight == p->item_weight && p->item_weight > 0.f ? p->item_weight : 0.f;
    const u8 lf = p->light_fingers_rank > 5u ? 5u : p->light_fingers_rank;

    /* Base Skyrim LE Pickpocket formula with Light Fingers, Cutpurse, Night Thief, detection & equipped penalties. */
    const f32 skill_term = 40.0f + 1.5f * p_skill - 0.5f * t_skill;
    const f32 lf_mult = 1.0f + 0.20f * (f32)lf;
    const f32 pen_scale = 1.0f / (1.0f + 0.10f * (f32)lf);
    const f32 value_pen = val * 0.075f * pen_scale;
    const f32 weight_pen = wt * 2.0f * pen_scale;
    const f32 detect_pen = p->target_detected ? 25.0f : 0.0f;
    const f32 equip_pen = (p->is_equipped_weapon || p->is_equipped_armor) ? 25.0f : 0.0f;

    f32 chance = (skill_term - value_pen - weight_pen - detect_pen - equip_pen) * lf_mult;
    if (p->is_gold && p->perk_cutpurse) chance *= 1.50f;
    if (p->target_sleeping && p->perk_night_thief) chance += 25.0f;
    if (p->disease_penalty_pct == p->disease_penalty_pct && p->disease_penalty_pct > 0.f)
        chance -= p->disease_penalty_pct;

    /* TESV.exe FUN_00598db0: clamp non-gated pickpocket chance to [fPickPocketMinChance (5%), fPickPocketMaxChance (90%)]. */
    return clampf(chance, 5.0f, 90.0f);
}

/* ---- OSKV Save Chunk 'CRIM' ---- */
void osk_crime_save_fill(const OskCrimeSys *c, OskCrimeSave *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!c) return;
    out->version = OSK_CRIME_SAVE_VERSION;
    memcpy(out->holds, c->holds, sizeof out->holds);
    memcpy(out->incidents, c->incidents, sizeof out->incidents);
    out->times_jailed = c->times_jailed;
    out->days_jailed = c->days_jailed;
    out->fines_paid = c->fines_paid;
    out->largest_bounty = c->largest_bounty;
}

int osk_crime_save_apply(OskCrimeSys *c, const void *chunk, u32 size) {
    if (!c || !chunk || size < sizeof(OskCrimeSave)) return 0;
    OskCrimeSave v;
    memcpy(&v, chunk, sizeof v);
    if (v.version < 1u) return 0;

    for (u32 i = 0; i < OSK_HOLD_COUNT; i++) {
        if (v.holds[i].violent_bounty > v.holds[i].bounty) return 0;
    }
    for (u32 i = 0; i < OSK_CRIME_MAX_INCIDENTS; i++) {
        if (v.incidents[i].active) {
            if (v.incidents[i].hold >= OSK_HOLD_COUNT || v.incidents[i].kind >= OSK_CRIME_KIND_COUNT ||
                v.incidents[i].witness_count > OSK_CRIME_MAX_WITNESSES)
                return 0;
        }
    }

    memcpy(c->holds, v.holds, sizeof c->holds);
    memcpy(c->incidents, v.incidents, sizeof c->incidents);
    c->times_jailed = v.times_jailed;
    c->days_jailed = v.days_jailed;
    c->fines_paid = v.fines_paid;
    c->largest_bounty = v.largest_bounty;
    c->last_message[0] = '\0';
    c->rev++;
    return 1;
}
