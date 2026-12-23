/* The test player at puzzles (side_puzzle.h). What stands where is read from the puzzle's own scripts. */
#include "app/host/side_puzzle.h"

#include <string.h>

#include "core/log.h"

#define FROSTBITE 0x2B96Bu
#define FLAMES 0x12FCDu

static s32 var_of(OskQuestSys *qs, u32 ref, const char *name) {
    OskScriptValue v = {0};
    return osk_script_form_get_var(qs->vm, ref, 0, osk_script_name(qs->vm, name), &v) == OSK_OK ? (s32)v.v.i : -1;
}
static int put(OskQuestSys *qs, OskSideGoal *g, u32 how, u32 ref, u32 item) {
    u32 w = 0, c = 0;
    if (!osk_quest_ref_position(qs, ref, g->pos, &w, &c)) return 0;
    g->how = how, g->ref = ref, g->item = item, g->world = c ? 0 : w, g->cell = c;
    return 1;
}
/* The Oculory (mg06 50): cold turns the armillary a place on, fire one back; in the fourth the beams meet the lenses. Then
 * each lens to its own place by its button. */
static int oculory(OskQuestSys *qs, OskSideGoal *g) {
    static const u32 lens[3] = {0x94ABCu, 0x94ABBu, 0x94ABAu}, button[3] = {0x9BC57u, 0x9BC58u, 0x9BC59u};
    const s32 at = var_of(qs, 0x94ABDu, "::Positionvar_var");
    OSK_LOGI("side: the Oculory: beams %d, lenses %d %d %d", (int)at, (int)var_of(qs, lens[0], "DomeReady"), (int)var_of(qs, lens[1], "DomeReady"), (int)var_of(qs, lens[2], "DomeReady"));
    if (at > 0 && at != 4) {
        const u32 spell = at < 4 ? FROSTBITE : FLAMES;
        if (!osk_quest_has_spell(qs, OSK_PLAYER_REF, spell)) OSK_LOGI("side: NOTE: learns %08x from its tome", (unsigned)spell), osk_quest_add_spell(qs, OSK_PLAYER_REF, spell, 1);
        return put(qs, g, OSK_SIDE_CAST, 0x94ABDu, spell);
    }
    for (int i = 0; i < 3; i++) if (var_of(qs, lens[i], "DomeReady") <= 0) return put(qs, g, OSK_SIDE_USE, button[i], 0);
    return 0;
}
int side_puzzle(OskQuestSys *qs, u32 quest, s32 stage, OskSideGoal *g) {
    static u32 tries, was;
    if (was != quest * 1000u + (u32)stage) was = quest * 1000u + (u32)stage, tries = 0;
    if (++tries > 60) return 0;
    const char *id = osk_quest_edid(qs, quest);
    if (!strcmp(id, "mg06") && stage == 50) return oculory(qs, g);
    return 0;
}
