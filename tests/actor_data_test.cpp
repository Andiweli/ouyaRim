// engine/actor against converted data (records.osk ACHR/NPCA/ACTC, anims.osk, actors_npc.osk) with a mock GPU.
// Skips (exit 0) when the data directory is missing. Data: $OSK_DATA or $HOME/OpenSK-Vita-data/.
//   1. Riverwood: guards spawn, skeleton/meshes bind, palettes valid, one guard turns to face the player,
//      FaceGen head parts land on the head (the B4 "~120 unit offset" question), CPU-skinned capture PNG.
//   2. Whiterun market: 24-actor pool, every actor animated every frame -> HOST cost per actor (inline + jobs).
#include "asset_mock_gpu.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "oskview/png_io.h"

extern "C" {
#include "actor/actor.h"
#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "core/frame.h"
#include "core/jobs.h"
#include "core/profile.h"
#include "game/collision.h"
#include "platform/platform.h"
}
#include <osk/actors.h>
#include <osk/anim.h>
#include <osk/hash.h>
#include <osk/skin.h>
#include <osk/world.h>

static int g_fail = 0, g_checks = 0;
#undef CHECK
#define CHECK(c)                                                                          \
    do {                                                                                  \
        g_checks++;                                                                       \
        if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } \
    } while (0)

static std::string g_data;

static void make_view(OskFrameView &v, const f32 eye[3], const f32 at[3]) {
    std::memset(&v, 0, sizeof v);
    f32 f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    f32 l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (f32 &x : f) x /= l;
    f32 up[3] = {0, 0, 1};
    f32 r[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    for (f32 &x : r) x /= l;
    f32 u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    f32 V[16] = {r[0], r[1], r[2], -(r[0] * eye[0] + r[1] * eye[1] + r[2] * eye[2]),
                 u[0], u[1], u[2], -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]),
                 -f[0], -f[1], -f[2], (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]),
                 0, 0, 0, 1};
    f32 zn = 10.f, zf = 40000.f, ys = 1.f / std::tan(0.5f * 65.f * 3.14159265f / 180.f), xs = ys * 544.f / 960.f;
    f32 P[16] = {xs, 0, 0, 0, 0, ys, 0, 0, 0, 0, zf / (zn - zf), zn * zf / (zn - zf), 0, 0, -1, 0};
    std::memcpy(v.view, V, sizeof V);
    std::memcpy(v.proj, P, sizeof P);
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            f32 s = 0;
            for (int k = 0; k < 4; k++) s += P[i * 4 + k] * V[k * 4 + j];
            v.view_proj[i * 4 + j] = s;
        }
    std::memcpy(v.cam_pos, eye, 12);
    v.fov_y = 65.f * 3.14159265f / 180.f;
    v.z_near = zn;
    v.z_far = zf;
}

static void load_terrain(OskCollisionWorld *col, s32 gx0, s32 gx1, s32 gy0, s32 gy1) {
    std::vector<u8> buf;
    for (s32 gy = gy0; gy <= gy1; gy++)
        for (s32 gx = gx0; gx <= gx1; gx++) {
            OskPak *pak = nullptr;
            const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_TERRAIN, 0x3C, (u32)gx, (u32)gy), &pak);
            if (!e) continue;
            buf.resize(e->size);
            if (osk_pak_read_sync(pak, e, 0, buf.data(), e->size) == (s64)e->size) osk_collision_add_terrain(col, buf.data(), e->size);
        }
}

static u32 g_draws_bad = 0, g_draws_total = 0;
static void run_frames(int n, const OskFrameView &v, const f32 player[3], const OskCollisionWorld *col, OskDrawList *dl) {
    for (int f = 0; f < n; f++) {
        osk_frame_next();
        osk_stream_pump(20000);
        osk_res_update();
        osk_actors_update(&v, player, col, 1.f / 60.f);
        dl->items = (OskDrawItem *)osk_frame_alloc(sizeof(OskDrawItem) * 4096, 16);
        dl->capacity = 4096;
        dl->count = 0;
        osk_actors_build_draws(&v, dl);
        for (u32 i = 0; i < dl->count; i++) {
            g_draws_total++;
            const OskDrawItem &it = dl->items[i];
            if (!it.bones || !it.world || !it.mesh) { g_draws_bad++; continue; }
            for (int k = 0; k < 12; k++)
                if (!std::isfinite(it.bones[k]) || std::fabs(it.bones[k]) > 1e5f) { g_draws_bad++; break; }
        }
    }
}

