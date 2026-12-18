/* Standing Stones, Divine Shrines, Diseases, Vampirism, Lycanthropy & Sleep Bonuses (Skyrim LE). */
#include "game/blessings.h"

#include <string.h>

static const OskStoneInfo kStones[OSK_STONE_COUNT] = {
    {OSK_STONE_NONE,       "None",                 0,                       0,                    0},
    {OSK_STONE_WARRIOR,    "The Warrior Stone",    OSK_STONE_AB_WARRIOR,    OSK_STONE_PK_WARRIOR, 0},
    {OSK_STONE_MAGE,       "The Mage Stone",       OSK_STONE_AB_MAGE,       OSK_STONE_PK_MAGE,    0},
    {OSK_STONE_THIEF,      "The Thief Stone",      OSK_STONE_AB_THIEF,      OSK_STONE_PK_THIEF,   0},
    {OSK_STONE_LOVER,      "The Lover Stone",      OSK_STONE_AB_LOVER,      OSK_STONE_PK_LOVER,   0},
    {OSK_STONE_APPRENTICE, "The Apprentice Stone", OSK_STONE_AB_APPRENTICE, 0,                    0},
    {OSK_STONE_ATRONACH,   "The Atronach Stone",   OSK_STONE_AB_ATRONACH,   0,                    0},
    {OSK_STONE_LADY,       "The Lady Stone",       OSK_STONE_AB_LADY,       0,                    0},
    {OSK_STONE_LORD,       "The Lord Stone",       OSK_STONE_AB_LORD,       0,                    0},
    {OSK_STONE_RITUAL,     "The Ritual Stone",     0,                       0,                    OSK_STONE_PW_RITUAL},
    {OSK_STONE_SERPENT,    "The Serpent Stone",    0,                       0,                    OSK_STONE_PW_SERPENT},
    {OSK_STONE_SHADOW,     "The Shadow Stone",     0,                       0,                    OSK_STONE_PW_SHADOW},
    {OSK_STONE_STEED,      "The Steed Stone",      OSK_STONE_AB_STEED,      0,                    0},
    {OSK_STONE_TOWER,      "The Tower Stone",      0,                       0,                    OSK_STONE_PW_TOWER},
};

static const OskShrineInfo kShrines[OSK_SHRINE_COUNT] = {
    {OSK_SHRINE_NONE,     "None",                 0},
    {OSK_SHRINE_AKATOSH,  "Blessing of Akatosh",  OSK_SHRINE_SPEL_AKATOSH},
    {OSK_SHRINE_ARKAY,    "Blessing of Arkay",    OSK_SHRINE_SPEL_ARKAY},
    {OSK_SHRINE_DIBELLA,  "Blessing of Dibella",  OSK_SHRINE_SPEL_DIBELLA},
    {OSK_SHRINE_JULIANOS, "Blessing of Julianos", OSK_SHRINE_SPEL_JULIANOS},
    {OSK_SHRINE_KYNARETH, "Blessing of Kynareth", OSK_SHRINE_SPEL_KYNARETH},
    {OSK_SHRINE_MARA,     "Blessing of Mara",     OSK_SHRINE_SPEL_MARA},
    {OSK_SHRINE_STENDARR, "Blessing of Stendarr", OSK_SHRINE_SPEL_STENDARR},
    {OSK_SHRINE_TALOS,    "Blessing of Talos",    OSK_SHRINE_SPEL_TALOS},
    {OSK_SHRINE_ZENITHAR, "Blessing of Zenithar", OSK_SHRINE_SPEL_ZENITHAR},
};

