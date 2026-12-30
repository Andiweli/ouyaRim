/* T-CORE3: see occ_async.h. */
#include "world/occ_async.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "asset/asset_shim.h"
#include "platform/thread.h"
#include "world/occ_neon.h"

#define MAX_PICKS 256u
#define MAX_OCCLUDERS 80u

enum { ST_IDLE = 0, ST_RUNNING, ST_DONE };

static struct {
    OskOccAsync *b;
    OskThread *thread;
    OskSemaphore wake;
    atomic_int state;
    atomic_int quit;
    u16 pick[MAX_PICKS];
    u8 occluder[OSK_OCC_ASYNC_MAX];
} S;

static const OskOccAsyncObj *s_sort_obj; /* by_score's objects (the worker thread only) */
static int by_score(const void *x, const void *y) {
    const u16 i = *(const u16 *)x, j = *(const u16 *)y;
    const f32 a = s_sort_obj[i].score, b = s_sort_obj[j].score;
    if (a != b) return (a < b) - (a > b);
    return (i > j) - (i < j); /* equal scores: submission order (deterministic) */
}

static int pick_less(const OskOccAsyncObj *obj, u16 i, u16 j) { /* heap order: lower score, later submission first */
    return obj[i].score < obj[j].score || (obj[i].score == obj[j].score && i > j);
}

/* The best MAX_PICKS occluder candidates (score >= 0.008) of ALL b->count objects, best first: a min-heap of the kept
 * ones, the weakest replaced by any better candidate (the first 256 qualifying objects in submission order used to be
 * kept, whatever came after them). */
static u32 pick_top(const OskOccAsync *b, u16 *pick) {
    const OskOccAsyncObj *obj = b->obj;
    u32 n = 0;
    for (u32 k = 0; k < b->count; k++) {
        if (!(obj[k].score >= 0.008f)) continue;
        u32 c;
        if (n < MAX_PICKS) { /* sift up */
            c = n++;
            while (c && pick_less(obj, (u16)k, pick[(c - 1u) / 2u])) {
                pick[c] = pick[(c - 1u) / 2u];
                c = (c - 1u) / 2u;
            }
            pick[c] = (u16)k;
            continue;
        }
        if (!pick_less(obj, pick[0], (u16)k)) continue; /* not better than the weakest kept */
        c = 0; /* replace the root, sift down */
        for (;;) {
            const u32 l = 2u * c + 1u, r = l + 1u;
            u32 m = c;
            u16 mv = (u16)k;
            if (l < n && pick_less(obj, pick[l], mv)) m = l, mv = pick[l];
            if (r < n && pick_less(obj, pick[r], mv)) m = r, mv = pick[r];
            if (m == c) break;
            pick[c] = pick[m];
            c = m;
        }
        pick[c] = (u16)k;
    }
    if (n > 1u) {
        s_sort_obj = obj;
        qsort(pick, n, sizeof pick[0], by_score);
    }
    return n;
}

static void run_job(void) {
    OskOccAsync *b = S.b;
    const u64 t0 = oskshim_time_us();
    u32 picks = 0, tris = 0;
    b->meshes = b->hidden = 0;
    if (b->count) memset(S.occluder, 0, b->count);
    osk_occ_neon_begin(b->vp, b->cam, b->near_w);
    picks = pick_top(b, S.pick);
    for (u32 p = 0; p < picks && b->meshes < MAX_OCCLUDERS && tris < b->most_tris; p++) {
        const OskOccAsyncObj *o = &b->obj[S.pick[p]];
        if (tris + o->tri_count > b->most_tris && b->meshes >= 8u) continue;
        if (!osk_occ_neon_add_mesh(o->world, o->verts, o->vert_count, o->tris, o->tri_count)) continue;
        S.occluder[S.pick[p]] = 1; /* it is the surface that hides things: never tested against itself */
        tris += o->tri_count;
        b->meshes++;
    }
    for (u32 t = 0; t < b->terr_count; t++)
        if (osk_occ_neon_add_terrain(b->terr[t].x0, b->terr[t].y0, b->terr[t].h)) b->meshes++;
    for (u32 k = 0; k < b->plane_count; k++) {
        const OskOccAsyncPlane *pl = &b->planes[k];
        if (pl->is_box) {
            const f32 hx = pl->ext[0], hy = pl->ext[1], hz = pl->ext[2];
            const f32 bv[24] = {
                -hx, -hy, -hz,  hx, -hy, -hz,  hx,  hy, -hz, -hx,  hy, -hz,
                -hx, -hy,  hz,  hx, -hy,  hz,  hx,  hy,  hz, -hx,  hy,  hz,
            };
            static const u16 bt[36] = {
                4, 5, 6, 4, 6, 7,  0, 3, 2, 0, 2, 1,  0, 1, 5, 0, 5, 4,
                2, 3, 7, 2, 7, 6,  1, 2, 6, 1, 6, 5,  3, 0, 4, 3, 4, 7,
            };
            if (osk_occ_neon_add_mesh(pl->world, bv, 8u, bt, 12u)) b->meshes++;
        } else {
            const f32 hx = pl->ext[0], hz = pl->ext[2];
            const f32 qv[12] = { -hx, 0.0f, -hz,  hx, 0.0f, -hz,  hx, 0.0f, hz, -hx, 0.0f, hz };
            static const u16 qt[12] = { 0, 1, 2, 0, 2, 3,  0, 2, 1, 0, 3, 2 };
            if (osk_occ_neon_add_mesh(pl->world, qv, 4u, qt, 4u)) b->meshes++;
        }
    }
    if (b->meshes) {
        osk_occ_neon_finish();
        for (u32 k = 0; k < b->count; k++) {
            OskOccAsyncObj *o = &b->obj[k];
            if (S.occluder[k]) continue;
            o->hidden = (u8)osk_occ_neon_test_obb_pad(o->lod ? NULL : o->world, o->mn, o->mx, b->pad);
            b->hidden += o->hidden != 0;
        }
    }
    b->us = (u32)(oskshim_time_us() - t0);
}

