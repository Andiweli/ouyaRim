/* Default objects: the engine's built-in table of well-known forms (BGSDefaultObjectManager), C11 + C++17, header only.
 *
 * TESV.exe holds 346 slots (.data, file offset 0xe43c60: name, form type, record tag); the DOBJ record (form 0x31)
 * fills them by tag (DNAM = {tag, form id} pairs). Later plugins override single tags, so the converter merges every
 * version of the record in load order. Tags the executable does not know are ignored by it and by the converter.
 *
 *   'DOBJ' table in records.osk: key_kind OSK_REC_KEY_DOBJ_SLOT, key = slot = row index (dense, always
 *          OSK_DOBJ_COUNT rows), row = OskRecDobj. The table is optional: a records.osk without it makes the runtime
 *          use the vanilla forms below (Skyrim.esm + Update.esm).
 *
 * OSK_DOBJ_LIST(X) expands X(slot, ID, "name in the executable", tag chars x4, form type, vanilla form or 0). */
#ifndef OSK_RECORDS_DOBJ_H
#define OSK_RECORDS_DOBJ_H

#include <osk/records.h>

#define OSK_DOBJ_COUNT 346
#define OSK_REC_KEY_DOBJ_SLOT 3 /* OskRecTableHeader.key_kind (0..2: records.h) */

typedef struct OskRecDobj {
    u32 form;           /* resolved form id, 0 = the slot is empty */
    u32 tag;            /* DNAM tag, OSK_FOURCC(...) */
} OskRecDobj;           /* 8 B */

#if defined(__cplusplus)
static_assert(sizeof(OskRecDobj) == 8, "OskRecDobj");
#else
OSK_STATIC_ASSERT(sizeof(OskRecDobj) == 8, "OskRecDobj");
#endif

