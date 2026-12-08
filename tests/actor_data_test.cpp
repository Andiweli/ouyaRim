// engine/actor against converted data (records.osk ACHR/NPCA/ACTC, anims.osk, actors_npc.osk) with a mock GPU.
// Skips (exit 0) when the data directory is missing. Data: $OSK_DATA or $HOME/OpenSK-Vita-data/.
//   1. Riverwood: guards spawn, skeleton/meshes bind, palettes valid, one guard turns to face the player,
//      FaceGen head parts land on the head (the B4 "~120 unit offset" question), CPU-skinned capture PNG.
//   2. Whiterun market: 24-actor pool, every actor animated every frame -> HOST cost per actor (inline + jobs).
#include "asset_mock_gpu.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <vector>
#include <unistd.h>

#include "oskview/png_io.h"

extern "C" {
#include "actor/actor.h"
#include "actor/nav.h"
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

static u32 g_draws_bad = 0, g_draws_total = 0, g_draws_rigid = 0;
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
            if (!it.world || !it.mesh) { g_draws_bad++; continue; }
            if (!it.bones) { g_draws_rigid++; continue; } /* F4: rigid attachment (weapon / shield) */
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
    CHECK(st->meshes_pending == 0 && st->meshes_resident >= st->active); // creatures (F4) have a single skinned mesh
    CHECK(g_draws_total > 0 && g_draws_bad == 0);

    int faced = 0, checked_heads = 0;
    std::string skel_buf;
    for (u32 i = 0; i < ac.max_actors; i++) {
        OskActorInfo ai;
        if (!osk_actors_debug_info(i, &ai)) continue;
        std::printf("  actor %08X npc %08X pos %.0f %.0f %.0f heading %.2f scale %.2f mode %u meshes ready %u failed %u of %u\n", ai.ref_id,
                    ai.npc_id, ai.pos[0], ai.pos[1], ai.pos[2], ai.heading, ai.scale, ai.mode, ai.meshes_ready, ai.meshes_failed, ai.mesh_count);
        // humans: body/hands/feet/head; creatures (F4): one mesh. Offscreen actors have no pose yet (model NULL).
        CHECK(ai.meshes_ready + ai.meshes_failed == ai.mesh_count && ai.meshes_ready >= (ai.bone_count == 99 ? 3u : 1u));
        CHECK(ai.model != nullptr || ai.bone_count != 99);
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
            if (!(((const OskMeshHeader *)P.data())->flags & OSK_MESH_F_SKINNED)) continue; /* shield: static (F4 rigid) */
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

// ---- F4: Riverwood schedules (AI packages): townsfolk outside by day, inside at night, inn in the evening ----
struct Who { const char *name; u32 ref; };
static const Who kTown[] = {{"Alvor", 0x13482}, {"Sigrid", 0x13483}, {"Gerdur", 0x13489}, {"Hod", 0x1348A},
                            {"Faendal", 0x1348C}, {"Sven", 0x13491}};
static const char *kProcName[] = {"none", "sandbox", "travel", "sleep", "eat", "sit", "idle marker", "patrol", "wander",
                                  "follow", "escort", "wait", "other"};

static void print_town(const char *when) {
    std::printf("  %s:\n", when);
    for (const Who &w : kTown) {
        OskActorSimInfo si;
        if (!osk_actors_sim_info(w.ref, &si)) { std::printf("    %-8s no schedule\n", w.name); continue; }
        std::printf("    %-8s %s %08X pos %.0f %.0f %.0f package %08X (%s)%s\n", w.name, si.world ? "world" : "cell ",
                    si.world ? si.world : si.cell, si.pos[0], si.pos[1], si.pos[2], si.package, kProcName[si.proc % 13],
                    si.loaded ? " [loaded]" : "");
    }
}

static int count_loaded_scheduled(int print) {
    int n = 0;
    for (u32 i = 0; i < 64; i++) {
        OskActorInfo ai;
        if (!osk_actors_debug_info(i, &ai) || !ai.package) continue;
        n++;
        if (print)
            std::printf("    loaded %08X package %08X mode %u speed %.0f walk %.2f run %.2f turn %.2f attach %u\n", ai.ref_id,
                        ai.package, ai.mode, ai.speed, ai.walk_w, ai.run_w, ai.turn_w, ai.attach_count);
    }
    return n;
}

// F5: navmesh cells stream on the IO thread: give it wall time (the frame loop itself does not sleep).
static void wait_nav(int ms) {
    for (int i = 0; i < ms && (osk_nav_stats()->cells_pending || i < 20); i++) { osk_stream_pump(20000); usleep(1000); }
}

static const char *kFurnName[] = {"other", "chair", "bench", "bed", "bedroll", "lean", "forge", "anvil", "grindstone", "chop",
                                  "tanning", "cook", "alchemy", "enchant", "workbench"};
static int g_furn_seen[16];
// F5: actors using furniture right now (state 3 entering .. 5 leaving); prints them.
static int count_furniture(const char *when) {
    int n = 0;
    std::printf("  furniture %s:", when);
    for (u32 i = 0; i < 64; i++) {
        OskActorInfo ai;
        if (!osk_actors_debug_info(i, &ai) || ai.furn_state < 3) continue;
        n++;
        g_furn_seen[ai.furn_kind & 15]++;
        std::printf(" %08X:%s(%u)@%.0f,%.0f,%.0f", ai.ref_id, kFurnName[ai.furn_kind % 15], ai.furn_state, ai.pos[0], ai.pos[1], ai.pos[2]);
    }
    std::printf("  -> %d\n", n);
    return n;
}

static u32 g_events = 0, g_foot = 0;
static void on_event(void *, u32, const char *ev, const f32 *) {
    g_events++;
    if (std::strncmp(ev, "Foot", 4) == 0 || std::strstr(ev, "FootStep") || std::strstr(ev, "Footstep")) g_foot++;
}

static void riverwood_schedules(OskCollisionWorld *col) {
    OskActorConfig ac;
    osk_actors_default_config(&ac);
    ac.data_root = g_data.c_str();
    CHECK(osk_actors_init(&ac) == OSK_OK);
    const OskActorStats *st = osk_actors_stats();
    if (!st->sched_actors) { std::printf("riverwood schedules: SKIP (actor_records.osk has no ASCH table)\n"); osk_actors_shutdown(); return; }
    osk_actors_set_event_callback(on_event, nullptr);
    load_terrain(col, 3, 6, -13, -10);
    // Camera on the Riverwood main street looking north-east (forge, Sleeping Giant, Riverwood Trader).
    f32 eye[3] = {19800.f, -46200.f, 250.f}, at[3] = {21000.f, -45200.f, -60.f};
    f32 player[3] = {19800.f, -46200.f, -100.f};
    OskFrameView v;
    make_view(v, eye, at);
    OskDrawList dl{};

    osk_actors_set_game_time(12.f, 0);
    run_frames(2, v, player, col, &dl); // first update evaluates every schedule
    print_town("12:00 (after the first evaluation)");
    OskActorSimInfo si;
    CHECK(osk_actors_sim_info(0x13482, &si) && si.world == 0x3C && si.package == 0x1CB07); // Alvor: AlvorWork8x12 (forge)
    CHECK(osk_actors_sim_info(0x13483, &si) && si.world == 0x3C);                           // Sigrid: garden / sweep
    CHECK(osk_actors_sim_info(0x13489, &si) && si.cell == 0x133C7);                         // Gerdur: GerdurEatHome12x1
    CHECK(osk_actors_sim_info(0x1348A, &si) && si.world == 0x3C);                           // Hod: sawmill sandbox
    CHECK(osk_actors_sim_info(0x1348C, &si) && si.world == 0x3C);                           // Faendal: FaendalWork7x12
    CHECK(osk_actors_sim_info(0x13491, &si) && si.cell == 0x133C6);                         // Sven: plays at the inn
    for (int k = 0; k < 6; k++) { run_frames(100, v, player, col, &dl); wait_nav(200); }
    run_frames(1200, v, player, col, &dl); // 20 s: walk to furniture, enter
    int noon_furn = count_furniture("riverwood 12:00 after 30 s");
    {
        const OskActorStats *as = osk_actors_stats();
        std::printf("riverwood 12:00 nav: requests %u paths %u failed %u, furniture picks %u entered %u, nav update %u us, "
                    "%u cells resident\n", as->nav_requests, as->nav_paths, as->nav_failed, as->furn_picks, as->furn_entered,
                    as->nav_us, osk_nav_stats()->cells_loaded);
        CHECK(as->nav_paths > 0 && osk_nav_stats()->cells_loaded >= 9);
        CHECK(as->furn_picks > 0);
    }
    (void)noon_furn;
    std::printf("riverwood 12:00: active %u (scheduled loaded %u of %u) visible %u draws %u (rigid %u) events %u (footsteps %u) "
                "sim %u us update %u us\n", st->active, st->sched_loaded, st->sched_actors, st->visible, st->draws, st->attachments,
                g_events, g_foot, st->sim_us, st->update_us);
    int day_loaded = count_loaded_scheduled(1);
    CHECK(day_loaded >= 3); // Alvor, Sigrid, Hod, Faendal are outside within the spawn radius
    CHECK(g_draws_bad == 0);
    print_town("12:00 after 10 s");

    // Night: 23:30 -> everyone heads home (AlvorTavernPackage ended at 23:00; DefaultSandboxHomeowner remains).
    u32 tr0 = st->sched_transitions;
    osk_actors_set_game_time(23.5f, 0);
    u64 t0 = osk_time_us();
    run_frames(1, v, player, col, &dl);
    u64 jump_us = osk_time_us() - t0;
    u32 jump_sim = st->sim_us;
    for (int k = 0; k < 9; k++) { // 15 s: loaded actors walk to their door or vanish out of view
        run_frames(100, v, player, col, &dl);
        for (u32 i = 0; i < 64; i++) {
            OskActorInfo ai;
            if (osk_actors_debug_info(i, &ai) && ai.ref_id == 0x13482)
            {
                f32 tz = 0, n[3];
                int ok = osk_collision_terrain_height(col, ai.pos[0], ai.pos[1], &tz, n);
                std::printf("    alvor t+%d: pos %.0f %.0f %.0f mode %u speed %.0f path %u furn %u/%u terrain %d %.0f walk %.2f\n", (k + 1) * 100, ai.pos[0], ai.pos[1],
                            ai.pos[2], ai.mode, ai.speed, ai.path_points, ai.furn_state, ai.furn_kind, ok, tz, ai.walk_w);
            }
        }
    }
    print_town("23:30 after 15 s");
    std::printf("riverwood 23:30: active %u scheduled loaded %u, transitions %u, time-jump frame %llu us (sim %u us)\n", st->active,
                st->sched_loaded, st->sched_transitions - tr0, (unsigned long long)jump_us, jump_sim);
    CHECK(osk_actors_sim_info(0x13482, &si) && si.cell == 0x133C8 && !si.loaded); // Alvor at home (Alvor and Sigrid's House)
    CHECK(osk_actors_sim_info(0x13489, &si) && si.cell == 0x133C7);                // Gerdur sleeps at home
    CHECK(osk_actors_sim_info(0x1348C, &si) && si.cell == 0x133CA);                // Faendal at home
    int night_loaded = count_loaded_scheduled(1);
    CHECK(night_loaded < day_loaded);

    // Evening in the Sleeping Giant Inn (0x133C6) at 21:30: Alvor (tavern 21-23), Hod (inn 19-22), Sven (inn 10-02).
    osk_actors_set_game_time(21.5f, 0);
    run_frames(2, v, player, col, &dl);
    osk_actors_set_location(0, 0x133C6);
    f32 ieye[3] = {-300.f, -200.f, 120.f}, iat[3] = {0.f, 200.f, 60.f};
    OskFrameView iv;
    make_view(iv, ieye, iat);
    f32 iplayer[3] = {-300.f, -200.f, 0.f};
    run_frames(120, iv, iplayer, nullptr, &dl);
    run_frames(1800, iv, iplayer, nullptr, &dl); // F5: 30 s: patrons walk to chairs / benches and sit down
    int inn_furn = count_furniture("Sleeping Giant Inn 21:30 after 32 s");
    CHECK(inn_furn >= 2);
    print_town("21:30 inside the Sleeping Giant Inn");
    std::printf("inn: location cell %08X active %u scheduled loaded %u\n", st->location_cell, st->active, st->sched_loaded);
    CHECK(st->location_cell == 0x133C6);
    CHECK(osk_actors_sim_info(0x13482, &si) && si.loaded && si.cell == 0x133C6); // Alvor at the inn
    CHECK(osk_actors_sim_info(0x1348A, &si) && si.loaded);                        // Hod
    CHECK(osk_actors_sim_info(0x13491, &si) && si.loaded);                        // Sven
    CHECK(st->active >= 4);                                                       // + inn residents (Orgnar, Delphine)
    // Leaving to the exterior: everyone in the inn despawns, the low simulation keeps them.
    osk_actors_set_location(0x3C, 0);
    run_frames(2, v, player, col, &dl);
    CHECK(osk_actors_sim_info(0x13482, &si) && !si.loaded && si.cell == 0x133C6);
    // F5: 23:30 in Gerdur's house (0x133C7): Gerdur's sleep package puts her in a bed.
    osk_actors_set_game_time(23.5f, 0);
    run_frames(2, v, player, col, &dl);
    osk_actors_set_location(0, 0x133C7);
    run_frames(1800, iv, iplayer, nullptr, &dl);
    int sleepers = 0;
    for (u32 i = 0; i < 64; i++) {
        OskActorInfo ai;
        if (osk_actors_debug_info(i, &ai) && ai.furn_state >= 3 && (ai.furn_kind == OSK_FURN_BED || ai.furn_kind == OSK_FURN_BEDROLL)) sleepers++;
    }
    count_furniture("Gerdur's house 23:30 after 30 s");
    for (u32 i = 0; i < 64; i++) {
        OskActorInfo ai;
        if (osk_actors_debug_info(i, &ai))
            std::printf("    house: %08X pos %.0f %.0f %.0f mode %u package %08X furn %u/%u path %u\n", ai.ref_id, ai.pos[0], ai.pos[1],
                        ai.pos[2], ai.mode, ai.package, ai.furn_state, ai.furn_kind, ai.path_points);
    }
    std::printf("    house nav: %u cells %u tris\n", osk_nav_stats()->cells_loaded, osk_nav_stats()->tris_loaded);
    CHECK(sleepers >= 1);
    std::printf("furniture kinds used during the test:");
    for (int k = 0; k < 15; k++) if (g_furn_seen[k]) std::printf(" %s", kFurnName[k]);
    std::printf("\n");
    osk_actors_set_location(0x3C, 0);
    run_frames(2, v, player, col, &dl);
    osk_actors_shutdown();
}

static void whiterun_bench(int workers) {
    OskActorConfig ac;
    osk_actors_default_config(&ac);
    ac.data_root = g_data.c_str();
    ac.world_form_id = 0x1A26F;
    ac.max_actors = 24;
    ac.lod_dist[0] = ac.lod_dist[1] = ac.lod_dist[2] = 1e9f; /* worst case: every visible actor every frame */
    ac.spawn_radius = 16000.f; /* F4: at noon part of the market is indoors (schedules); fill the pool from the whole city */
    ac.despawn_radius = 17000.f;
    ac.jobs_per_update = workers ? 4 : 0;
    CHECK(osk_actors_init(&ac) == OSK_OK);
    osk_actors_set_game_time(12.f, 0); /* F4: market hours (scheduled vendors are outside) */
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
    riverwood_schedules(col);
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
