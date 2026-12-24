/* engine/fx/body_emit.h: how many particles an effect shader has, where they go and what they look like. */
extern "C" {
#include "fx/body_emit.h"
}

#include <osk/efsh_bake.h>

#include <initializer_list>
#include <cmath>
#include <cstdio>
#include <cstring>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)
#define CHECK_NEAR(a, b, e) CHECK(std::fabs((a) - (b)) < (e))

namespace {
OskRecEfsh shader() { /* 100 at once after a second of growing, each for 2 s */
    OskRecEfsh e{};
    e.data_size = sizeof(OskRecEfshData);
    e.texture_key[OSK_EFSH_TEX_PARTICLE] = 5;
    OskRecEfshData &d = e.d;
    d.birth_ramp_up = 1.f, d.birth_full = 100.f, d.birth_full_count = d.birth_persistent_count = 100.f;
    d.lifetime = 2.f;
    d.speed_normal = 10.f, d.accel_normal = -4.f;
    d.velocity[2] = 5.f, d.accel[2] = 6.f;
    d.scale_key1 = 3.f, d.scale_key2 = 65.f, d.scale_key1_time = 0.25f, d.scale_key2_time = 0.75f;
    d.particle_color[0][0] = 255, d.particle_color[1][1] = 255, d.particle_color[2][2] = 255;
    d.particle_alpha[0] = 1.f, d.particle_alpha[1] = 0.5f, d.particle_alpha[2] = 0.25f;
    d.particle_color_time[0] = 0.1f, d.particle_color_time[1] = 0.5f, d.particle_color_time[2] = 0.9f;
    d.tex_count_u = 4, d.tex_count_v = 2;
    return e;
}
int g_there = 1;
int point(u32, u32, u32 *, f32 pos[3], f32 out[3]) {
    pos[0] = 100.f, pos[1] = 0.f, pos[2] = 50.f, out[0] = 0.f, out[1] = 1.f, out[2] = 0.f;
    return g_there;
}
void run(float seconds) {
    OskFrameView v{};
    OskDrawList l{}; /* (no room for draws) */
    for (int i = 0, n = (int)(seconds * 60.f + 0.5f); i < n; i++) osk_body_emit_frame(1.f / 60.f, &v, &l);
}
} // namespace

