/* Real converted-content scene for the GXM bench (see real.c). */
#ifndef OSK_BENCH_REAL_H
#define OSK_BENCH_REAL_H

#include <stdio.h>

#include "common/gpu_api.h"

typedef void (*BenchLog)(const char *fmt, ...);

typedef struct RealMesh {
    OskGpuMesh mesh;
    u32 submeshes;
    float bmin[3], bmax[3];
} RealMesh;

/* Loads up to `count` meshes (+ their diffuse textures) from <dir>/meshes.osk and <dir>/textures.osk.
 * Returns the number of meshes loaded (0 when the paks are absent). */
int bench_real_load(const OskGpuApi *api, const char *dir, const char *const *mesh_paths, u32 count, RealMesh *out,
                    BenchLog log);

#endif
