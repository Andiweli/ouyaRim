/* Stage setter index (HOST tool, T-QUEST2): static scan of scripts.osk + bindings for SetStage call sites with a
 * known quest receiver and stage. See setters.c. */
#ifndef OSK_BENCH_SETTERS_H
#define OSK_BENCH_SETTERS_H

#include <osk/types.h>

#include "quest/quest.h"

typedef struct OskStageSetter {
    u32 quest, stage;
    u32 form;        /* form that runs the call (quest, INFO, SCEN, PACK, REFR / ACHR / base object) */
    u32 form_kind;   /* OskScrBindKind */
    u32 cls, func;   /* script name ids (osk_setters_name) */
    u32 derived;     /* T-QUEST8: not the SetStage call itself but a call that leads to it */
    u32 alias;       /* quest alias id + 1 of an alias script (0 = the form's own script) */
    u32 after;       /* the script does nothing before this stage of the quest is done (preReqStage); 0 = always */
} OskStageSetter;

#define OSK_SETTER_START 0xFFFFFFFFu /* T-QUEST8: "stage" of the setters that start the quest (Quest.Start, story events) */
#define OSK_SETTER_END 0xFFFFFFFEu /* ... of what completes an objective of another quest, or ends it (a hint, once its quest is on) */
#define OSK_SETTER_VAR 0x80000000u /* | name id: what writes that variable of the quest's scripts (osk_setters_var) */
int osk_setters_build(const OskQuestSys *qs, const char *data_root); /* 0 ok */
void osk_setters_free(void);
u32 osk_setters_find(u32 quest, u32 stage, const OskStageSetter **out, u32 cap);
const char *osk_setters_name(u32 id);
u32 osk_setters_var(const char *name); /* the "stage" to look for with osk_setters_find; 0 = no such name */
/* "dialogue", "scene", "package", "stage" (another stage's fragment), "trigger", "death", "item", "activate",
 * "location", "timer", "combat", "story", "animation", "script function", ... */
const char *osk_setter_cause(const OskStageSetter *s);

#endif
