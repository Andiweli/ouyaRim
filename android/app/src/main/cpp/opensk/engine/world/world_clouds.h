/* The weather's cloud banks (world_clouds.c) as world.c draws them. */
#ifndef OSK_WORLD_CLOUDS_H
#define OSK_WORLD_CLOUDS_H

#include "asset/resource.h"
#include "world/cull.h"

typedef struct WCloudDraw {
    OskResMesh mesh;
    const f32 *world; /* 3x4 */
    const u8 *tint;   /* the sky statics colour, [3] = how much of it is there */
    f32 dist, radius;
    f32 lo[3], hi[3]; /* the box round it, in the world */
} WCloudDraw;

/* Those of worldspace `world` in sight in this weather, up to `max`. */
u32 w_clouds_draws(u32 world, const f32 cam[3], f32 far_plane, const OskFrustum *fr, WCloudDraw *out, u32 max);
void w_clouds_close(void); /* lets go of the models */

#endif
