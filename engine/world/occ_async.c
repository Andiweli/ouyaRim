/* T-CORE3: see occ_async.h. */
#include "world/occ_async.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "asset/asset_shim.h"
#include "platform/thread.h"
#include "world/occ_neon.h"

#define MAX_PICKS 256u
#define MAX_OCCLUDERS 64u
#define MAX_TRIS 3072u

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

static int by_score(const void *x, const void *y) {
    const f32 a = S.b->obj[*(const u16 *)x].score, b = S.b->obj[*(const u16 *)y].score;
    return (a < b) - (a > b);
}

static void run_job(void) {
    OskOccAsync *b = S.b;
    const u64 t0 = oskshim_time_us();
    u32 picks = 0, tris = 0;
    b->meshes = b->hidden = 0;
    memset(S.occluder, 0, sizeof S.occluder);
    osk_occ_neon_begin(b->vp, b->cam, b->near_w);
    for (u32 k = 0; k < b->count && picks < MAX_PICKS; k++)
        if (b->obj[k].score >= 0.008f) S.pick[picks++] = (u16)k;
    if (picks > 1u) qsort(S.pick, picks, sizeof S.pick[0], by_score);
    for (u32 p = 0; p < picks && b->meshes < MAX_OCCLUDERS && tris < MAX_TRIS; p++) {
        const OskOccAsyncObj *o = &b->obj[S.pick[p]];
        if (tris + o->tri_count > MAX_TRIS && b->meshes >= 8u) continue;
        if (!osk_occ_neon_add_mesh(o->world, o->verts, o->vert_count, o->tris, o->tri_count)) continue;
        S.occluder[S.pick[p]] = 1; /* it is the surface that hides things: never tested against itself */
        tris += o->tri_count;
        b->meshes++;
    }
    for (u32 t = 0; t < b->terr_count; t++)
        if (osk_occ_neon_add_terrain(b->terr[t].x0, b->terr[t].y0, b->terr[t].h)) b->meshes++;
    osk_occ_neon_finish();
    for (u32 k = 0; k < b->count && b->meshes; k++) {
        OskOccAsyncObj *o = &b->obj[k];
        if (S.occluder[k]) continue;
        o->hidden = (u8)osk_occ_neon_test_obb_pad(o->lod ? NULL : o->world, o->mn, o->mx, b->pad);
        b->hidden += o->hidden != 0;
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
    atomic_store(&S.state, ST_IDLE);
    atomic_store(&S.quit, 0);
    osk_sem_init(&S.wake, 0);
    /* the lowest user priority: whatever the system runs on that core comes first */
    S.thread = osk_thread_create("osk_occ", thread_main, NULL, 31, core_mask, 32u * 1024u);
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
    b->count = b->terr_count = 0;
}

void osk_occ_async_submit(void) {
    if (!S.thread) return;
    atomic_store(&S.state, ST_RUNNING);
    osk_sem_signal(&S.wake, 1);
}
