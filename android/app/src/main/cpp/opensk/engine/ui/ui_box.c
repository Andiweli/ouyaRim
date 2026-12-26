/* Message boxes: a queue of questions over the game or over a menu, shown by Skyrim's messagebox movie. */
#include <stdio.h>
#include <string.h>

#include "core/log.h"
#include "ui/ui_data.h"
#include "ui/ui_help.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define MAX_BOXES 8
#define MAX_BUTTONS 10

typedef struct Box {
    char text[2048], title[96]; /* a title: one of the game's help boxes, which has a movie of its own and only an exit */
    char label[MAX_BUTTONS][64];
    u32 n;
    OskUiBoxFn fn;
    void *user;
} Box;
static struct {
    int sel; /* the button the keys are on */
    Box q[MAX_BOXES];
    u32 n;
    int on, press; /* press: the button the movie reported, -1 */
} B = {.press = -1};

void osk_ui_box_enable(int on) { B.on = on; }
int osk_ui_box_active(void) { return B.n > 0; }
OskUiScreen ui_box_wanted(const OskUiContext *c) { return B.n ? (B.q[0].title[0] ? OSK_UI_TUTORIAL : OSK_UI_BOX) : ui_levelup_wanted(c) ? OSK_UI_LEVELUP : OSK_UI_NONE; }

int osk_ui_box(const char *text, const char *const *buttons, u32 n, OskUiBoxFn fn, void *user) {
    if (!B.on || B.n >= MAX_BOXES) return 0;
    Box *b = &B.q[B.n++];
    memset(b, 0, sizeof *b);
    snprintf(b->text, sizeof b->text, "%s", ui_say(text));
    for (u32 i = 0; i < n && i < MAX_BUTTONS; i++) snprintf(b->label[b->n++], sizeof b->label[0], "%s", ui_say(buttons[i]));
    if (!b->n) snprintf(b->label[b->n++], sizeof b->label[0], "%s", ui_say("Ok"));
    b->fn = fn;
    b->user = user;
    return 1;
}
int ui_help_box(const char *title, const char *text) {
    if (!title[0] || !osk_ui_box(text, NULL, 0, NULL, NULL)) return 0;
    snprintf(B.q[B.n - 1].title, sizeof B.q[0].title, "%s", title);
    return 1;
}
static void answer(int button) {
    const Box *b = &B.q[0];
    OskUiBoxFn fn = b->fn;
    void *user = b->user;
    B.n--;
    B.press = -1;
    memmove(&B.q[0], &B.q[1], B.n * sizeof *b);
    if (fn) fn(user, button);
}

static void show(void) {
    const Box *b = &B.q[0];
    SwfVal a[1 + MAX_BUTTONS] = {swfm_str(b->text), swf_bool(1)};
    B.press = -1;
    swf_delegate(W.p, "setMessageText", 2, a);
    a[0] = swf_bool(1);
    for (u32 i = 0; i < b->n; i++) a[1 + i] = swfm_str(b->label[i]);
    swf_delegate(W.p, "setButtons", 1 + (int)b->n, a);
    /* the original player's way with auto-sized text (verticalAutoSize "center") puts the labels lower */
    for (u32 i = 0; i < b->n; i++) {
        char path[96];
        snprintf(path, sizeof path, "MessageMenu.Buttons.Button%u.ButtonText", (unsigned)i);
        const SwfVal t = swf_path(W.p, path);
        swf_set(W.p, t, "_y", swf_num(0));
        const double mid = swf_tonum(W.p, swf_get(W.p, t, "_height")) / 2;
        snprintf(path, sizeof path, "MessageMenu.Buttons.Button%u.SelectionIndicatorHolder.SelectionIndicator", (unsigned)i);
        swf_set(W.p, swf_path(W.p, path), "_y", swf_num(mid));
    }
    swfm_call("MessageMenu.ResetDimensions", 0, NULL);
    B.sel = 0;
}
static void box_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    (void)id;
    if (!strcmp(n, "buttonPress") && argc > 0) B.press = (int)swf_tonum(W.p, argv[0]);
}
static int box_buttons(u32 pressed) {
    const int n = (int)B.q[0].n, at = B.sel;
    if (pressed & OSK_BTN_LEFT && B.sel > 0) B.sel--;
    if (pressed & OSK_BTN_RIGHT && B.sel < n - 1) B.sel++;
    if (B.sel != at) {
        char path[64];
        snprintf(path, sizeof path, "MessageMenu.Buttons.Button%d", B.sel);
        const SwfVal v = swf_path(W.p, path);
        swf_call(W.p, "Selection.setFocus", 1, &v);
    }
    if (pressed & OSK_BTN_CROSS) B.press = B.sel;
    return 1;
}
const SwfMenu swf_menu_box = {show, box_request, box_buttons, NULL, NULL, NULL};

/* The help box: the game's tutorial movie. A long text scrolls with the arrows, which the movie does itself. */
static void help_show(void) {
    const SwfVal plat[2] = {swf_num(3), swf_bool(0)};
    swfm_call("Menu_mc.InitExtensions", 0, NULL);
    swfm_call("Menu_mc.SetPlatform", 2, plat);
    swf_set(W.p, swf_path(W.p, "Menu_mc.HelpTitle"), "text", swfm_str(B.q[0].title));
    swf_set(W.p, swf_path(W.p, "Menu_mc.HelpText"), "text", swfm_str(B.q[0].text));
    B.press = -1;
}
static int help_buttons(u32 pressed) {
    if (pressed & (OSK_BTN_CROSS | OSK_BTN_CIRCLE)) B.press = 0;
    return (pressed & (OSK_BTN_CROSS | OSK_BTN_CIRCLE)) != 0;
}
const SwfMenu swf_menu_help = {help_show, NULL, help_buttons, NULL, NULL, NULL};

/* 1 = a box has the pad this frame */
int ui_box_update(const OskInput *in, u32 pressed, const OskUiContext *c, f32 dt) {
    OskUiScreen s = ui_box_wanted(c);
    if (s == OSK_UI_TUTORIAL && !osk_ui_swf_has(s)) B.q[0].title[0] = 0, s = OSK_UI_BOX; /* no such movie: an ordinary box */
    if (s != OSK_UI_BOX && s != OSK_UI_TUTORIAL) {
        if (!ui_swf_box(s, in, pressed, c, dt)) return 0; /* missing movie (e.g. levelupmenu.oswf): never softlock */
        return s != OSK_UI_NONE;
    }
    if (!ui_swf_box(s, in, pressed, c, dt)) { /* no movie: nothing to ask with */
        OSK_LOGW("menu: message box without its movie: %s", B.q[0].text);
        answer(0);
        return 1;
    }
    if (B.press >= 0) {
        answer(B.press);
        ui_swf_box(ui_box_wanted(c), in, 0, c, dt);
    }
    return 1;
}
