/* What scripts make a body's own model do (osk/bodyfx.h): which sequence each of its meshes is in, and what that makes of its
 * material now. No bodies in here: engine/actor keeps one OskBodyClip for each mesh it draws. */
#ifndef OSK_ACTOR_BODY_CLIPS_H
#define OSK_ACTOR_BODY_CLIPS_H

#include <osk/bodyfx.h>

#include "common/draw.h"

typedef struct OskBodyClip {
    const OskBodyFxModel *model; /* NULL = a mesh nothing happens to */
    const OskBodyFxClip *clip;   /* NULL = as its material says */
    f32 age;                     /* seconds since it began */
} OskBodyClip;

/* The table of the mounted paks (magicfx.osk; without one nothing happens), or a test's own. */
void osk_body_clips_init(void);
const char *osk_body_clips_use(const void *table, u32 size); /* NULL = taken, else what is wrong with it */
void osk_body_clips_shutdown(void);
/* Does any model do something when this event comes (osk_bodyfx_name)? */
int osk_body_clips_known(u32 name);
/* The bone the art of a visual effect hangs on (osk_anim_name_hash), 0 = the body's root. */
u32 osk_body_clips_node(u64 model);

void osk_body_clip_begin(OskBodyClip *c, u64 mesh_key);
void osk_body_clip_reset(OskBodyClip *c); /* as when it began: before the events are told again */
/* The event came `age` seconds ago (events in the order they came). */
void osk_body_clip_event(OskBodyClip *c, u32 name, f32 age);
/* What the pieces of one kind (OSK_BODYFX_SOLID ..) look like now: 0 as their material says, 1 as *out, -1 there is nothing left of them. */
int osk_body_clip_look(const OskBodyClip *c, u32 part, OskBodyLook *out);
/* Was there something of them when what they do now began (blood that nobody has drawn yet is hidden from the start)? */
int osk_body_clip_began(const OskBodyClip *c, u32 part);

#endif
