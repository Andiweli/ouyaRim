/* Lightning as the game draws it: a bolt's model (meshes/magic/lightningbolt*.nif and the shock explosions, impacts and
 * runes) holds no shape of its own, but a BSProceduralLightningController that makes one: a strip bent by halves, with
 * branches, made anew several times a second (magic_bolt.c). */
#ifndef OSK_MAGIC_BOLT_H
#define OSK_MAGIC_BOLT_H

#include "common/draw.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Once, on the main thread, with the paks mounted. without gpu: nothing is drawn (tests). */
void osk_bolt_init(const OskGpuApi *gpu);
void osk_bolt_shutdown(void);
void osk_bolt_frame(void); /* once a frame: keeps the few looks in memory */
/* The model has lightning of its own. */
int osk_bolt_has(u64 model);
/* Draws the model's: `world` its 3x4 frame (a projectile's goes along +Y), len the way to where it ends (0 = the length it
 * has by itself: an explosion's arcs; a projectile's bolt is not drawn then), age in seconds since it came, fade 1 .. 0, seed: another number, another shape. Returns the items added. */
u32 osk_bolt_draw(u64 model, const f32 world[12], f32 len, f32 age, f32 fade, u32 seed, const OskFrameView *view, OskDrawList *out);
/* The points of one strip, for tests: 1 << sub of them, x and z of each in units of the arc. */
void osk_bolt_shape(u32 seed, u32 sub, f32 (*xz)[2]);

#ifdef __cplusplus
}
#endif
#endif