static const OskDiseaseInfo kDiseases[OSK_DISEASE_COUNT] = {
    {OSK_DISEASE_ROCKJOINT,           "Rockjoint",           OSK_DISEASE_SPEL_ROCKJOINT},
    {OSK_DISEASE_WITBANE,             "Witbane",             OSK_DISEASE_SPEL_WITBANE},
    {OSK_DISEASE_ATAXIA,              "Ataxia",              OSK_DISEASE_SPEL_ATAXIA},
    {OSK_DISEASE_BONE_BREAK_FEVER,    "Bone Break Fever",    OSK_DISEASE_SPEL_BONE_BREAK_FEVER},
    {OSK_DISEASE_BRAIN_ROT,           "Brain Rot",           OSK_DISEASE_SPEL_BRAIN_ROT},
    {OSK_DISEASE_RATTLES,             "Rattles",             OSK_DISEASE_SPEL_RATTLES},
    {OSK_DISEASE_SANGUINARE_VAMPIRIS, "Sanguinare Vampiris", OSK_DISEASE_SPEL_SANGUINARE},
};

static int finite_in(f32 v, f32 lo, f32 hi) { return v == v && v >= lo && v <= hi; }
static f32 clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

const OskStoneInfo *osk_blessings_stone_info(OskStandingStone stone) {
    if ((u32)stone >= (u32)OSK_STONE_COUNT) return &kStones[OSK_STONE_NONE];
    return &kStones[stone];
}

OskStandingStone osk_blessings_stone_from_form(u32 form_id) {
    if (!form_id) return OSK_STONE_NONE;
    for (int i = 1; i < OSK_STONE_COUNT; i++) {
        if (kStones[i].ability_form == form_id || kStones[i].perk_form == form_id || kStones[i].power_form == form_id)
            return kStones[i].id;
    }
    return OSK_STONE_NONE;
}

const OskShrineInfo *osk_blessings_shrine_info(OskShrineDivine shrine) {
    if ((u32)shrine >= (u32)OSK_SHRINE_COUNT) return &kShrines[OSK_SHRINE_NONE];
    return &kShrines[shrine];
}

OskShrineDivine osk_blessings_shrine_from_form(u32 form_id) {
    if (!form_id) return OSK_SHRINE_NONE;
    for (int i = 1; i < OSK_SHRINE_COUNT; i++)
        if (kShrines[i].spell_form == form_id) return kShrines[i].id;
    return OSK_SHRINE_NONE;
}

const OskDiseaseInfo *osk_blessings_disease_info(OskDisease disease) {
    if ((u32)disease >= (u32)OSK_DISEASE_COUNT) return NULL;
    return &kDiseases[disease];
}

void osk_blessings_init(OskBlessings *b) {
    if (!b) return;
    memset(b, 0, sizeof *b);
}

int osk_blessings_has_stone(const OskBlessings *b, OskStandingStone stone) {
    if (!b || stone <= OSK_STONE_NONE || stone >= OSK_STONE_COUNT) return 0;
    if (b->active_stone == (u8)stone) return 1;
    if (b->aetherial_crown_equipped && b->crown_stone == (u8)stone) return 1;
    return 0;
}

int osk_blessings_activate_stone(OskBlessings *b, OskStandingStone stone) {
    if (!b || stone <= OSK_STONE_NONE || stone >= OSK_STONE_COUNT) return 0;
    const u16 bit = (u16)(1u << (unsigned)stone);
    const int newly_discovered = (b->stones_discovered_mask & bit) == 0;
    b->stones_discovered_mask |= bit;

    if (b->active_stone != (u8)stone) {
        if (b->aetherial_crown_equipped && b->active_stone != OSK_STONE_NONE) {
            /* Aetherial Crown stores the previously active stone in its second slot. */
            b->crown_stone = b->active_stone;
        }
        b->active_stone = (u8)stone;
        if (b->crown_stone == b->active_stone) b->crown_stone = OSK_STONE_NONE;
    }

    /* Lover Stone is mutually exclusive with Rested sleep bonuses. */
    if (osk_blessings_has_stone(b, OSK_STONE_LOVER)) {
        b->rested_tier = OSK_SKILL_RESTED_NONE;
        b->rested_hours_left = 0.f;
    }
    b->rev++;
    return newly_discovered;
}