// ---- CPU skinning of one actor's meshes (actor space), for the head-part check and the capture ----
struct SkinnedTri { f32 p[3][3]; f32 n[3]; u8 mesh; };

static bool read_payload(u64 key, std::vector<u8> &out) {
    OskPak *pak = nullptr;
    const OskPakEntry *e = osk_assets_find(key, &pak);
    if (!e) return false;
    out.resize(e->size);
    return osk_pak_read_sync(pak, e, 0, out.data(), e->size) == (s64)e->size;
}

// Skins every vertex of `mesh` with model matrices `model` (skeleton bones) using the same name binding as the
// runtime. Returns z range per submesh through zr (min,max pairs).
static void cpu_skin(const std::vector<u8> &P, const f32 *model, const OskActorInfo &ai, const char *skel_names_unused,
                     std::vector<SkinnedTri> &tris, u8 mesh_id, std::vector<std::pair<f32, f32>> &zr,
                     u16 (*bone_of)(const char *)) {
    (void)skel_names_unused;
    (void)ai;
    const OskMeshHeader *h = (const OskMeshHeader *)P.data();
    const OskSkinHeader *sh = (const OskSkinHeader *)(P.data() + h->reserved[0]);
    const OskSubmesh *sm = (const OskSubmesh *)(P.data() + h->submesh_offset);
    const OskSkinSubmesh *ss = (const OskSkinSubmesh *)(P.data() + sh->palette_offset);
    const u16 *pal = (const u16 *)(P.data() + sh->palette_index_offset);
    const u32 *names = (const u32 *)(P.data() + sh->bone_name_offset);
    const f32 *inv = (const f32 *)(P.data() + sh->inv_bind_offset);
    const u8 *vb = P.data() + h->vertex_offset;
    const u16 *ib = (const u16 *)(P.data() + h->index_offset);
    for (u32 s = 0; s < h->submesh_count; s++) {
        f32 zmin = 1e9f, zmax = -1e9f;
        std::vector<f32> M(ss[s].palette_count * 12);
        for (u32 j = 0; j < ss[s].palette_count; j++) {
            u32 b = pal[ss[s].palette_first + j];
            const f32 *A = model + 12 * bone_of((const char *)P.data() + names[b]);
            const f32 *B = inv + 12 * b;
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 4; c++)
                    M[j * 12 + r * 4 + c] = A[r * 4 + 0] * B[0 * 4 + c] + A[r * 4 + 1] * B[1 * 4 + c] + A[r * 4 + 2] * B[2 * 4 + c] +
                                            (c == 3 ? A[r * 4 + 3] : 0.f);
        }
        std::vector<f32> sp(sm[s].vertex_count * 3);
        for (u32 v = 0; v < sm[s].vertex_count; v++) {
            const u8 *vp = vb + (size_t)(sm[s].vertex_first + v) * 32;
            s16 q[3];
            std::memcpy(q, vp, 6);
            f32 p[3] = {q[0] * h->pos_scale[0] + h->pos_bias[0], q[1] * h->pos_scale[1] + h->pos_bias[1], q[2] * h->pos_scale[2] + h->pos_bias[2]};
            f32 o[3] = {0, 0, 0};
            for (int k = 0; k < 4; k++) {
                u8 bi = vp[24 + k], w = vp[28 + k];
                if (!w || bi >= ss[s].palette_count) continue;
                const f32 *m = &M[bi * 12];
                for (int r = 0; r < 3; r++) o[r] += (w / 255.f) * (m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3]);
            }
            std::memcpy(&sp[v * 3], o, 12);
            zmin = std::fmin(zmin, o[2]);
            zmax = std::fmax(zmax, o[2]);
        }
        zr.push_back({zmin, zmax});
        for (u32 i = 0; i + 2 < sm[s].index_count; i += 3) {
            SkinnedTri t;
            for (int k = 0; k < 3; k++) std::memcpy(t.p[k], &sp[ib[sm[s].index_first + i + k] * 3], 12);
            f32 e1[3], e2[3];
            for (int k = 0; k < 3; k++) { e1[k] = t.p[1][k] - t.p[0][k]; e2[k] = t.p[2][k] - t.p[0][k]; }
            t.n[0] = e1[1] * e2[2] - e1[2] * e2[1]; t.n[1] = e1[2] * e2[0] - e1[0] * e2[2]; t.n[2] = e1[0] * e2[1] - e1[1] * e2[0];
            f32 l = std::sqrt(t.n[0] * t.n[0] + t.n[1] * t.n[1] + t.n[2] * t.n[2]);
            if (l > 0) for (f32 &x : t.n) x /= l;
            t.mesh = (u8)(mesh_id * 3 + s); /* distinct colour per submesh */
            tris.push_back(t);
            (void)0;
        }
    }
}

