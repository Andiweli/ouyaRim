/* Shim: the OSKS/OSKA format lives in docs/anim/anim_format.h until the lead moves it to
 * shared/include/osk/anim.h; this picks up whichever exists (both use the same include guard). */
#ifndef OSK_ANIM_FORMAT_INC_H
#define OSK_ANIM_FORMAT_INC_H
#if defined(__has_include)
#if __has_include(<osk/anim.h>)
#include <osk/anim.h>
#endif
#endif
#ifndef OSK_ANIM_FORMAT_H
#include "../../docs/anim/anim_format.h"
#endif
#endif