/* clang-format off */
#define OSK_DOBJ_LIST(X) \
    X(  0, WEREWOLF_SPELL, "Werewolf Spell", 'W', 'W', 'S', 'P', 22, 0x00092C48u) \
    X(  1, SITTING_ANGLE_LIMIT, "Sitting Angle Limit", 'S', 'A', 'L', 'T', 9, 0x0007F8F0u) \
    X(  2, ALLOW_PLAYER_SHOUT, "Allow Player Shout", 'A', 'P', 'S', 'H', 9, 0x000AFB80u) \
    X(  3, GOLD, "Gold", 'G', 'O', 'L', 'D', 32, 0x0000000Fu) \
    X(  4, LOCKPICK, "Lockpick", 'L', 'K', 'P', 'K', 32, 0x0000000Au) \
    X(  5, SKELETONKEY, "SkeletonKey", 'S', 'K', 'L', 'K', 32, 0x0003A070u) \
    X(  6, PLAYER_FACTION, "Player Faction", 'P', 'F', 'A', 'C', 11, 0x00000DB1u) \
    X(  7, GUARD_FACTION, "Guard Faction", 'G', 'F', 'A', 'C', 11, 0x00086EEEu) \
    X(  8, DEFAULT_MUSIC, "Default Music", 'D', 'F', 'M', 'S', 109, 0x00089A9Cu) \
    X(  9, BATTLE_MUSIC, "Battle Music", 'B', 'T', 'M', 'S', 109, 0x0003418Eu) \
    X( 10, DEATH_MUSIC, "Death Music", 'D', 'T', 'M', 'S', 109, 0x00013686u) \
    X( 11, SUCCESS_MUSIC, "Success Music", 'S', 'C', 'M', 'S', 109, 0x0003B565u) \
    X( 12, LEVEL_UP_MUSIC, "Level Up Music", 'L', 'U', 'M', 'S', 109, 0x0003B565u) \
    X( 13, DUNGEON_CLEARED_MUSIC, "Dungeon Cleared Music", 'D', 'C', 'M', 'S', 109, 0x0010963Fu) \
    X( 14, PLAYER_VOICE_MALE, "Player Voice (Male)", 'P', 'V', 'M', 'A', 98, 0x00000000u) \
    X( 15, PLAYER_VOICE_MALE_CHILD, "Player Voice (Male Child)", 'P', 'V', 'M', 'C', 98, 0x00000000u) \
    X( 16, PLAYER_VOICE_FEMALE, "Player Voice (Female)", 'P', 'V', 'F', 'A', 98, 0x00000000u) \
    X( 17, PLAYER_VOICE_FEMALE_CHILD, "Player Voice (Female Child)", 'P', 'V', 'F', 'C', 98, 0x00000000u) \
    X( 18, EAT_PACKAGE_DEFAULT_FOOD, "Eat Package Default Food", 'E', 'P', 'D', 'F', 91, 0x00024048u) \
    X( 19, LEFTHAND_EQUIP, "LeftHand Equip", 'L', 'H', 'E', 'Q', 120, 0x00013F43u) \
    X( 20, RIGHTHAND_EQUIP, "RightHand Equip", 'R', 'H', 'E', 'Q', 120, 0x00013F42u) \
    X( 21, EITHERHAND_EQUIP, "EitherHand Equip", 'E', 'H', 'E', 'Q', 120, 0x00013F44u) \
    X( 22, VOICE_EQUIP, "Voice Equip", 'V', 'O', 'E', 'Q', 120, 0x00025BEEu) \
    X( 23, POTION_EQUIP, "Potion Equip", 'P', 'O', 'E', 'Q', 120, 0x00035698u) \
    X( 24, EVERY_ACTOR_ABILITY, "Every Actor Ability", 'E', 'A', 'C', 'A', 22, 0x00000000u) \
    X( 25, COMMANDED_ACTOR_ABILITY, "Commanded Actor Ability", 'C', 'A', 'C', 'A', 22, 0x00000000u) \
    X( 26, DRUG_WEARS_OFF_IMAGE_SPACE, "Drug Wears Off Image Space", 'D', 'E', 'I', 'S', 90, 0x00000000u) \
    X( 27, FOOTSTEP_SET, "Footstep Set", 'D', 'F', 'T', 'S', 111, 0x00012F16u) \
    X( 28, LANDSCAPE_MATERIAL, "Landscape Material", 'D', 'L', 'M', 'T', 99, 0x00012F38u) \
    X( 29, DRAGON_LAND_ZONE_MARKER, "Dragon Land Zone Marker", 'D', 'L', 'Z', 'M', 34, 0x000138C0u) \
    X( 30, DRAGON_CRASH_ZONE_MARKER, "Dragon Crash Zone Marker", 'D', 'C', 'Z', 'M', 34, 0x0003DF55u) \
    X( 31, COMBAT_STYLE, "Combat Style", 'C', 'S', 'T', 'Y', 80, 0x0000003Du) \
    X( 32, DEFAULT_PACK_LIST, "Default Pack List", 'P', 'L', 'S', 'T', 91, 0x00021E81u) \
    X( 33, WAIT_FOR_DIALOGUE_PACKAGE, "Wait-For-Dialogue Package", 'P', 'W', 'F', 'D', 79, 0x0001CC5Au) \
    X( 34, LOCREFTYPE_BOSS, "LocRefType Boss", 'L', 'R', 'T', 'B', 5, 0x000130F7u) \
    X( 35, VIRTUAL_LOCATION, "Virtual Location", 'V', 'L', 'O', 'C', 104, 0x00018ED2u) \
    X( 36, PERSISTALL_LOCATION, "PersistAll Location", 'P', 'L', 'O', 'C', 104, 0x000216A7u) \
    X( 37, INVENTORY_PLAYER, "Inventory Player", 'I', 'N', 'V', 'P', 43, 0x000361F3u) \
    X( 38, PATHING_TEST_NPC, "Pathing Test NPC", 'P', 'T', 'N', 'P', 43, 0x00023AB5u) \
    X( 39, FAVOR_COST_SMALL, "Favor Cost Small", 'F', 'P', 'C', 'S', 9, 0x00000000u) \
    X( 40, FAVOR_COST_MEDIUM, "Favor Cost Medium", 'F', 'P', 'C', 'M', 9, 0x00000000u) \
    X( 41, FAVOR_COST_LARGE, "Favor Cost Large", 'F', 'P', 'C', 'L', 9, 0x00000000u) \
    X( 42, FAVOR_GIFTS_PER_DAY, "Favor Gifts Per Day", 'F', 'G', 'P', 'D', 9, 0x00000000u) \
    X( 43, ACTION_SWIM_STATE_CHANGE, "Action Swim State Change", 'A', 'A', 'S', 'W', 6, 0x00013003u) \
    X( 44, ACTION_LOOK, "Action Look", 'A', 'A', 'L', 'K', 6, 0x0001300Au) \
    X( 45, ACTION_LEFTATTACK, "Action LeftAttack", 'A', 'A', 'L', 'A', 6, 0x00013004u) \
    X( 46, ACTION_LEFTREADY, "Action LeftReady", 'A', 'A', 'L', 'D', 6, 0x00013452u) \
    X( 47, ACTION_LEFTRELEASE, "Action LeftRelease", 'A', 'A', 'L', 'R', 6, 0x00013451u) \
    X( 48, ACTION_LEFTINTERRUPT, "Action LeftInterrupt", 'A', 'A', 'L', 'I', 6, 0x00013453u) \
    X( 49, ACTION_RIGHTATTACK, "Action RightAttack", 'A', 'A', 'R', 'A', 6, 0x00013005u) \
    X( 50, ACTION_RIGHTREADY, "Action RightReady", 'A', 'A', 'R', 'D', 6, 0x00013455u) \
    X( 51, ACTION_RIGHTRELEASE, "Action RightRelease", 'A', 'A', 'R', 'R', 6, 0x00013454u) \
    X( 52, ACTION_RIGHTINTERRUPT, "Action RightInterrupt", 'A', 'A', 'R', 'I', 6, 0x00013456u) \
    X( 53, ACTION_DUALATTACK, "Action DualAttack", 'A', 'A', 'D', 'A', 6, 0x00050C96u) \
    X( 54, ACTION_DUALRELEASE, "Action DualRelease", 'A', 'A', 'D', 'L', 6, 0x00050C97u) \
    X( 55, ACTION_ACTIVATE, "Action Activate", 'A', 'A', 'A', 'C', 6, 0x00013009u) \
    X( 56, ACTION_JUMP, "Action Jump", 'A', 'A', 'J', 'P', 6, 0x00013006u) \
    X( 57, ACTION_FALL, "Action Fall", 'A', 'A', 'F', 'A', 6, 0x000937F4u) \
    X( 58, ACTION_LAND, "Action Land", 'A', 'A', 'L', 'N', 6, 0x000937F5u) \
    X( 59, ACTION_SNEAK, "Action Sneak", 'A', 'A', 'S', 'N', 6, 0x00013007u) \
    X( 60, ACTION_VOICE, "Action Voice", 'A', 'A', 'V', 'C', 6, 0x00013008u) \
    X( 61, ACTION_VOICEREADY, "Action VoiceReady", 'A', 'A', 'V', 'D', 6, 0x00013458u) \
    X( 62, ACTION_VOICERELEASE, "Action VoiceRelease", 'A', 'A', 'V', 'R', 6, 0x00013457u) \
    X( 63, ACTION_VOICEINTERRUPT, "Action VoiceInterrupt", 'A', 'A', 'V', 'I', 6, 0x00013459u) \
    X( 64, ACTION_IDLE, "Action Idle", 'A', 'A', 'I', 'D', 6, 0x00013002u) \
    X( 65, ACTION_SPRINT_START, "Action Sprint Start", 'A', 'A', 'S', 'T', 6, 0x0003B4A7u) \
    X( 66, ACTION_SPRINT_STOP, "Action Sprint Stop", 'A', 'A', 'S', 'P', 6, 0x00013219u) \
    X( 67, ACTION_DRAW, "Action Draw", 'A', 'A', 'D', 'R', 6, 0x000132AFu) \
    X( 68, ACTION_SHEATH, "Action Sheath", 'A', 'A', 'S', 'H', 6, 0x00046BAFu) \
    X( 69, ACTION_LEFT_POWER_ATTACK, "Action Left Power Attack", 'A', 'L', 'P', 'A', 6, 0x0002E2F6u) \
    X( 70, ACTION_RIGHT_POWER_ATTACK, "Action Right Power Attack", 'A', 'A', 'P', 'A', 6, 0x00013383u) \
    X( 71, ACTION_DUAL_POWER_ATTACK, "Action Dual Power Attack", 'A', 'D', 'P', 'A', 6, 0x0002E2F7u) \
    X( 72, ACTION_STAGGER_START, "Action Stagger Start", 'A', 'A', 'S', '1', 6, 0x000138D2u) \
    X( 73, ACTION_BLOCK_HIT, "Action Block Hit", 'A', 'A', 'B', 'H', 6, 0x00013AF4u) \
    X( 74, ACTION_BLOCK_ANTICIPATE, "Action Block Anticipate", 'A', 'A', 'B', 'A', 6, 0x000193CEu) \
    X( 75, ACTION_RECOIL, "Action Recoil", 'A', 'A', 'R', 'C', 6, 0x00013AF5u) \
    X( 76, ACTION_LARGE_RECOIL, "Action Large Recoil", 'A', 'A', 'R', '2', 6, 0x00013EC8u) \
    X( 77, ACTION_BLEEDOUT_START, "Action Bleedout Start", 'A', 'A', 'B', '1', 6, 0x00013EC9u) \
    X( 78, ACTION_BLEEDOUT_STOP, "Action Bleedout Stop", 'A', 'A', 'B', '2', 6, 0x00013ECAu) \
    X( 79, ACTION_IDLE_STOP, "Action Idle Stop", 'A', 'A', 'I', 'S', 6, 0x00018BA8u) \
    X( 80, ACTION_WARD_HIT, "Action Ward Hit", 'A', 'A', 'W', 'H', 6, 0x00024B3Au) \
    X( 81, ACTION_FORCE_EQUIP, "Action Force Equip", 'A', 'A', 'F', 'Q', 6, 0x0002ADF1u) \
    X( 82, ACTION_SHIELD_CHANGE, "Action Shield Change", 'A', 'A', 'S', 'C', 6, 0x00094065u) \
    X( 83, ACTION_PATH_START, "Action Path Start", 'A', 'A', 'P', 'S', 6, 0x0002EDB8u) \
    X( 84, ACTION_PATH_END, "Action Path End", 'A', 'A', 'P', 'E', 6, 0x0002EDB9u) \
    X( 85, ACTION_LARGE_MOVEMENT_DELTA, "Action Large Movement Delta", 'A', 'A', 'L', 'M', 6, 0x0002E444u) \
    X( 86, ACTION_FLY_START, "Action Fly Start", 'A', 'A', 'F', '1', 6, 0x0003B4E3u) \
    X( 87, ACTION_FLY_STOP, "Action Fly Stop", 'A', 'A', 'F', '2', 6, 0x0003B4E4u) \
    X( 88, ACTION_HOVER_START, "Action Hover Start", 'A', 'A', 'H', '1', 6, 0x0003B4E5u) \
    X( 89, ACTION_HOVER_STOP, "Action Hover Stop", 'A', 'A', 'H', '2', 6, 0x0003B4E6u) \
    X( 90, ACTION_BUMPED_INTO, "Action Bumped Into", 'A', 'A', 'B', 'I', 6, 0x0003DE4Du) \
    X( 91, ACTION_SUMMONED_START, "Action Summoned Start", 'A', 'A', 'S', 'S', 6, 0x00045B5Bu) \
    X( 92, ACTION_TALKING_IDLE, "Action Talking Idle", 'A', 'T', 'K', 'I', 6, 0x000489F1u) \
    X( 93, ACTION_LISTEN_IDLE, "Action Listen Idle", 'A', 'L', 'T', 'I', 6, 0x000489F2u) \
    X( 94, ACTION_DEATH, "Action Death", 'A', 'A', 'D', 'E', 6, 0x000489EDu) \
    X( 95, ACTION_DEATH_WAIT, "Action Death Wait", 'A', 'A', 'D', 'W', 6, 0x0005DD59u) \
    X( 96, ACTION_IDLE_WARN, "Action Idle Warn", 'A', 'I', 'D', 'W', 6, 0x00098886u) \
    X( 97, ACTION_MOVE_START, "Action Move Start", 'A', 'M', 'S', 'T', 6, 0x000959F8u) \
    X( 98, ACTION_MOVE_STOP, "Action Move Stop", 'A', 'M', 'S', 'P', 6, 0x000959F9u) \
    X( 99, ACTION_TURN_RIGHT, "Action Turn Right", 'A', 'T', 'R', 'I', 6, 0x000959FCu) \
    X(100, ACTION_TURN_LEFT, "Action Turn Left", 'A', 'T', 'L', 'E', 6, 0x000959FDu) \
    X(101, ACTION_TURN_STOP, "Action Turn Stop", 'A', 'T', 'S', 'P', 6, 0x000959FEu) \
    X(102, ACTION_MOVE_FORWARD, "Action Move Forward", 'A', 'M', 'F', 'D', 6, 0x0005EDC9u) \
    X(103, ACTION_MOVE_BACKWARD, "Action Move Backward", 'A', 'M', 'B', 'K', 6, 0x0005EDCCu) \
    X(104, ACTION_MOVE_LEFT, "Action Move Left", 'A', 'M', 'L', 'T', 6, 0x0005EDCDu) \
    X(105, ACTION_MOVE_RIGHT, "Action Move Right", 'A', 'M', 'R', 'T', 6, 0x0005EDCEu) \
    X(106, ACTION_RESET_ANIMATION_GRAPH, "Action Reset Animation Graph", 'A', 'R', 'A', 'G', 6, 0x000D1FDEu) \
    X(107, ACTION_KNOCKDOWN, "Action Knockdown", 'A', 'K', 'D', 'N', 6, 0x000D1FDCu) \
    X(108, ACTION_GET_UP, "Action Get Up", 'A', 'A', 'G', 'U', 6, 0x000D1FDDu) \
    X(109, ACTION_IDLE_STOP_INSTANT, "Action Idle Stop Instant", 'A', 'S', 'I', 'D', 6, 0x0007F8E3u) \
    X(110, ACTION_RAGDOLL_INSTANT, "Action Ragdoll Instant", 'A', 'R', 'G', 'I', 6, 0x0009BB4Eu) \
    X(111, ACTION_WATERWALK_START, "Action Waterwalk Start", 'A', 'W', 'W', 'S', 6, 0x00000000u) \
    X(112, ACTION_RELOAD, "Action Reload", 'A', 'R', 'E', 'L', 6, 0x00000000u) \
    X(113, PICKUP_SOUND_GENERIC, "Pickup Sound Generic", 'P', 'U', 'S', 'G', 128, 0x0003C7BAu) \
    X(114, PUTDOWN_SOUND_GENERIC, "Putdown Sound Generic", 'P', 'D', 'S', 'G', 128, 0x0003C7B9u) \
    X(115, PICKUP_SOUND_WEAPON, "Pickup Sound Weapon", 'P', 'U', 'S', 'W', 128, 0x0003C7BEu) \
    X(116, PUTDOWN_SOUND_WEAPON, "Putdown Sound Weapon", 'P', 'D', 'S', 'W', 128, 0x0003C7C0u) \
    X(117, PICKUP_SOUND_ARMOR, "Pickup Sound Armor", 'P', 'U', 'S', 'A', 128, 0x0003E609u) \
    X(118, PUTDOWN_SOUND_ARMOR, "Putdown Sound Armor", 'P', 'D', 'S', 'A', 128, 0x0003E60Bu) \
    X(119, PICKUP_SOUND_BOOK, "Pickup Sound Book", 'P', 'U', 'S', 'B', 128, 0x0003EDDEu) \
    X(120, PUTDOWN_SOUND_BOOK, "Putdown Sound Book", 'P', 'D', 'S', 'B', 128, 0x0003EE0Cu) \
    X(121, PICKUP_SOUND_INGREDIENT, "Pickup Sound Ingredient", 'P', 'U', 'S', 'I', 128, 0x0003C7C2u) \
    X(122, PUTDOWN_SOUND_INGREDIENT, "Putdown Sound Ingredient", 'P', 'D', 'S', 'I', 128, 0x0003C7C3u) \
    X(123, HARVEST_SOUND, "Harvest Sound", 'H', 'V', 'S', 'S', 128, 0x00000000u) \
    X(124, HARVEST_FAILED_SOUND, "Harvest Failed Sound", 'H', 'V', 'F', 'S', 128, 0x0003C7C4u) \
    X(125, WARD_BREAK_SOUND, "Ward Break Sound", 'W', 'B', 'S', 'N', 128, 0x0003D11Au) \
    X(126, WARD_ABSORB_SOUND, "Ward Absorb Sound", 'W', 'A', 'S', 'N', 128, 0x0003D119u) \
    X(127, WARD_DEFLECT_SOUND, "Ward Deflect Sound", 'W', 'D', 'S', 'N', 128, 0x0003D11Bu) \
    X(128, MAGIC_FAIL_SOUND, "Magic Fail Sound", 'M', 'F', 'S', 'N', 128, 0x0003D0D3u) \
    X(129, SHOUT_FAIL_SOUND, "Shout Fail Sound", 'S', 'F', 'S', 'N', 128, 0x0010FAE5u) \
    X(130, HEARTBEAT_SOUND_FAST, "Heartbeat Sound Fast", 'H', 'F', 'S', 'D', 128, 0x0004DAAEu) \
    X(131, HEARTBEAT_SOUND_SLOW, "Heartbeat Sound Slow", 'H', 'S', 'S', 'D', 128, 0x0004DAADu) \
    X(132, IMAGESPACE_LOW_HEALTH, "Imagespace: Low Health", 'I', 'M', 'L', 'H', 90, 0x0010C445u) \
    X(133, SOUL_CAPTURED_SOUND, "Soul Captured Sound", 'S', 'C', 'S', 'D', 128, 0x00000000u) \
    X(134, NO_ACTIVATION_SOUND, "No-Activation Sound", 'N', 'A', 'S', 'D', 128, 0x0006D1C6u) \
    X(135, MAP_MENU_LOOPING_SOUND, "Map Menu Looping Sound", 'M', 'M', 'S', 'D', 128, 0x000C2936u) \
    X(136, DIALOGUE_VOICE_CATEGORY, "Dialogue Voice Category", 'D', 'D', 'S', 'C', 130, 0x000876BBu) \
    X(137, NON_DIALOGUE_VOICE_CATEGORY, "Non-Dialogue Voice Category", 'N', 'D', 'S', 'C', 130, 0x000876BCu) \
    X(138, SFX_TO_FADE_IN_DIALOGUE_CATEGORY, "SFX To Fade In Dialogue Category", 'S', 'F', 'D', 'C', 130, 0x00000E9Eu) \
    X(139, PAUSE_DURING_MENU_CATEGORY_FADE, "Pause During Menu Category (Fade)", 'P', 'D', 'M', 'C', 130, 0x0009F254u) \
    X(140, PAUSE_DURING_MENU_CATEGORY_IMMEDIATE, "Pause During Menu Category (Immediate)", 'P', 'I', 'M', 'C', 130, 0x000DDDC5u) \
    X(141, PAUSE_DURING_LOADING_MENU_CATEGORY, "Pause During Loading Menu Category", 'P', 'D', 'L', 'C', 130, 0x0010AA60u) \
    X(142, MUSIC_SOUND_CATEGORY, "Music Sound Category", 'M', 'D', 'S', 'C', 130, 0x00071E64u) \
    X(143, STATS_MUTE_CATEGORY, "Stats Mute Category", 'S', 'M', 'S', 'C', 130, 0x00071E63u) \
    X(144, STATS_MUSIC, "Stats Music", 'S', 'S', 'S', 'C', 109, 0x0001BA72u) \
    X(145, MASTER_SOUND_CATEGORY, "Master Sound Category", 'M', 'T', 'S', 'C', 130, 0x00000000u) \
    X(146, TIME_SENSITIVE_SOUND_CATEGORY, "Time Sensitive Sound Category", 'T', 'S', 'S', 'C', 130, 0x000EA51Fu) \
    X(147, DIALOGUE_OUTPUT_MODEL_3D, "Dialogue Output Model (3D)", 'D', 'O', 'P', '2', 131, 0x000B5184u) \
    X(148, DIALOGUE_OUTPUT_MODEL_2D, "Dialogue Output Model (2D)", 'D', 'O', 'P', '3', 131, 0x000B5183u) \
    X(149, PLAYER_S_OUTPUT_MODEL_1ST_PERSON, "Player's Output Model (1st Person)", 'P', 'O', 'P', 'M', 131, 0x000B4058u) \
    X(150, PLAYER_S_OUTPUT_MODEL_3RD_PERSON, "Player's Output Model (3rd Person)", 'P', '3', 'O', 'M', 131, 0x000428B6u) \
    X(151, INTERFACE_OUTPUT_MODEL, "Interface Output Model", 'I', 'O', 'P', 'M', 131, 0x000B75FBu) \
    X(152, REVERB_TYPE, "Reverb Type", 'R', 'V', 'B', 'T', 134, 0x000C5B6Eu) \
    X(153, UNDERWATER_LOOP_SOUND, "Underwater Loop Sound", 'U', 'W', 'L', 'S', 128, 0x00044ED8u) \
    X(154, UNDERWATER_REVERB_TYPE, "Underwater Reverb Type", 'U', 'R', 'V', 'T', 134, 0x00000000u) \
    X(155, KEYWORD_HORSE, "Keyword - Horse", 'H', 'R', 'S', 'K', 4, 0x00026110u) \
    X(156, KEYWORD_UNDEAD, "Keyword - Undead", 'U', 'N', 'D', 'K', 4, 0x00013796u) \
    X(157, KEYWORD_NPC, "Keyword - NPC", 'N', 'P', 'C', 'K', 4, 0x00013794u) \
    X(158, KEYWORD_BEASTRACE, "Keyword - BeastRace", 'K', 'W', 'B', 'R', 4, 0x000D61D1u) \
    X(159, KEYWORD_DUMMYOBJECT, "Keyword - DummyObject", 'K', 'W', 'D', 'M', 4, 0x000F3E6Cu) \
    X(160, KEYWORD_USEGEOMETRYEMITTER, "Keyword - UseGeometryEmitter", 'K', 'W', 'G', 'E', 4, 0x000FCD57u) \
    X(161, KEYWORD_MUSTSTOP, "Keyword - MustStop", 'K', 'W', 'M', 'S', 4, 0x0010805Bu) \
    X(162, KEYWORD_UPDATEDURINGARCHERY, "Keyword - UpdateDuringArchery", 'K', 'W', 'U', 'A', 4, 0x0010C443u) \
    X(163, KEYWORD_SKIP_OUTFIT_ITEMS, "Keyword - Skip Outfit Items", 'K', 'W', 'O', 'T', 4, 0x00000000u) \
    X(164, MALE_FACE_TEXTURE_SET_HEAD, "Male Face Texture Set: Head", 'F', 'T', 'H', 'D', 7, 0x0003B521u) \
    X(165, MALE_FACE_TEXTURE_SET_MOUTH, "Male Face Texture Set: Mouth", 'F', 'T', 'M', 'O', 7, 0x0003B523u) \
    X(166, MALE_FACE_TEXTURE_SET_EYES, "Male Face Texture Set: Eyes", 'F', 'T', 'E', 'L', 7, 0x00000000u) \
    X(167, FEMALE_FACE_TEXTURE_SET_HEAD, "Female Face Texture Set: Head", 'F', 'T', 'H', 'F', 7, 0x0003B522u) \
    X(168, FEMALE_FACE_TEXTURE_SET_MOUTH, "Female Face Texture Set: Mouth", 'F', 'T', 'M', 'F', 7, 0x0003B523u) \
    X(169, FEMALE_FACE_TEXTURE_SET_EYES, "Female Face Texture Set: Eyes", 'F', 'T', 'R', 'F', 7, 0x00000000u) \
    X(170, IMAGESPACEMODIFIER_FOR_INVENTORY_MENU, "ImageSpaceModifier for inventory menu.", 'I', 'M', 'I', 'D', 90, 0x000434BBu) \
    X(171, PACKAGE_TEMPLATE, "Package template", 'P', 'T', 'E', 'M', 79, 0x00016FAAu) \
    X(172, MAIN_MENU_CELL, "Main Menu Cell", 'M', 'M', 'C', 'L', 60, 0x0006F3EBu) \
    X(173, DEFAULT_MOVEMENTTYPE_WALK, "Default MovementType: Walk", 'D', 'M', 'W', 'L', 127, 0x0003580Du) \
    X(174, DEFAULT_MOVEMENTTYPE_RUN, "Default MovementType: Run", 'D', 'M', 'R', 'N', 127, 0x0003580Du) \
    X(175, DEFAULT_MOVEMENTTYPE_SWIM, "Default MovementType: Swim", 'D', 'M', 'S', 'W', 127, 0x00036D42u) \
    X(176, DEFAULT_MOVEMENTTYPE_FLY, "Default MovementType: Fly", 'D', 'M', 'F', 'L', 127, 0x0003580Du) \
    X(177, DEFAULT_MOVEMENTTYPE_SNEAK, "Default MovementType: Sneak", 'D', 'M', 'S', 'N', 127, 0x0003580Bu) \
    X(178, DEFAULT_MOVEMENTTYPE_SPRINT, "Default MovementType: Sprint", 'D', 'M', 'S', 'P', 127, 0x000F3469u) \
    X(179, KEYWORD_SPECIAL_FURNITURE, "Keyword - Special Furniture", 'S', 'P', 'F', 'K', 4, 0x0006E9C7u) \
    X(180, KEYWORD_FURNITURE_FORCES_1ST_PERSON, "Keyword - Furniture Forces 1st Person", 'F', 'F', 'F', 'P', 4, 0x000A56D7u) \
    X(181, KEYWORD_FURNITURE_FORCES_3RD_PERSON, "Keyword - Furniture Forces 3rd Person", 'F', 'F', 'T', 'P', 4, 0x000A56D8u) \
    X(182, KEYWORD_ACTIVATOR_FURNITURE_NO_PLAYER, "Keyword - Activator Furniture No Player", 'A', 'F', 'N', 'P', 4, 0x000B7DB3u) \
    X(183, TELEKINESIS_GRAB_SOUND, "Telekinesis Grab Sound", 'T', 'K', 'G', 'S', 128, 0x00053A5Du) \
    X(184, TELEKINESIS_THROW_SOUND, "Telekinesis Throw Sound", 'T', 'K', 'T', 'S', 128, 0x00053A5Eu) \
    X(185, WORLD_MAP_WEATHER, "World Map Weather", 'W', 'M', 'W', 'E', 54, 0x000A6858u) \
    X(186, HELP_MANUAL_PC, "Help Manual PC", 'H', 'M', 'P', 'C', 91, 0x00000163u) \
    X(187, HELP_MANUAL_XBOX, "Help Manual XBox", 'H', 'M', 'X', 'B', 91, 0x00000165u) \
    X(188, KEYWORD_TYPE_AMMO, "Keyword - Type Ammo", 'T', 'K', 'A', 'M', 4, 0x00000000u) \
    X(189, KEYWORD_TYPE_ARMOR, "Keyword - Type Armor", 'T', 'K', 'A', 'R', 4, 0x00000000u) \
    X(190, KEYWORD_TYPE_BOOK, "Keyword - Type Book", 'T', 'K', 'B', 'K', 4, 0x00000000u) \
    X(191, KEYWORD_TYPE_INGREDIENT, "Keyword - Type Ingredient", 'T', 'K', 'I', 'G', 4, 0x00000000u) \
    X(192, KEYWORD_TYPE_KEY, "Keyword - Type Key", 'T', 'K', 'K', 'Y', 4, 0x00000000u) \
    X(193, KEYWORD_TYPE_MISC, "Keyword - Type Misc", 'T', 'K', 'M', 'S', 4, 0x00000000u) \
    X(194, KEYWORD_TYPE_SOULGEM, "Keyword - Type SoulGem", 'T', 'K', 'S', 'G', 4, 0x00000000u) \
    X(195, KEYWORD_TYPE_WEAPON, "Keyword - Type Weapon", 'T', 'K', 'W', 'P', 4, 0x00000000u) \
    X(196, KEYWORD_TYPE_POTION, "Keyword - Type Potion", 'T', 'K', 'P', 'T', 4, 0x00000000u) \
    X(197, BASE_WEAPON_ENCHANTMENT, "Base Weapon Enchantment", 'B', 'E', 'N', 'W', 21, 0x00000000u) \
    X(198, BASE_ARMOR_ENCHANTMENT, "Base Armor Enchantment", 'B', 'E', 'N', 'A', 21, 0x00000000u) \
    X(199, BASE_POTION, "Base Potion", 'B', 'A', 'P', 'O', 46, 0x0005661Fu) \
    X(200, BASE_POISON, "Base Poison", 'B', 'A', 'P', 'S', 46, 0x0005629Eu) \
    X(201, KEYWORD_DRAGON, "Keyword - Dragon", 'D', 'R', 'A', 'K', 4, 0x00000000u) \
    X(202, KEYWORD_MOVABLE, "Keyword - Movable", 'M', 'V', 'B', 'L', 4, 0x000BCEF6u) \
    X(203, ART_OBJECT_ABSORB_EFFECT, "Art Object - Absorb Effect", 'A', 'B', 'S', 'E', 125, 0x000A6EF6u) \
    X(204, WEAPON_MATERIAL_LIST, "Weapon Material List", 'W', 'E', 'M', 'L', 91, 0x000753D2u) \
    X(205, ARMOR_MATERIAL_LIST, "Armor Material List", 'A', 'R', 'T', 'L', 91, 0x000753D3u) \
    X(206, KEYWORD_DISALLOW_ENCHANTING, "Keyword - Disallow Enchanting", 'D', 'I', 'E', 'N', 4, 0x000C27BDu) \
    X(207, FAVOR_TRAVEL_MARKER_LOCATION, "Favor travel marker location", 'F', 'T', 'M', 'L', 34, 0x00000000u) \
    X(208, KEYWORD_HOLD_LOCATION, "Keyword - Hold Location", 'L', 'K', 'H', 'O', 4, 0x00016771u) \
    X(209, KEYWORD_CIVIL_WAR_OWNER, "Keyword - Civil War Owner", 'C', 'W', 'O', 'K', 4, 0x0002A456u) \
    X(210, KEYWORD_CIVIL_WAR_NEUTRAL, "Keyword - Civil War Neutral", 'C', 'W', 'N', 'E', 4, 0x000E0DACu) \
    X(211, LOCREFTYPE_CIVIL_WAR_SOLDIER, "LocRefType - Civil War Soldier", 'L', 'R', 'S', 'O', 5, 0x0001DA51u) \
    X(212, KEYWORD_CLEARABLELOCATION, "Keyword - ClearableLocation", 'K', 'W', 'D', 'O', 4, 0x000F5E80u) \
    X(213, LOCREFTYPE_RESOURCE_DESTRUCTIBLE, "LocRefType - Resource Destructible", 'L', 'R', 'R', 'D', 5, 0x0001D4DFu) \
    X(214, FORMLIST_HAIR_COLOR_LIST, "FormList - Hair Color List", 'H', 'C', 'L', 'L', 91, 0x000E7BEDu) \
    X(215, COMPLEX_SCENE_OBJECT, "Complex Scene Object", 'C', 'M', 'P', 'X', 34, 0x0001C035u) \
    X(216, KEYWORD_REUSABLE_SOULGEM, "Keyword - Reusable SoulGem", 'R', 'U', 'S', 'G', 4, 0x000ED2F1u) \
    X(217, KEYWORD_ANIMAL, "Keyword - Animal", 'A', 'N', 'M', 'L', 4, 0x00013798u) \
    X(218, KEYWORD_DAEDRA, "Keyword - Daedra", 'D', 'A', 'E', 'D', 4, 0x00013797u) \
    X(219, KEYWORD_ROBOT, "Keyword - Robot", 'B', 'E', 'E', 'P', 4, 0x0001397Au) \
    X(220, KEYWORD_NIRNROOT, "Keyword - Nirnroot", 'N', 'R', 'N', 'T', 4, 0x001010B1u) \
    X(221, FIGHTERS_GUILD_FACTION, "Fighters' Guild Faction", 'F', 'T', 'G', 'F', 11, 0x00048362u) \
    X(222, MAGES_GUILD_FACTION, "Mages' Guild Faction", 'M', 'G', 'G', 'F', 11, 0x0001F259u) \
    X(223, THIEVES_GUILD_FACTION, "Thieves' Guild Faction", 'T', 'V', 'G', 'F', 11, 0x00029DA9u) \
    X(224, DARK_BROTHERHOOD_FACTION, "Dark Brotherhood Faction", 'D', 'B', 'H', 'F', 11, 0x0001BDB3u) \
    X(225, JARL_FACTION, "Jarl Faction", 'J', 'R', 'L', 'F', 11, 0x00050920u) \
    X(226, BUNNY_FACTION, "Bunny Faction", 'A', 'W', 'W', 'W', 11, 0x000A3087u) \
    X(227, PLAYER_IS_VAMPIRE_VARIABLE, "Player Is Vampire Variable", 'P', 'I', 'V', 'V', 9, 0x000ED06Du) \
    X(228, PLAYER_IS_WEREWOLF_VARIABLE, "Player Is Werewolf Variable", 'P', 'I', 'W', 'V', 9, 0x000ED06Cu) \
    X(229, ROAD_MARKER, "Road Marker", 'N', 'M', 'R', 'D', 34, 0x000F077Bu) \
    X(230, KEYWORD_SCALE_ACTOR_TO_1_0, "Keyword: Scale Actor To 1.0", 'S', 'A', 'T', '1', 4, 0x000FD0E1u) \
    X(231, KEYWORD_VAMPIRE, "Keyword: Vampire", 'V', 'A', 'M', 'P', 4, 0x000A82BBu) \
    X(232, KEYWORD_FORGE, "Keyword: Forge", 'F', 'O', 'R', 'G', 4, 0x00088105u) \
    X(233, KEYWORD_COOKING_POT, "Keyword: Cooking Pot", 'C', 'O', 'O', 'K', 4, 0x000A5CB3u) \
    X(234, KEYWORD_SMELTER, "Keyword: Smelter", 'S', 'M', 'L', 'T', 4, 0x000A5CCEu) \
    X(235, KEYWORD_TANNING_RACK, "Keyword: Tanning Rack", 'T', 'A', 'N', 'N', 4, 0x0007866Au) \
    X(236, HELP_BASIC_LOCKPICKING_PC, "Help - Basic Lockpicking (PC)", 'H', 'B', 'L', 'K', 105, 0x0000017Cu) \
    X(237, HELP_BASIC_LOCKPICKING_CONSOLE, "Help - Basic Lockpicking (Console)", 'H', 'B', 'L', 'X', 105, 0x0000017Cu) \
    X(238, HELP_BASIC_FORGING, "Help - Basic Forging", 'H', 'B', 'F', 'G', 105, 0x000F7C3Fu) \
    X(239, HELP_BASIC_COOKING, "Help - Basic Cooking", 'H', 'B', 'C', 'O', 105, 0x0010D9A4u) \
    X(240, HELP_BASIC_SMELTING, "Help - Basic Smelting", 'H', 'B', 'M', 'L', 105, 0x000FFCDDu) \
    X(241, HELP_BASIC_TANNING, "Help - Basic Tanning", 'H', 'B', 'T', 'A', 105, 0x0010701Du) \
    X(242, HELP_BASIC_OBJECT_CREATION, "Help - Basic Object Creation", 'H', 'B', 'O', 'C', 105, 0x00000000u) \
    X(243, HELP_BASIC_ENCHANTING, "Help - Basic Enchanting", 'H', 'B', 'E', 'C', 105, 0x000F77EDu) \
    X(244, HELP_BASIC_SMITHING_WEAPON, "Help - Basic Smithing Weapon", 'H', 'B', 'S', 'M', 105, 0x000F7C3Eu) \
    X(245, HELP_BASIC_SMITHING_ARMOR, "Help - Basic Smithing Armor", 'H', 'B', 'S', 'A', 105, 0x000F7C3Du) \
    X(246, HELP_BASIC_ALCHEMY, "Help - Basic Alchemy", 'H', 'B', 'A', 'L', 105, 0x000F7C3Cu) \
    X(247, HELP_BARTER, "Help - Barter", 'H', 'B', 'B', 'R', 105, 0x0010705Cu) \
    X(248, HELP_LEVELING_UP, "Help - Leveling up", 'H', 'B', 'L', 'U', 105, 0x00000178u) \
    X(249, HELP_SKILLS_MENU, "Help - Skills Menu", 'H', 'B', 'S', 'K', 105, 0x00000178u) \
    X(250, HELP_MAP_MENU, "Help - Map Menu", 'H', 'B', 'M', 'M', 105, 0x000F7CB8u) \
    X(251, HELP_JOURNAL, "Help - Journal", 'H', 'B', 'J', 'L', 105, 0x000F7CB6u) \
    X(252, HELP_LOW_HEALTH, "Help - Low Health", 'H', 'B', 'L', 'H', 105, 0x0010CC2Au) \
    X(253, HELP_LOW_MAGICKA, "Help - Low Magicka", 'H', 'B', 'L', 'M', 105, 0x0010CC2Cu) \
    X(254, HELP_LOW_STAMINA, "Help - Low Stamina", 'H', 'B', 'L', 'S', 105, 0x0010CC2Bu) \
    X(255, HELP_JAIL, "Help - Jail", 'H', 'B', 'H', 'J', 105, 0x0010E000u) \
    X(256, HELP_TEAMATE_FAVOR, "Help - Teamate Favor", 'H', 'B', 'F', 'T', 105, 0x0010E004u) \
    X(257, HELP_WEAPON_CHARGE, "Help - Weapon Charge", 'H', 'B', 'W', 'C', 105, 0x0010F718u) \
    X(258, HELP_FAVORITES, "Help - Favorites", 'H', 'B', 'F', 'S', 105, 0x0010FE3Du) \
    X(259, KINECT_HELP_FORMLIST, "Kinect Help FormList", 'K', 'H', 'F', 'L', 91, 0x0100094Au) \
    X(260, HELP_FLYING_MOUNT, "Help - Flying Mount", 'H', 'B', 'F', 'M', 105, 0x00000000u) \
    X(261, HELP_TARGET_LOCK, "Help - Target Lock", 'H', 'B', 'T', 'L', 105, 0x00000000u) \
    X(262, HELP_ATTACK_TARGET, "Help - Attack Target", 'H', 'B', 'A', 'T', 105, 0x00000000u) \
    X(263, IMAGESPACE_LOAD_SCREEN, "Imagespace: Load screen", 'L', 'S', 'I', 'S', 89, 0x000FF9DBu) \
    X(264, KEYWORD_WEAPON_MATERIAL_DAEDRIC, "Keyword - Weapon Material Daedric", 'W', 'M', 'D', 'A', 4, 0x0001E71Fu) \
    X(265, KEYWORD_WEAPON_MATERIAL_DRAUGR, "Keyword - Weapon Material Draugr", 'W', 'M', 'D', 'R', 4, 0x000C5C01u) \
    X(266, KEYWORD_WEAPON_MATERIAL_DRAUGRHONED, "Keyword - Weapon Material DraugrHoned", 'W', 'M', 'D', 'H', 4, 0x000C5C02u) \
    X(267, KEYWORD_WEAPON_MATERIAL_DWARVEN, "Keyword - Weapon Material Dwarven", 'W', 'M', 'D', 'W', 4, 0x0001E71Au) \
    X(268, KEYWORD_WEAPON_MATERIAL_EBONY, "Keyword - Weapon Material Ebony", 'W', 'M', 'E', 'B', 4, 0x0001E71Eu) \
    X(269, KEYWORD_WEAPON_MATERIAL_ELVEN, "Keyword - Weapon Material Elven", 'W', 'M', 'E', 'L', 4, 0x0001E71Bu) \
    X(270, KEYWORD_WEAPON_MATERIAL_FALMER, "Keyword - Weapon Material Falmer", 'W', 'M', 'F', 'A', 4, 0x000C5C03u) \
    X(271, KEYWORD_WEAPON_MATERIAL_FALMERHONED, "Keyword - Weapon Material FalmerHoned", 'W', 'M', 'F', 'H', 4, 0x000C5C04u) \
    X(272, KEYWORD_WEAPON_MATERIAL_GLASS, "Keyword - Weapon Material Glass", 'W', 'M', 'G', 'L', 4, 0x0001E71Du) \
    X(273, KEYWORD_WEAPON_MATERIAL_IMPERIAL, "Keyword - Weapon Material Imperial", 'W', 'M', 'I', 'M', 4, 0x000C5C00u) \
    X(274, KEYWORD_WEAPON_MATERIAL_IRON, "Keyword - Weapon Material Iron", 'W', 'M', 'I', 'R', 4, 0x0001E718u) \
    X(275, KEYWORD_WEAPON_MATERIAL_ORCISH, "Keyword - Weapon Material Orcish", 'W', 'M', 'O', 'R', 4, 0x0001E71Cu) \
    X(276, KEYWORD_WEAPON_MATERIAL_STEEL, "Keyword - Weapon Material Steel", 'W', 'M', 'S', 'T', 4, 0x0001E719u) \
    X(277, KEYWORD_WEAPON_MATERIAL_WOOD, "Keyword - Weapon Material Wood", 'W', 'M', 'W', 'O', 4, 0x0001E717u) \
    X(278, KEYWORD_WEAPONTYPEBOUNDARROW, "Keyword - WeaponTypeBoundArrow", 'W', 'T', 'B', 'A', 4, 0x0010D501u) \
    X(279, KEYWORD_ARMOR_MATERIAL_DAEDRIC, "Keyword - Armor Material Daedric", 'A', 'O', 'D', 'A', 4, 0x0006BBD4u) \
    X(280, KEYWORD_ARMOR_MATERIAL_DRAGONPLATE, "Keyword - Armor Material Dragonplate", 'A', 'O', 'D', 'P', 4, 0x0006BBD5u) \
    X(281, KEYWORD_ARMOR_MATERIAL_DRAGONSCALE, "Keyword - Armor Material Dragonscale", 'A', 'O', 'D', 'S', 4, 0x0006BBD6u) \
    X(282, KEYWORD_ARMOR_MATERIAL_DRAGONBONE, "Keyword - Armor Material Dragonbone", 'A', 'O', 'D', 'B', 4, 0x00000000u) \
    X(283, KEYWORD_ARMOR_MATERIAL_DWARVEN, "Keyword - Armor Material Dwarven", 'A', 'O', 'D', 'W', 4, 0x0006BBD7u) \
    X(284, KEYWORD_ARMOR_MATERIAL_EBONY, "Keyword - Armor Material Ebony", 'A', 'O', 'E', 'B', 4, 0x0006BBD8u) \
    X(285, KEYWORD_ARMOR_MATERIAL_ELVEN, "Keyword - Armor Material Elven", 'A', 'O', 'E', 'L', 4, 0x0006BBD9u) \
    X(286, KEYWORD_ARMOR_MATERIAL_ELVENSPLINTED, "Keyword - Armor Material ElvenSplinted", 'A', 'O', 'E', 'S', 4, 0x0006BBDAu) \
    X(287, KEYWORD_ARMOR_MATERIAL_FULLLEATHER, "Keyword - Armor Material FullLeather", 'A', 'O', 'F', 'L', 4, 0x0006BBDBu) \
    X(288, KEYWORD_ARMOR_MATERIAL_GLASS, "Keyword - Armor Material Glass", 'A', 'O', 'G', 'L', 4, 0x0006BBDCu) \
    X(289, KEYWORD_ARMOR_MATERIAL_HIDE, "Keyword - Armor Material Hide", 'A', 'O', 'H', 'I', 4, 0x0006BBDDu) \
    X(290, KEYWORD_ARMOR_MATERIAL_IMPERIAL, "Keyword - Armor Material Imperial", 'A', 'O', 'I', 'M', 4, 0x0006BBE0u) \
    X(291, KEYWORD_ARMOR_MATERIAL_IMPERIALHEAVY, "Keyword - Armor Material ImperialHeavy", 'A', 'O', 'I', 'H', 4, 0x0006BBE2u) \
    X(292, KEYWORD_ARMOR_MATERIAL_IMPERIALREINFORCED, "Keyword - Armor Material ImperialReinforced", 'A', 'O', 'I', 'R', 4, 0x0006BBE1u) \
    X(293, KEYWORD_ARMOR_MATERIAL_IRON, "Keyword - Armor Material Iron", 'A', 'O', 'F', 'E', 4, 0x0006BBE3u) \
    X(294, KEYWORD_ARMOR_MATERIAL_IRONBANDED, "Keyword - Armor Material IronBanded", 'A', 'O', 'I', 'B', 4, 0x0006BBE4u) \
    X(295, KEYWORD_ARMOR_MATERIAL_ORCISH, "Keyword - Armor Material Orcish", 'A', 'O', 'O', 'R', 4, 0x0006BBE5u) \
    X(296, KEYWORD_ARMOR_MATERIAL_SCALED, "Keyword - Armor Material Scaled", 'A', 'O', 'S', 'C', 4, 0x0006BBDEu) \
    X(297, KEYWORD_ARMOR_MATERIAL_STEEL, "Keyword - Armor Material Steel", 'A', 'O', 'S', 'T', 4, 0x0006BBE6u) \
    X(298, KEYWORD_ARMOR_MATERIAL_STEELPLATE, "Keyword - Armor Material SteelPlate", 'A', 'O', 'S', 'P', 4, 0x0006BBE7u) \
    X(299, KEYWORD_ARMOR_MATERIAL_STORMCLOAK, "Keyword - Armor Material Stormcloak", 'A', 'O', 'S', 'K', 4, 0x000AC13Au) \
    X(300, KEYWORD_ARMOR_MATERIAL_STUDDED, "Keyword - Armor Material Studded", 'A', 'O', 'S', 'D', 4, 0x0006BBDFu) \
    X(301, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_01, "Keyword - Generic Craftable Keyword 01", 'G', 'C', 'K', '1', 4, 0x00000000u) \
    X(302, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_02, "Keyword - Generic Craftable Keyword 02", 'G', 'C', 'K', '2', 4, 0x00000000u) \
    X(303, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_03, "Keyword - Generic Craftable Keyword 03", 'G', 'C', 'K', '3', 4, 0x00000000u) \
    X(304, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_04, "Keyword - Generic Craftable Keyword 04", 'G', 'C', 'K', '4', 4, 0x00000000u) \
    X(305, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_05, "Keyword - Generic Craftable Keyword 05", 'G', 'C', 'K', '5', 4, 0x00000000u) \
    X(306, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_06, "Keyword - Generic Craftable Keyword 06", 'G', 'C', 'K', '6', 4, 0x00000000u) \
    X(307, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_07, "Keyword - Generic Craftable Keyword 07", 'G', 'C', 'K', '7', 4, 0x00000000u) \
    X(308, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_08, "Keyword - Generic Craftable Keyword 08", 'G', 'C', 'K', '8', 4, 0x00000000u) \
    X(309, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_09, "Keyword - Generic Craftable Keyword 09", 'G', 'C', 'K', '9', 4, 0x00000000u) \
    X(310, KEYWORD_GENERIC_CRAFTABLE_KEYWORD_10, "Keyword - Generic Craftable Keyword 10", 'G', 'C', 'K', 'X', 4, 0x00000000u) \
    X(311, KEYWORD_JEWELRY, "Keyword - Jewelry", 'J', 'W', 'L', 'R', 4, 0x0006BBE9u) \
    X(312, KEYWORD_CUIRASS, "Keyword - Cuirass", 'K', 'W', 'C', 'U', 4, 0x0006C0ECu) \
    X(313, LOCAL_MAP_HIDE_PLANE, "Local Map Hide Plane", 'L', 'M', 'H', 'P', 34, 0x000F13C4u) \
    X(314, SNOW_LOD_MATERIAL, "Snow LOD Material", 'S', 'L', 'D', 'M', 126, 0x00050372u) \
    X(315, SNOW_LOD_MATERIAL_HD, "Snow LOD Material (HD)", 'S', 'L', 'H', 'D', 126, 0x0006AE38u) \
    X(316, ASH_LOD_MATERIAL, "Ash LOD Material", 'A', 'L', 'D', 'M', 126, 0x00000000u) \
    X(317, ASH_LOD_MATERIAL_HD, "Ash LOD Material (HD)", 'A', 'L', 'H', 'D', 126, 0x00000000u) \
    X(318, DIALOGUEFOLLOWER_QUEST, "DialogueFollower Quest", 'D', 'G', 'F', 'L', 77, 0x000750BAu) \
    X(319, POTENTIALFOLLOWER_FACTION, "PotentialFollower Faction", 'P', 'T', 'F', 'R', 11, 0x0005C84Du) \
    X(320, WEREWOLF_AVAILABLE_PERKS, "Werewolf Available Perks", 'A', 'V', 'W', 'P', 9, 0x00000000u) \
    X(321, VAMPIRE_AVAILABLE_PERKS, "Vampire Available Perks", 'A', 'V', 'V', 'P', 9, 0x00000000u) \
    X(322, WEREWOLF_RACE, "Werewolf Race", 'R', 'I', 'W', 'R', 14, 0x00000000u) \
    X(323, VAMPIRE_RACE, "Vampire Race", 'R', 'I', 'V', 'R', 14, 0x00000000u) \
    X(324, VAMPIRE_SPELLS, "Vampire Spells", 'R', 'I', 'V', 'S', 91, 0x00000000u) \
    X(325, DRAGON_MOUNT_NO_LAND_LIST, "Dragon Mount No Land List", 'D', 'M', 'X', 'L', 91, 0x00000000u) \
    X(326, PLAYER_CAN_MOUNT_DRAGON_HERE_LIST, "Player Can Mount Dragon Here List", 'P', 'C', 'M', 'D', 91, 0x00000000u) \
    X(327, FLYING_MOUNT_ALLOWED_SPELLS, "Flying Mount - Allowed Spells", 'F', 'M', 'Y', 'S', 91, 0x00000000u) \
    X(328, FLYING_MOUNT_DISALLOWED_SPELLS, "Flying Mount - Disallowed Spells", 'F', 'M', 'N', 'S', 91, 0x00000000u) \
    X(329, KEYWORD_MOUNT, "Keyword - Mount", 'M', 'N', 'T', '2', 4, 0x00000000u) \
    X(330, VERLET_CAPE, "Verlet Cape", 'A', 'I', 'V', 'C', 26, 0x00000000u) \
    X(331, FURNITURE_TEST_NPC, "Furniture Test NPC", 'F', 'T', 'N', 'P', 43, 0x00088E0Fu) \
    X(332, KEYWORD_CONDITIONAL_EXPLOSION, "Keyword - Conditional Explosion", 'C', 'O', 'E', 'X', 4, 0x00000000u) \
    X(333, VAMPIRE_FEED_NO_CRIME_FACTION, "Vampire Feed No Crime Faction", 'V', 'F', 'N', 'C', 11, 0x00000000u) \
    X(334, SKYRIM_WORLDSPACE, "Skyrim - Worldspace", 'K', 'W', 'S', 'P', 71, 0x0000003Cu) \
    X(335, KEYWORD_ARMOR_MATERIAL_LIGHT_BONEMOLD, "Keyword - Armor Material Light Bonemold", 'A', 'L', 'B', 'M', 4, 0x00000000u) \
    X(336, KEYWORD_ARMOR_MATERIAL_LIGHT_CHITIN, "Keyword - Armor Material Light Chitin", 'A', 'L', 'C', 'H', 4, 0x00000000u) \
    X(337, KEYWORD_ARMOR_MATERIAL_LIGHT_NORDIC, "Keyword - Armor Material Light Nordic", 'A', 'L', 'N', 'C', 4, 0x00000000u) \
    X(338, KEYWORD_ARMOR_MATERIAL_LIGHT_STALHRIM, "Keyword - Armor Material Light Stalhrim", 'A', 'L', 'S', 'M', 4, 0x00000000u) \
    X(339, FLYING_MOUNT_FLY_FAST_WORLDSPACES, "Flying Mount - Fly Fast Worldspaces", 'F', 'M', 'F', 'F', 91, 0x00000000u) \
    X(340, KEYWORD_ARMOR_MATERIAL_HEAVY_BONEMOLD, "Keyword - Armor Material Heavy Bonemold", 'A', 'H', 'B', 'M', 4, 0x00000000u) \
    X(341, KEYWORD_ARMOR_MATERIAL_HEAVY_CHITIN, "Keyword - Armor Material Heavy Chitin", 'A', 'H', 'C', 'H', 4, 0x00000000u) \
    X(342, KEYWORD_ARMOR_MATERIAL_HEAVY_NORDIC, "Keyword - Armor Material Heavy Nordic", 'A', 'H', 'N', 'C', 4, 0x00000000u) \
    X(343, KEYWORD_ARMOR_MATERIAL_HEAVY_STALHRIM, "Keyword - Armor Material Heavy Stalhrim", 'A', 'H', 'S', 'M', 4, 0x00000000u) \
    X(344, KEYWORD_WEAPON_MATERIAL_NORDIC, "Keyword - Weapon Material Nordic", 'W', 'P', 'N', 'C', 4, 0x00000000u) \
    X(345, KEYWORD_WEAPON_MATERIAL_STALHRIM, "Keyword - Weapon Material Stalhrim", 'W', 'P', 'S', 'M', 4, 0x00000000u)
/* clang-format on */

enum {
#define OSK_DOBJ_ENUM_(slot, id, name, a, b, c, d, type, form) OSK_DOBJ_##id = slot,
    OSK_DOBJ_LIST(OSK_DOBJ_ENUM_)
#undef OSK_DOBJ_ENUM_
    OSK_DOBJ_SLOTS_END_ = OSK_DOBJ_COUNT
};

#endif