// Skeleton name lookup for cpu_skin (same rule as the runtime: lowercase FNV-1a 32 through the OSKS lookup).
static const OskSkelHeader *g_skel_hdr;
static u16 bone_of(const char *name) {
    u32 hsh = osk_anim_name_hash(name);
    const OskSkelNameLookup *lk = (const OskSkelNameLookup *)((const u8 *)g_skel_hdr + g_skel_hdr->lookup_offset);
    for (u32 i = 0; i < g_skel_hdr->bone_count; i++)
        if (lk[i].hash == hsh) return lk[i].bone;
    return g_skel_hdr->root_bone;
}

// Orthographic front (-Y view: actor faces +Y, so look from +Y towards -Y) + side view, flat lambert, z-buffer.
static void render_png(const std::vector<SkinnedTri> &tris, const char *path) {
    const int W = 640, H = 480;
    std::vector<u8> rgb(W * H * 3, 40);
    std::vector<f32> zb(W * H, -1e9f);
    static const u8 pal[8][3] = {{200, 170, 140}, {120, 140, 200}, {140, 200, 120}, {220, 200, 90}, {200, 110, 110}, {150, 110, 200}, {90, 200, 200}, {230, 230, 230}};
    for (int view = 0; view < 2; view++) {
        int ox = view * (W / 2);
        for (const SkinnedTri &t : tris) {
            f32 sx[3], sy[3], sz[3];
            for (int k = 0; k < 3; k++) {
                f32 hx = view == 0 ? -t.p[k][0] : t.p[k][1]; // front: screen x = -X (actor's right on the left)
                f32 dep = view == 0 ? t.p[k][1] : t.p[k][0];
                sx[k] = ox + W / 4 + hx * 3.0f;
                sy[k] = H - 16 - t.p[k][2] * 3.0f;
                sz[k] = dep;
            }
            f32 nz = view == 0 ? t.n[1] : t.n[0];
            f32 shade = 0.35f + 0.65f * std::fabs(nz);
            int x0 = std::max(ox, (int)std::floor(std::min({sx[0], sx[1], sx[2]}))), x1 = std::min(ox + W / 2 - 1, (int)std::ceil(std::max({sx[0], sx[1], sx[2]})));
            int y0 = std::max(0, (int)std::floor(std::min({sy[0], sy[1], sy[2]}))), y1 = std::min(H - 1, (int)std::ceil(std::max({sy[0], sy[1], sy[2]})));
            f32 area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
            if (std::fabs(area) < 1e-6f) continue;
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    f32 px = x + .5f, py = y + .5f;
                    f32 w0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) / area;
                    f32 w1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) / area;
                    f32 w2 = 1 - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    f32 z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2];
                    if (z <= zb[y * W + x]) continue;
                    zb[y * W + x] = z;
                    for (int c = 0; c < 3; c++) rgb[(y * W + x) * 3 + c] = (u8)(pal[t.mesh & 7][c] * shade);
                }
        }
    }
    osk::png_write(path, W, H, rgb.data());
}

