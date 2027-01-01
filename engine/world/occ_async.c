/* T-CORE3: see occ_async.h. */
#include "world/occ_async.h"

#include <stdatomic.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "asset/asset_shim.h"
#include "platform/thread.h"
#include "world/occ_neon.h"

#define MAX_PICKS 256u
#define MAX_PARTS 1024u

enum { ST_IDLE = 0, ST_RUNNING, ST_DONE };

static struct {
    OskOccAsync *b;
    OskThread *thread;
    OskSemaphore wake;
    atomic_int state;
    atomic_int quit;
} S;

typedef struct Pick {
    f32 score;
    u16 obj, part; /* part: 0xFFFF = all of it */
} Pick;
static struct { /* osk_occ_draw_best's */
    Pick obj[MAX_PICKS], part[MAX_PARTS];
} P;

static int less(const Pick *a, const Pick *b) { /* lower score, later submission first */
    if (a->score != b->score) return a->score < b->score;
    return a->obj != b->obj ? a->obj > b->obj : a->part > b->part;
}
static int best_first(const void *x, const void *y) { return less((const Pick *)x, (const Pick *)y) ? 1 : -1; }

/* A heap of the best `most`, the weakest at the top. */
static u32 keep(Pick *h, u32 n, u32 most, Pick p) {
    u32 c = 0;
    if (n < most) { /* sift up */
        c = n++;
        while (c && less(&p, &h[(c - 1u) / 2u])) h[c] = h[(c - 1u) / 2u], c = (c - 1u) / 2u;
        h[c] = p;
        return n;
    }
    if (!less(&h[0], &p)) return n;
    for (;;) { /* in place of the weakest, sift down */
        const u32 l = 2u * c + 1u, r = l + 1u;
        u32 m = c;
        const Pick *mv = &p;
        if (l < n && less(&h[l], mv)) m = l, mv = &h[l];
        if (r < n && less(&h[r], mv)) m = r;
        if (m == c) break;
        h[c] = h[m];
        c = m;
    }
    h[c] = p;
    return n;
}

/* The best MAX_PICKS occluder candidates (score >= 0.008) of ALL objects, best first (the first 256 qualifying objects in
 * submission order used to be kept, whatever came after them). */
static u32 pick_top(const OskOccAsyncObj *obj, u32 count, Pick *pick) {
    u32 n = 0;
    for (u32 k = 0; k < count; k++)
        if (obj[k].score >= 0.008f) n = keep(pick, n, MAX_PICKS, (Pick){obj[k].score, (u16)k, 0xFFFFu});
    if (n > 1u) qsort(pick, n, sizeof pick[0], best_first);
    return n;
}

/* The parts of one shape that are in the picture and look this way, each by how much of the picture it takes for its triangles. */
static u32 pick_parts(const OskOccAsyncObj *o, u16 k, const f32 cam[3], f32 near_w, Pick *pick, u32 n) {
    f32 m[16], pl[5][4], len[5], c[3];
    const f32 *w = o->world;
    const f32 s2 = w[0] * w[0] + w[4] * w[4] + w[8] * w[8]; /* the scale is one for all sides */
    if (!(s2 > 1e-8f)) return n;
    osk_occ_neon_compose(m, w);
    for (u32 a = 0; a < 4u; a++) {
        pl[0][a] = m[12u + a] + m[a], pl[1][a] = m[12u + a] - m[a];
        pl[2][a] = m[12u + a] + m[4u + a], pl[3][a] = m[12u + a] - m[4u + a];
        pl[4][a] = m[12u + a];
    }
    pl[4][3] -= near_w;
    for (u32 i = 0; i < 5u; i++) len[i] = sqrtf(pl[i][0] * pl[i][0] + pl[i][1] * pl[i][1] + pl[i][2] * pl[i][2]);
    for (u32 a = 0; a < 3u; a++) /* where the eye is, as the shape has it */
        c[a] = (w[a] * (cam[0] - w[3]) + w[4u + a] * (cam[1] - w[7]) + w[8u + a] * (cam[2] - w[11])) / s2;
    for (u32 j = 0; j < o->part_count; j++) {
        const OskMeshOccluderPart *p = &o->parts[j];
        u32 i = 0;
        while (i < 5u && pl[i][0] * p->mid[0] + pl[i][1] * p->mid[1] + pl[i][2] * p->mid[2] + pl[i][3] >= -p->radius * len[i]) i++;
        if (i < 5u) continue;
        const f32 d[3] = {c[0] - p->mid[0], c[1] - p->mid[1], c[2] - p->mid[2]};
        const f32 d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        const f32 to = (d[0] * p->facing[0] + d[1] * p->facing[1] + d[2] * p->facing[2]) / sqrtf(d2 + 1.0f), any = 0.5f * p->area;
        const f32 seen = 0.5f * (to + (fabsf(to) > any ? fabsf(to) : any)); /* what looks here, less what looks away */
        const f32 share = seen / (d2 + 2500.0f / s2);
        if (share < 0.001f) continue;
        n = keep(pick, n, MAX_PARTS, (Pick){(share < 1.0f ? share : 1.0f) / (f32)p->tri_count, k, (u16)j});
    }
    return n;
}

