/* The particles of effect shaders (EFSH): what flies off a body that wears one, scales, embers, smoke. By Skyrim's own rules
 * (TESV.exe 0x499220 and what it calls); the look of a particle follows from its age alone,
 * nothing is integrated. Who wears which shader is the app's (app/app_worn.inc.h); where a body's bones are, the asker's.
 * No memory and no work until the first one starts. Game thread. */
#ifndef OSK_FX_BODY_EMIT_H
#define OSK_FX_BODY_EMIT_H

#include <osk/records_parity.h>

#include "common/draw.h"

#define OSK_EMIT_MAX 12u        /* shaders with particles at once */
#define OSK_EMIT_PARTICLES 512u /* of all of them together */
#define OSK_EMIT_FILL 300000.f  /* estimated pixels a frame; over it the biggest are drawn fewer and denser */
#define OSK_EMIT_FILL_LEAST 0.25f /* ... and so much of that is left when the frames come late */

/* A point on the body and which way is out of it (unit length), at random. 0 = it is not there: nothing is born. */
typedef int (*OskEmitPointFn)(u32 ref, u32 on, u32 *rng, f32 pos[3], f32 out[3]);
void osk_body_emit_set_point_fn(OskEmitPointFn fn);

int osk_body_emit_has(const OskRecEfsh *e);
/* `ago`: how long it has been going on. 0 = it has no particles, or there is no room. */
u32 osk_body_emit_start(u32 ref, u32 on, const OskRecEfsh *e, f32 ago);
void osk_body_emit_stop(u32 id); /* no more by the shader's own way out; those that fly go on */
void osk_body_emit_reset(void);  /* all gone at once (another game) */
void osk_body_emit_shutdown(void);
u32 osk_body_emit_live(void);

u32 osk_body_emit_frame(f32 dt, const OskFrameView *v, OskDrawList *out); /* returns the draws added */
void osk_body_emit_idle(void); /* with osk_particles_idle */

/* ---- the rules by themselves ---- */
f32 osk_emit_share(const f32 *want, u32 n, f32 all); /* the most any of them may have so that all together have no more than `all` */
f32 osk_emit_ease(f32 k, f32 ms); /* the share of OSK_EMIT_FILL there is after a frame of ms: less at once when it was late, more again slowly */
typedef struct OskEmitPart {
    f32 from[3], out[3];
    f32 age, pace;        /* seconds; how much faster than the shader says it lives */
    f32 speed;            /* outwards, units/s */
    f32 turn, spin;       /* radians, and a second */
    u16 frame0, frames;   /* of the texture's grid: the first, and how many more in its life */
    u8 loop;              /* where it goes on after the last */
    u8 owner;             /* 1 + the emitter, 0 = free */
} OskEmitPart;
typedef struct OskEmitLook { f32 pos[3], half, turn, rgba[4]; u32 frame; } OskEmitLook;
/* What is born in a step: `n` wanted alive now, `rest` carried over. */
u32 osk_emit_births(const OskRecEfshData *d, f32 n, f32 dt, f32 *rest);
void osk_emit_born(const OskRecEfshData *d, const f32 at[3], const f32 out[3], u32 *rng, OskEmitPart *p);
int osk_emit_look(const OskRecEfshData *d, const OskEmitPart *p, OskEmitLook *l); /* 0 = its life is over */

#endif
