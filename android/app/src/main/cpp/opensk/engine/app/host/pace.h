/* Who walks where and why, a line a person ten times a second (host/pace.c, read by scripts/pace_report.py). */
#ifndef OSK_APP_HOST_PACE_H
#define OSK_APP_HOST_PACE_H
#include "osk/types.h"

/* OSK_PACE=FILE: tab-separated, a header line first. OSK_PACE_STEP=S: every S seconds (0.1), 0 = every step. After each
 * osk_app_frame. */
void pace_frame(u32 frame, f32 dt);
#endif