static void one_particle() {
    OskRecEfsh e = shader();
    u32 rng = 7;
    OskEmitPart p{};
    OskEmitLook l;
    const f32 at[3] = {1, 2, 3}, out[3] = {1, 0, 0};
    osk_emit_born(&e.d, at, out, &rng, &p);
    CHECK(osk_emit_look(&e.d, &p, &l));
    CHECK_NEAR(l.pos[0], 1.f, 1e-4f);
    CHECK_NEAR(l.half, 3.f, 1e-4f);
    CHECK_NEAR(l.rgba[3], 0.f, 1e-4f);
    p.age = 0.2f; /* a tenth of its life: the first colour, whole */
    osk_emit_look(&e.d, &p, &l);
    CHECK_NEAR(l.rgba[0], 1.f, 1e-3f);
    CHECK_NEAR(l.rgba[3], 1.f, 1e-3f);
    p.age = 1.f;
    osk_emit_look(&e.d, &p, &l);
    CHECK_NEAR(l.pos[0], 1.f + 10.f - 2.f, 1e-3f); /* out, and drawn back */
    CHECK_NEAR(l.pos[2], 3.f + 5.f + 3.f, 1e-3f);
    CHECK_NEAR(l.half, 34.f, 1e-3f);
    CHECK_NEAR(l.rgba[1], 1.f, 1e-3f);
    CHECK_NEAR(l.rgba[3], 0.5f, 1e-3f);
    p.age = 1.9f; /* half way from the third key to nothing */
    osk_emit_look(&e.d, &p, &l);
    CHECK_NEAR(l.half, 65.f, 1e-3f);
    CHECK_NEAR(l.rgba[2], 1.f, 1e-3f);
    CHECK_NEAR(l.rgba[3], 0.125f, 1e-3f);
    p.age = 2.f;
    CHECK(!osk_emit_look(&e.d, &p, &l));
}
static void frames_of_the_grid() {
    OskRecEfsh e = shader();
    u32 rng = 3, seen = 0;
    OskEmitPart p{};
    OskEmitLook l;
    const f32 at[3] = {0, 0, 0}, out[3] = {0, 0, 1};
    for (int i = 0; i < 200; i++) { /* a still one: any of the eight */
        osk_emit_born(&e.d, at, out, &rng, &p);
        osk_emit_look(&e.d, &p, &l);
        CHECK(l.frame < 8);
        seen |= 1u << l.frame;
    }
    CHECK(seen == 0xFFu);
    e.d.flags |= OSK_EFSH_F_PARTICLE_ANIMATED; /* from 1 to 5, then 3, 4, 5, 3 .. */
    e.d.anim_start_frame = 1, e.d.anim_end_frame = 5, e.d.anim_loop_start = 3, e.d.anim_frame_count = 10;
    osk_emit_born(&e.d, at, out, &rng, &p);
    static const u32 want[10] = {1, 2, 3, 4, 5, 3, 4, 5, 3, 4};
    for (int i = 0; i < 10; i++) {
        p.age = 0.2f * (f32)i + 0.1f;
        osk_emit_look(&e.d, &p, &l);
        CHECK(l.frame == want[i]);
    }
}
static void as_many_as_it_says() {
    const OskRecEfsh e = shader();
    osk_body_emit_set_point_fn(point);
    CHECK(osk_body_emit_live() == 0);
    const u32 id = osk_body_emit_start(0x14, 0, &e, 0.f);
    CHECK(id != 0);
    run(0.5f);
    CHECK(osk_body_emit_live() > 2 && osk_body_emit_live() < 25);
    run(4.f);
    CHECK_NEAR((f32)osk_body_emit_live(), 100.f, 6.f);
    osk_body_emit_stop(id); /* in the middle of its full time: it keeps to it no more only after that */
    run(1.f);
    CHECK(osk_body_emit_live() > 0);
    osk_body_emit_reset();
    CHECK(osk_body_emit_live() == 0);

    OskRecEfsh s = shader(); /* one that may end at once */
    s.d.birth_ramp_up = s.d.birth_full = 0.f;
    const u32 b = osk_body_emit_start(0x14, 0, &s, 0.f);
    run(3.f);
    CHECK_NEAR((f32)osk_body_emit_live(), 100.f, 6.f);
    osk_body_emit_stop(b);
    run(1.f);
    CHECK(osk_body_emit_live() > 30 && osk_body_emit_live() < 60); /* half of them have not lived out */
    run(1.1f);
    CHECK(osk_body_emit_live() == 0);

    osk_body_emit_start(0x14, 0, &s, 30.f); /* a loaded one: there are as many in the air as there were */
    CHECK_NEAR((f32)osk_body_emit_live(), 100.f, 16.f);
    osk_body_emit_reset();

    g_there = 0; /* the body is out of sight */
    osk_body_emit_start(0x99, 0, &s, 0.f);
    run(1.f);
    CHECK(osk_body_emit_live() == 0);
    g_there = 1;
    osk_body_emit_reset();
    OskRecEfsh none = shader();
    none.d.flags |= OSK_EFSH_F_NO_PARTICLES;
    CHECK(!osk_body_emit_start(0x14, 0, &none, 0.f));
    for (u32 i = 0; i < OSK_EMIT_MAX; i++) CHECK(osk_body_emit_start(i + 1, 0, &s, 0.f));
    CHECK(!osk_body_emit_start(0x77, 0, &s, 0.f)); /* no room */
    run(5.f);
    CHECK(osk_body_emit_live() <= OSK_EMIT_PARTICLES);
    osk_body_emit_shutdown();
}

