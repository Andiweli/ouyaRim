// Scenario 44: eating an ingredient. Its first effect is known from then on (more with Experimenter), and works.
#include "ingame_harness.h"

namespace {
s32 have(u32 f) { return osk_inv_count(osk_inv_player(), f); }
void give(u32 form, int n) {
    char t[48];
    std::snprintf(t, sizeof t, "player.additem %08x %d", (unsigned)form, n), ig_console(t);
}
bool open_at(const char *name) {
    osk_ui_open_inventory(), osk_app_pause(1);
    return ig_menu_up(OSK_UI_INVENTORY) && ig_pick_all(name);
}
// In the menu, as people do it.
void in_menu(u32 form) {
    OskItemInfo it;
    osk_items_get(form, &it);
    give(form, 2), ig_idle(20);
    IG_CHECK(osk_ingr_known(form) == 0, "%s: nothing is known of it yet", it.name);
    if (!open_at(it.name)) { IG_CHECK(false, "%s is in the menu", it.name), ig_menus_close(); return; }
    ig_notices_clear();
    ig_press(OSK_BTN_CROSS, 40);
    char fx[OSK_NAME_LEN] = "";
    ui_mgef_name(it.effects[0].mgef, fx, sizeof fx);
    IG_CHECK(ig_notice(fx) && ig_notice(it.name), "%s: the player is told what it shows (%s)", it.name, ig_notices().c_str());
    IG_CHECK(have(form) == 1, "%s: one is eaten (%d left)", it.name, (int)have(form));
    IG_CHECK(osk_ingr_known(form) == 1u, "%s: and its first effect is known (%x)", it.name, (unsigned)osk_ingr_known(form));
    for (int k = 0; k < 4; k++) {
        const std::string says = ig_movie_text("Menu_mc.ItemCardFadeHolder_mc.ItemCard_mc.EffectLabel" + std::to_string(k) + ".text");
        IG_CHECK((says == fx) == (k == 0), "%s: line %d of its card says \"%s\"", it.name, k + 1, says.c_str());
    }
    ig_notices_clear();
    ig_press(OSK_BTN_CROSS, 40);
    IG_CHECK(have(form) == 0 && !ig_notice(fx), "%s: the last one is eaten, nothing new is told (%s)", it.name, ig_notices().c_str());
    ig_menus_close(), ig_idle(20);
}
// Each one there is: known, told and at work after one bite, with every rank of Experimenter.
void all_of_them() {
    static const u32 kRank[] = {0, 0x58218, 0x105F2A, 0x105F2B};
    u32 forms[256], n = 0;
    for (u32 tab = 0; tab < 2 && !n; tab++) {
        const OskRecLookup *t = ui_tab(tab ? "ALCH" : "INGR");
        for (u32 i = 0; t && n < 256 && i < t->hdr.count; i++)
            if (osk_items_kind(t->keys[i]) == OSK_ITEM_INGREDIENT) forms[n++] = t->keys[i];
    }
    IG_CHECK(n > 80, "%u ingredients", (unsigned)n);
    for (u32 r = 0; r < 4; r++) {
        if (r) { char t[48]; std::snprintf(t, sizeof t, "player.addperk %x", (unsigned)kRank[r]), ig_console(t), ig_idle(5); }
        u32 wrong = 0;
        for (u32 i = 0; i < n; i++) {
            OskItemInfo it;
            osk_items_get(forms[i], &it);
            osk_inv_add(osk_inv_player(), forms[i], 1, 0);
            const u32 want = (1u << std::min<u32>(r + 1, it.effect_count)) - 1u;
            if (osk_inv_use(forms[i]) != OSK_OK || (osk_ingr_known(forms[i]) & want) != want || osk_ingr_known(forms[i]) & ~0xFu) wrong++, ig_note("%s: %x, not %x", it.name, (unsigned)osk_ingr_known(forms[i]), (unsigned)want);
        }
        IG_CHECK(!wrong, "rank %u of Experimenter: %u of them show %u effects (%u do not)", (unsigned)r, (unsigned)n, (unsigned)r + 1, (unsigned)wrong);
    }
}
}

void ig_eating(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {19700.f, -44700.f, 0.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_hurry(true);
    ig_console("tgm");
    for (u32 f : {0x4B0BAu, 0x6BC02u, 0x77E1Cu, 0x34CDFu}) in_menu(f); // wheat, bear claws, blue mountain flower, salt pile
    all_of_them();
    const u32 knew = osk_ingr_known(0x4B0BA);
    const std::vector<u8> img = ig_save();
    const u32 done = ig_frame()->transitions_done;
    osk_made_reset();
    IG_CHECK(osk_app_load_state(img.data(), (u32)img.size()) == OSK_OK && ig_settle(done), "loaded again");
    IG_CHECK(knew && osk_ingr_known(0x4B0BA) == knew, "what is known of wheat came with the save (%x)", (unsigned)osk_ingr_known(0x4B0BA));
    { // what a quest needs cannot be eaten
        osk_inv_set_quest_item_fn([](u32 base) { return base == 0x4B0BAu ? 1 : 0; });
        osk_inv_add(osk_inv_player(), 0x4B0BA, 1, 0), ig_idle(5);
        ig_notices_clear();
        IG_CHECK(open_at("Wheat"), "wheat, needed by a quest, is in the menu");
        ig_press(OSK_BTN_CROSS, 40);
        IG_CHECK(have(0x4B0BA) == 1 && !ig_notices().empty(), "and it stays there (%d left, %s)", (int)have(0x4B0BA), ig_notices().c_str());
        ig_menus_close();
    }
    ig_shutdown();
}
