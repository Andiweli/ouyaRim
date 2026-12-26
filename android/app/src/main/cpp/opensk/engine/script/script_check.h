/* Checks of the payloads of scripts.osk before the VM uses them in place: every offset, count and instruction it follows
 * without looking. A damaged file is refused (the class is then missing), never run. Cost: one pass over the payload. */
#ifndef OSK_SCRIPT_CHECK_H
#define OSK_SCRIPT_CHECK_H

#include <osk/script.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Each returns NULL when the payload is sound, else what is wrong with it. */
const char *osk_scr_check_index(const void *payload, u32 size);
const char *osk_scr_check_class(const void *payload, u32 size);
const char *osk_scr_check_bindings(const void *payload, u32 size);

#ifdef __cplusplus
}
#endif
#endif
