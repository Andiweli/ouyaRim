/* The title screen: Continue / New / Load / Quit over black, the logo behind (Skyrim's startmenu movie). */
#include <stdio.h>
#include <string.h>

#include "save/save.h"
#include "ui/ui_swf_int.h"

#define W ui_swf

static struct {
    int slot[OSK_SAVE_TOTAL_SLOTS];
    u32 nslot;
    int seen;    /* saves known when the list was made */
    int characters; /* the Special Edition's movie asked whose saves to list: it gets all of them, as in 2011 */
    int faded;   /* waiting for what the fade led to */
    f32 wait;
} T;

static void properties(void) { /* quit button, saves exist, version, press start, add-on content */
    T.seen = osk_save_io_latest() >= 0;
    SwfVal a[10] = {swf_bool(1), swf_bool(T.seen), W.ctx && W.ctx->version ? swfm_str(strncmp(W.ctx->version, "OpenSK-Vita ", 12) ? W.ctx->version : W.ctx->version + 12) : swf_undef(), swf_bool(0), swf_bool(0),
                    /* the Special Edition's: downloads, help, mods, creations; signed in, or it waits at a login screen */
                    swf_bool(0), swf_bool(0), swf_bool(0), swf_bool(0), swf_bool(1)};
    swf_delegate(W.p, "sendMenuProperties", 10, a);
}
static void title_open(void) {
    memset(&T, 0, sizeof T);
    swfm_call("InitExtensions", 0, NULL);
    SwfVal plat[2] = {swf_num(3), swf_bool(0)};
    swfm_call("SetPlatform", 2, plat);
    properties();
    swf_delegate(W.p, "FadeInMenu", 0, NULL);
}
static void act(OskUiAction a, int slot) {
    if (W.out) W.out->ev = (OskUiEvent){a, slot};
    T.faded = 1;
    T.wait = 0;
}
static int row_slot(const SwfVal *v) {
    const int r = (int)swf_tonum(W.p, *v);
    return r >= 0 && r < (int)T.nslot ? T.slot[r] : -1;
}
static void saves(SwfVal list) {
    swf_set(W.p, list, "length", swf_num(0));
    T.nslot = ui_swf_save_list(list, T.slot);
    SwfVal yes = swf_bool(1);
    swf_delegate(W.p, "onSaveLoadBatchComplete", 1, &yes);
}
static void title_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    (void)id;
    if (!strcmp(n, "CONTINUE")) {
        SwfVal t = swfm_str("Continue from your last saved game?");
        swf_delegate(W.p, "ConfirmContinue", 1, &t);
    } else if (!strcmp(n, "NEW")) {
        SwfVal t = swfm_str("Start a new game?");
        swf_delegate(W.p, "ConfirmNewGame", 1, &t);
    } else if (!strcmp(n, "LOAD") && argc) {
        saves(argv[0]);
    } else if (!strcmp(n, "PopulateCharacterList")) {
        T.characters = 1;
    } else if (!strcmp(n, "PrepSaveGameScreenshot") && argc > 1) {
        const int s = row_slot(argv);
        if (s >= 0) ui_swf_save_info(argv[1], s);
        ui_swf_save_picture(s);
        swf_delegate(W.p, "ScreenshotReady", 0, NULL);
    } else if (!strcmp(n, "IsOKtoLoad")) {
        swf_delegate(W.p, "ConfirmOKToLoad", 0, NULL);
    } else if (!strcmp(n, "LoadGame") && argc) {
        const int s = row_slot(argv);
        const OskSaveSlotInfo *si = s >= 0 ? osk_save_io_slot(s) : NULL;
        if (si && si->valid) act(OSK_UI_ACT_LOAD, s);
        else swf_delegate(W.p, "FadeInMenu", 0, NULL);
    } else if (!strcmp(n, "DeleteSave") && argc) {
        const int s = row_slot(argv);
        if (s >= 0 && osk_save_io_delete(s) == OSK_OK) {
            for (u32 i = (u32)swf_tonum(W.p, argv[0]); i + 1 < T.nslot; i++) T.slot[i] = T.slot[i + 1];
            T.nslot--;
        }
    } else if (!strcmp(n, "ContinueLastSavedGame")) {
        act(OSK_UI_ACT_CONTINUE, osk_save_io_latest());
    } else if (!strcmp(n, "StartNewGame")) {
        act(OSK_UI_ACT_NEW_GAME, 0);
    } else if (!strcmp(n, "OpenCreditsMenu")) {
        osk_ui_open_credits();
        swfm_go(OSK_UI_CREDITS);
    } else if (!strcmp(n, "QuitToDesktop")) {
        act(OSK_UI_ACT_EXIT, 0);
    }
}
static void title_tick(f32 dt) {
    if (T.characters) { /* through its step of choosing one, and on to the saves */
        const SwfVal at = swf_path(W.p, "MenuHolder.Menu_mc.strCurrentState");
        const char *s = at.t == SWF_STR ? swf_tostr(W.p, at) : "";
        SwfVal yes = swf_bool(1);
        if (T.characters == 1 && !strcmp(s, "CharacterLoad")) T.characters = 2, swf_delegate(W.p, "onFillCharacterListComplete", 1, &yes);
        else if (!strcmp(s, "CharacterSelection")) T.characters = 0, saves(swf_path(W.p, "MenuHolder.Menu_mc.SaveLoadListHolder.List_mc.entryList"));
    }
    if (!T.seen && osk_save_io_latest() >= 0) properties(); /* the card was still being read */
    if (T.faded && !W.ctx->io_busy && (T.wait += dt) > 2.f) { /* it did not work out */
        T.faded = 0;
        swf_delegate(W.p, "FadeInMenu", 0, NULL);
    }
}
const SwfMenu swf_menu_title = {title_open, title_request, NULL, title_tick, ui_swf_save_picture_away, NULL};
