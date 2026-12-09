/* Skyrim actor value indices (T-SKILLS). C11 + C++17, header only.
 *
 * Records carry actor values as indices (RACE DATA skill boosts, WEAP DNAM skill, BOOK teaches, CTDA GetActorValue
 * param 1, MGEF primary AV); Papyrus names them by string (Actor.GetActorValue("OneHanded")). This table is the one
 * place that maps between the two, for the converter (AVIF -> index), the quest module (conditions, natives) and the
 * player skill module (engine/game/skills.h). Index order = the engine's ActorValue enum (UESP Skyrim:Actor Value
 * Indices); only the first OSK_AV_NAMED_COUNT values are named here (the "...Mod" / "...PowerMod" tail is not used by
 * the converted content's conditions). */
#ifndef OSK_ACTOR_VALUES_H
#define OSK_ACTOR_VALUES_H

#include <osk/types.h>

enum {
    OSK_AV_AGGRESSION = 0, OSK_AV_CONFIDENCE = 1, OSK_AV_ENERGY = 2, OSK_AV_MORALITY = 3, OSK_AV_MOOD = 4,
    OSK_AV_ASSISTANCE = 5,
    OSK_AV_ONE_HANDED = 6, OSK_AV_TWO_HANDED = 7, OSK_AV_MARKSMAN = 8, OSK_AV_BLOCK = 9, OSK_AV_SMITHING = 10,
    OSK_AV_HEAVY_ARMOR = 11, OSK_AV_LIGHT_ARMOR = 12, OSK_AV_PICKPOCKET = 13, OSK_AV_LOCKPICKING = 14, OSK_AV_SNEAK = 15,
    OSK_AV_ALCHEMY = 16, OSK_AV_SPEECHCRAFT = 17, OSK_AV_ALTERATION = 18, OSK_AV_CONJURATION = 19,
    OSK_AV_DESTRUCTION = 20, OSK_AV_ILLUSION = 21, OSK_AV_RESTORATION = 22, OSK_AV_ENCHANTING = 23,
    OSK_AV_IDX_HEALTH = 24, OSK_AV_IDX_MAGICKA = 25, OSK_AV_IDX_STAMINA = 26,
    OSK_AV_FIRST_SKILL = OSK_AV_ONE_HANDED,
    OSK_AV_SKILL_COUNT = 18,
    OSK_AV_NAMED_COUNT = 96
};

/* Papyrus / console names, index order. */
static const char *const osk_av_names[OSK_AV_NAMED_COUNT] = {
    "Aggression", "Confidence", "Energy", "Morality", "Mood", "Assistance",
    "OneHanded", "TwoHanded", "Marksman", "Block", "Smithing", "HeavyArmor", "LightArmor", "Pickpocket", "Lockpicking",
    "Sneak", "Alchemy", "Speechcraft", "Alteration", "Conjuration", "Destruction", "Illusion", "Restoration",
    "Enchanting",
    "Health", "Magicka", "Stamina", "HealRate", "MagickaRate", "StaminaRate", "SpeedMult", "InventoryWeight",
    "CarryWeight", "CritChance", "MeleeDamage", "UnarmedDamage", "Mass", "VoicePoints", "VoiceRate", "DamageResist",
    "PoisonResist", "FireResist", "ElectricResist", "FrostResist", "MagicResist", "DiseaseResist",
    "PerceptionCondition", "EnduranceCondition", "LeftAttackCondition", "RightAttackCondition",
    "LeftMobilityCondition", "RightMobilityCondition", "BrainCondition", "Paralysis", "Invisibility", "NightEye",
    "DetectLifeRange", "WaterBreathing", "WaterWalking", "IgnoreCrippledLimbs", "Fame", "Infamy", "JumpingBonus",
    "WardPower", "RightItemCharge", "ArmorPerks", "ShieldPerks", "WardDeflection",
    "Variable01", "Variable02", "Variable03", "Variable04", "Variable05", "Variable06", "Variable07", "Variable08",
    "Variable09", "Variable10", "BowSpeedBonus", "FavorActive", "FavorsPerDay", "FavorsPerDayTimer",
    "LeftItemCharge", "AbsorbChance", "Blindness", "WeaponSpeedMult", "ShoutRecoveryMult", "BowStaggerBonus",
    "Telekinesis", "FavorPointsBonus", "LastBribedIntimidated", "LastFlattered", "MovementNoiseMult",
    "BypassVendorStolenCheck", "BypassVendorKeywordCheck", "WaitingForPlayer",
};

/* Skill display names (AVIF FULL of Skyrim LE, English), skill order = index - OSK_AV_FIRST_SKILL. Used when the
 * records pak has no 'AVIF' table. */
static const char *const osk_av_skill_display[OSK_AV_SKILL_COUNT] = {
    "One-Handed", "Two-Handed", "Archery", "Block", "Smithing", "Heavy Armor", "Light Armor", "Pickpocket",
    "Lockpicking", "Sneak", "Alchemy", "Speech", "Alteration", "Conjuration", "Destruction", "Illusion",
    "Restoration", "Enchanting",
};

static inline int osk_av_ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return *a == *b;
}

/* Index of a Papyrus actor value name (case-insensitive; the aliases the scripts use too: "Archery", "Speech",
 * "LockPicking", "PickPocket", "OneHand"). -1 = unknown. */
static inline int osk_av_index(const char *name) {
    if (!name || !*name) return -1;
    for (int i = 0; i < OSK_AV_NAMED_COUNT; i++)
        if (osk_av_ieq(name, osk_av_names[i])) return i;
    if (osk_av_ieq(name, "Archery")) return OSK_AV_MARKSMAN;
    if (osk_av_ieq(name, "Speech")) return OSK_AV_SPEECHCRAFT;
    if (osk_av_ieq(name, "Mysticism")) return OSK_AV_ILLUSION; /* AVIF editor id of Illusion is AVMysticism */
    if (osk_av_ieq(name, "ResistFire")) return 41;
    if (osk_av_ieq(name, "ResistFrost")) return 43;
    if (osk_av_ieq(name, "ResistShock")) return 42;
    if (osk_av_ieq(name, "ResistMagic")) return 44;
    if (osk_av_ieq(name, "ResistDisease")) return 45;
    if (osk_av_ieq(name, "ResistPoison")) return 40;
    return -1;
}

static inline int osk_av_is_skill(int av) { return av >= OSK_AV_FIRST_SKILL && av < OSK_AV_FIRST_SKILL + OSK_AV_SKILL_COUNT; }

#endif