static int thread_main(void *arg) {
    (void)arg;
    for (;;) {
        osk_sem_wait(&S.wake);
        if (atomic_load(&S.quit)) return 0;
        run_job();
        atomic_store(&S.state, ST_DONE);
    }
}

OskOccAsync *osk_occ_async_start(u32 core_mask) {
    if (S.thread) return S.b;
    if (!S.b) S.b = (OskOccAsync *)oskshim_alloc(sizeof *S.b);
    if (!S.b) return NULL;
    memset(S.b, 0, sizeof *S.b);
    S.b->most_tris = OSK_OCC_ASYNC_TRIS_MOST;
    atomic_store(&S.state, ST_IDLE);
    atomic_store(&S.quit, 0);
    osk_sem_init(&S.wake, 0);
    /* below everything else of the game but the thread that makes the shapes (osk_res_set_occluders) */
    S.thread = osk_thread_create("osk_occ", thread_main, NULL, 30, core_mask, 32u * 1024u);
    if (!S.thread) {
        osk_sem_destroy(&S.wake);
        oskshim_free(S.b);
        S.b = NULL;
    }
    return S.b;
}

int osk_occ_async_stop(void) {
    if (!S.thread) return 1;
    for (int spin = 0; atomic_load(&S.state) == ST_RUNNING; spin++) {
        if (spin >= 500) return 0;
        oskshim_sleep_us(1000);
    }
    atomic_store(&S.quit, 1);
    osk_sem_signal(&S.wake, 1);
    osk_thread_join(S.thread);
    S.thread = NULL;
    osk_sem_destroy(&S.wake);
    oskshim_free(S.b);
    S.b = NULL;
    return 1;
}

int osk_occ_async_poll(void) {
    const int st = atomic_load(&S.state);
    if (!S.thread || st == ST_RUNNING) return -1;
    if (st == ST_IDLE) return 0;
    S.b->last_us = S.b->us;
    S.b->last_tested = S.b->count;
    S.b->last_meshes = S.b->meshes;
    atomic_store(&S.state, ST_IDLE);
    return 1;
}

void osk_occ_async_stalled(int move) {
    char s[128] = "";
    if (!S.thread) return;
    osk_thread_describe(S.thread, s, sizeof s);
    OSK_LOGI("T-CORE3: occlusion thread: %s", s);
    if (move) OSK_LOGI("T-CORE3: moved to the game's cores: %s", osk_thread_set_cores(S.thread, OSK_CORE_ALL) ? "refused" : "ok");
}

void osk_occ_async_reset(OskOccAsync *b, const f32 view_proj[16], const f32 cam[3], f32 near_w, f32 pad) {
    memcpy(b->vp, view_proj, sizeof b->vp);
    memcpy(b->cam, cam, sizeof b->cam);
    b->near_w = near_w;
    b->pad = pad;
    b->count = b->terr_count = b->plane_count = 0;
    /* The shapes stay from build to build (their handles are never given twice) until they take most of the room. */
    if (b->dyn_full || b->dyn_vc > OSK_OCC_ASYNC_DYN_VERTS / 2u || b->dyn_tc > OSK_OCC_ASYNC_DYN_TRIS / 2u || b->dyn_cn > OSK_OCC_ASYNC_DYN_CACHE / 2u)
        b->dyn_vc = b->dyn_tc = b->dyn_cn = b->dyn_full = 0;
}

void osk_occ_async_submit(void) {
    if (!S.thread) return;
    atomic_store(&S.state, ST_RUNNING);
    osk_sem_signal(&S.wake, 1);
}
