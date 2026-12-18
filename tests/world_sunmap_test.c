/* Macro sun-visibility map (engine/world/world_sunmap.c): a teleport or a time-skip while the map is valid must run the
 * double-buffered rebuild 1 -> 2 -> 0 to completion and commit the new origin / sun, not restart stage 1 every frame. */
#include "world/world_sunmap.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* Frames a rebuild needs: 1 (heights) + SIZE/8 (rows). */
#define REBUILD_FRAMES (1u + OSK_SUNMAP_SIZE / 8u)

static void norm(f32 v[3]) {
    const f32 l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= l; v[1] /= l; v[2] /= l;
}

/* Runs frames until the view's origin matches (ox, oy) and the generation moved; returns frames used or 0. */
static u32 run_until(const f32 cam[3], const f32 sun[3], f32 ox, f32 oy, u32 max_frames, u32 *gen_out) {
    OskSunMapView v;
    osk_sunmap_get_view(&v);
    const u32 g0 = v.generation;
    for (u32 f = 1; f <= max_frames; f++) {
        osk_sunmap_update(cam, sun, 0);
        osk_sunmap_get_view(&v);
        if (v.origin_x == ox && v.origin_y == oy && v.generation != g0) {
            if (gen_out) *gen_out = v.generation;
            return f;
        }
    }
    return 0;
}

static void settle(const f32 cam[3], const f32 sun[3]) {
    for (u32 f = 0; f < 4u * REBUILD_FRAMES; f++) osk_sunmap_update(cam, sun, 0);
}

static void teleport_completes(void) {
    osk_sunmap_init();
    f32 sun[3] = {0.3f, 0.2f, 0.8f};
    norm(sun);
    const f32 cam0[3] = {1000.0f, 1000.0f, 0.0f};
    settle(cam0, sun);

    /* Teleport 20 cells away: target origin = snapped camera - span/2. */
    const f32 cam1[3] = {82000.0f, -60000.0f, 0.0f};
    const f32 snap = OSK_SUNMAP_STEP * 8.0f;
    const f32 want_ox = floorf(cam1[0] / snap) * snap - OSK_SUNMAP_SPAN * 0.5f;
    const f32 want_oy = floorf(cam1[1] / snap) * snap - OSK_SUNMAP_SPAN * 0.5f;
    OskSunMapView before;
    osk_sunmap_get_view(&before);
    u32 gen = 0;
    const u32 frames = run_until(cam1, sun, want_ox, want_oy, 4u * REBUILD_FRAMES, &gen);
    CHECK(frames != 0);
    CHECK(frames <= REBUILD_FRAMES + 1u);
    CHECK(gen > before.generation);

    /* Once committed the map is idle: with an unchanged camera and sun nothing changes for a whole rebuild period. */
    OskSunMapView a, b;
    osk_sunmap_get_view(&a);
    for (u32 f = 0; f < 2u * REBUILD_FRAMES; f++) osk_sunmap_update(cam1, sun, 0);
    osk_sunmap_get_view(&b);
    CHECK(a.generation == b.generation);
    CHECK(b.origin_x == want_ox && b.origin_y == want_oy);
    osk_sunmap_shutdown();
}

