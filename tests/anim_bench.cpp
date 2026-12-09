// HOST benchmark + real-data validation for engine/anim over a converted anims.osk.
// Binds every OSKS/OSKA payload (validator), checks each clip against its skeleton, samples every clip
// over its duration (finite output), then times per-character work. Numbers are HOST (desktop CPU) only.
#include "anim/anim.h"

#include <osk/hash.h>
#include <osk/pak.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static std::vector<u8> g_file;

static const OskPakEntry *find(const OskPakHeader *h, u64 key) {
    const OskPakEntry *e = (const OskPakEntry *)(g_file.data() + h->toc_offset);
    u32 lo = 0, hi = h->entry_count;
    while (lo < hi) {
        u32 m = (lo + hi) / 2;
        if (e[m].key < key) lo = m + 1;
        else hi = m;
    }
    return lo < h->entry_count && e[lo].key == key ? &e[lo] : nullptr;
}

static double now_ns() {
    return (double)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static OskAnimPose g_a, g_b;
static OskAnimMat34 g_m[OSK_ANIM_MAX_BONES];

int main(int argc, char **argv) {
    std::string path;
    if (argc > 1) path = argv[1];
    else if (const char *d = std::getenv("OSK_DATA")) path = std::string(d) + "/anims.osk";
    else path = std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/OpenSK-Vita-data/anims.osk";
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) { std::printf("anim_bench_host: %s not found (run osk-anim convert first)\n", path.c_str()); return 0; }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    g_file.resize((size_t)n);
    if (std::fread(g_file.data(), 1, (size_t)n, f) != (size_t)n) return 1;
    std::fclose(f);
    const OskPakHeader *h = (const OskPakHeader *)g_file.data();
    if (h->magic != OSK_PAK_MAGIC) { std::printf("not an OSKP\n"); return 1; }
    const OskPakEntry *e = (const OskPakEntry *)(g_file.data() + h->toc_offset);

    // ---- validation over every payload ----
    std::map<u64, OskAnimSkeleton> skels;
    u32 nclip = 0, bad = 0, mismatch = 0, nonfinite = 0;
    double total_dur = 0, total_bytes = 0;
    for (u32 i = 0; i < h->entry_count; i++)
        if (e[i].type == OSK_ASSET_SKELETON) {
            OskAnimSkeleton s;
            if (osk_anim_skeleton_bind(&s, g_file.data() + e[i].offset, e[i].size, e[i].key) != OSK_OK) bad++;
            else skels[e[i].key] = s;
        }
    for (u32 i = 0; i < h->entry_count; i++) {
        if (e[i].type != OSK_ASSET_ANIM) continue;
        OskAnimClip c;
        if (osk_anim_clip_bind(&c, g_file.data() + e[i].offset, e[i].size) != OSK_OK) { bad++; continue; }
        nclip++;
        total_dur += c.duration;
        total_bytes += e[i].size;
        auto it = skels.find(c.hdr->skeleton_key);
        if (it == skels.end() || !osk_anim_clip_matches(&c, &it->second, &it->second)) { mismatch++; continue; }
        for (int k = 0; k <= 8; k++) {
            osk_anim_pose_bind(&it->second, &g_a);
            osk_anim_sample(&c, c.duration * k / 8.0f, &g_a);
            osk_anim_model_matrices(&it->second, &g_a, g_m);
            for (u32 b = 0; b < it->second.bone_count; b++)
                for (int j = 0; j < 12; j++)
                    if (!std::isfinite(g_m[b][j])) { nonfinite++; b = it->second.bone_count; break; }
        }
    }
    std::printf("validation: %zu skeletons, %u clips bound, %u payloads rejected, %u clip/skeleton mismatches, "
                "%u non-finite poses\n", skels.size(), nclip, bad, mismatch, nonfinite);
    std::printf("OSKA: %.1f s of animation in %.0f bytes = %.0f B/s\n", total_dur, total_bytes, total_bytes / total_dur);

    // ---- timing (HOST) ----
    const u64 skel_key = osk_path_key("meshes/actors/character/character assets/skeleton.hkx");
    const char *walk_p = "meshes/actors/character/animations/male/mt_walkforward.hkx";
    const char *run_p = "meshes/actors/character/animations/male/mt_runforward.hkx";
    const OskPakEntry *se = find(h, skel_key), *we = find(h, osk_path_key(walk_p)), *re = find(h, osk_path_key(run_p));
    if (!se || !we || !re) { std::printf("timing clips not in pak\n"); return bad || mismatch || nonfinite ? 1 : 0; }
    OskAnimSkeleton s;
    OskAnimClip walk, run;
    osk_anim_skeleton_bind(&s, g_file.data() + se->offset, se->size, se->key);
    osk_anim_clip_bind(&walk, g_file.data() + we->offset, we->size);
    osk_anim_clip_bind(&run, g_file.data() + re->offset, re->size);
    std::printf("sampling path: %s\n", osk_anim_simd() ? "NEON" : "scalar");
    std::printf("timing skeleton %u bones; walk: %u frames @ %.1f Hz, %u rot + %u trans dynamic channels; run: %u frames @ %.1f Hz\n",
                s.bone_count, walk.frame_count, walk.fps, walk.hdr->rot_groups * 4, walk.hdr->trans_groups * 4,
                run.frame_count, run.fps);
    const int N = 200000;
    volatile float sink = 0;
    float t = 0;
    auto bench = [&](const char *name, auto &&fn) {
        for (int i = 0; i < 2000; i++) fn();  // warm-up
        double t0 = now_ns();
        for (int i = 0; i < N; i++) fn();
        double ns = (now_ns() - t0) / N;
        std::printf("HOST %-44s %8.0f ns/character\n", name, ns);
        sink = sink + g_m[s.bone_count - 1][3] + g_a.qx[5];
    };
    bench("sample 1 clip (pose reset + sample)", [&] {
        t = osk_anim_time(&walk, t + 0.0137f, 1);
        osk_anim_pose_bind(&s, &g_a);
        osk_anim_sample(&walk, t, &g_a);
    });
    bench("model matrices (99 bones)", [&] { osk_anim_model_matrices(&s, &g_a, g_m); });
    bench("1 clip: reset + sample + model matrices", [&] {
        t = osk_anim_time(&walk, t + 0.0137f, 1);
        osk_anim_pose_bind(&s, &g_a);
        osk_anim_sample(&walk, t, &g_a);
        osk_anim_model_matrices(&s, &g_a, g_m);
    });
    bench("2-clip blend: 2x sample + blend + matrices", [&] {
        t = osk_anim_time(&walk, t + 0.0137f, 1);
        float u = t / walk.duration * run.duration;  // phase-matched
        osk_anim_pose_bind(&s, &g_a);
        osk_anim_sample(&walk, t, &g_a);
        osk_anim_pose_bind(&s, &g_b);
        osk_anim_sample(&run, u, &g_b);
        osk_anim_blend(&g_a, &g_a, &g_b, 0.35f, s.bone_count);
        osk_anim_model_matrices(&s, &g_a, g_m);
    });
    bench("event dispatch (1/30 s step, looping)", [&] {
        osk_anim_events(&walk, t, 1.0f / 30.0f, 1, nullptr, nullptr);
        t = osk_anim_time(&walk, t + 1.0f / 30.0f, 1);
    });
    (void)sink;
    return bad || mismatch || nonfinite ? 1 : 0;
}
