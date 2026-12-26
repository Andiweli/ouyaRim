/* Skyrim actor value indices (T-SKILLS). C11 + C++17, header only.
 *
 * Records carry actor values as indices (RACE DATA skill boosts, WEAP DNAM skill, BOOK teaches, CTDA GetActorValue
 * param 1, MGEF primary AV); Papyrus names them by string (Actor.GetActorValue("OneHanded")). This table is the one
 * place that maps between the two, for the converter (AVIF -> index), the quest module (conditions, natives) and the
 * player skill module (engine/game/skills.h). Index order and names = the 164 entries of TESV.exe's ActorValueList
 * (code at 0x5ad84b registers them). Four groups follow the single values: <skill>Mod (96..113, "fortify skill"
 * enchantments), <skill>SkillAdvance (114..131, skill use collected), <skill>PowerMod (135..152, "fortify skill"
 * potions); each has the 18 skills in skill order. Modifier layers and value flags: engine/game/av_stack.h. */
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
    OSK_AV_HEAL_RATE = 27, OSK_AV_MAGICKA_RATE = 28, OSK_AV_STAMINA_RATE = 29, OSK_AV_SPEED_MULT = 30,
    OSK_AV_INVENTORY_WEIGHT = 31, OSK_AV_CARRY_WEIGHT = 32, OSK_AV_CRIT_CHANCE = 33, OSK_AV_MELEE_DAMAGE = 34,
    OSK_AV_UNARMED_DAMAGE = 35, OSK_AV_MASS = 36, OSK_AV_VOICE_POINTS = 37, OSK_AV_VOICE_RATE = 38,
    OSK_AV_DAMAGE_RESIST = 39, OSK_AV_POISON_RESIST = 40, OSK_AV_FIRE_RESIST = 41, OSK_AV_ELECTRIC_RESIST = 42,
    OSK_AV_FROST_RESIST = 43, OSK_AV_MAGIC_RESIST = 44, OSK_AV_DISEASE_RESIST = 45,
    OSK_AV_PERCEPTION_CONDITION = 46, OSK_AV_ENDURANCE_CONDITION = 47, OSK_AV_LEFT_ATTACK_CONDITION = 48,
    OSK_AV_RIGHT_ATTACK_CONDITION = 49, OSK_AV_LEFT_MOBILITY_CONDITION = 50, OSK_AV_RIGHT_MOBILITY_CONDITION = 51,
    OSK_AV_BRAIN_CONDITION = 52, OSK_AV_PARALYSIS = 53, OSK_AV_INVISIBILITY = 54, OSK_AV_NIGHT_EYE = 55,
    OSK_AV_DETECT_LIFE_RANGE = 56, OSK_AV_WATER_BREATHING = 57, OSK_AV_WATER_WALKING = 58,
    OSK_AV_IGNORE_CRIPPLED_LIMBS = 59, OSK_AV_FAME = 60, OSK_AV_INFAMY = 61, OSK_AV_JUMPING_BONUS = 62,
    OSK_AV_WARD_POWER = 63, OSK_AV_RIGHT_ITEM_CHARGE = 64, OSK_AV_ARMOR_PERKS = 65, OSK_AV_SHIELD_PERKS = 66,
    OSK_AV_WARD_DEFLECTION = 67, OSK_AV_VARIABLE_01 = 68 /* .. Variable10 = 77 */, OSK_AV_BOW_SPEED_BONUS = 78,
    OSK_AV_FAVOR_ACTIVE = 79, OSK_AV_FAVORS_PER_DAY = 80, OSK_AV_FAVORS_PER_DAY_TIMER = 81,
    OSK_AV_LEFT_ITEM_CHARGE = 82, OSK_AV_ABSORB_CHANCE = 83, OSK_AV_BLINDNESS = 84, OSK_AV_WEAPON_SPEED_MULT = 85,
    OSK_AV_SHOUT_RECOVERY_MULT = 86, OSK_AV_BOW_STAGGER_BONUS = 87, OSK_AV_TELEKINESIS = 88,
    OSK_AV_FAVOR_POINTS_BONUS = 89, OSK_AV_LAST_BRIBED_INTIMIDATED = 90, OSK_AV_LAST_FLATTERED = 91,
    OSK_AV_MOVEMENT_NOISE_MULT = 92, OSK_AV_BYPASS_VENDOR_STOLEN = 93, OSK_AV_BYPASS_VENDOR_KEYWORD = 94,
    OSK_AV_WAITING_FOR_PLAYER = 95,
    OSK_AV_FIRST_MOD = 96,            /* OneHandedMod .. EnchantingMod: first + (skill - OSK_AV_FIRST_SKILL) */
    OSK_AV_ONE_HANDED_MOD = 96, OSK_AV_TWO_HANDED_MOD = 97, OSK_AV_MARKSMAN_MOD = 98, OSK_AV_BLOCK_MOD = 99,
    OSK_AV_SMITHING_MOD = 100, OSK_AV_HEAVY_ARMOR_MOD = 101, OSK_AV_LIGHT_ARMOR_MOD = 102, OSK_AV_PICKPOCKET_MOD = 103,
    OSK_AV_LOCKPICKING_MOD = 104, OSK_AV_SNEAK_MOD = 105, OSK_AV_ALCHEMY_MOD = 106, OSK_AV_SPEECHCRAFT_MOD = 107,
    OSK_AV_ALTERATION_MOD = 108, OSK_AV_CONJURATION_MOD = 109, OSK_AV_DESTRUCTION_MOD = 110, OSK_AV_ILLUSION_MOD = 111,
    OSK_AV_RESTORATION_MOD = 112, OSK_AV_ENCHANTING_MOD = 113,
    OSK_AV_FIRST_SKILL_ADVANCE = 114, /* OneHandedSkillAdvance .. EnchantingSkillAdvance = 131 */
    OSK_AV_LEFT_WEAPON_SPEED_MULT = 132, OSK_AV_DRAGON_SOULS = 133, OSK_AV_COMBAT_HEALTH_REGEN_MULT = 134,
    OSK_AV_FIRST_POWER_MOD = 135,     /* OneHandedPowerMod .. EnchantingPowerMod = 152 */
    OSK_AV_DRAGON_REND = 153, OSK_AV_ATTACK_DAMAGE_MULT = 154, OSK_AV_HEAL_RATE_MULT = 155,
    OSK_AV_MAGICKA_RATE_MULT = 156, OSK_AV_STAMINA_RATE_MULT = 157, OSK_AV_WEREWOLF_PERKS = 158,
    OSK_AV_VAMPIRE_PERKS = 159, OSK_AV_GRAB_ACTOR_OFFSET = 160, OSK_AV_GRABBED = 161, OSK_AV_DEPRECATED_05 = 162,
    OSK_AV_REFLECT_DAMAGE = 163,
    OSK_AV_FIRST_SKILL = OSK_AV_ONE_HANDED,
    OSK_AV_SKILL_COUNT = 18,
    OSK_AV_TOTAL = 164,
    OSK_AV_NAMED_COUNT = OSK_AV_TOTAL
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
    "OneHandedMod", "TwoHandedMod", "MarksmanMod", "BlockMod", "SmithingMod", "HeavyArmorMod", "LightArmorMod",
    "PickPocketMod", "LockpickingMod", "SneakMod", "AlchemyMod", "SpeechcraftMod", "AlterationMod", "ConjurationMod",
    "DestructionMod", "IllusionMod", "RestorationMod", "EnchantingMod", "OneHandedSkillAdvance",
    "TwoHandedSkillAdvance", "MarksmanSkillAdvance", "BlockSkillAdvance", "SmithingSkillAdvance",
    "HeavyArmorSkillAdvance", "LightArmorSkillAdvance", "PickPocketSkillAdvance", "LockpickingSkillAdvance",
    "SneakSkillAdvance", "AlchemySkillAdvance", "SpeechcraftSkillAdvance", "AlterationSkillAdvance",
    "ConjurationSkillAdvance", "DestructionSkillAdvance", "IllusionSkillAdvance", "RestorationSkillAdvance",
    "EnchantingSkillAdvance", "LeftWeaponSpeedMult", "DragonSouls", "CombatHealthRegenMult", "OneHandedPowerMod",
    "TwoHandedPowerMod", "MarksmanPowerMod", "BlockPowerMod", "SmithingPowerMod", "HeavyArmorPowerMod",
    "LightArmorPowerMod", "PickPocketPowerMod", "LockpickingPowerMod", "SneakPowerMod", "AlchemyPowerMod",
    "SpeechcraftPowerMod", "AlterationPowerMod", "ConjurationPowerMod", "DestructionPowerMod", "IllusionPowerMod",
    "RestorationPowerMod", "EnchantingPowerMod", "DragonRend", "AttackDamageMult", "HealRateMult", "MagickaRateMult",
    "StaminaRateMult", "WerewolfPerks", "VampirePerks", "GrabActorOffset", "Grabbed", "DEPRECATED05", "ReflectDamage",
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
/* The skill (OSK_AV_ONE_HANDED ..) a <skill>Mod / <skill>PowerMod value belongs to, -1 = not one. */
static inline int osk_av_mod_skill(int av) {
    return av >= OSK_AV_FIRST_MOD && av < OSK_AV_FIRST_MOD + OSK_AV_SKILL_COUNT ? av - OSK_AV_FIRST_MOD + OSK_AV_FIRST_SKILL : -1;
}
static inline int osk_av_power_mod_skill(int av) {
    return av >= OSK_AV_FIRST_POWER_MOD && av < OSK_AV_FIRST_POWER_MOD + OSK_AV_SKILL_COUNT
               ? av - OSK_AV_FIRST_POWER_MOD + OSK_AV_FIRST_SKILL : -1;
}

#endif
