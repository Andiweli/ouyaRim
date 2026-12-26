/* OskInput comes from platform/input.h (INTERFACES.md). Until that header is merged, declare the
 * same layout here so game code and its tests build standalone. */
#ifndef OSK_GAME_INPUT_H
#define OSK_GAME_INPUT_H

#include <osk/types.h>

#if defined(__has_include)
#if __has_include("platform/input.h")
#include "platform/input.h"
#define OSK_GAME_HAS_PLATFORM_INPUT 1
#endif
#endif

#ifndef OSK_GAME_HAS_PLATFORM_INPUT
typedef struct OskInput {
    u32 buttons;  /* held */
    u32 pressed;  /* went down since the previous poll */
    f32 lx, ly;   /* left stick, -1..1 */
    f32 rx, ry;   /* right stick, -1..1 */
} OskInput;
#endif

#endif
