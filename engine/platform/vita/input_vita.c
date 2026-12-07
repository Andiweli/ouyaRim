#include "platform/input.h"

#include <psp2/ctrl.h>
#include <string.h>

static u32 s_prev;
static f32 s_deadzone = 0.2f;

void osk_input_set_deadzone(f32 deadzone)
{
    s_deadzone = deadzone < 0 ? 0 : (deadzone > 0.9f ? 0.9f : deadzone);
}

void osk_input_poll(OskInput *out)
{
    SceCtrlData pad;
    memset(out, 0, sizeof *out);
    if (sceCtrlPeekBufferPositive(0, &pad, 1) < 0) {
        s_prev = 0;
        return;
    }
    out->buttons = pad.buttons & 0xffffu;
    out->pressed = out->buttons & ~s_prev;
    s_prev = out->buttons;
    out->lx = osk_input_axis(pad.lx);
    out->ly = -osk_input_axis(pad.ly);
    out->rx = osk_input_axis(pad.rx);
    out->ry = -osk_input_axis(pad.ry);
    osk_input_apply_deadzone(&out->lx, &out->ly, s_deadzone);
    osk_input_apply_deadzone(&out->rx, &out->ry, s_deadzone);
}
