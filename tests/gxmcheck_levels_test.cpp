// The detail levels with what they lack at the open edges (asset/mesh_brim.h), the way the game takes: from a pak through the
// asset layer into the renderer (engine/gfx/vita, unchanged, on gxmcheck). At each distance exactly the level's list and its brim
// is drawn, cut at the edge of the view or not, one by one, merged or instanced; the mesh takes little more memory than its
// payload, and all of it comes back.
#include "asset_test_util.h"

#include <cmath>
#include <common/pak_writer.h>

#include "asset/asset_shim.h"
#include "asset/mesh_brim.h"
#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "gfx/gfx_meshlod.h"
#include "mesh_brim_piece.h"
extern "C" {
#include "core/frame.h"
#include "core/jobs.h"
#include "gfx/gfx.h"
#include "gxc.h"
#include "platform/platform.h"
}

static const u64 kWall = 0x1001, kLeaves = 0x1002;
static OskDrawItem s_items[64];
static f32 s_world[64][12];
static OskDrawList s_list;

static void view_make(OskFrameView *v) { // from the origin to the north (+y), row-major
    std::memset(v, 0, sizeof *v);
    v->view[0] = 1.f, v->view[6] = 1.f, v->view[9] = -1.f, v->view[15] = 1.f;
    v->fov_y = 1.13f, v->z_near = 5.f, v->z_far = 100000.f;
    const f32 f = 1.f / std::tan(0.5f * v->fov_y), k = v->z_far / (v->z_near - v->z_far);
    v->proj[0] = f * 544.f / 960.f, v->proj[5] = f, v->proj[10] = k, v->proj[11] = k * v->z_near, v->proj[14] = -1.f;
    for (u32 i = 0; i < 4; i++)
        for (u32 j = 0; j < 4; j++)
            for (u32 l = 0; l < 4; l++) v->view_proj[i * 4 + j] += v->proj[i * 4 + l] * v->view[l * 4 + j];
    v->sun_dir[2] = 1.f;
    for (int i = 0; i < 3; i++) v->sun_color[i] = 1.f, v->ambient_color[i] = 0.3f;
    v->fog_near = 20000.f, v->fog_far = 50000.f, v->time_of_day = 12.f, v->interior = 1;
}

static void add(OskGpuMesh m, u32 subs, u8 pass, f32 x, f32 y, f32 z) {
    f32 *w = s_world[s_list.count / subs];
    std::memset(w, 0, sizeof s_world[0]);
    w[0] = w[5] = w[10] = 1.f, w[3] = x, w[7] = y, w[11] = z;
    for (u32 s = 0; s < subs; s++) {
        OskDrawItem *it = &s_items[s_list.count];
        std::memset(it, 0, sizeof *it);
        it->mesh = m, it->submesh = (u16)s, it->pass = pass, it->world = w;
        it->sort_key = (u64)pass << OSK_SORT_PASS_SHIFT | s_list.count++;
    }
}

static u32 render() { // the triangles drawn
    OskFrameView v;
    view_make(&v);
    osk_stream_pump(2000);
    osk_res_update();
    s_list.items = s_items, s_list.capacity = 64;
    osk_gfx_begin_frame();
    osk_gfx_submit(&v, &s_list);
    osk_gfx_end_frame();
    osk_frame_next();
    return osk_gfx_stats()->triangles;
}

static OskGpuMesh loaded(OskResMesh m) {
    for (int i = 0; i < 4000 && !osk_res_mesh_gpu(m); i++) {
        osk_stream_pump(2000);
        osk_res_update();
        oskshim_sleep_us(100);
    }
    CHECK(osk_res_mesh_gpu(m) != 0);
    return osk_res_mesh_gpu(m);
}

static u32 mesh_kb() {
    OskGfxAudit a;
    osk_gfx_audit(&a, 0);
    return a.mesh_kb_cdram + a.mesh_kb_main;
}

static void log_line(const char *s) {
    const char *e = std::strstr(s, "ERROR: ");
    if (e) gxc_note_renderer_error(e + 7);
}

