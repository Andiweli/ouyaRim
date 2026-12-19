/* AnimObjects: what an actor holds while it plays a clip (Hadvar's list and quill, a smith's hammer, a cook's spoon).
 * 'AOBJ' (osk/packages.h) names them per clip; engine/actor hangs them on the pose as it does with weapons. No state
 * and no allocations here. */
#ifndef OSK_ACTOR_ANIM_PROPS_H
#define OSK_ACTOR_ANIM_PROPS_H

#include <osk/packages.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_ANIM_PROPS_MAX 4 /* held at once */

/* The props of the clip with path key `clip`, into out[]; how many (0: none, or no table). */
u32 osk_anim_props_of(const void *aobj, u64 clip, OskClipProp out[OSK_ANIM_PROPS_MAX]);
/* Is it in hand `t` seconds into a clip of `duration` seconds? */
int osk_anim_prop_shown(const OskClipProp *p, f32 t, f32 duration);
static inline u64 osk_anim_prop_mesh(const OskClipProp *p) { return (u64)p->mesh_hi << 32 | p->mesh_lo; }

#ifdef __cplusplus
}
#endif
#endif
