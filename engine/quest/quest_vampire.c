/* The player as a vampire: the disease, the stages and the powers are the engine's (game/blessings.c). The quests know of it
 * by what PlayerVampireQuest (000EAFD5) leaves behind as it turns, starves and cures the player; this does the same for them,
 * and tells the engine when that quest's VampireCure has run (Falion's ritual). */
#include "quest/quest_internal.h"

#include "core/log.h"

#define IS_VAMPIRE     0x000ED06Du /* GLOB PlayerIsVampire */
#define FEED_READY     0x000F69CFu /* GLOB VampireFeedReady: the stage less one */
#define VAMPIRE_PC     0x000C4DE0u /* FACT VampirePCFaction */
#define HATE_FACTIONS  0x000957F6u /* FLST WerewolfHateFactions, the quest's CrimeFactions */
#define CURE_QUEST     0x0005C625u /* VC01, Rising at Dawn */
#define MSG_STAGE      0x000EB0CEu
#define MSG_STAGE_4    0x00105EE1u
#define MARK           1u          /* KV_RACE (player, MARK): the stage the quests were told of, plus one */

static const u32 k_race[10][2] = {
    {0x13740u, 0x8883Au}, {0x13741u, 0x8883Cu}, {0x13742u, 0x8883Du}, {0x13743u, 0x88840u}, {0x13744u, 0x88844u},
    {0x13745u, 0x88845u}, {0x13746u, 0x88794u}, {0x13747u, 0xA82B9u}, {0x13748u, 0x88846u}, {0x13749u, 0x88884u}};
static const u32 k_disease[7] = {0xB877Cu, 0xB877Eu, 0xB877Fu, 0xB8780u, 0xB8781u, 0xB8782u, 0xB8783u};

static int is_vampire_race(u32 race) {
    for (u32 i = 0; i < 10; i++)
        if (k_race[i][1] == race) return 1;
    return 0;
}
/* Stage 4: the holds are enemies, and who is not aggressive attacks as well (SetAttackActorOnSight). */
static void hated(OskQuestSys *qs, int on) {
    if ((osk_quest_in_faction(qs, OSK_PLAYER_REF, VAMPIRE_PC) != 0) == (on != 0)) return;
    osk_q_faction_set(qs, OSK_PLAYER_REF, VAMPIRE_PC, on ? 0 : -1);
    osk_quest_set_actor_state(qs, OSK_PLAYER_REF, OSK_QAS_ATTACK_ON_SIGHT, on);
    for (s32 i = 0; i < 64; i++) {
        const u32 f = osk_q_flst_at(qs, HATE_FACTIONS, i);
        if (!f) break;
        osk_q_player_enemy(qs, f, on);
    }
}
static void message(OskQuestSys *qs, u32 mesg) {
    if (qs->cfg.hooks.message_show) qs->cfg.hooks.message_show(qs->cfg.hooks.user, mesg, NULL, 0, 0);
}

int osk_quest_player_vampire(OskQuestSys *qs, u32 stage) {
    if (!qs) return 0;
    const u32 *m = osk_q_kv(qs, KV_RACE, OSK_PLAYER_REF, MARK, 0), *k = osk_q_kv(qs, KV_RACE, OSK_PLAYER_REF, 0, 0);
    const u32 told = m && *m ? *m - 1u : 0u, race = k ? *k : 0u;
    if (told && !is_vampire_race(race) && osk_quest_global(qs, IS_VAMPIRE) < 0.5f) { /* VampireCure: its last step is the global */
        osk_q_kv_remove(qs, KV_RACE, OSK_PLAYER_REF, MARK);
        osk_quest_set_global(qs, FEED_READY, 0.f);
        hated(qs, 0);
        OSK_LOGI("quest: the player is cured of vampirism (stage %u)", (unsigned)stage);
        return stage != 0;
    }
    if (told == stage) return 0;
    if (stage && !told) {
        for (u32 i = 0; i < 10; i++)
            if (k_race[i][0] == qs->cfg.player_race) {
                u32 *r = osk_q_kv(qs, KV_RACE, OSK_PLAYER_REF, 0, 1);
                if (r) *r = k_race[i][1];
            }
        for (u32 i = 0; i < 7; i++)
            if (osk_quest_has_spell(qs, OSK_PLAYER_REF, k_disease[i])) osk_quest_add_spell(qs, OSK_PLAYER_REF, k_disease[i], 0);
        osk_quest_set_global(qs, IS_VAMPIRE, 1.f);
        if (osk_quest_stage_done(qs, CURE_QUEST, 200)) osk_quest_set_stage(qs, CURE_QUEST, 25); /* cured once: he may ask again */
    } else if (!stage) { /* the engine ended it (Beast Blood) */
        if (is_vampire_race(race)) osk_q_kv_remove(qs, KV_RACE, OSK_PLAYER_REF, 0);
        osk_quest_set_global(qs, IS_VAMPIRE, 0.f);
    }
    osk_quest_set_global(qs, FEED_READY, stage ? (f32)(stage - 1u) : 0.f);
    hated(qs, stage >= 4);
    if (stage > told && stage > 1) message(qs, stage >= 4 ? MSG_STAGE_4 : MSG_STAGE);
    if (stage) {
        u32 *t = osk_q_kv(qs, KV_RACE, OSK_PLAYER_REF, MARK, 1);
        if (t) *t = stage + 1u;
    } else osk_q_kv_remove(qs, KV_RACE, OSK_PLAYER_REF, MARK);
    OSK_LOGI("quest: the player is a vampire of stage %u for the quests (was %u)", (unsigned)stage, (unsigned)told);
    return 0;
}