static void what_others_hide_is_left_out() {
    static u8 hid[OSK_EMIT_HID];
    CHECK(!osk_emit_covered(hid, 480.f, 272.f, 60.f, 1.f, 2.f));
    CHECK(!osk_emit_covered(hid, 480.f, 272.f, 60.f, 1.f, 2.f));
    CHECK(osk_emit_covered(hid, 480.f, 272.f, 60.f, 1.f, 2.f)); /* behind two */
    CHECK(osk_emit_covered(hid, 485.f, 270.f, 40.f, 1.f, 2.f));
    CHECK(!osk_emit_covered(hid, 480.f, 272.f, 6.f, 1.f, 2.f)); /* a spark */
    for (int i = 0; i < 6; i++) CHECK(!osk_emit_covered(hid, 200.f, 100.f, 60.f, 0.25f, 2.f)); /* one can see through these */
    CHECK(!osk_emit_covered(hid, 600.f, 272.f, 60.f, 1.f, 2.f)); /* beside them */
    CHECK(!osk_emit_covered(hid, 480.f, 272.f, 250.f, 1.f, 2.f)); /* sticks out all around */
    CHECK(osk_emit_covered(hid, -80.f, 272.f, 60.f, 1.f, 2.f)); /* outside the picture */
    f32 k = 1.f;
    for (int i = 0; i < 15; i++) k = osk_emit_shown(k, 1, 1.f / 60.f);
    CHECK(k == 0.f); /* gone, not just next to invisible */
    CHECK(osk_emit_shown(k, 0, 1.f / 60.f) > 0.f && osk_emit_shown(k, 0, 1.f) == 1.f);
    CHECK(osk_emit_covered(hid, 480.f, 700.f, 60.f, 1.f, 2.f));
}
static void the_big_ones_share_what_is_left() {
    const f32 few[3] = {100.f, 50.f, 20.f}, many[4] = {5000.f, 100.f, 900.f, 0.f};
    CHECK(osk_emit_share(few, 3, 200.f) == 100.f); /* all there is */
    const f32 s = osk_emit_share(many, 4, 1000.f);
    CHECK(s > 449.f && s < 451.f); /* the small one has its 100 */
}
static void late_frames_draw_less() {
    for (f32 part : {1.f, 0.5f, 0.15f, 0.04f}) {
        f32 keep, size;
        osk_emit_fit(part, &keep, &size);
        CHECK(keep <= 1.f && keep >= part && size >= 0.6f && size <= 1.f);
        CHECK(keep * size * size > part * 0.999f && keep * size * size < part * 1.001f);
    }
    /* those that hide what is behind them: whole while there is room, then smaller and smaller, never under the least */
    CHECK(osk_emit_smaller(50000.f, 100000.f) == 1.f && osk_emit_smaller(100000.f, 100000.f) == 1.f);
    f32 last = 1.f;
    for (f32 want : {2e5f, 5e5f, 9e5f, 9e6f}) {
        const f32 s = osk_emit_smaller(want, 1e5f);
        CHECK(s <= last && s >= OSK_EMIT_SMALLEST);
        last = s;
    }
    CHECK(last == OSK_EMIT_SMALLEST);
}
/* A shader played and stopped in the same moment (a dragon's fire) still gives off all it has: rise, stay, way out. */
static void a_stopped_one_runs_its_time() {
    OskRecEfsh e;
    std::memset(&e, 0, sizeof e);
    e.texture_key[OSK_EFSH_TEX_PARTICLE] = 1;
    e.d.birth_ramp_up = 0.5f, e.d.birth_full = 4.f, e.d.birth_ramp_down = 0.5f, e.d.birth_full_count = 200.f, e.d.lifetime = 1.25f;
    osk_body_emit_reset();
    osk_body_emit_set_point_fn([](u32, u32, u32 *, f32 p[3], f32 o[3]) { p[0] = p[1] = p[2] = 0.f, o[0] = o[1] = 0.f, o[2] = 1.f; return 1; });
    const u32 id = osk_body_emit_start(0x99, 0, &e, 0.f);
    CHECK(id != 0);
    osk_body_emit_stop(id);
    OskFrameView v;
    OskDrawList l;
    std::memset(&v, 0, sizeof v), std::memset(&l, 0, sizeof l);
    for (int i = 0; i < 120; i++) osk_body_emit_frame(1.f / 60.f, &v, &l);
    CHECK(osk_body_emit_room() == 1.f);
    osk_body_emit_late(5000); /* the graphics chip was late: less at once, and it comes back */
    CHECK(osk_body_emit_room() < 0.8f);
    for (int i = 0; i < 2000; i++) osk_body_emit_late(5000);
    CHECK(osk_body_emit_room() == OSK_EMIT_FILL_LEAST);
    for (int i = 0; i < 9000; i++) osk_body_emit_late(100);
    CHECK(osk_body_emit_room() > 0.98f);
    CHECK(osk_body_emit_live() > 100);
    for (int i = 0; i < 300; i++) osk_body_emit_frame(1.f / 60.f, &v, &l);
    CHECK(osk_body_emit_live() == 0);
}

/* The pictures the converter bakes: a shader with a palette has one, shared by those that look the same. */
static void baked_pictures() {
    OskRecEfsh e = shader();
    CHECK(osk_efsh_bake_key(&e) == 0); /* no palette */
    e.texture_key[OSK_EFSH_TEX_PARTICLE_PALETTE] = 7, e.d.flags = OSK_EFSH_F_PARTICLE_GRAY_COLOR | OSK_EFSH_F_PARTICLE_ANIMATED;
    e.d.particle_dst_blend = 6u;
    const u64 key = osk_efsh_bake_key(&e);
    CHECK(key != 0);
    OskRecEfsh f = e;
    f.d.birth_full_count = 7.f, f.d.lifetime = 9.f; /* how many and how long: the same picture */
    CHECK(osk_efsh_bake_key(&f) == key);
    f.d.particle_alpha[1] = 0.25f;
    CHECK(osk_efsh_bake_key(&f) != key);
    f.d.particle_dst_blend = 2u; /* only adds light */
    CHECK(osk_efsh_bake_key(&f) == 0);
    e.d.anim_start_frame_var = 7u, e.d.anim_frame_count = 20u;
    for (u32 v = 0; v < OSK_EFSH_BAKE_VARIANTS; v++)
        for (u32 a = 0; a < OSK_EFSH_BAKE_AGES; a++) CHECK(osk_efsh_bake_frame(&e.d, v, ((f32)a + 0.5f) / (f32)OSK_EFSH_BAKE_AGES) < 8u);
    CHECK(osk_efsh_bake_frame(&e.d, 3, 0.f) == 7u && osk_efsh_bake_frame(&e.d, 0, 0.f) == 0u);
}

int main() {
    baked_pictures();
    the_big_ones_share_what_is_left();
    what_others_hide_is_left_out();
    late_frames_draw_less();
    a_stopped_one_runs_its_time();
    one_particle();
    frames_of_the_grid();
    as_many_as_it_says();
    if (!g_fail) std::printf("body_emit: ok\n");
    return g_fail;
}
