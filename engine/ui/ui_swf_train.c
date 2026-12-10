/* The training menu's movie: a skill level for gold, five times a character level. */
#include <stdio.h>
#include <string.h>

#include "game/skills.h"
#include "inventory/inventory.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define CARD "TrainingMenuObj.TrainingCard."

static struct {
    int skill, max;
    char name[32];
} V;

static s32 cost(f32 level) { /* fTrainingMultCost, iTrainingExpertCost, iTrainingMasterCost */
    return (s32)level * 10 * (level < 50.f ? 1 : level < 75.f ? 3 : 5);
}
static void text(const char *field, const char *t) {
    char path[64];
    snprintf(path, sizeof path, "%s%s", CARD, field);
    SwfVal a = swfm_str(t);
    swf_set(W.p, swf_path(W.p, path), "text", a);
}
static void fill(void) {
    char t[48];
    const f32 level = osk_skills_base(W.ctx->skills, V.skill);
    snprintf(t, sizeof t, "%s %d", V.name, (int)level);
    text("SkillName", t);
    text("TrainerSkill", V.max >= 90 ? "Master" : V.max >= 75 ? "Expert" : "Common");
    snprintf(t, sizeof t, "%u/%u", (unsigned)W.ctx->skills->trained, (unsigned)OSK_SKILLS_TRAININGS);
    text("TimesTrained", t);
    snprintf(t, sizeof t, "%d", (int)cost(level));
    text("TrainCost", t);
    snprintf(t, sizeof t, "%d", (int)osk_inv_count(osk_inv_player(), OSK_FORM_GOLD));
    text("CurrentGold", t);
}
static void meter(double pct) { swf_set(W.p, swf_path(W.p, CARD "SkillMeter"), "TargetPercent", swf_num(pct)); }

static void train_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)};
    swfm_call("TrainingMenuObj.SetPlatform", 2, plat);
    fill();
    meter(100.0 * (double)osk_skills_progress(W.ctx->skills, V.skill));
}
static void train(void) {
    const f32 level = osk_skills_base(W.ctx->skills, V.skill);
    const s32 price = cost(level);
    if (level >= (f32)V.max) osk_ui_message("This NPC cannot help you train any higher.", 3.f);
    else if (W.ctx->skills->trained >= OSK_SKILLS_TRAININGS) osk_ui_message("You must level up to train more.", 3.f);
    else if (osk_inv_count(osk_inv_player(), OSK_FORM_GOLD) < price) osk_ui_message("You have insufficient gold to train.", 3.f);
    else if (W.ctx->train && W.ctx->train(V.skill)) {
        osk_inv_remove(osk_inv_player(), OSK_FORM_GOLD, price);
        meter(100.0);
        fill();
    }
}
static void train_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    (void)id, (void)argc, (void)argv;
    if (!strcmp(n, "Train")) train();
    else if (!strcmp(n, "Exit")) swfm_go(OSK_UI_NONE);
}
static int train_buttons(u32 pressed) {
    if (pressed & OSK_BTN_CROSS) train();
    if (pressed & OSK_BTN_CIRCLE) swfm_go(OSK_UI_NONE);
    return 1;
}
const SwfMenu swf_menu_train = {train_open, train_request, train_buttons, NULL, NULL, NULL};

void osk_ui_open_train(int skill, int max, const char *name) {
    V.skill = skill;
    V.max = max;
    snprintf(V.name, sizeof V.name, "%s", name);
    osk_ui_open(OSK_UI_TRAIN);
}
