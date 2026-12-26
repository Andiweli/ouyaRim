/* Buttons and analog sticks. Sticks are -1..1 after a radial deadzone: +x = right, +y = UP
 * (stick pushed forward). `pressed` holds buttons that went down since the previous poll. */
#ifndef OSK_PLATFORM_INPUT_H
#define OSK_PLATFORM_INPUT_H

#include <osk/types.h>

/* Same bit values as SceCtrl. */
enum {
    OSK_BTN_SELECT = 0x0001,
    OSK_BTN_START = 0x0008,
    OSK_BTN_UP = 0x0010,
    OSK_BTN_RIGHT = 0x0020,
    OSK_BTN_DOWN = 0x0040,
    OSK_BTN_LEFT = 0x0080,
    OSK_BTN_L = 0x0100,
    OSK_BTN_R = 0x0200,
    OSK_BTN_TRIANGLE = 0x1000,
    OSK_BTN_CIRCLE = 0x2000,
    OSK_BTN_CROSS = 0x4000,
    OSK_BTN_SQUARE = 0x8000
};

typedef struct OskInput {
    u32 buttons, pressed;
    f32 lx, ly, rx, ry;
} OskInput;

/* Main thread only. */
void osk_input_poll(OskInput *out);
void osk_input_set_deadzone(f32 deadzone); /* 0..0.9, default 0.2 */
/* Radial deadzone with rescaling: magnitude `deadzone` maps to 0, 1 stays 1. */
void osk_input_apply_deadzone(f32 *x, f32 *y, f32 deadzone);
/* Raw 0..255 axis to -1..1. */
static inline f32 osk_input_axis(u8 raw) { return ((f32)raw - 127.5f) * (1.0f / 127.5f); }

#if defined(OSK_HOST)
/* Test scripting: each poll consumes one queued state (buttons/sticks as given; `pressed` is
 * computed). With an empty queue the poll returns neutral input. Holds up to 256 states. */
int osk_input_script_push(const OskInput *state);
void osk_input_script_clear(void);
#endif

#endif
