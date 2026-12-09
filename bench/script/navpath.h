/* Whole-data navmesh paths for the HOST quest replay (T-QUEST2). See navpath.c. */
#ifndef OSK_BENCH_NAVPATH_H
#define OSK_BENCH_NAVPATH_H

#include <osk/types.h>

typedef struct OskNavPathStats { u32 searches, failed, cache_hits; u64 expansions; } OskNavPathStats;

int osk_navpath_init(const char *data_root); /* loads <root>navmesh.osk; 0 ok */
void osk_navpath_shutdown(void);
/* Up to max points of the path from `from` to `to` in one space (world, or interior cell with world 0); the last point
 * of a complete path is `to`. 0 = no path (no navmesh at either end / not connected): walk straight. */
u32 osk_navpath_find(const f32 from[3], const f32 to[3], u32 world, u32 cell, f32 (*pts)[3], u32 max);
void osk_navpath_stats(OskNavPathStats *out);
/* T-QUEST5: navmesh path length from `from` to `to` (one space), -1 = no path. */
f32 osk_navpath_length(const f32 from[3], const f32 to[3], u32 world, u32 cell);

#endif
