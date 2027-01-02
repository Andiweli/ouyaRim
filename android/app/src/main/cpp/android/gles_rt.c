/* T-RT for GLES: one thread owns the GL context for good. A game frame (begin, submit, UI, swap) runs there while the game
 * thread builds the next one; everything else that needs GL is handed over and waited for (gl_call), so it never overlaps
 * with a frame. Protocol and data lifetimes as in vita/gfx_rt.c. render_thread.txt "0" = all on the game thread. */
#include "gles.h"
#include "core/frame.h"

#include <pthread.h>
#include <stdlib.h>
#include <time.h>

void gl_context_release(void);
void gl_context_take(void);
void gl_first_person_moved(const OskDrawList *from, const OskDrawList *to);
void gl_api_destroy_now(u32 h, int tex);

static struct {
    int on, recorded;
    pthread_t th;
    pthread_mutex_t mx;
    pthread_cond_t go, idle;
    volatile int busy;
    void (*fn)(void *);
    void *arg;
    OskFrameView view;
    OskDrawList list;
    const OskDrawList *src;
    u32 busy_us, wait_us, wait_acc;
    u32 *dead; /* handle << 0, kind in dead_tex: GL objects to delete before the next thing done here */
    u8 *dead_tex;
    u32 ndead, cdead;
} RT = {.mx = PTHREAD_MUTEX_INITIALIZER, .go = PTHREAD_COND_INITIALIZER, .idle = PTHREAD_COND_INITIALIZER};

static u32 now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u32)((u64)t.tv_sec * 1000000u + (u64)t.tv_nsec / 1000u);
}
static int here(void) { return !RT.on || pthread_equal(pthread_self(), RT.th); }

static void bury(void) { /* render thread (or before it exists): the game thread waits or is past the hand-over */
    for (u32 i = 0; i < RT.ndead; i++) gl_api_destroy_now(RT.dead[i], RT.dead_tex[i]);
    RT.ndead = 0;
}
static void *rt_main(void *a) {
    (void)a;
    pthread_mutex_lock(&RT.mx);
    for (;;) {
        while (!RT.busy) pthread_cond_wait(&RT.go, &RT.mx);
        pthread_mutex_unlock(&RT.mx);
        RT.fn(RT.arg);
        pthread_mutex_lock(&RT.mx);
        RT.busy = 0;
        pthread_cond_broadcast(&RT.idle);
    }
    return NULL;
}
static void post(void (*fn)(void *), void *arg) { /* the thread is idle (osk_gfx_rt_sync) */
    pthread_mutex_lock(&RT.mx);
    RT.fn = fn, RT.arg = arg;
    RT.busy = 1;
    pthread_cond_signal(&RT.go);
    pthread_mutex_unlock(&RT.mx);
}
static void wait_idle(void) {
    pthread_mutex_lock(&RT.mx);
    while (RT.busy) pthread_cond_wait(&RT.idle, &RT.mx);
    pthread_mutex_unlock(&RT.mx);
}
void osk_gfx_rt_sync(void) {
    if (here() || !RT.on) return;
    const u32 t0 = now_us();
    wait_idle();
    RT.wait_acc += now_us() - t0;
}

typedef struct Call { void (*fn)(void *); void *arg; } Call;
static void call_run(void *p) {
    const Call *c = (const Call *)p;
    bury();
    c->fn(c->arg);
}
void gl_call(void (*fn)(void *), void *arg) {
    if (here()) { fn(arg); return; }
    Call c = {fn, arg};
    osk_gfx_rt_sync();
    post(call_run, &c);
    wait_idle();
}
int gl_later_destroy(u32 h, int tex) { /* 1 = noted; whole cells go at once, a hand-over for each object would add up */
    if (here()) return 0;
    osk_gfx_rt_sync();
    if (RT.ndead == RT.cdead) {
        const u32 n = RT.cdead ? RT.cdead * 2 : 256;
        u32 *d = (u32 *)realloc(RT.dead, n * sizeof *d);
        if (d) RT.dead = d;
        u8 *t = (u8 *)realloc(RT.dead_tex, n);
        if (t) RT.dead_tex = t;
        if (!d || !t) return 0;
        RT.cdead = n;
    }
    RT.dead[RT.ndead] = h, RT.dead_tex[RT.ndead++] = (u8)tex;
    return 1;
}

static void frame_run(void *p) {
    (void)p;
    const u32 t0 = now_us();
    bury();
    gl_land_upload();
    gl_first_person_moved(RT.src, &RT.list);
    RT.recorded = 1; /* begin_frame keeps the UI that is there */
    osk_gfx_begin_frame();
    RT.recorded = 0;
    osk_gfx_submit(&RT.view, &RT.list);
    osk_gfx_end_frame();
    RT.busy_us = now_us() - t0;
}
int gl_rt_recorded(void) { return RT.recorded; }

static int rt_busy(void) { return RT.on && RT.busy; }
static void take(void *p) { (void)p; gl_context_take(); }
int osk_gfx_rt_start(u32 core_mask, int priority) {
    (void)core_mask, (void)priority;
    if (RT.on) return 1;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1u << 20);
    gl_context_release();
    if (pthread_create(&RT.th, &at, rt_main, NULL) != 0) { gl_context_take(); return 0; }
    RT.on = 1;
    post(take, NULL);
    wait_idle();
    g_osk_render_sync = osk_gfx_rt_sync;
    g_osk_render_busy = rt_busy;
    return 1;
}
int osk_gfx_rt_on(void) { return RT.on; }
int osk_gfx_rt_record(void) {
    if (!RT.on) return 0;
    osk_gfx_rt_sync();
    gl_ui_begin();
    g_gl.in_frame = 1; /* the UI calls until the kick fill the list the frame draws at its end */
    return 1;
}
void osk_gfx_rt_kick(const OskFrameView *view, const OskDrawList *list) {
    osk_gfx_rt_sync();
    RT.view = *view, RT.list = *list, RT.src = list;
    gl_land_hand_over();
    RT.wait_us = RT.wait_acc;
    RT.wait_acc = 0;
    post(frame_run, NULL);
}
void osk_gfx_rt_times(u32 *b, u32 *w) {
    if (b) *b = RT.busy_us;
    if (w) *w = RT.wait_us;
}