void osk_blessings_set_aetherial_crown(OskBlessings *b, int equipped) {
    if (!b) return;
    b->aetherial_crown_equipped = (u8)(equipped ? 1 : 0);
    if (b->aetherial_crown_equipped && b->crown_stone == b->active_stone) b->crown_stone = OSK_STONE_NONE;
    if (osk_blessings_has_stone(b, OSK_STONE_LOVER)) {
        b->rested_tier = OSK_SKILL_RESTED_NONE;
        b->rested_hours_left = 0.f;
    }
    b->rev++;
}

int osk_blessings_cure_diseases(OskBlessings *b) {
    if (!b) return 0;
    int cured = 0;
    for (int i = 0; i < OSK_DISEASE_COUNT; i++) {
        if (b->disease_mask & (1u << (unsigned)i)) cured++;
    }
    b->disease_mask = 0;
    b->sanguinare_hours = 0.f;
    if (cured > 0) b->rev++;
    return cured;
}

int osk_blessings_activate_shrine(OskBlessings *b, OskShrineDivine shrine) {
    if (!b || shrine <= OSK_SHRINE_NONE || shrine >= OSK_SHRINE_COUNT) return 0;
    const int cured = osk_blessings_cure_diseases(b);
    b->active_shrine = (u8)shrine;
    b->shrine_time_left_s = OSK_SHRINE_DURATION_S;
    b->rev++;
    return cured;
}

int osk_blessings_has_disease(const OskBlessings *b, OskDisease disease) {
    if (!b || (u32)disease >= (u32)OSK_DISEASE_COUNT) return 0;
    return (b->disease_mask & (1u << (unsigned)disease)) != 0;
}

int osk_blessings_contract_disease(OskBlessings *b, OskDisease disease, f32 disease_resist_pct, f32 roll_01) {
    if (!b || (u32)disease >= (u32)OSK_DISEASE_COUNT) return 0;
    /* Vampires and Werewolves have 100% disease immunity. */
    if (b->vampire_stage > 0 || b->is_werewolf) return 0;
    if (osk_blessings_has_disease(b, disease)) return 0;
    if (disease_resist_pct != disease_resist_pct) disease_resist_pct = 0.f;
    if (roll_01 != roll_01) roll_01 = 1.f;
    const f32 res = clampf(disease_resist_pct, 0.f, 100.f);
    if (res >= 100.f) return 0;
    const f32 chance = (100.f - res) * 0.01f;
    if (roll_01 >= chance) return 0;

    b->disease_mask |= (1u << (unsigned)disease);
    if (disease == OSK_DISEASE_SANGUINARE_VAMPIRIS) b->sanguinare_hours = 0.f;
    b->diseases_contracted++;
    b->rev++;
    return 1;
}

int osk_blessings_vampire_feed(OskBlessings *b) {
    if (!b || b->vampire_stage == 0) return 0;
    b->vampire_stage = 1;
    b->vampire_hours_unfed = 0.f;
    b->vampire_feeds++;
    b->rev++;
    return 1;
}

int osk_blessings_cure_vampirism(OskBlessings *b) {
    if (!b) return 0;
    const int had = (b->vampire_stage > 0) || osk_blessings_has_disease(b, OSK_DISEASE_SANGUINARE_VAMPIRIS);
    b->vampire_stage = 0;
    b->vampire_hours_unfed = 0.f;
    b->disease_mask &= ~(1u << (unsigned)OSK_DISEASE_SANGUINARE_VAMPIRIS);
    b->sanguinare_hours = 0.f;
    if (had) b->rev++;
    return had ? 1 : 0;
}

