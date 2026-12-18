#include "platform/input.h"

#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/touch.h>
#include <string.h>

/* Canonical extended bits matching OskGameSettings (OSK_BTN_EXT_* in game/settings.h):
 *   0x0002 = L3 (rear bottom-left / DS4 L3: Sneak)
 *   0x0004 = R3 (rear bottom-right / DS4 R3: View toggle)
 *   0x0400 = L2 (rear top-left / DS4 L2: Sprint)
 *   0x0800 = R2 (rear top-right / DS4 R2: Dedicated Shout / Power, no Square conflict) */
#define VITA_EXT_L3 0x0002u
#define VITA_EXT_R3 0x0004u
#define VITA_EXT_L2 0x0400u
#define VITA_EXT_R2 0x0800u

static u32 s_prev;
static f32 s_deadzone = 0.2f;
static int s_inited;
static int s_back_touch_ok;
static s32 s_bx0 = 0, s_bx1 = 1920, s_by0 = 108, s_by1 = 889;

static void vita_input_lazy_init(void)
{
    if (s_inited) return;
    s_inited = 1;
    (void)sceCtrlSetSamplingModeExt(SCE_CTRL_MODE_ANALOG_WIDE);
    /* Handheld Vita rear touchpad is opt-in only (ux0:data/opensk/rear_touch.txt): holding the Vita naturally rests
     * fingers on the back panel, causing unintended Sneak (L3), Shout (R2), and View Toggle (R3) triggers. Physical
     * PSTV/DS3/DS4 L2/R2/L3/R3 buttons remain active via sceCtrlPeekBufferPositiveExt2. */
    SceIoStat st;
    if (sceIoGetstat("ux0:data/opensk/rear_touch.txt", &st) >= 0 &&
        sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START) >= 0) {
        s_back_touch_ok = 1;
        SceTouchPanelInfo info;
        if (sceTouchGetPanelInfo(SCE_TOUCH_PORT_BACK, &info) >= 0 &&
            info.maxAaX > info.minAaX && info.maxAaY > info.minAaY) {
            s_bx0 = info.minAaX;
            s_bx1 = info.maxAaX;
            s_by0 = info.minAaY;
            s_by1 = info.maxAaY;
        }
    }
}

void osk_input_set_deadzone(f32 deadzone)
{
    s_deadzone = deadzone < 0 ? 0 : (deadzone > 0.9f ? 0.9f : deadzone);
}

static u32 poll_rear_touch_quadrants(void)
{
    if (!s_back_touch_ok) return 0u;
    SceTouchData td;
    if (sceTouchPeek(SCE_TOUCH_PORT_BACK, &td, 1) <= 0 || td.reportNum == 0) return 0u;
    const s32 mx = (s_bx0 + s_bx1) / 2;
    const s32 my = (s_by0 + s_by1) / 2;
    const s32 dx = (s_bx1 - s_bx0) / 16; /* center dead-strip avoids accidental edge triggers */
    const s32 dy = (s_by1 - s_by0) / 12;
    u32 n = td.reportNum > SCE_TOUCH_MAX_REPORT ? SCE_TOUCH_MAX_REPORT : td.reportNum;
    u32 ext = 0u;
    for (u32 i = 0; i < n; i++) {
        const s32 x = td.report[i].x;
        const s32 y = td.report[i].y;
        const int left = x < mx - dx;
        const int right = x > mx + dx;
        const int top = y < my - dy;
        const int bot = y > my + dy;
        if (top && left) ext |= VITA_EXT_L2;
        else if (top && right) ext |= VITA_EXT_R2;
        else if (bot && left) ext |= VITA_EXT_L3;
        else if (bot && right) ext |= VITA_EXT_R3;
    }
    return ext;
}

void osk_input_poll(OskInput *out)
{
    SceCtrlData pad;
    memset(out, 0, sizeof *out);
    vita_input_lazy_init();

    u32 btns = 0u;
    /* Try Ext2 first (supports PSTV + DS3/DS4 L1/R1/L2/R2/L3/R3; on handheld Vita L1/R1 are the physical L/R triggers). */
    int got_ext2 = sceCtrlPeekBufferPositiveExt2(0, &pad, 1) >= 0;
    if (!got_ext2) got_ext2 = sceCtrlPeekBufferPositiveExt2(1, &pad, 1) >= 0;
    if (got_ext2) {
        /* Keep Select, Start, D-Pad, and face buttons verbatim. */
        btns = pad.buttons & 0xF0F9u;
        if (pad.buttons & SCE_CTRL_L1) btns |= OSK_BTN_L;
        if (pad.buttons & SCE_CTRL_R1) btns |= OSK_BTN_R;
        if ((pad.buttons & SCE_CTRL_L2) || pad.lt > 64) btns |= VITA_EXT_L2;
        if ((pad.buttons & SCE_CTRL_R2) || pad.rt > 64) btns |= VITA_EXT_R2;
        if (pad.buttons & SCE_CTRL_L3) btns |= VITA_EXT_L3;
        if (pad.buttons & SCE_CTRL_R3) btns |= VITA_EXT_R3;
    } else {
        if (sceCtrlPeekBufferPositive(0, &pad, 1) < 0) {
            s_prev = 0;
            return;
        }
        btns = pad.buttons & 0xF3F9u;
    }

    btns |= poll_rear_touch_quadrants();

    out->buttons = btns;
    out->pressed = out->buttons & ~s_prev;
    s_prev = out->buttons;
    out->lx = osk_input_axis(pad.lx);
    out->ly = -osk_input_axis(pad.ly);
    out->rx = osk_input_axis(pad.rx);
    out->ry = -osk_input_axis(pad.ry);
    osk_input_apply_deadzone(&out->lx, &out->ly, s_deadzone);
    osk_input_apply_deadzone(&out->rx, &out->ry, s_deadzone);
}
