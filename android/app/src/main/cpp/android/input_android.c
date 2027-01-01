/* platform/input.h: the state the activity's key / motion events leave (UI thread) is read by the game thread. */
#include "platform/input.h"
#include "core/profile.h"
#include "osk_native.h"

#include <pthread.h>
#include <stdio.h>

static pthread_mutex_t s_mx = PTHREAD_MUTEX_INITIALIZER;
static u32 s_down, s_tapped, s_prev;
static f32 s_ax[4], s_dead = 0.2f;

void osk_android_button(unsigned mask, int down) {
    pthread_mutex_lock(&s_mx);
    if (down) s_down |= mask, s_tapped |= mask;
    else s_down &= ~mask;
    pthread_mutex_unlock(&s_mx);
}
void osk_android_axes(float lx, float ly, float rx, float ry) {
    pthread_mutex_lock(&s_mx);
    s_ax[0] = lx, s_ax[1] = ly, s_ax[2] = rx, s_ax[3] = ry;
    pthread_mutex_unlock(&s_mx);
}

void osk_input_set_deadzone(f32 deadzone) { s_dead = deadzone < 0.f ? 0.f : deadzone > 0.9f ? 0.9f : deadzone; }

void osk_input_touch(u32 wanted) { (void)wanted; } /* no touchscreen on the OUYA */

/* Test runs without a controller: stick.txt, one line per movement, "start seconds lx ly rx ry" (seconds since the start). */
static struct { f32 t, len, a[4]; } s_script[32];
static int s_script_n = -1;
static void script_axes(f32 a[4]) {
    static u64 t0;
    if (s_script_n < 0) {
        FILE *f = fopen("ux0:data/opensk/stick.txt", "r");
        s_script_n = 0, t0 = osk_time_us();
        while (f && s_script_n < 32 && fscanf(f, "%f %f %f %f %f %f", &s_script[s_script_n].t, &s_script[s_script_n].len, &s_script[s_script_n].a[0],
                                             &s_script[s_script_n].a[1], &s_script[s_script_n].a[2], &s_script[s_script_n].a[3]) == 6) s_script_n++;
        if (f) fclose(f);
    }
    const f32 t = s_script_n ? (f32)(osk_time_us() - t0) * 1e-6f : 0.f;
    for (int i = 0; i < s_script_n; i++)
        if (t >= s_script[i].t && t < s_script[i].t + s_script[i].len) for (int k = 0; k < 4; k++) a[k] = s_script[i].a[k];
}

void osk_input_poll(OskInput *out) {
    pthread_mutex_lock(&s_mx);
    const u32 b = s_down | s_tapped; /* a tap shorter than a frame still counts for one poll */
    s_tapped = 0;
    out->lx = s_ax[0], out->ly = s_ax[1], out->rx = s_ax[2], out->ry = s_ax[3];
    pthread_mutex_unlock(&s_mx);
    f32 a[4] = {out->lx, out->ly, out->rx, out->ry};
    script_axes(a);
    out->lx = a[0], out->ly = a[1], out->rx = a[2], out->ry = a[3];
    out->buttons = b;
    out->pressed = b & ~s_prev;
    s_prev = b;
    osk_input_apply_deadzone(&out->lx, &out->ly, s_dead);
    osk_input_apply_deadzone(&out->rx, &out->ry, s_dead);
}
