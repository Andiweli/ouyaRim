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

#define OSK_OCC_ASYNC_MAX 2048u
#define OSK_OCC_ASYNC_TERR 9u
#define OSK_OCC_ASYNC_PLANES 64u
#define OSK_OCC_ASYNC_DYN_VERTS 6144u
#define OSK_OCC_ASYNC_DYN_TRIS 9216u
#define OSK_OCC_ASYNC_DYN_CACHE 128u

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

typedef struct OskOccAsyncPlane {
    f32 world[12];        /* 3x4 row-major object->world */
    f32 ext[3];           /* shrunk half-extents (hx, hy, hz); is_box==0 -> quad in local XZ at y=0 */
    u8 is_box;            /* 1 = solid box (12 outward tris), 0 = double-sided occlusion plane (4 tris) */
} OskOccAsyncPlane;

/* How many triangles hide things: as many as let the answer come within the frame. One that comes a frame later is for a place he has
 * left (on horseback the half of them went unused). */
#define OSK_OCC_ASYNC_TRIS_LEAST 3072u
#define OSK_OCC_ASYNC_TRIS_MOST 7168u
static inline u32 osk_occ_async_fit(u32 tris, u32 us, u32 frame_us) {
    if (us > frame_us * 11u / 16u) tris -= tris / 8u;
    else if (us < frame_us * 9u / 16u) tris += 128u;
    return tris < OSK_OCC_ASYNC_TRIS_LEAST ? OSK_OCC_ASYNC_TRIS_LEAST : tris > OSK_OCC_ASYNC_TRIS_MOST ? OSK_OCC_ASYNC_TRIS_MOST : tris;
}

typedef struct OskOccAsync {
    f32 vp[16], cam[3], near_w, pad;
    u32 most_tris;        /* the caller's (osk_occ_async_fit); kept from job to job */
    u32 count, terr_count, plane_count;
    OskOccAsyncObj obj[OSK_OCC_ASYNC_MAX];
    OskOccAsyncTerr terr[OSK_OCC_ASYNC_TERR];
    OskOccAsyncPlane planes[OSK_OCC_ASYNC_PLANES];
    /* Owned copy of runtime-built mesh occluders for this job (deduped by mesh handle; safe across eviction). */
    f32 dyn_verts[OSK_OCC_ASYNC_DYN_VERTS * 3u];
    u16 dyn_tris[OSK_OCC_ASYNC_DYN_TRIS * 3u];
    u32 dyn_vc, dyn_tc, dyn_cn, dyn_full; /* dyn_full: one found no room */
    u32 dyn_h[OSK_OCC_ASYNC_DYN_CACHE];
    u32 dyn_voff[OSK_OCC_ASYNC_DYN_CACHE];
    u32 dyn_toff[OSK_OCC_ASYNC_DYN_CACHE];
    u16 dyn_nv[OSK_OCC_ASYNC_DYN_CACHE];
    u16 dyn_nt[OSK_OCC_ASYNC_DYN_CACHE];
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
