/* The beast races' tails (osk/tails.h, tails.osk): the tail's own clip next to the body's, sampled into the same pose, so
 * every blend, fade and ragdoll of the body has it. The table is read when a beast first turns up, a clip when it is first
 * played (4 KB on average); until then the idle one plays. */
#ifndef OSK_GAME_TAILS_H
#define OSK_GAME_TAILS_H

#include "anim/anim.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Main thread, every frame somebody with a tail is there: reads what is wanted (asynchronously, a few at a time). */
void osk_tails_update(void);
void osk_tails_shutdown(void);
/* Any thread. TailBone01's number in a skeleton, -1: it has no tail. */
int osk_tail_first(const OskAnimSkeleton *s);
/* Any thread. 1: osk_tails_sample does something. */
int osk_tails_ready(void);
/* Any thread: the five bones for the body's clip (its .key) at time t of it. clock: seconds that go on whatever plays, for the
 * idle tail. The pose is one of a skeleton osk_tail_first found a tail in. */
void osk_tails_sample(const OskAnimClip *body, f32 t, f32 clock, OskAnimPose *pose);
/* Without the file: a tail that hangs and sways over the bind pose, which holds it straight out behind. phase: 0..2 pi;
 * move, air: 0..1. */
void osk_tail_hang(OskAnimPose *pose, int first, f32 phase, f32 move, f32 air);

/* Tests: the payload itself (stays the caller's); every clip is there at once. NULL: none. */
OskResult osk_tails_load_memory(const void *payload, u32 size);

#ifdef __cplusplus
}
#endif
#endif