void osk_blessings_set_werewolf(OskBlessings *b, int enabled) {
    if (!b) return;
    b->is_werewolf = (u8)(enabled ? 1 : 0);
    if (b->is_werewolf) {
        /* Lycanthropy is mutually exclusive with Vampirism, cures all diseases, and blocks sleep bonuses. */
        b->vampire_stage = 0;
        b->vampire_hours_unfed = 0.f;
        b->disease_mask = 0;
        b->sanguinare_hours = 0.f;
        b->rested_tier = OSK_SKILL_RESTED_NONE;
        b->rested_hours_left = 0.f;
    } else {
        b->beast_form_active = 0;
        b->beast_form_time_left_s = 0.f;
    }
    b->rev++;
}

int osk_blessings_beast_form_start(OskBlessings *b) {
    if (!b || !b->is_werewolf) return 0;
    b->beast_form_active = 1;
    b->beast_form_time_left_s = OSK_BEAST_FORM_BASE_S;
    b->beast_transformations++;
    b->rev++;
    return 1;
}

int osk_blessings_beast_form_feed(OskBlessings *b) {
    if (!b || !b->is_werewolf || !b->beast_form_active) return 0;
    b->beast_form_time_left_s += OSK_BEAST_FORM_FEED_S;
    b->rev++;
    return 1;
}

void osk_blessings_beast_form_end(OskBlessings *b) {
    if (!b || !b->beast_form_active) return;
    b->beast_form_active = 0;
    b->beast_form_time_left_s = 0.f;
    b->rev++;
}

int osk_blessings_on_sleep(OskBlessings *b, int owned_bed, int spouse_present) {
    if (!b) return OSK_SKILL_RESTED_NONE;
    if (b->is_werewolf || osk_blessings_has_stone(b, OSK_STONE_LOVER)) {
        b->rested_tier = OSK_SKILL_RESTED_NONE;
        b->rested_hours_left = 0.f;
        b->rev++;
        return OSK_SKILL_RESTED_NONE;
    }
    int tier = OSK_SKILL_RESTED;
    if (spouse_present) tier = OSK_SKILL_LOVERS_COMFORT;
    else if (owned_bed) tier = OSK_SKILL_WELL_RESTED;
    b->rested_tier = (u8)tier;
    b->rested_hours_left = OSK_RESTED_DURATION_H;
    b->rev++;
    return tier;
}

void osk_blessings_update_real_time(OskBlessings *b, f32 dt_s) {
    if (!b || !(dt_s > 0.f) || dt_s != dt_s) return;
    if (b->active_shrine != OSK_SHRINE_NONE) {
        b->shrine_time_left_s -= dt_s;
        if (b->shrine_time_left_s <= 0.f) {
            b->active_shrine = OSK_SHRINE_NONE;
            b->shrine_time_left_s = 0.f;
            b->rev++;
        }
    }
    if (b->beast_form_active) {
        b->beast_form_time_left_s -= dt_s;
        if (b->beast_form_time_left_s <= 0.f) {
            b->beast_form_active = 0;
            b->beast_form_time_left_s = 0.f;
            b->rev++;
        }
    }
}

void osk_blessings_advance_game_hours(OskBlessings *b, f32 game_hours) {
    if (!b || !(game_hours > 0.f) || game_hours != game_hours) return;

    /* Sleep rested bonus decays over 8 in-game hours. */
    if (b->rested_tier != OSK_SKILL_RESTED_NONE) {
        b->rested_hours_left -= game_hours;
        if (b->rested_hours_left <= 0.f) {
            b->rested_tier = OSK_SKILL_RESTED_NONE;
            b->rested_hours_left = 0.f;
            b->rev++;
        }
    }

    /* Sanguinare Vampiris 72-hour incubation into Stage 1 Vampirism. */
    if (b->vampire_stage == 0 && osk_blessings_has_disease(b, OSK_DISEASE_SANGUINARE_VAMPIRIS)) {
        b->sanguinare_hours += game_hours;
        if (b->sanguinare_hours >= OSK_VAMP_INCUBATION_H) {
            const f32 overflow_h = b->sanguinare_hours - OSK_VAMP_INCUBATION_H;
            b->disease_mask = 0; /* Full vampirism confers 100% disease immunity */
            b->sanguinare_hours = 0.f;
            b->vampire_stage = 1;
            b->vampire_hours_unfed = 0.f;
            b->rev++;
            if (overflow_h > 0.f) {
                b->vampire_hours_unfed = overflow_h;
                u32 extra_stages = (u32)(b->vampire_hours_unfed / OSK_VAMP_STAGE_STEP_H);
                u32 stage = 1u + extra_stages;
                if (stage > 4u) stage = 4u;
                b->vampire_stage = (u8)stage;
            }
        }
        return;
    }

    /* Vampire hunger progression: +1 stage per 24 in-game hours unfed, up to Stage 4. */
    if (b->vampire_stage > 0) {
        b->vampire_hours_unfed += game_hours;
        u32 stage = 1u + (u32)(b->vampire_hours_unfed / OSK_VAMP_STAGE_STEP_H);
        if (stage > 4u) stage = 4u;
        if (stage > b->vampire_stage) {
            b->vampire_stage = (u8)stage;
            b->rev++;
        }
    }
}

