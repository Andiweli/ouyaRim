/* The training menu's movie: a skill level for gold, five times a character level. */
#include <stdio.h>
#include <string.h>

#include "game/num.h"
#include "game/skills.h"
#include "inventory/inventory.h"
#include "ui/ui_data.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define CARD "TrainingMenuObj.TrainingCard."

static struct {
    int skill, max;
    u32 trainer_ref, trainer_base;
    char name[32];
} V;

/* 10 gold a level up to 50, 30 up to 75, 50 above (fTrainingMultCost and the tiers' 1 / 3 / 5), and fTrainingBaseCost */
s32 ui_train_cost(f32 level) {
    const s32 lv = (s32)osk_f32_in(level, 0.f, OSK_SKILL_MAX);
    const s32 mult = lv <= 50 ? 1 : lv <= 75 ? 3 : 5;
    return osk_s32_of((f32)(mult * lv) * ui_gmst_f("fTrainingMultCost", 10.f) + ui_gmst_f("fTrainingBaseCost", 50.f) + 0.5f);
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
    snprintf(t, sizeof t, "%d", (int)ui_train_cost(level));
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
    const s32 price = ui_train_cost(level);
    if (level >= (f32)V.max) osk_ui_notice("This NPC cannot help you train any higher.");
    else if (W.ctx->skills->trained >= OSK_SKILLS_TRAININGS) osk_ui_notice("You must level up to train more.");
    else if (osk_inv_count(osk_inv_player(), OSK_FORM_GOLD) < price) osk_ui_notice("You have insufficient gold to train.");
    else if (W.ctx->train && W.ctx->train(V.skill)) {
        osk_inv_remove(osk_inv_player(), OSK_FORM_GOLD, price);
        if (V.trainer_ref) {
            OskInventory *ti = osk_loot_open(V.trainer_ref, V.trainer_base, OSK_CONT_KIND_CORPSE);
            if (ti) {
                osk_inv_add(ti, OSK_FORM_GOLD, price, 0);
                osk_loot_touch(V.trainer_ref);
            }
        }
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

void osk_ui_open_train_npc(int skill, int max, const char *name, u32 trainer_ref, u32 trainer_base) {
    V.skill = skill;
    V.max = max;
    V.trainer_ref = trainer_ref;
    V.trainer_base = trainer_base;
    snprintf(V.name, sizeof V.name, "%s", name ? name : "");
    osk_ui_open(OSK_UI_TRAIN);
}
void osk_ui_open_train(int skill, int max, const char *name) {
    osk_ui_open_train_npc(skill, max, name, 0, 0);
}
