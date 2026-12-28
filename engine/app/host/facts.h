/* What the side-by-side check (scripts/side_by_side.py) cannot ask a script: is somebody alive drawn in the pose its skeleton was
 * built in (a T-pose), does nobody move it any more, is a mesh of its missing. With OSK_FACTS set, one line each time it begins:
 *   OSK P <seconds> <ref> <what>
 * OSK_FACTS=2 also writes everybody's distance from that pose, twice a second (OSK Q). */
#ifndef OSK_APP_FACTS_H
#define OSK_APP_FACTS_H

#include <osk/types.h>

void facts_frame(f32 dt);

#endif