static void apply_stone(OskStandingStone stone, OskBlessingBonuses *out, int is_crown) {
    if (stone <= OSK_STONE_NONE || stone >= OSK_STONE_COUNT) return;
    const OskStoneInfo *info = &kStones[stone];
    if (info->power_form) {
        if (is_crown) out->crown_power_form = info->power_form;
        else out->active_power_form = info->power_form;
    }
    switch (stone) {
    case OSK_STONE_WARRIOR:    out->skill_stone_mask |= OSK_SKILL_STONE_WARRIOR; break;
    case OSK_STONE_THIEF:      out->skill_stone_mask |= OSK_SKILL_STONE_THIEF; break;
    case OSK_STONE_MAGE:       out->skill_stone_mask |= OSK_SKILL_STONE_MAGE; break;
    case OSK_STONE_LOVER:      out->skill_stone_mask |= OSK_SKILL_STONE_LOVER; break;
    case OSK_STONE_APPRENTICE:
        out->magicka_regen_pct += 100.f;
        out->magic_resist_pct -= 100.f;
        break;
    case OSK_STONE_ATRONACH:
        out->magicka_bonus += 50.f;
        out->spell_absorb_pct += 50.f;
        out->magicka_regen_pct -= 50.f;
        break;
    case OSK_STONE_LADY:
        out->health_regen_pct += 25.f;
        out->stamina_regen_pct += 25.f;
        break;
    case OSK_STONE_LORD:
        out->armor_rating_bonus += 50.f;
        out->magic_resist_pct += 25.f;
        break;
    case OSK_STONE_STEED:
        out->carry_weight_bonus += 100.f;
        out->weightless_equipped_armor = 1;
        break;
    default:
        break;
    }
}