int main() {
    const std::vector<u8> wall = make_piece(3), leaves = make_piece(2, false, OSK_MAT_ALPHA_TEST);
    OskMeshLevels *lv[2] = {osk_mesh_levels_build(wall.data(), (u32)wall.size()), osk_mesh_levels_build(leaves.data(), (u32)leaves.size())};
    CHECK(lv[0] && lv[1]);
    if (!lv[0] || !lv[1]) return 1;
    u32 tris[2][3] = {}, own = 0; // of the whole piece at full detail and at each level
    for (u32 k = 0; k < 2; k++)
        for (u32 l = 0; l < 3; l++)
            for (u32 s = 0; s < lv[k]->submeshes; s++)
                tris[k][l] += (l ? osk_mesh_levels_ranges(lv[k])[(l - 1) * lv[k]->submeshes + s].index_count : kPieceSquares * kPieceSquares * 6) / 3;
    const OskMeshHeader *h = (const OskMeshHeader *)wall.data();
    const OskMeshLodRange *r = osk_meshlod_ranges(osk_meshlod_table(h, (u32)wall.size()));
    for (u32 k = 0; k < 6; k++) own += r[k].index_count;
    CHECK(tris[0][0] > tris[0][1] && tris[0][1] > tris[0][2]);

    const std::string path = test_tmp_path("levels.osk");
    osk::PakWriter w;
    CHECK(w.open(path));
    w.add(kWall, OSK_ASSET_MESH, wall.data(), wall.size());
    w.add(kLeaves, OSK_ASSET_MESH, leaves.data(), leaves.size());
    w.finish();

    osk_platform_init();
    osk_jobs_init(2);
    static u64 frame_mem[(8u << 20) / 8u];
    osk_frame_init(frame_mem, sizeof frame_mem);
    GxcOptions o{};
    o.gpu_lag = -1;
    gxc_reset(&o);
    OskGfxConfig c{};
    c.vblank_interval = 1, c.log_fn = log_line;
    CHECK(osk_gfx_init(&c) == OSK_OK);
    CHECK(osk_pak_mount(path.c_str()) != nullptr);
    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    CHECK(osk_stream_init(&sc) == OSK_OK);
    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = osk_gfx_gpu_api();
    rc.max_resources = 16;
    CHECK(osk_res_init(&rc) == OSK_OK);

    const u32 none = render();
    for (int round = 0; round < 3; round++) {
        const u32 kb = mesh_kb();
        const OskResMesh m = osk_res_mesh_acquire(kWall, 100);
        const OskGpuMesh g = loaded(m);
        // the payload without its own levels and what lies behind them, and the new lists
        const u32 want = (u32)(h->index_offset + h->index_count * 2 + lv[0]->index_count * 2) >> 10, got = mesh_kb() - kb;
        CHECK(got <= want + 1 && got + 2 >= want && got < ((u32)wall.size() + (lv[0]->index_count - own) * 2) / 1024 + 1);
        const OskResMesh m2 = osk_res_mesh_acquire(kLeaves, 100);
        const OskGpuMesh g2 = loaded(m2);
        static const f32 k_far[3] = {620.f, 1500.f, 3500.f}; // full detail, level 1, level 2 (more than 2 pixels off nearer than that)
        for (int runs = 0; runs < 16; runs += 15) {
            osk_gfx_set_mesh_runs(runs);
            for (u32 l = 0; l < 3; l++) {
                s_list.count = 0;
                add(g, 3, OSK_PASS_OPAQUE, -480.f, k_far[l], -160.f);
                CHECK_EQ(render() - none, tris[0][l]);
                CHECK(!l || osk_gfx_extra_stats()->mesh_lod_draws[l - 1] == 3);
                s_list.count = 0;
                add(g2, 2, OSK_PASS_OPAQUE, -320.f, k_far[l], -160.f);
                CHECK_EQ(render() - none, tris[1][l]);
            }
            s_list.count = 0; // many of them: instanced
            for (u32 i = 0; i < 6; i++) add(g, 3, OSK_PASS_OPAQUE, -480.f, 3300.f + 30.f * (f32)i, -160.f);
            CHECK_EQ(render() - none, tris[0][2] * 6);
        }
        for (u32 l = 0; l < 3; l++) { // the view's edge goes through it: a part of it, and never something else
            s_list.count = 0;
            render(); // (an idle frame: after slow ones the renderer does not cut)
            add(g, 3, OSK_PASS_OPAQUE, k_far[l] * 1.1f - 480.f, k_far[l], -160.f);
            const u32 part = render() - none;
            CHECK(part && part < tris[0][l]);
            s_list.count = 0;
            add(g, 3, OSK_PASS_OPAQUE, k_far[l] * 3.f, k_far[l], -160.f);
            CHECK_EQ(render() - none, 0);
        }
        s_list.count = 0;
        add(g, 3, OSK_PASS_OPAQUE, -480.f, 3500.f, -160.f);
        render();
        osk_res_release(m), osk_res_release(m2); // the GPU still draws it
        osk_res_drop_cached();
        s_list.count = 0;
        for (int i = 0; i < 8; i++) render();
        CHECK_EQ(mesh_kb(), kb);
    }
    osk_res_shutdown();
    osk_stream_shutdown();
    osk_pak_unmount_all();
    osk_gfx_wait_frame(osk_gfx_frame_index() - 1u);
    osk_gfx_shutdown();
    gxc_check_leaks();
    if (gxc_faults_total()) gxc_summary(stderr);
    CHECK_EQ(gxc_faults_total(), 0);
    std::free(lv[0]), std::free(lv[1]);
    std::remove(path.c_str());
    std::printf("gxmcheck_levels_test: %d failures (triangles %u, %u, %u)\n", g_failures, tris[0][0], tris[0][1], tris[0][2]);
    return g_failures != 0;
}
