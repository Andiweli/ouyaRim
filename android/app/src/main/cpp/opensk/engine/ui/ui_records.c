/* Journal data for the menus, from the quest module's own QUST/STRP tables (osk_quest_tables / osk_quest_strp) and its
 * objective text API (alias names substituted). */
#include "ui/ui_internal.h"

#include <osk/records.h>
#include <osk/records_quest.h>

#include <stdio.h>
#include <string.h>

#include "quest/quest.h"

static const OskRecQust *qust_row(OskQuestSys *qs, u32 quest) {
    const void *t = qs ? osk_quest_tables(qs)->qust : NULL;
    return t ? (const OskRecQust *)osk_rec_find(t, quest) : NULL;
}

u32 osk_ui_journal_objectives(OskQuestSys *qs, u32 quest, OskUiJournalObjective *out, u32 cap) {
    const OskRecQust *q = qust_row(qs, quest);
    if (!q) return 0;
    const OskRecQuestObjective *o = (const OskRecQuestObjective *)osk_rec_list(osk_quest_tables(qs)->qust, q->objectives, 8);
    u32 n = 0;
    char text[256];
    for (u32 i = 0; i < q->objectives.count && n < cap; i++) {
        int st = osk_quest_objective_state(qs, quest, o[i].index);
        if (st < 0 || !(st & OSK_QOBJ_DISPLAYED)) continue;
        out[n].index = o[i].index;
        out[n].state = (u8)st;
        osk_quest_objective_text(qs, quest, o[i].index, text, sizeof text); /* <Alias=X> -> filled names */
        osk_ui_sanitize(out[n].text, sizeof out[n].text, text);
        if (!out[n].text[0]) snprintf(out[n].text, sizeof out[n].text, "OBJECTIVE %u", (unsigned)o[i].index);
        n++;
    }
    return n;
}

u32 osk_ui_journal_build(OskQuestSys *qs, OskUiJournalQuest *out, u32 cap) {
    if (!qs || !osk_quest_tables(qs)->qust) return 0;
    const void *qt = osk_quest_tables(qs)->qust;
    static u32 forms[2048];
    u32 nt = osk_quest_list_touched(qs, forms, 2048), n = 0;
    for (int pass = 0; pass < 3; pass++) { /* running with objectives, completed, then named in-progress quests */
        for (u32 i = 0; i < nt && n < cap; i++) {
            int done = osk_quest_is_completed(qs, forms[i]);
            int running = osk_quest_is_running(qs, forms[i]);
            if (pass == 0 ? !running || done : pass == 1 ? !done : !running || done) continue;
            const OskRecQust *q = qust_row(qs, forms[i]);
            if (!q) continue;
            if (pass == 2) { /* no displayed objective yet: list named quests that advanced past stage 0 */
                int shown_any = 0;
                for (u32 k = 0; k < n; k++) shown_any |= out[k].form == forms[i];
                if (shown_any || !q->name || osk_quest_get_stage(qs, forms[i]) <= 0) continue;
                out[n].form = forms[i];
                out[n].completed = 0;
                out[n].objective_count = 0;
                osk_ui_sanitize(out[n].name, sizeof out[n].name, osk_quest_strp(qs, q->name));
                n++;
                continue;
            }
            const OskRecQuestObjective *o = (const OskRecQuestObjective *)osk_rec_list(qt, q->objectives, 8);
            u32 shown = 0;
            for (u32 k = 0; k < q->objectives.count; k++) {
                int st = osk_quest_objective_state(qs, forms[i], o[k].index);
                shown += st > 0 && (st & OSK_QOBJ_DISPLAYED);
            }
            if (!shown) continue;
            out[n].form = forms[i];
            out[n].completed = (u8)(done != 0);
            out[n].objective_count = (u8)(shown > 255 ? 255 : shown);
            osk_ui_sanitize(out[n].name, sizeof out[n].name, osk_quest_name(qs, forms[i]));
            n++;
        }
    }
    return n;
}
