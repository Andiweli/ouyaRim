#include "app/app.h"
#include "osk_build_id.h" /* generated per build: OSK_VERSION, OSK_BUILD_ID */

#if defined(OSK_ANDROID) && !defined(OSK_AMIGA)
const char *osk_app_version(void) { return "ouyaRim " OSK_VERSION; }
#else
const char *osk_app_version(void) { return "OpenSK-Vita " OSK_VERSION; }
#endif
