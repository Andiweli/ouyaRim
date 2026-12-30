/* The weather's cloud banks (world_clouds.c) as world.c draws them. */
#ifndef OSK_WORLD_CLOUDS_H
#define OSK_WORLD_CLOUDS_H

#include "asset/resource.h"
#include "world/cull.h"

typedef struct WCloudDraw {
    OskResMesh mesh;
    const f32 *world; /* 3x4 */
    const f32 *ball;  /* its sphere in the world */
    const u8 *tint;   /* the sky statics colour, [3] = how much of it is there */
    f32 dist, radius;
    u32 model;        /* < W_CLOUD_MODELS: the same for the same mesh */
    u32 id;           /* its place among those of the world */
} WCloudDraw;
#define W_CLOUD_MODELS 256u

/* Those of worldspace `world` in sight in this weather, up to `max`, the farthest first. */
u32 w_clouds_draws(u32 world, const f32 cam[3], f32 far_plane, const OskFrustum *fr, WCloudDraw *out, u32 max);
void w_clouds_close(void); /* lets go of the models */
u32 w_clouds_dropped(void); /* goes up whenever it did: what w_clouds_draws said before is void */

#endif
