/* The player as a werewolf: what the game asks of the quests that run the form (PlayerWerewolfQuest, 0002BA16). */
#include "quest/quest_internal.h"

#include "core/log.h"


#define WOLF_QUEST 0x0002BA16u

u32 osk_quest_player_race(OskQuestSys *qs) {
    const u32 *k = qs ? osk_q_kv(qs, KV_RACE, OSK_PLAYER_REF, 0, 0) : NULL;
    return k && *k ? *k : qs ? qs->cfg.player_race : 0;
}
u32 osk_quest_ref_race_set(OskQuestSys *qs, u32 ref) {
    const u32 *k = qs && ref ? osk_q_kv(qs, KV_RACE, ref, 0, 0) : NULL;
    return k ? *k : 0;
}
int osk_quest_beast_form(const OskQuestSys *qs) { return qs && (osk_q_x((OskQuestSys *)qs, 0, OSK_QX_GAMEFLAGS) & OSK_QG_BEAST) != 0; }

/* What the perk PlayerWerewolfFeed (0002BA1D) runs for a body: its fragment calls the quest's Feed(body), and the spell that
 * comes with it (00106396) marks the body as eaten. */
int osk_quest_werewolf_feeds(OskQuestSys *qs, u32 body) {
    if (!qs || !qs->vm || !body) return 0;
    const OskScriptInst si = osk_script_instance_find(qs->vm, WOLF_QUEST, 0, osk_script_name(qs->vm, "playerwerewolfchangescript"));
    const OskScriptValue arg = osk_script_obj(body, 0);
    if (!si || !osk_script_call(qs->vm, si, osk_script_name(qs->vm, "feed"), &arg, 1)) {
        OSK_LOGW("quest: nobody to tell that the werewolf feeds on %08x", (unsigned)body);
        return 0;
    }
    osk_quest_set_actor_state(qs, body, OSK_QAS_EATEN, 1);
    return 1;
}