static void sun_jump_completes(void) {
    osk_sunmap_init();
    f32 sun0[3] = {0.6f, 0.0f, 0.8f};
    norm(sun0);
    const f32 cam[3] = {5000.0f, 7000.0f, 0.0f};
    settle(cam, sun0);
    OskSunMapView v0;
    osk_sunmap_get_view(&v0);

    /* Time-skip: sun swings ~70 degrees. The rebuild must finish and then go quiet. */
    f32 sun1[3] = {-0.5f, 0.4f, 0.75f};
    norm(sun1);
    u32 quiet_from = 0, last_gen = v0.generation;
    for (u32 f = 1; f <= 4u * REBUILD_FRAMES; f++) {
        osk_sunmap_update(cam, sun1, 0);
        OskSunMapView v;
        osk_sunmap_get_view(&v);
        if (v.generation != last_gen) {
            last_gen = v.generation;
            quiet_from = 0;
        } else if (!quiet_from) {
            quiet_from = f;
        }
    }
    CHECK(last_gen > v0.generation);
    /* Stuck in the 1 -> 2 -> 1 loop the generation never moved (no commit) or never settled. */
    CHECK(quiet_from != 0 && quiet_from <= REBUILD_FRAMES + 2u);
    /* The committed sun is the new one: a sample right where the sun now shines must not need another sweep. */
    OskSunMapView a, b;
    osk_sunmap_get_view(&a);
    for (u32 f = 0; f < REBUILD_FRAMES; f++) osk_sunmap_update(cam, sun1, 0);
    osk_sunmap_get_view(&b);
    CHECK(a.generation == b.generation);
    osk_sunmap_shutdown();
}

/* A second teleport while a rebuild is in flight restarts it toward the new target and still completes. */
static void retarget_mid_rebuild(void) {
    osk_sunmap_init();
    f32 sun[3] = {0.3f, 0.2f, 0.8f};
    norm(sun);
    const f32 cam0[3] = {0.0f, 0.0f, 0.0f};
    settle(cam0, sun);
    const f32 cam1[3] = {100000.0f, 0.0f, 0.0f};
    for (u32 f = 0; f < 4u; f++) osk_sunmap_update(cam1, sun, 0);
    const f32 cam2[3] = {-100000.0f, 50000.0f, 0.0f};
    const f32 snap = OSK_SUNMAP_STEP * 8.0f;
    const f32 want_ox = floorf(cam2[0] / snap) * snap - OSK_SUNMAP_SPAN * 0.5f;
    const f32 want_oy = floorf(cam2[1] / snap) * snap - OSK_SUNMAP_SPAN * 0.5f;
    CHECK(run_until(cam2, sun, want_ox, want_oy, 4u * REBUILD_FRAMES, NULL) != 0);
    osk_sunmap_shutdown();
}

/* A sun that keeps drifting (the clock running) re-uploads the map only when a sweep changed texels: with no world
 * loaded the ground is flat and nothing shades, so a drifting sun must not bump the generation (it used to every frame
 * of every sweep, a 16 KB texture upload per frame), and at most once per sweep in any case. */
static void drift_publishes_once_per_sweep(void) {
    osk_sunmap_init();
    f32 sun[3] = {0.7f, 0.1f, 0.45f};
    norm(sun);
    const f32 cam[3] = {3000.0f, 2000.0f, 0.0f};
    settle(cam, sun);
    OskSunMapView v0, v;
    osk_sunmap_get_view(&v0);
    u32 last = v0.generation, bumps = 0;
    const u32 sweeps = 4u, frames = sweeps * (OSK_SUNMAP_SIZE / 8u);
    for (u32 f = 0; f < frames; f++) {
        const f32 a = 0.004f * (f32)(f + 1); /* ~0.23 deg a frame: drifts past 0.6 deg each sweep, never a 5 deg jump */
        f32 s[3] = {0.7f * cosf(a) - 0.1f * sinf(a), 0.7f * sinf(a) + 0.1f * cosf(a), 0.45f};
        norm(s);
        osk_sunmap_update(cam, s, 0);
        osk_sunmap_get_view(&v);
        if (v.generation != last) bumps++, last = v.generation;
    }
    CHECK(bumps == 0u);
    osk_sunmap_shutdown();
}

int main(void) {
    teleport_completes();
    sun_jump_completes();
    retarget_mid_rebuild();
    drift_publishes_once_per_sweep();
    if (fails) {
        fprintf(stderr, "%d failure(s)\n", fails);
        return 1;
    }
    printf("world_sunmap ok\n");
    return 0;
}
