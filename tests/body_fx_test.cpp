/* engine/fx/body_fx.h: how an effect shader over a body comes, stays, pulses and goes. */
extern "C" {
#include "fx/body_fx.h"
}

#include <cmath>
#include <cstdio>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)
#define CHECK_NEAR(a, b, e) CHECK(std::fabs((a) - (b)) < (e))

namespace {
OskRecEfsh shader() { /* as Ironflesh's: up in 0.5 s, there for 1, down to a rest in 2 */
    OskRecEfsh e{};
    e.data_size = sizeof(OskRecEfshData);
    OskRecEfshData &d = e.d;
    d.membrane_src_blend = 5, d.membrane_dst_blend = 6;
    d.fill_alpha_fade_in = 0.5f, d.fill_full_alpha_time = 1.f, d.fill_alpha_fade_out = 2.f;
    d.fill_full_alpha = 0.8f, d.fill_persistent_alpha = 0.2f;
    d.edge_full_alpha = 1.f, d.edge_persistent_alpha = 1.f; /* there at once */
    d.fill_color[0] = 255, d.fill_color2[0] = 255, d.fill_color3[1] = 255;
    d.fill_color_time[1] = 1.f, d.fill_color_time[2] = 3.f;
    d.fill_color_scale[0] = d.fill_color_scale[1] = 1.f, d.fill_color_scale[2] = 3.f;
    d.edge_color[2] = 51;
    d.fill_tex_scale_u = 2.f, d.fill_tex_scale_v = 3.f;
    d.fill_anim_speed_v = 0.5f;
    return e;
}
int run(OskBodyFx *x, float seconds) {
    int on = 1;
    for (int i = 0, n = (int)(seconds * 60.f + 0.5f); i < n && on; i++) on = osk_body_fx_step(x, 1.f / 60.f);
    return on;
}
} // namespace

static void comes_stays_and_rests() {
    const OskRecEfsh e = shader();
    OskBodyFx x;
    OskMembrane m;
    osk_body_fx_start(&x, &e);
    CHECK_NEAR(x.fill_a, 0.f, 1e-4f);
    CHECK_NEAR(x.edge_a, 1.f, 1e-4f);
    run(&x, 0.25f);
    CHECK_NEAR(x.fill_a, 0.4f, 0.02f);
    run(&x, 0.75f);
    CHECK_NEAR(x.fill_a, 0.8f, 1e-4f);
    run(&x, 1.5f); /* 2.5 s: half way down */
    CHECK_NEAR(x.fill_a, 0.5f, 0.02f);
    CHECK(run(&x, 10.f));
    CHECK_NEAR(x.fill_a, 0.2f, 1e-4f);
    CHECK(osk_body_fx_look(&x, &e, &m));
    CHECK_NEAR(m.fill[3], 0.2f, 1e-4f);
    CHECK_NEAR(m.fill[0], 0.f, 1e-4f); /* the third colour */
    CHECK_NEAR(m.fill[1], 1.f, 1e-4f);
    CHECK_NEAR(m.scale, 3.f, 1e-4f);
    CHECK_NEAR(m.edge[2], 0.2f, 1e-4f);
    CHECK_NEAR(m.uv[0], 2.f, 1e-4f);
    CHECK(m.uv[3] >= 0.f);
    CHECK(m.uv[3] < 1.f);
}

static void goes_when_ending() {
    const OskRecEfsh e = shader();
    OskBodyFx x;
    osk_body_fx_start(&x, &e);
    run(&x, 0.1f);
    x.ending = 1; /* the first two phases still run */
    CHECK(run(&x, 1.3f));
    CHECK_NEAR(x.fill_a, 0.8f, 1e-4f);
    CHECK(run(&x, 1.f)); /* loses rest / out = 0.1 a second */
    CHECK_NEAR(x.fill_a, 0.71f, 0.02f);
    CHECK_NEAR(x.edge_a, 0.f, 1e-4f); /* no fade of its own: gone at once */
    CHECK(!run(&x, 10.f));
    CHECK_NEAR(osk_body_fx_alpha(0.5f, 1.f, 9.f, 1, 0.f, 0.f, 100.f, 1.f, 0.f), 0.45f, 1e-4f); /* never slower than this */
}

static void pulses_and_hides() {
    OskRecEfsh e = shader();
    e.d.fill_alpha_pulse_amp = 0.5f, e.d.fill_alpha_pulse_freq = 1.f;
    e.d.flags = OSK_EFSH_F_EDGE_INVERSE;
    OskBodyFx x;
    OskMembrane m;
    osk_body_fx_start(&x, &e);
    x.t = 7.f, x.fill_a = 0.2f;
    osk_body_fx_look(&x, &e, &m);
    CHECK_NEAR(m.fill[3], 0.3f, 1e-3f);
    CHECK_NEAR(m.edge[0], -1.f, 1e-4f);
    x.t = 7.5f;
    osk_body_fx_look(&x, &e, &m);
    CHECK_NEAR(m.fill[3], 0.1f, 1e-3f);
    e.d.flags = OSK_EFSH_F_NO_MEMBRANE;
    CHECK(!osk_body_fx_look(&x, &e, &m));
}