static int riverwood(OskCollisionWorld *col) {
    OskActorConfig ac;
    osk_actors_default_config(&ac);
    ac.data_root = g_data.c_str();
    CHECK(osk_actors_init(&ac) == OSK_OK);
    load_terrain(col, 3, 6, -13, -10);
    // Guards stand around (18500,-47200); the player stands next to GuardRiverwoodImperial01 (18592,-47104).
    f32 eye[3] = {18560.f, -47700.f, 300.f}, at[3] = {18560.f, -47150.f, -60.f};
    f32 player[3] = {18592.f + 150.f, -47104.f - 120.f, -160.f};
    OskFrameView v;
    make_view(v, eye, at);
    OskDrawList dl{};
    run_frames(600, v, player, col, &dl);
    const OskActorStats *st = osk_actors_stats();
    std::printf("riverwood: placements %u active %u visible %u animated %u meshes ready %u pending %u draws %u palette bones %u "
                "skin slots %u no-skeleton %u\n",
                st->placements_world, st->active, st->visible, st->animated, st->meshes_resident, st->meshes_pending, st->draws,
                st->palette_bones, st->skin_cache_used, st->spawn_rejected_no_skeleton);
    CHECK(st->active >= 3);
    CHECK(st->draws > 0);
    CHECK(st->meshes_pending == 0 && st->meshes_resident >= 3 * st->active);
    CHECK(g_draws_total > 0 && g_draws_bad == 0);

    int faced = 0, checked_heads = 0;
    std::string skel_buf;
    for (u32 i = 0; i < ac.max_actors; i++) {
        OskActorInfo ai;
        if (!osk_actors_debug_info(i, &ai)) continue;
        std::printf("  actor %08X npc %08X pos %.0f %.0f %.0f heading %.2f scale %.2f mode %u meshes ready %u failed %u of %u\n", ai.ref_id,
                    ai.npc_id, ai.pos[0], ai.pos[1], ai.pos[2], ai.heading, ai.scale, ai.mode, ai.meshes_ready, ai.meshes_failed, ai.mesh_count);
        CHECK(ai.model != nullptr && ai.meshes_ready + ai.meshes_failed == ai.mesh_count && ai.meshes_ready >= 3);
        if (ai.mode == 2) {
            f32 want = std::atan2(player[0] - ai.pos[0], player[1] - ai.pos[1]);
            f32 d = std::fabs(std::remainder(want - ai.heading, 6.2831853f));
            std::printf("    faces player: heading error %.3f rad\n", d);
            CHECK(d < 0.1f);
            faced++;
        }
        // Head-part check: CPU-skin every mesh in the current pose; FaceGen parts must sit on the head.
        const OskRecNpcLook *L = nullptr;
        std::vector<u8> npca, achr, skel;
        if (!read_payload(osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, OSK_FOURCC('N', 'P', 'C', 'A'), 0), npca)) continue;
        L = (const OskRecNpcLook *)osk_rec_find(npca.data(), ai.npc_id);
        if (!L || !(L->flags & OSK_LOOK_F_FACEGEN) || ai.bone_count != 99) continue;
        if (!read_payload(L->skeleton_hkx_key, skel)) continue;
        g_skel_hdr = (const OskSkelHeader *)skel.data();
        const u32 *ml = osk_rec_list(npca.data(), L->meshes, 4);
        std::vector<SkinnedTri> tris;
        f32 body_top = -1e9f, head_min = 1e9f, head_max = -1e9f;
        for (u32 m = 0; m < L->meshes.count; m++) {
            std::vector<u8> P;
            if (!read_payload((u64)ml[m * 4] | ((u64)ml[m * 4 + 1] << 32), P)) continue;
            std::vector<std::pair<f32, f32>> zr;
            bool face = m == L->meshes.count - 1;
            size_t t0 = tris.size();
            cpu_skin(P, ai.model, ai, nullptr, tris, (u8)m, zr, bone_of);
            if ((ml[m * 4 + 2] & 0x1u) && !face) tris.resize(t0); /* helmet hides the face: drop it from the capture */
            for (size_t s = 0; s < zr.size(); s++) {
                if (face) { head_min = std::fmin(head_min, zr[s].first); head_max = std::fmax(head_max, zr[s].second); }
                else body_top = std::fmax(body_top, zr[s].second);
                if (face) std::printf("    facegen submesh %zu skinned z %.1f .. %.1f\n", s, zr[s].first, zr[s].second);
            }
        }
        std::printf("    body top z %.1f, facegen z %.1f .. %.1f (actor space, before scale %.2f)\n", body_top, head_min, head_max, ai.scale);
        // Every FaceGen submesh (head, hair, eyes, brows, mouth) within the head band [95, 140] and above the neck.
        CHECK(head_min > 95.f && head_max < 140.f);
        checked_heads++;
        if (checked_heads == 1) {
            char path[512];
            std::snprintf(path, sizeof path, "%scaptures/f3_actor_%08x_cpu_skinned.png", g_data.c_str(), ai.ref_id);
            render_png(tris, path);
            std::printf("    capture %s (%zu triangles)\n", path, tris.size());
        }
    }
    CHECK(faced >= 1);
    CHECK(checked_heads >= 1);
    osk_actors_shutdown();
    return 0;
}

