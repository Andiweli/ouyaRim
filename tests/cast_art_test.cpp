// What a spell's model in the hand plays (app/cast_art.h): the order the game's behaviour graphs have the states in.
extern "C" {
#include "app/cast_art.h"
#include "world/billboard.h"
}

#include <cstdio>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)
#define CHECK_EQ(a, b) CHECK((a) == (b))
#define CHECK_NEAR(a, b, e) CHECK(fabsf((a) - (b)) < (e))

namespace {
struct Model {
    std::vector<u32> buf;
    OskCastTable t;
    OskCastPlay p{};
    Model(u32 graph, const std::vector<u32> &states, f32 len = 0.5f) {
        OskCastHeader h{};
        h.magic = OSK_CASTART_MAGIC, h.version = OSK_CASTART_VERSION;
        OskCastModel m{7, 0, 0, (u16)states.size(), 1, graph};
        std::vector<OskCastClip> c;
        std::vector<OskCastCurve> v;
        for (u32 s : states) {
            const bool loops = s == OSK_CAST_IDLE || s == OSK_CAST_READY || s == OSK_CAST_IDLE_STAFF;
            c.push_back({s, 100 + s, loops ? 0u : 2u, 1.f, 0.f, len, (u32)v.size(), 0});
            v.push_back({0, s == OSK_CAST_CHARGE ? 3u : 0u});
        }
        const OskCastPart part{16, {0, 0, 0, 1}};
        OskCastKey k[3] = {};
        k[0].m[0] = k[0].m[5] = k[0].m[10] = 1.f;
        k[1] = k[0], k[1].t = 0.2f, k[1].m[0] = k[1].m[5] = k[1].m[10] = 3.f, k[1].at[2] = 4.f;
        k[2].t = 0.4f; // not seen from there
        std::vector<u8> b(sizeof h);
        auto put = [&](const void *d, u32 n, size_t size, u32 &count, u32 &off) {
            while (b.size() & 15u) b.push_back(0);
            count = n, off = (u32)b.size();
            b.insert(b.end(), (const u8 *)d, (const u8 *)d + n * size);
        };
        put(&m, 1, sizeof m, h.model_count, h.model_offset), put(c.data(), (u32)c.size(), sizeof c[0], h.clip_count, h.clip_offset);
        put(&part, 1, sizeof part, h.part_count, h.part_offset), put(v.data(), (u32)v.size(), sizeof v[0], h.curve_count, h.curve_offset);
        put(k, 3, sizeof k[0], h.key_count, h.key_offset);
        memcpy(b.data(), &h, sizeof h);
        buf.resize((b.size() + 3) / 4);
        memcpy(buf.data(), b.data(), b.size());
        CHECK(osk_cast_table(&t, buf.data(), (u32)b.size()) == 1);
        p.m = osk_cast_model(&t, 7);
        CHECK(p.m != nullptr);
        CHECK(osk_cast_model(&t, 8) == nullptr);
    }
    u32 go(u32 what, f32 seconds, int fired = 0) {
        for (f32 x = 0.f; x < seconds; x += 0.1f, fired = 0) osk_cast_step(&t, &p, what, fired, 0.1f);
        return p.clip->state;
    }
};
const std::vector<u32> kAll = {OSK_CAST_INTRO, OSK_CAST_IDLE, OSK_CAST_CHARGE, OSK_CAST_READY, OSK_CAST_CAST, OSK_CAST_CAST_CON, OSK_CAST_IDLE_STAFF};
}