u32 osk_occ_draw_best(const OskOccAsyncObj *obj, u32 count, const f32 cam[3], f32 near_w, u32 most_tris, u32 *tris_out) {
    const u32 objs = pick_top(obj, count, P.obj);
    u32 n = 0, drawn = 0, tris = 0;
    for (u32 i = 0; i < objs; i++) {
        const OskOccAsyncObj *o = &obj[P.obj[i].obj];
        if (o->parts) n = pick_parts(o, P.obj[i].obj, cam, near_w, P.part, n);
        else n = keep(P.part, n, MAX_PARTS, (Pick){(o->score < 1.0f ? o->score : 1.0f) * 0.5f / (f32)(o->tri_count ? o->tri_count : 1u), P.obj[i].obj, 0xFFFFu});
    }
    if (n > 1u) qsort(P.part, n, sizeof P.part[0], best_first);
    for (u32 i = 0; i < n && tris < most_tris; i++) {
        const OskOccAsyncObj *o = &obj[P.part[i].obj];
        const OskMeshOccluderPart *p = P.part[i].part != 0xFFFFu ? &o->parts[P.part[i].part] : NULL;
        const u32 nt = p ? p->tri_count : o->tri_count;
        if (tris + nt > most_tris && drawn >= 8u) continue;
        if (p) { /* what the last picture had behind something hides nothing more in this one */
            const f32 *w = o->world, s = sqrtf(w[0] * w[0] + w[4] * w[4] + w[8] * w[8]) * p->radius;
            f32 lo[3], hi[3];
            for (u32 a = 0; a < 3u; a++) {
                const f32 at = w[a * 4u] * p->mid[0] + w[a * 4u + 1u] * p->mid[1] + w[a * 4u + 2u] * p->mid[2] + w[a * 4u + 3u];
                lo[a] = at - s, hi[a] = at + s;
            }
            if (osk_occ_neon_test_pub_aabb(lo, hi, 0.0f)) continue;
        }
        if (!(p ? osk_occ_neon_add_part(o->world, o->verts, p->vert_first, p->vert_count, o->tris + p->tri_first * 3u, nt)
                : osk_occ_neon_add_mesh(o->world, o->verts, o->vert_count, o->tris, nt)))
            continue;
        tris += nt;
        drawn++;
    }
    if (tris_out) *tris_out = tris;
    return drawn;
}

static void run_job(void) {
    OskOccAsync *b = S.b;
    const u64 t0 = oskshim_time_us();
    b->hidden = 0;
    osk_occ_neon_begin(b->vp, b->cam, b->near_w);
    b->meshes = osk_occ_draw_best(b->obj, b->count, b->cam, b->near_w, b->most_tris, NULL);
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
            /* (also what hides others: its shape lies inside its own box and so never hides that) */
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
}

void osk_occ_async_submit(void) {
    if (!S.thread) return;
    atomic_store(&S.state, ST_RUNNING);
    osk_sem_signal(&S.wake, 1);
}
