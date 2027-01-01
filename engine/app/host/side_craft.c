/* The test player at a workbench (OSK_SIDE_CRAFT, side_brain.h): the crafting menu itself, its movie included, with the
 * buttons a player presses. What is made goes the game's way (osk_app_crafted): the quests hear of it from there. */
#include "app/host/side_craft.h"

#include <string.h>
#include <unistd.h>

#include "core/log.h"

#include "app/app.h"
#include "quest/quest.h"
#include "ui/ui_swf.h"
#include "ui/ui_swf_craft.h"

static u32 s_made; /* how often something came of it */
static void crafted(int skill, f32 xp, u32 form, s32 count) {
    s_made++;
    osk_app_crafted(skill, xp, form, count);
}
static int image(const SwfImage *im) { (void)im; return 1; }
static void image_free(int id) { (void)id; }
static void poly(int img, const SwfQuad *q) { (void)img, (void)q; }

static OskUiContext s_ctx;
static void step(u32 press) {
    OskInput in;
    memset(&in, 0, sizeof in);
    in.pressed = in.buttons = press;
    osk_ui_update(&in, &s_ctx, 1.f / 30.f);
    osk_ui_swf_tick();
}
static void ask(const char *what, int row) { /* what the movie sends */
    SwfResult r;
    SwfVal a = swf_num(row);
    memset(&r, 0, sizeof r);
    ui_swf.out = &r;
    ui_swf.menu->request(what, swf_num(1), 1, &a);
    ui_swf.out = NULL;
}
static void yes(void) {
    for (int i = 0; osk_ui_box_active() && i < 2000; i++) step(OSK_BTN_CROSS), usleep(500);
}
static u32 s_done[512], s_ndone; /* SIDE_CRAFT_NEXT: what has been made or tried */
static int s_plan; /* what was made last is the plan of a wing: only one at a time, so it is built first */
int side_craft_last(void) { return s_made ? s_plan ? 2 : 1 : 0; }
int side_craft(const char *root, u32 furniture, u32 form) {
    static int ready;
    static const OskUiSwfHost host = {image, image_free, poly, NULL, NULL};
    if (!ready) osk_ui_init(), osk_ui_swf_init(root, &host), ready = 1;
    memset(&s_ctx, 0, sizeof s_ctx);
    s_ctx.quests = osk_quest_app_sys();
    s_ctx.skills = osk_app_player_skills();
    s_ctx.has_perk = osk_app_has_perk;
    s_ctx.crafted = crafted;
    const OskAppCombatInfo *ci = osk_app_combat_info();
    memcpy(s_ctx.av, ci->av, sizeof s_ctx.av);
    memcpy(s_ctx.av_max, ci->av_max, sizeof s_ctx.av_max);
    osk_ui_box_enable(1);
    s_made = 0;
    if (osk_ui_open_craft(furniture)) {
        for (int i = 0; i < 4000 && (osk_ui_screen() != OSK_UI_CRAFT || !ui_swf.p); i++) step(0), usleep(500);
        if (osk_ui_screen() == OSK_UI_CRAFT && ui_swf.p) {
            ui_swf.ctx = &s_ctx;
            OSK_LOGI("side: at the %s: %u things", craft.name, (unsigned)craft.n);
            if (form == SIDE_CRAFT_NEXT) {
                for (u32 i = 0; i < craft.n && !s_made; i++) {
                    const u32 f = osk_item_base(craft.row[i].form);
                    u32 k = 0;
                    while (k < s_ndone && s_done[k] != f) k++;
                    if (k < s_ndone || s_ndone >= 512) continue;
                    s_done[s_ndone++] = f;
                    if (!craft.row[i].ok) { OSK_LOGW("side: NOT MADE: %08x %s: parts, skill or perk", (unsigned)f, craft.row[i].name); continue; }
                    OskItemInfo it;
                    osk_items_get(f, &it);
                    s_plan = !strncmp(it.name, "Addition - ", 11);
                    ask("ChooseItem", (int)i), yes();
                    OSK_LOGI("side: %s: %08x %s", s_made ? "MADE" : "NOT MADE", (unsigned)f, it.name);
                }
            } else if (form) {
                int row = -1;
                for (u32 i = 0; i < craft.n && row < 0; i++) if (osk_item_base(craft.row[i].form) == form) row = (int)i;
                if (row >= 0) {
                    if (!craft.row[row].ok) OSK_LOGW("side: %08x cannot be made or improved: parts, skill or perk", (unsigned)form);
                    ask("ChooseItem", row), yes();
                    if (!s_made) step(OSK_BTN_SQUARE), yes(); /* (improving: picked, then done) */
                } else OSK_LOGW("side: %08x is not in the list", (unsigned)form);
            } else /* any potion: two things that go together */
                for (u32 a = 0; a < craft.n && !s_made; a++)
                    for (u32 b = a + 1; b < craft.n && !s_made; b++) {
                        ask("ChooseItem", (int)a), ask("ChooseItem", (int)b), step(OSK_BTN_SQUARE), yes();
                        if (!s_made) step(OSK_BTN_TRIANGLE);
                    }
        } else OSK_LOGW("side: the crafting menu did not come up");
        osk_ui_open(OSK_UI_NONE);
        for (int i = 0; i < 4; i++) step(0);
    }
    osk_ui_box_enable(0);
    return s_made != 0;
}
