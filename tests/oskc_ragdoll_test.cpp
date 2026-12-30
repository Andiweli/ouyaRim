// osk-ragdoll body shapes (tools/oskc/main_ragdoll.cpp): bhkTransformShape / bhkConvexTransformShape transforms are
// applied and every bhkListShape child counts. The tool's translation unit is included with its main() renamed.
#define main osk_ragdoll_main
#include "../tools/oskc/main_ragdoll.cpp"
#undef main

#include <cstdio>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_NEAR(a, b, e) CHECK(std::fabs((double)(a) - (double)(b)) <= (e))

namespace {
struct Blocks {
    NifBlockTable bt;
    std::vector<u8> d;
    s32 add(const std::string &type, const std::vector<u8> &body) {
        size_t ti = 0;
        while (ti < bt.type_names.size() && bt.type_names[ti] != type) ti++;
        if (ti == bt.type_names.size()) bt.type_names.push_back(type);
        bt.type_of.push_back((u16)ti);
        bt.offs.push_back(d.size());
        bt.sizes.push_back((u32)body.size());
        d.insert(d.end(), body.begin(), body.end());
        return (s32)bt.type_of.size() - 1;
    }
};
template <typename T> void put(std::vector<u8> &b, T v) { const u8 *p = (const u8 *)&v; b.insert(b.end(), p, p + sizeof v); }
std::vector<u8> sphere(f32 r) { std::vector<u8> b; put(b, (u32)0); put(b, r); return b; }
std::vector<u8> capsule(f32 r, const f32 a[3], const f32 c[3]) {
    std::vector<u8> b;
    put(b, (u32)0); put(b, r); put(b, (u32)0); put(b, (u32)0);
    for (int k = 0; k < 3; k++) put(b, a[k]);
    put(b, r);
    for (int k = 0; k < 3; k++) put(b, c[k]);
    put(b, r);
    return b;
}
// hkTransform column-major: rotation columns then translation (havok metres)
std::vector<u8> xform(s32 child, const f32 rot_cols[9], const f32 t[3]) {
    std::vector<u8> b;
    put(b, child); put(b, (u32)0); put(b, 0.f); put(b, (u32)0); put(b, (u32)0);
    for (int c = 0; c < 3; c++) { for (int k = 0; k < 3; k++) put(b, rot_cols[c * 3 + k]); put(b, 0.f); }
    for (int k = 0; k < 3; k++) put(b, t[k]);
    put(b, 1.f);
    return b;
}
std::vector<u8> list(const std::vector<s32> &ch) {
    std::vector<u8> b;
    put(b, (u32)ch.size());
    for (s32 c : ch) put(b, c);
    put(b, (u32)0);
    return b;
}
}  // namespace

