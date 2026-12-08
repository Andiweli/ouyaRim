// T-O1 host tests (synthetic data only): the occlusion buffer (engine/world/occlusion.c) never hides a box that is
// partly in front of or outside an occluder, and hides one fully behind it; the offline box builder
// (tools/oskc/occluder_build.cpp) finds validated boxes inside a closed mesh, none inside a mesh open on one side,
// keeps mirrored transforms front-facing and records contributors.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include <osk/mesh.h>
#include <osk/occluder.h>

extern "C" {
#include "core/math.h"
#include "world/occlusion.h"
}
#include "occluder_build.h"

static int g_failures;
#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            std::fprintf(stderr, "CHECK failed %s:%d: %s\n", __FILE__, __LINE__, #c); \
            g_failures++;                                                         \
        }                                                                         \
    } while (0)

static void view_proj(f32 out[16], OskVec3 eye, OskVec3 target) {
    OskMat4 P = osk_mat4_perspective(1.134f, 960.f / 544.f, 5.f, 100000.f);
    OskMat4 V = osk_mat4_look_at(eye, target, OskVec3{0.f, 0.f, 1.f});
    OskMat4 M;
    osk_mat4_mul(&M, &P, &V);
    std::memcpy(out, M.m, sizeof(f32) * 16);
}