static void whiterun_bench(int workers) {
    OskActorConfig ac;
    osk_actors_default_config(&ac);
    ac.data_root = g_data.c_str();
    ac.world_form_id = 0x1A26F;
    ac.max_actors = 24;
    ac.lod_dist[0] = ac.lod_dist[1] = ac.lod_dist[2] = 1e9f; /* worst case: every visible actor every frame */
    ac.jobs_per_update = workers ? 4 : 0;
    CHECK(osk_actors_init(&ac) == OSK_OK);
    f32 eye[3] = {26500.f, 400.f, -900.f}, at[3] = {26500.f, 1600.f, -1450.f};
    OskFrameView v;
    make_view(v, eye, at);
    v.view_proj[0] *= 0.25f; /* very wide frustum so the whole pool is visible */
    v.view_proj[1] *= 0.25f;
    v.view_proj[2] *= 0.25f;
    v.view_proj[3] *= 0.25f;
    OskDrawList dl{};
    run_frames(240, v, nullptr, nullptr, &dl); /* stream in */
    u64 upd = 0, anim = 0, build = 0, animated = 0, bones = 0;
    const int N = 600;
    for (int f = 0; f < N; f++) {
        run_frames(1, v, nullptr, nullptr, &dl);
        const OskActorStats *st = osk_actors_stats();
        upd += st->update_us;
        anim += st->anim_us;
        build += st->build_us;
        animated += st->animated;
        bones += st->palette_bones;
    }
    const OskActorStats *st = osk_actors_stats();
    std::printf("whiterun HOST (%s): active %u visible %u draws/frame %u palette bones/frame %llu | per frame: update %.1f us (anim+palette jobs %.1f us), "
                "build_draws %.1f us | per animated actor: %.0f ns (pose 1-2 clips + %u-bone matrices + palettes)\n",
                workers ? "4 jobs on 2 workers" : "inline, 1 thread", st->active, st->visible, st->draws,
                (unsigned long long)(bones / N), (double)upd / N, (double)anim / N, (double)build / N,
                animated ? (double)anim * 1000.0 / (double)animated : 0.0, 99u);
    CHECK(st->active == 24);
    osk_actors_shutdown();
}

int main() {
    const char *env = std::getenv("OSK_DATA");
    g_data = env ? env : (std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/OpenSK-Vita-data/");
    if (!g_data.empty() && g_data.back() != '/') g_data += '/';
    struct stat sb;
    if (stat((g_data + "records.osk").c_str(), &sb) != 0 || stat((g_data + "actors_npc.osk").c_str(), &sb) != 0) {
        std::printf("test_actor_data: SKIP (no converted data in %s)\n", g_data.c_str());
        return 0;
    }
    osk_platform_init();
    std::vector<u8> fmem(16u << 20);
    osk_frame_init(fmem.data(), fmem.size());
    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    if (osk_stream_init(&sc) != OSK_OK) return 1;
    MockGpu gpu;
    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = &gpu.api;
    rc.budget[OSK_RES_MESH] = 96u << 20;
    rc.budget[OSK_RES_TEXTURE] = 16u << 20;
    rc.budget[OSK_RES_TERRAIN] = 1u << 20;
    rc.tex_wait_frames = 1;
    if (osk_res_init(&rc) != OSK_OK) return 1;
    osk_pak_mount((g_data + "world_tamriel.osk").c_str());
    OskCollisionConfig cc = {16, 1024, 4096};
    std::vector<u8> cmem(osk_collision_world_size(&cc));
    OskCollisionWorld *col = osk_collision_world_init(cmem.data(), cmem.size(), &cc);
    osk_collision_set_exterior(col, 1);

    riverwood(col);
    whiterun_bench(0);
    osk_jobs_init(2);
    whiterun_bench(1);
    osk_jobs_shutdown();

    osk_res_shutdown();
    osk_stream_shutdown();
    osk_pak_unmount_all();
    osk_frame_shutdown();
    std::printf("test_actor_data: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