int main() {
    const f32 I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    const f32 Rz[9] = {0, 1, 0, -1, 0, 0, 0, 0, 1};  // 90 degrees about Z: x -> y, y -> -x
    {  // a capsule along x under a transform: rotated onto y and moved by (0, 0, 1) m
        Blocks B;
        const f32 a[3] = {-0.5f, 0, 0}, c[3] = {0.5f, 0, 0}, t[3] = {0, 0, 1};
        s32 cap = B.add("bhkCapsuleShape", capsule(0.1f, a, c));
        s32 x = B.add("bhkConvexTransformShape", xform(cap, Rz, t));
        std::vector<Prim> prims;
        std::map<std::string, u32> odd;
        CHECK(collect(B.bt, B.d, x, Xf34(), 0, prims, odd) == 1);
        OskRagdollBody o{};
        fit_capsule(prims, true, o);
        CHECK_NEAR(o.radius, 0.1f * kUnit, 1e-3);
        CHECK_NEAR(o.a[0], 0, 1e-3); CHECK_NEAR(o.a[1], -0.5f * kUnit, 1e-3); CHECK_NEAR(o.a[2], kUnit, 1e-3);
        CHECK_NEAR(o.b[0], 0, 1e-3); CHECK_NEAR(o.b[1], 0.5f * kUnit, 1e-3); CHECK_NEAR(o.b[2], kUnit, 1e-3);
    }
    {  // a list of two spheres moved to x = -1 and x = +1: the capsule spans both
        Blocks B;
        s32 s0 = B.add("bhkSphereShape", sphere(0.1f));
        const f32 tl[3] = {-1, 0, 0}, tr[3] = {1, 0, 0};
        s32 x0 = B.add("bhkTransformShape", xform(s0, I, tl));
        s32 x1 = B.add("bhkTransformShape", xform(s0, I, tr));
        s32 l = B.add("bhkListShape", list({x0, x1}));
        std::vector<Prim> prims;
        std::map<std::string, u32> odd;
        CHECK(collect(B.bt, B.d, l, Xf34(), 0, prims, odd) == 0);
        CHECK(prims.size() == 2);
        OskRagdollBody o{};
        fit_capsule(prims, false, o);
        CHECK_NEAR(o.radius, 0.1f * kUnit, 1e-3);
        CHECK_NEAR(o.a[0], -kUnit, 1e-3); CHECK_NEAR(o.b[0], kUnit, 1e-3);
        CHECK_NEAR(o.a[1], 0, 1e-3); CHECK_NEAR(o.a[2], 0, 1e-3);
    }
    {  // nested transforms compose (parent applied after child)
        Blocks B;
        s32 s0 = B.add("bhkSphereShape", sphere(0.2f));
        const f32 t1[3] = {1, 0, 0}, t2[3] = {0, 0, 2};
        s32 inner = B.add("bhkConvexTransformShape", xform(s0, I, t1));
        s32 outer = B.add("bhkTransformShape", xform(inner, Rz, t2));
        std::vector<Prim> prims;
        std::map<std::string, u32> odd;
        CHECK(collect(B.bt, B.d, outer, Xf34(), 0, prims, odd) == 1);
        CHECK(prims.size() == 1);
        if (!prims.empty()) {
            CHECK_NEAR(prims[0].a[0], 0, 1e-3); CHECK_NEAR(prims[0].a[1], kUnit, 1e-3); CHECK_NEAR(prims[0].a[2], 2 * kUnit, 1e-3);
        }
    }
    {  // whose bones a placed body's pose is: a row to spare is fine, an older draugr's neck too, another body part is not
        const std::vector<u8> man = {2, 8, 9, 0, 1}, beast = {2, 8, 9, 0, 0, 0, 1};
        CHECK(pose_of({2, 8, 9, 0, 1}, man)); CHECK(pose_of({2, 8, 9, 0, 1, 0}, man)); CHECK(pose_of({2, 8, 9, 1, 1}, man));
        CHECK(!pose_of({2, 8, 9, 0}, man)); CHECK(!pose_of({2, 8, 8, 0, 1}, man)); CHECK(!pose_of({2, 8, 9, 0, 1, 3}, man));
        CHECK(pose_of({2, 8, 9, 0, 0, 0, 1, 0}, beast));
        CHECK(plain({0, 0})); CHECK(!plain(man));
    }
    {  // the turn of a row: x, then y, then z, each the other way round, as a reference's own
        const f32 z90[3] = {0, 0, 1.5707963f};
        f32 q[4];
        s16 s[3];
        turn_quat(z90, q);
        CHECK_NEAR(q[2], -0.70710678f, 1e-5); CHECK_NEAR(q[3], 0.70710678f, 1e-5);
        const f32 xy[3] = {1.5707963f, 1.5707963f, 0};
        turn_quat(xy, q);
        CHECK_NEAR(q[0], -0.5f, 1e-5); CHECK_NEAR(q[1], -0.5f, 1e-5); CHECK_NEAR(q[2], 0.5f, 1e-5); CHECK_NEAR(q[3], 0.5f, 1e-5);
        const f32 neg[4] = {0.6f, 0, 0, -0.8f};
        quat_pack(neg, s);
        CHECK(s[0] == -(s16)std::lround(0.6f * 32767.f) && !s[1] && !s[2]);
    }
    {  // a body thrown about has no pose
        std::vector<u8> x(kPoseRow * 2);
        PoseRows o{};
        CHECK(pose_rows(x.data(), x.size(), o)); CHECK(o.parts.size() == 2);
        const f32 far = 900.f;
        std::memcpy(x.data() + 4, &far, 4);
        CHECK(!pose_rows(x.data(), x.size(), o)); CHECK(!pose_rows(x.data(), 27, o)); CHECK(!pose_rows(x.data(), 0, o));
    }
    if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
    std::printf("oskc ragdoll tests ok\n");
    return 0;
}