void osk_blessings_compute(const OskBlessings *b, int in_sunlight, OskBlessingBonuses *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    out->shout_cooldown_mult = 1.0f;
    if (!b) return;

    /* 1. Standing Stones (primary + optional Aetherial Crown slot) */
    apply_stone((OskStandingStone)b->active_stone, out, 0);
    if (b->aetherial_crown_equipped && b->crown_stone != OSK_STONE_NONE && b->crown_stone != b->active_stone) {
        apply_stone((OskStandingStone)b->crown_stone, out, 1);
    }

    /* 2. 9 Divines Shrine Blessing */
    switch ((OskShrineDivine)b->active_shrine) {
    case OSK_SHRINE_AKATOSH:  out->magicka_regen_pct += 10.f; break;
    case OSK_SHRINE_ARKAY:    out->health_bonus += 25.f; break;
    case OSK_SHRINE_DIBELLA:  out->skill_bonus[OSK_AV_SPEECHCRAFT - OSK_AV_FIRST_SKILL] += 10.f; break;
    case OSK_SHRINE_JULIANOS: out->magicka_bonus += 25.f; break;
    case OSK_SHRINE_KYNARETH: out->stamina_bonus += 25.f; break;
    case OSK_SHRINE_MARA:     out->restoration_mag_pct += 10.f; break;
    case OSK_SHRINE_STENDARR: out->block_pct += 10.f; break;
    case OSK_SHRINE_TALOS:    out->shout_cooldown_mult *= 0.80f; break;
    case OSK_SHRINE_ZENITHAR: out->barter_bonus_pct += 10.f; break;
    default: break;
    }

    /* 3. Active Diseases */
    if (osk_blessings_has_disease(b, OSK_DISEASE_ROCKJOINT)) out->melee_damage_pct -= 25.f;
    if (osk_blessings_has_disease(b, OSK_DISEASE_WITBANE)) out->magicka_regen_pct -= 50.f;
    if (osk_blessings_has_disease(b, OSK_DISEASE_ATAXIA)) {
        out->lockpick_penalty_pct += 25.f;
        out->pickpocket_penalty_pct += 25.f;
    }
    if (osk_blessings_has_disease(b, OSK_DISEASE_BONE_BREAK_FEVER)) out->stamina_bonus -= 25.f;
    if (osk_blessings_has_disease(b, OSK_DISEASE_BRAIN_ROT)) out->magicka_bonus -= 25.f;
    if (osk_blessings_has_disease(b, OSK_DISEASE_RATTLES)) out->stamina_regen_pct -= 50.f;
    if (osk_blessings_has_disease(b, OSK_DISEASE_SANGUINARE_VAMPIRIS)) out->health_bonus -= 25.f;

    /* 4. Vampirism (Stages 1..4) */
    if (b->vampire_stage >= 1 && b->vampire_stage <= 4) {
        static const u32 kServant[4] = {
            OSK_VAMP_POWER_SERVANT_1, OSK_VAMP_POWER_SERVANT_2,
            OSK_VAMP_POWER_SERVANT_3, OSK_VAMP_POWER_SERVANT_4
        };
        const f32 stage = (f32)b->vampire_stage;
        out->disease_resist_pct += 100.f;
        out->poison_resist_pct += 100.f;
        out->frost_resist_pct += 25.f * stage;
        out->fire_resist_pct -= 25.f * stage;
        out->illusion_mag_pct += 25.f;
        out->sneak_bonus_pct += 25.f;
        out->vampire_servant_form = kServant[b->vampire_stage - 1];
        out->vampire_hated = (u8)(b->vampire_stage >= 4 ? 1 : 0);
        if (in_sunlight) {
            const f32 sun_pen = 15.f * stage;
            out->health_bonus -= sun_pen;
            out->magicka_bonus -= sun_pen;
            out->stamina_bonus -= sun_pen;
            out->health_regen_pct -= 100.f;
            out->magicka_regen_pct -= 100.f;
            out->stamina_regen_pct -= 100.f;
            out->sunlight_no_regen = 1;
        }
    }

    /* 5. Lycanthropy & Beast Form */
    if (b->is_werewolf) {
        out->disease_resist_pct += 100.f;
        if (b->beast_form_active) {
            out->beast_form_active = 1;
            out->health_bonus += 100.f;
            out->stamina_bonus += 100.f;
            out->carry_weight_bonus += 100.f;
        }
    }

    /* 6. Effective Sleep Rested Tier */
    if (!b->is_werewolf && !(out->skill_stone_mask & OSK_SKILL_STONE_LOVER) && b->rested_hours_left > 0.f) {
        out->rested_tier = b->rested_tier <= OSK_SKILL_LOVERS_COMFORT ? b->rested_tier : 0;
    } else {
        out->rested_tier = OSK_SKILL_RESTED_NONE;
    }
}

void osk_blessings_sync_skills(const OskBlessings *b, OskPlayerSkills *skills) {
    if (!b || !skills) return;
    OskBlessingBonuses bon;
    osk_blessings_compute(b, 0, &bon);
    osk_skills_set_xp_flags(skills, bon.skill_stone_mask, (int)bon.rested_tier, (int)b->is_werewolf);
    for (int i = 0; i < OSK_SKILL_COUNT; i++) skills->bless_mod[i] = bon.skill_bonus[i];
    skills->rev++;
}