static const f32 I34[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

static void test_buffer() {
    f32 vp[16];
    OskVec3 eye = {0.f, 0.f, 100.f};
    view_proj(vp, eye, OskVec3{0.f, 1000.f, 100.f});
    const f32 cam[3] = {eye.x, eye.y, eye.z};
    osk_occ_set_resolution(128, 72);
    osk_occ_begin(vp, cam, 5.f);
    // wall 800 wide, 20 deep, 600 tall at y = 500
    const f32 wmn[3] = {-400.f, 490.f, -200.f}, wmx[3] = {400.f, 510.f, 400.f};
    CHECK(osk_occ_add_box(I34, wmn, wmx) == 1);
    osk_occ_finish();
    { // small box well behind the wall: hidden
        const f32 mn[3] = {-50.f, 1500.f, 50.f}, mx[3] = {50.f, 1600.f, 150.f};
        CHECK(osk_occ_test_obb(I34, mn, mx) == 1);
    }
    { // same box in front of the wall: visible
        const f32 mn[3] = {-50.f, 200.f, 50.f}, mx[3] = {50.f, 300.f, 150.f};
        CHECK(osk_occ_test_obb(I34, mn, mx) == 0);
    }
    { // behind, but sticking out past the wall's side: visible
        const f32 mn[3] = {300.f, 1500.f, 50.f}, mx[3] = {1400.f, 1600.f, 150.f};
        CHECK(osk_occ_test_obb(I34, mn, mx) == 0);
    }
    { // touching the wall's back face (not strictly behind its nearest depth everywhere): visible
        const f32 mn[3] = {-50.f, 480.f, 50.f}, mx[3] = {50.f, 900.f, 150.f};
        CHECK(osk_occ_test_obb(I34, mn, mx) == 0);
    }
    { // behind the camera / straddling the near plane: visible
        const f32 mn[3] = {-50.f, -10.f, 50.f}, mx[3] = {50.f, 2000.f, 150.f};
        CHECK(osk_occ_test_obb(I34, mn, mx) == 0);
    }
    // camera inside an occluder box: the box is rejected
    osk_occ_begin(vp, cam, 5.f);
    const f32 imn[3] = {-100.f, -100.f, 0.f}, imx[3] = {100.f, 100.f, 200.f};
    CHECK(osk_occ_add_box(I34, imn, imx) == 0);
    osk_occ_finish();
    { // nothing rasterised: nothing hidden
        const f32 mn[3] = {-50.f, 1500.f, 50.f}, mx[3] = {50.f, 1600.f, 150.f};
        CHECK(osk_occ_test_obb(I34, mn, mx) == 0);
    }
}

// Axis-aligned cube of half size h, outward CCW faces; `skip_face` (0..5 = -x,+x,-y,+y,-z,+z, -1 none) left open.
static std::vector<u8> cube_mesh(f32 h, int skip_face) {
    static const int quads[6][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
    std::vector<u16> idx;
    for (int f = 0; f < 6; f++) {
        if (f == skip_face) continue;
        const int *q = quads[f];
        u16 t[6] = {(u16)q[0], (u16)q[1], (u16)q[2], (u16)q[0], (u16)q[2], (u16)q[3]};
        idx.insert(idx.end(), t, t + 6);
    }
    OskMeshHeader hd{};
    hd.magic = OSK_MESH_MAGIC;
    hd.version = OSK_MESH_VERSION;
    hd.vertex_format = OSK_VF_STATIC;
    hd.vertex_stride = 20;
    hd.submesh_count = 1;
    hd.material_count = 1;
    hd.vertex_count = 8;
    hd.index_count = (u32)idx.size();
    for (int i = 0; i < 3; i++) {
        hd.bounds_min[i] = -h;
        hd.bounds_max[i] = h;
        hd.pos_scale[i] = h / 32767.f;
    }
    hd.sphere[3] = h * 1.7321f;
    std::vector<u8> b(sizeof hd);
    auto pad = [&]() { while (b.size() & 15) b.push_back(0); };
    pad();
    hd.submesh_offset = (u32)b.size();
    OskSubmesh sm{};
    sm.vertex_count = 8;
    sm.index_count = (u32)idx.size();
    sm.sphere[3] = hd.sphere[3];
    b.insert(b.end(), (const u8 *)&sm, (const u8 *)&sm + sizeof sm);
    pad();
    hd.material_offset = (u32)b.size();
    OskMaterial mt{};
    mt.diffuse_key = 1;
    mt.shader_class = OSK_SHADER_LIT;
    mt.alpha = 1.f;
    mt.uv_scale[0] = mt.uv_scale[1] = 1.f;
    b.insert(b.end(), (const u8 *)&mt, (const u8 *)&mt + sizeof mt);
    pad();
    hd.vertex_offset = (u32)b.size();
    for (int v = 0; v < 8; v++) {
        u8 vb[20] = {};
        s16 q[4] = {(s16)((v & 1) ? 32767 : -32767), (s16)((v & 2) ? 32767 : -32767), (s16)((v & 4) ? 32767 : -32767), 0};
        std::memcpy(vb, q, sizeof q);
        b.insert(b.end(), vb, vb + 20);
    }
    pad();
    hd.index_offset = (u32)b.size();
    b.insert(b.end(), (const u8 *)idx.data(), (const u8 *)idx.data() + idx.size() * 2);
    pad();
    std::memcpy(b.data(), &hd, sizeof hd);
    return b;
}

static u32 build_cube(const std::vector<u8> &mesh, const f32 M[12], std::vector<occb::Box> &boxes) {
    occb::Params p;
    occb::default_params(&p);
    std::vector<occb::Tri> tris;
    occb::V3 mn = {1e30f, 1e30f, 1e30f}, mx = {-1e30f, -1e30f, -1e30f};
    CHECK(occb::add_mesh(mesh.data(), mesh.size(), M, 0, nullptr, nullptr, tris, &mn, &mx) > 0);
    occb::Info info;
    return occb::build(tris, mn, mx, 1, &p, boxes, &info);
}

static void test_builder() {
    const f32 h = 300.f;
    std::vector<occb::Box> boxes;
    // closed cube: boxes inside, valid for every camera height above the seal, contributor = the cube
    u32 n = build_cube(cube_mesh(h, -1), I34, boxes);
    CHECK(n >= 1);
    for (const auto &b : boxes) {
        for (int k = 0; k < 3; k++) {
            CHECK(b.min[k] >= -h + b.inset - 1e-3f);
            CHECK(b.max[k] <= h - b.inset + 1e-3f);
            CHECK(b.keep_min[k] <= b.min[k] && b.keep_max[k] >= b.max[k]);
        }
        CHECK(b.cam_z_max > 1e30f);
        CHECK(b.contrib.size() == 1 && b.contrib[0] == 0);
    }
    // mirrored transform: still front-facing from outside, same result
    const f32 mirror[12] = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    CHECK(build_cube(cube_mesh(h, -1), mirror, boxes) >= 1);
    // open on +x: every interior point is visible from cameras on that side
    CHECK(build_cube(cube_mesh(h, 1), I34, boxes) == 0);
    // inward-facing walls (inside-out cube): back faces do not occlude
    const f32 inside_out[12] = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    std::vector<occb::Tri> tris;
    occb::V3 mn = {1e30f, 1e30f, 1e30f}, mx = {-1e30f, -1e30f, -1e30f};
    std::vector<u8> cube = cube_mesh(h, -1);
    occb::add_mesh(cube.data(), cube.size(), inside_out, 0, nullptr, nullptr, tris, &mn, &mx);
    for (auto &t : tris) { // flip every triangle
        std::swap(t.b, t.c);
        t.n = {-t.n.x, -t.n.y, -t.n.z};
    }
    occb::Params p;
    occb::default_params(&p);
    occb::Info info;
    CHECK(occb::build(tris, mn, mx, 1, &p, boxes, &info) == 0);
}

int main() {
    test_buffer();
    test_builder();
    if (g_failures) {
        std::fprintf(stderr, "occlusion_test: %d failures\n", g_failures);
        return 1;
    }
    std::printf("occlusion_test: ok\n");
    return 0;
}
