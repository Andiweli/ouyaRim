/* T-CORE3: the software occlusion test (world/occ_neon.h) on a thread of its own, meant for the Vita's 4th core when a
 * plugin opens it. One job at a time, game thread only:
 *   osk_occ_async_poll() -> reset() -> fill obj[] / terr[] -> submit();   later: poll() == 1 -> read obj[].hidden.
 * The job works on its own copy, so cells may come and go meanwhile. Nothing here ever waits except stop(). */
#ifndef OSK_WORLD_OCC_ASYNC_H
#define OSK_WORLD_OCC_ASYNC_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_OCC_ASYNC_MAX 1024u
#define OSK_OCC_ASYNC_TERR 9u

typedef struct OskOccAsyncObj {
    f32 world[12];        /* 3x4 row-major; not read when lod */
    f32 mn[3], mx[3];     /* object space (lod: world space) */
    const f32 *verts;     /* occluder triangles, read only when score > 0 */
    const u16 *tris;
    const void *tag;      /* caller's: which cell this was */
    u64 t_ready;
    u32 index;
    f32 score;            /* how good an occluder; 0 = not one */
    u16 slot;
    u16 vert_count, tri_count;
    u8 lod;
    u8 hidden;            /* result: 0 no, 1 yes, 2 yes as far as the screen shows */
} OskOccAsyncObj;

typedef struct OskOccAsyncTerr {
    f32 x0, y0;
    f32 h[25];            /* 5x5 heights (owned copy so terrain may be evicted while Core 3 runs) */
} OskOccAsyncTerr;

typedef struct OskOccAsync {
    f32 vp[16], cam[3], near_w, pad;
    u32 count, terr_count;
    OskOccAsyncObj obj[OSK_OCC_ASYNC_MAX];
    OskOccAsyncTerr terr[OSK_OCC_ASYNC_TERR];
    /* results */
    u32 us, hidden, meshes;
    u32 last_us, last_tested, last_meshes; /* of the last finished job; the game thread's copy */
} OskOccAsync;

/* Starts the thread (OSK_CORE_* mask). NULL = no thread or no memory. osk_occ_neon_init() first. */
OskOccAsync *osk_occ_async_start(u32 core_mask);
/* Ends it. 0 = the thread did not answer within half a second: it is left alone and must keep its data. */
int osk_occ_async_stop(void);
/* -1 = a job is running (hands off the buffer), 0 = idle, 1 = idle and a job has finished since the last call. */
int osk_occ_async_poll(void);
/* The thread does not answer: says in the log what it is doing; move: takes it off its core to the game's. */
void osk_occ_async_stalled(int move);
void osk_occ_async_reset(OskOccAsync *b, const f32 view_proj[16], const f32 cam[3], f32 near_w, f32 pad);
void osk_occ_async_submit(void);

#ifdef __cplusplus
}
#endif
#endif
