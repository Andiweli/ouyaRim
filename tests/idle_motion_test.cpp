// What never rests (world/idle_motion.h): which submeshes move, wheels turn about their pivot, cloth keeps its fixed edge.
extern "C" {
#include "world/idle_motion.h"
}

#include <cstdio>
#include <cstring>
#include <initializer_list>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)
#define CHECK_NEAR(a, b, e) CHECK(fabsf((a) - (b)) < (e))

static void apply(const f32 m[12], const f32 p[3], f32 o[3]) {
    for (int r = 0; r < 3; r++) o[r] = m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3];
}

static void classes() {
    OskSubmesh s;
    std::memset(&s, 0, sizeof s);
    s.vertex_count = 35, s.index_count = 144;
    CHECK(osk_idle_class(1, &s) == 0); // a banner's counts without its bones: anything else
    s.flags = OSK_SUBMESH_SKIN_BAKED;
    CHECK(osk_idle_class(1, &s) == OSK_IDLE_HANG);
    s.vertex_count = 126, s.index_count = 624;
    CHECK(osk_idle_class(1, &s) == OSK_IDLE_FLY);
    std::memset(&s, 0, sizeof s);
    for (u32 i = 0; i < OSK_IDLE_ROTORS; i++) {
        s.flags = osk_idle_rotors[i].only;
        CHECK(osk_idle_class(osk_path_key(osk_idle_rotors[i].model), &s) == i + 1u);
        s.flags = 0; // the mill itself stands still
        if (osk_idle_rotors[i].only) CHECK(osk_idle_class(osk_path_key(osk_idle_rotors[i].model), &s) == 0);
    }
    CHECK(osk_idle_class(osk_path_key("meshes/clutter/bucket01.nif"), &s) == 0);
}

static void wheels_turn() {
    const f32 w[12] = {0, -1, 0, 100, 1, 0, 0, 200, 0, 0, 1, 300}; // a quarter turn, moved
    for (u32 i = 0; i < OSK_IDLE_ROTORS; i++) {
        const OskIdleRotor &r = osk_idle_rotors[i];
        const f32 rim[3] = {r.pivot[0] + 10.f * r.axis[2], r.pivot[1] + 10.f * r.axis[0], r.pivot[2] + 10.f * r.axis[1]};
        f32 m[12], a[3], b[3], hub[3];
        apply(w, r.pivot, hub);
        apply(w, rim, b);
        osk_idle_world(m, w, (u8)(i + 1u), 0.0);
        apply(m, rim, a);
        for (int k = 0; k < 3; k++) CHECK_NEAR(a[k], b[k], 1e-2f); // starts as stored
        osk_idle_world(m, w, (u8)(i + 1u), (double)(r.period + r.stuck) * 1000. + (double)r.period * .5);
        apply(m, r.pivot, a);
        for (int k = 0; k < 3; k++) CHECK_NEAR(a[k], hub[k], 1e-2f); // the hub stays
        apply(m, rim, a);
        f32 moved = 0, radius = 0;
        for (int k = 0; k < 3; k++) moved += (a[k] - b[k]) * (a[k] - b[k]), radius += (a[k] - hub[k]) * (a[k] - hub[k]);
        CHECK(moved > 100.f); // half a turn later the rim is elsewhere,
        CHECK_NEAR(sqrtf(radius), 10.f, 1e-2f); // as far from the hub
    }
}

// #200: "static dragons": hawks fly their round, inside the sphere they are culled by, as far in a second as they do in the original
static void hawks_fly() {
    const f32 w[12] = {.5f, 0, 0, 1000, 0, .5f, 0, -2000, 0, 0, .5f, 30}; // half as large
    for (u32 i = 0; i < OSK_IDLE_HAWKS; i++) {
        const OskIdleHawk &h = osk_idle_hawks[i];
        OskSubmesh s;
        std::memset(&s, 0, sizeof s);
        CHECK(osk_idle_class(osk_path_key(h.model), &s) == 0); // the nest
        s.flags = OSK_SUBMESH_ANIMATED;
        CHECK(osk_idle_class(osk_path_key(h.model), &s) == h.idle);
        CHECK(osk_idle_hawk(osk_path_key(h.model)) == &h);
        f32 body[3], all[4], was[3] = {0, 0, 0}; // the body's own origin, in the model as it is stored
        for (int a = 0; a < 3; a++) body[a] = -(h.rest[a] * h.rest[3] + h.rest[4 + a] * h.rest[7] + h.rest[8 + a] * h.rest[11]);
        osk_idle_hawk_sphere(&h, w, .5f, all);
        f32 way = 0, fastest = 0;
        const int secs = h.idle == OSK_IDLE_HAWK ? 62 : 150;
        for (int k = 0; k < secs * 10; k++) {
            f32 m[12], at[3], d = 0, o = 0, det;
            osk_idle_world(m, w, h.idle, k * .1);
            apply(m, body, at);
            for (int a = 0; a < 3; a++) d += (at[a] - was[a]) * (at[a] - was[a]), o += (at[a] - all[a]) * (at[a] - all[a]), was[a] = at[a];
            CHECK(sqrtf(o) < all[3]);
            det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
            CHECK_NEAR(det, .125f, 1e-3f); // neither bent nor stretched
            if (k) way += sqrtf(d), fastest = fmaxf(fastest, sqrtf(d));
        }
        CHECK(way > 9000.f && fastest < 60.f); // no jumps
    }
}

static void cloth_sways() {
    const f32 w[12] = {1, 0, 0, 5000, 0, 1, 0, -3000, 0, 0, 1, 80};
    for (u8 c : {(u8)OSK_IDLE_HANG, (u8)OSK_IDLE_FLY}) {
        const f32 edge[3] = {c == OSK_IDLE_HANG ? 20.f : 0.f, 3.f, c == OSK_IDLE_HANG ? 0.f : 20.f};
        const f32 end[3] = {c == OSK_IDLE_HANG ? 0.f : -100.f, 0.f, c == OSK_IDLE_HANG ? -100.f : 0.f};
        f32 lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < 200; i++) {
            f32 m[12], o[3];
            osk_idle_world(m, w, c, i * 0.05);
            apply(m, edge, o);
            for (int k = 0; k < 3; k++) CHECK_NEAR(o[k], edge[k] + w[k * 4 + 3], 1e-2f);
            apply(m, end, o);
            const f32 y = o[1] - w[7];
            lo = y < lo ? y : lo, hi = y > hi ? y : hi;
            CHECK(fabsf(y) < 60.f);
        }
        CHECK(hi - lo > 1.f);
    }
}

int main() {
    classes(), wheels_turn(), hawks_fly(), cloth_sways();
    std::printf(g_fail ? "test_idle_motion: FAILED\n" : "test_idle_motion: ok\n");
    return g_fail;
}