/* The holes: a straight line between two times, at rest before and after; equal times: where it starts. */
static void holes_grow() {
    OskRecEfsh e = shader();
    OskRecEfshData &d = e.d;
    d.holes_start_time = 2.f, d.holes_end_time = 4.f, d.holes_start_value = 255.f, d.holes_end_value = 0.f;
    CHECK(osk_body_fx_holes(&d, 0.f) == 255.f);
    CHECK(osk_body_fx_holes(&d, 2.f) == 255.f);
    CHECK(osk_body_fx_holes(&d, 3.f) == 128.f);
    CHECK(osk_body_fx_holes(&d, 3.5f) == 64.f);
    CHECK(osk_body_fx_holes(&d, 4.f) == 0.f);
    CHECK(osk_body_fx_holes(&d, 99.f) == 0.f);
    d.holes_start_value = 0.f, d.holes_end_value = 255.f; /* one that comes */
    CHECK(osk_body_fx_holes(&d, 1.f) == 0.f);
    CHECK(osk_body_fx_holes(&d, 5.f) == 255.f);
    d.holes_end_time = 2.f;
    CHECK(osk_body_fx_holes(&d, 5.f) == 0.f);
    /* only with a texture of holes, and then without a layer too */
    OskBodyFx x;
    OskMembrane m;
    d.holes_end_time = 4.f, d.flags |= OSK_EFSH_F_NO_MEMBRANE;
    osk_body_fx_start(&x, &e);
    run(&x, 3.f);
    CHECK(!osk_body_fx_look(&x, &e, &m));
    CHECK(m.holes_at == 255.f);
    e.texture_key[OSK_EFSH_TEX_HOLES] = 1;
    CHECK(osk_body_fx_look(&x, &e, &m));
    CHECK_NEAR(m.holes_at, 128.f, 3.f);
    /* what a piece looks like with it on: gone when nothing is left; see-through pieces go half way */
    OskBodyLook k;
    const OskMembrane *worn[1] = {&m};
    CHECK(osk_look_holes(&k, 0, worn, 1, OSK_PASS_OPAQUE) == 0); /* (its texture is not there yet) */
    m.holes = 7, m.holes_at = 100.f;
    CHECK(osk_look_holes(&k, 0, worn, 1, OSK_PASS_OPAQUE) == 1);
    CHECK(k.holes == 7 && k.holes_at == 100.f && k.cut < 0.f && k.glow[0] < 0.f);
    CHECK(osk_look_holes(&k, 0, worn, 1, OSK_PASS_TRANSLUCENT) == -1);
    m.holes_at = 0.f;
    CHECK(osk_look_holes(&k, 0, worn, 1, OSK_PASS_ALPHA_TEST) == -1);
}
/* An item's look is kept beside the list; equal ones once, and its fade stays. */
static void looks_are_shared() {
    OskBodyLook room[OSK_LOOKS_MAX], k;
    OskDrawList l{};
    OskDrawItem a{}, b{}, c{};
    osk_look_none(&k);
    k.cut = 40.f;
    CHECK(!osk_look_push(&l, &a, &k)); /* no room at all */
    CHECK(a.dither_fade == 0);
    l.looks = room;
    b.dither_fade = 100 | OSK_FADE_VEIL;
    CHECK(osk_look_push(&l, &a, &k) && osk_look_push(&l, &b, &k));
    CHECK(l.look_count == 1);
    CHECK((a.dither_fade & 0xFFu) == 255u);
    CHECK((b.dither_fade & 0x3FFu) == (100u | OSK_FADE_VEIL));
    CHECK(osk_look_of(&l, &a) == room && osk_look_of(&l, &b) == room && !osk_look_of(&l, &c));
    for (u32 i = 1; i < OSK_LOOKS_MAX; i++) {
        k.cut = 40.f + (f32)i;
        CHECK(osk_look_push(&l, &c, &k));
    }
    CHECK(osk_look_of(&l, &c)->cut == k.cut);
    k.cut = 1.f;
    CHECK(!osk_look_push(&l, &c, &k));
}

int main() {
    comes_stays_and_rests(), goes_when_ending(), pulses_and_hides();
    std::printf(g_fail ? "test_body_fx: FAILED\n" : "test_body_fx: ok\n");
    holes_grow();
    looks_are_shared();
    return g_fail;
}