/* ---- OSKV Save Chunk 'BLES' ---- */
void osk_blessings_save_fill(const OskBlessings *b, OskBlessingsSave *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!b) return;
    out->version = OSK_BLESSINGS_SAVE_VERSION;
    out->active_stone = b->active_stone;
    out->crown_stone = b->crown_stone;
    out->aetherial_crown_equipped = b->aetherial_crown_equipped;
    out->active_shrine = b->active_shrine;
    out->shrine_time_left_s = b->shrine_time_left_s;
    out->disease_mask = b->disease_mask;
    out->sanguinare_hours = b->sanguinare_hours;
    out->vampire_stage = b->vampire_stage;
    out->is_werewolf = b->is_werewolf;
    out->beast_form_active = b->beast_form_active;
    out->rested_tier = b->rested_tier;
    out->vampire_hours_unfed = b->vampire_hours_unfed;
    out->beast_form_time_left_s = b->beast_form_time_left_s;
    out->rested_hours_left = b->rested_hours_left;
    out->stones_discovered_mask = b->stones_discovered_mask;
    out->vampire_feeds = b->vampire_feeds;
    out->diseases_contracted = b->diseases_contracted;
    out->beast_transformations = b->beast_transformations;
}

int osk_blessings_save_apply(OskBlessings *b, const void *chunk, u32 size) {
    if (!b || !chunk || size < sizeof(OskBlessingsSave)) return 0;
    OskBlessingsSave v;
    memcpy(&v, chunk, sizeof v);
    if (v.version < 1u) return 0;
    if (v.active_stone >= OSK_STONE_COUNT || v.crown_stone >= OSK_STONE_COUNT) return 0;
    if (v.active_shrine >= OSK_SHRINE_COUNT) return 0;
    if (v.vampire_stage > 4u || v.rested_tier > OSK_SKILL_LOVERS_COMFORT) return 0;
    if (!finite_in(v.shrine_time_left_s, 0.f, OSK_SHRINE_DURATION_S * 2.f)) return 0;
    if (!finite_in(v.sanguinare_hours, 0.f, 1e5f)) return 0;
    if (!finite_in(v.vampire_hours_unfed, 0.f, 1e6f)) return 0;
    if (!finite_in(v.beast_form_time_left_s, 0.f, 1e5f)) return 0;
    if (!finite_in(v.rested_hours_left, 0.f, OSK_RESTED_DURATION_H * 2.f)) return 0;

    b->active_stone = v.active_stone;
    b->crown_stone = v.crown_stone;
    b->aetherial_crown_equipped = (u8)(v.aetherial_crown_equipped ? 1 : 0);
    b->active_shrine = v.active_shrine;
    b->shrine_time_left_s = v.shrine_time_left_s;
    b->disease_mask = v.disease_mask & ((1u << OSK_DISEASE_COUNT) - 1u);
    b->sanguinare_hours = v.sanguinare_hours;
    b->vampire_stage = v.vampire_stage;
    b->is_werewolf = (u8)(v.is_werewolf ? 1 : 0);
    b->beast_form_active = (u8)(v.beast_form_active && b->is_werewolf ? 1 : 0);
    b->rested_tier = v.rested_tier;
    b->vampire_hours_unfed = v.vampire_hours_unfed;
    b->beast_form_time_left_s = b->beast_form_active ? v.beast_form_time_left_s : 0.f;
    b->rested_hours_left = v.rested_hours_left;
    b->stones_discovered_mask = v.stones_discovered_mask;
    b->vampire_feeds = v.vampire_feeds;
    b->diseases_contracted = v.diseases_contracted;
    b->beast_transformations = v.beast_transformations;
    b->rev++;
    return 1;
}
