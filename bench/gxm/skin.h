/* Synthetic skinned mesh for the GXM bench (see skin.c). */
#ifndef OSK_BENCH_SKIN_H
#define OSK_BENCH_SKIN_H

#include "common/gpu_api.h"

#define BENCH_SKIN_BONES 3

/* Builds a 3-bone tube (OSK_VF_SKINNED OSKM + OskSkinHeader) through the zero-copy OskGpuApi path. */
OskGpuMesh bench_skin_mesh(const OskGpuApi *api, OskGpuTexture diffuse, int normal_mapped);
/* Writes BENCH_SKIN_BONES 3x4 skin matrices (bending tube) for animation phase `phase` (radians). */
void bench_skin_pose(float *palette, float phase);

#endif
