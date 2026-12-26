#include "platform/input.h"

#include <math.h>

void osk_input_apply_deadzone(f32 *x, f32 *y, f32 deadzone)
{
    f32 mag = sqrtf(*x * *x + *y * *y);
    if (mag <= deadzone || mag <= 0.0f) {
        *x = 0.0f;
        *y = 0.0f;
        return;
    }
    f32 scaled = (mag - deadzone) / (1.0f - deadzone);
    if (scaled > 1.0f)
        scaled = 1.0f;
    *x *= scaled / mag;
    *y *= scaled / mag;
}
