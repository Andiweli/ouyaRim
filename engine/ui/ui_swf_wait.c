/* The sleep / wait menu's movie. */
#include <string.h>

#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define HOUR_S 0.4f /* real seconds an hour takes */

static struct {
    int sleep, left; /* hours still to go */
    int first;
    f32 t;
} V;

static void time_text(void) {
    char b[96];
    swfm_date(b, sizeof b, W.ctx->hour, W.ctx->day);
    char *year = strstr(b, ", 4E");
    if (year) *year = 0;
    SwfVal v = swfm_str(b);
    swfm_call("SleepWaitMenu_mc.SetCurrentTime", 1, &v);
}
static void hours(int n) {
    swf_set(W.p, swf_path(W.p, "SleepWaitMenu_mc.HoursSlider"), "value", swf_num(n));
    swfm_call("SleepWaitMenu_mc.sliderChange", 0, NULL);
}

static void wait_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)}, sl = swf_bool(V.sleep);
    V.left = 0;
    V.t = 0;
    swfm_call("SleepWaitMenu_mc.InitExtensions", 0, NULL);
    swfm_call("SleepWaitMenu_mc.SetPlatform", 2, plat);
    swfm_call("SleepWaitMenu_mc.SetSleeping", 1, &sl);
    hours(1);
    time_text();
}
static void wait_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    int h = argc > 0 ? (int)swf_tonum(W.p, argv[0]) : 1;
    (void)id;
    if (!strcmp(n, "OK")) V.left = h > 0 ? h : 1, V.first = 1;
    else if (!strcmp(n, "Cancel")) swfm_go(OSK_UI_NONE);
}
static int wait_buttons(u32 pressed) {
    int d = 0;
    if (V.left) {
        if (pressed & OSK_BTN_CIRCLE) V.left = 0, swfm_go(OSK_UI_NONE);
        return 1;
    }
    if (pressed & OSK_BTN_LEFT) d = -1;
    if (pressed & OSK_BTN_RIGHT) d = 1;
    if (pressed & OSK_BTN_L) d = -4;
    if (pressed & OSK_BTN_R) d = 4;
    if (d) {
        SwfVal v = swf_num(d);
        swfm_call("SleepWaitMenu_mc.modifySliderValue", 1, &v);
    }
    return d != 0;
}
static void wait_tick(f32 dt) {
    if (!V.left || (V.t += dt) < HOUR_S) {
        time_text();
        return;
    }
    V.t -= HOUR_S;
    W.out->ev.action = OSK_UI_ACT_WAIT_HOUR;
    W.out->ev.slot = V.sleep | (V.first ? OSK_UI_HOUR_FIRST : 0) | (V.left == 1 ? OSK_UI_HOUR_LAST : 0);
    V.first = 0;
    if (--V.left == 0) swfm_go(OSK_UI_NONE);
    else hours(V.left);
}
const SwfMenu swf_menu_wait = {wait_open, wait_request, wait_buttons, wait_tick, NULL, NULL};

void osk_ui_open_wait(int sleep) {
    V.sleep = sleep;
    osk_ui_open(OSK_UI_WAIT);
}