static void cast_with_intro() {
    Model a(OSK_CAST_GRAPH_INTRO, kAll);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f), (u32)OSK_CAST_INTRO);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 1.f), (u32)OSK_CAST_IDLE);
    CHECK_EQ(a.go(OSK_CAST_DO_CHARGE, 0.05f), (u32)OSK_CAST_CHARGE);
    CHECK_EQ(a.go(OSK_CAST_DO_READY, 0.05f), (u32)OSK_CAST_READY);
    CHECK_EQ(a.go(OSK_CAST_DO_READY, 2.f), (u32)OSK_CAST_READY);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f, 1), (u32)OSK_CAST_CAST);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.25f), (u32)OSK_CAST_CAST);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.35f), (u32)OSK_CAST_IDLE);
    CHECK_EQ(a.go(OSK_CAST_DO_CHARGE, 0.25f), (u32)OSK_CAST_CHARGE); // let go too early
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f), (u32)OSK_CAST_IDLE);
    CHECK_EQ(a.go(OSK_CAST_DO_STREAM, 0.05f), (u32)OSK_CAST_CAST_CON);
    CHECK_EQ(a.go(OSK_CAST_DO_STREAM, 1.f), (u32)OSK_CAST_READY);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f), (u32)OSK_CAST_IDLE);
    CHECK_EQ(a.go(OSK_CAST_DO_REST, 3.f), (u32)OSK_CAST_IDLE_STAFF);
}
static void cast_basic() {
    Model a(OSK_CAST_GRAPH_BASIC, {OSK_CAST_INTRO, OSK_CAST_IDLE, OSK_CAST_CHARGE, OSK_CAST_READY, OSK_CAST_CAST});
    a.go(OSK_CAST_DO_HOLD, 1.f);
    CHECK_EQ(a.go(OSK_CAST_DO_STREAM, 0.05f), (u32)OSK_CAST_READY);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f), (u32)OSK_CAST_INTRO);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 1.f), (u32)OSK_CAST_IDLE);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f, 1), (u32)OSK_CAST_CAST);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.55f), (u32)OSK_CAST_INTRO);
}
static void cast_for_both_hands() {
    Model a(OSK_CAST_GRAPH_RITUAL, {OSK_CAST_INTRO, OSK_CAST_IDLE, OSK_CAST_CHARGE, OSK_CAST_READY_TRANS, OSK_CAST_READY, OSK_CAST_CAST});
    a.go(OSK_CAST_DO_HOLD, 1.f);
    CHECK_EQ(a.go(OSK_CAST_DO_CHARGE, 0.35f), (u32)OSK_CAST_CHARGE);
    CHECK_EQ(a.go(OSK_CAST_DO_READY, 0.05f), (u32)OSK_CAST_READY_TRANS);
    CHECK_EQ(a.go(OSK_CAST_DO_READY, 1.f), (u32)OSK_CAST_READY);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f, 1), (u32)OSK_CAST_CAST);
}
static void cast_ward() {
    Model a(OSK_CAST_GRAPH_WARD, {OSK_CAST_IDLE, OSK_CAST_CAST, OSK_CAST_WARD_START, OSK_CAST_WARD_END});
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 1.f), (u32)OSK_CAST_IDLE);
    CHECK_EQ(a.go(OSK_CAST_DO_STREAM, 0.05f), (u32)OSK_CAST_WARD_START);
    CHECK_EQ(a.go(OSK_CAST_DO_STREAM, 3.f), (u32)OSK_CAST_CAST);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f), (u32)OSK_CAST_WARD_END);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 1.f), (u32)OSK_CAST_IDLE);
}
static void cast_begin_loop_end() {
    Model a(OSK_CAST_GRAPH_LOOP, {OSK_CAST_BEGIN, OSK_CAST_LOOP, OSK_CAST_END});
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.05f), (u32)OSK_CAST_BEGIN);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 2.f), (u32)OSK_CAST_LOOP);
    CHECK_EQ(a.go(OSK_CAST_DO_END, 0.05f), (u32)OSK_CAST_END);
    CHECK(!osk_cast_ended(&a.p));
    CHECK_EQ(a.go(OSK_CAST_DO_END, 1.f), (u32)OSK_CAST_END);
    CHECK(osk_cast_ended(&a.p));
}
static void explosion_plays_once() {
    Model a(OSK_CAST_GRAPH_ONCE, {OSK_CAST_BEGIN});
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 0.25f), (u32)OSK_CAST_BEGIN);
    CHECK_NEAR(a.p.t, 0.3f, 0.11f);
    CHECK_EQ(a.go(OSK_CAST_DO_HOLD, 3.f), (u32)OSK_CAST_BEGIN); // stays at its end
    CHECK(osk_cast_ended(&a.p));
}
static void cast_parts_move() {
    Model a(OSK_CAST_GRAPH_INTRO, kAll);
    f32 m[12], at[3];
    a.go(OSK_CAST_DO_HOLD, 1.f);
    CHECK_EQ(osk_cast_part(&a.t, &a.p, 0, m, at), 1);
    CHECK_NEAR(m[0], 1.f, 1e-6f);
    osk_cast_step(&a.t, &a.p, OSK_CAST_DO_CHARGE, 0, 0.1f);
    a.p.t = 0.1f; // half way
    CHECK_EQ(osk_cast_part(&a.t, &a.p, 0, m, at), 1);
    CHECK_NEAR(m[5], 2.f, 1e-5f);
    CHECK_NEAR(at[2], 2.f, 1e-5f);
    a.p.t = 0.3f; // what goes away stays as it is until then
    CHECK_EQ(osk_cast_part(&a.t, &a.p, 0, m, at), 1);
    CHECK_NEAR(m[5], 3.f, 1e-5f);
    a.p.t = 0.45f;
    CHECK_EQ(osk_cast_part(&a.t, &a.p, 0, m, at), 0);
}

/* Where a card's middle, right and top points go. The camera at 0 looks along +Y, right +X, up +Z. */
static void card(u8 mode, const f32 at[3], f32 facing[3], f32 up[3]) {
    OskMeshBillboard b{};
    b.mode = mode == 1 || mode == 5 ? OSK_BILLBOARD_UP : OSK_BILLBOARD_FACE, b.nif_mode = mode;
    b.facing[mode == 5 ? 1 : 2] = 1.f, b.up[mode == 5 ? 2 : 1] = 1.f;
    const f32 world[12] = {0, 0, 1, at[0], 1, 0, 0, at[1], 0, 1, 0, at[2]}, cam[3] = {0, 0, 0}; /* Z along +X, Y upright */
    f32 view[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1}, o[12];
    osk_billboard_world(o, world, &b, cam, view);
    for (int i = 0; i < 3; i++) {
        facing[i] = o[i * 4] * b.facing[0] + o[i * 4 + 1] * b.facing[1] + o[i * 4 + 2] * b.facing[2];
        up[i] = o[i * 4] * b.up[0] + o[i * 4 + 1] * b.up[1] + o[i * 4 + 2] * b.up[2];
        CHECK_NEAR(o[i * 4 + 3], at[i], 1e-4f);
    }
}
static void cards_face_the_camera() {
    const f32 below[3] = {0, 0, -40.f}, beside[3] = {30.f, 40.f, -50.f};
    f32 f[3], u[3];
    for (u8 mode : {0, 2}) { /* parallel to the screen wherever they are */
        card(mode, below, f, u);
        CHECK_NEAR(f[1], -1.f, 1e-5f); CHECK_NEAR(u[2], 1.f, 1e-5f);
        card(mode, beside, f, u);
        CHECK_NEAR(f[1], -1.f, 1e-5f); CHECK_NEAR(u[2], 1.f, 1e-5f);
    }
    for (u8 mode : {3, 4}) { /* to its place */
        card(mode, beside, f, u);
        CHECK_NEAR(f[0], -30.f / 70.71f, 1e-3f); CHECK_NEAR(f[1], -40.f / 70.71f, 1e-3f); CHECK_NEAR(f[2], 50.f / 70.71f, 1e-3f);
        CHECK(u[2] > 0.6f);
    }
    for (u8 mode : {1, 5}) { /* and upright */
        card(mode, beside, f, u);
        CHECK_NEAR(f[0], -0.6f, 1e-4f); CHECK_NEAR(f[1], -0.8f, 1e-4f); CHECK_NEAR(u[2], 1.f, 1e-5f);
    }
}

int main() {
    cast_with_intro(), cast_basic(), cast_for_both_hands(), cast_ward(), cast_begin_loop_end(), explosion_plays_once(), cast_parts_move(), cards_face_the_camera();
    std::printf(g_fail ? "test_cast_art: FAILED\n" : "test_cast_art: ok\n");
    return g_fail;
}
