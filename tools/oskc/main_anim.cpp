// osk-anim: Skyrim animation compiler (HKX -> OSKS skeletons + OSKA clips in an OSKP archive).
//   osk-anim list    <Animations.bsa> [prefix]
//   osk-anim dump    <Animations.bsa> <path.hkx>
//   osk-anim convert <Animations.bsa> <out.osk> <report.txt> [list.txt] [--meshes <Meshes.bsa>] [--skip-pak <base.osk>]
//        list.txt lines: "skeleton <path>", "project <skeleton> <Project.txt> <dir>", "anim <skeleton path> <anim path
//        or prefix*>", "extend <out.hkx>|<base.hkx>|<skeleton.nif>|<bone prefix>" (T-CHARS4, needs --meshes)
//        (without a list, the built-in humanoid + creature set is used: osk-anim builtin-list all).
//        --skip-pak: entries the base pak already holds are not written (overlay paks, T-CHARS4).
//   osk-anim fpcam   <Animations.bsa> <out.osk> [first-person anim...]   the first-person camera's way through them
//        (osk/fpcam.h; default: the ones at Helgen's chopping block)
//   osk-anim killcam <Meshes.bsa> <out.osk> <camera...>       the cameras of the finishing moves (meshes/cameras/<camera>.nif)
//   osk-anim tails   <Animations.bsa> <out.osk> <pak>...   the beast races' tails (osk/tails.h) for the body clips of those paks
//   osk-anim builtin-list [all|sets]   prints the built-in line list (sets = osk/anim_sets.h only)
#include "anim_build.h"
#include "anim_motion.h"
#include "hkx.h"
#include "hkx_bsa.h"
#include "bsa.h"
#include "nif_seq.h"
#include "tails_build.h"

#include "common/pak_writer.h"

#include <osk/fpcam.h>
#include <osk/hash.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

using namespace oskanim;

static int write_cam_tracks(const std::map<u64, std::vector<f32>> &tracks, f32 hz, const char *out, const char *key_path) {
    OskFpcamHeader h = {OSK_FPCAM_MAGIC, OSK_FPCAM_VERSION, (u32)tracks.size(), 0};
    std::vector<OskFpcamTrack> rows;
    std::vector<f32> all;
    for (auto &kv : tracks) {
        rows.push_back({kv.first, (u32)(all.size() / 7), (u32)(kv.second.size() / 7), hz, 0});
        all.insert(all.end(), kv.second.begin(), kv.second.end());
    }
    h.key_count = (u32)(all.size() / 7);
    std::vector<u8> b((const u8 *)&h, (const u8 *)(&h + 1));
    b.insert(b.end(), (const u8 *)rows.data(), (const u8 *)(rows.data() + rows.size()));
    b.insert(b.end(), (const u8 *)all.data(), (const u8 *)(all.data() + all.size()));
    osk::PakWriter pw;
    if (!pw.open(out) || !pw.add(osk_path_key(key_path), OSK_ASSET_RAW, b.data(), b.size(), key_path) || !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out);
        return 1;
    }
    return 0;
}

// The first-person skeleton's camera bone through each clip, the clip's own motion added.
static int cmd_fpcam(const HkxBsa &bsa, const char *out, std::vector<std::string> list) {
    static const char dir[] = "meshes/actors/character/_1stperson/";
    if (list.empty())
        for (const char *n : {"enter", "idle", "chop", "idleonblockplayer", "alduinreaction"})
            list.push_back(std::string(dir) + "animations/aoexecutionee" + n + ".hkx");
    if (list.size() == 5) // and the cart on the way there
        for (const char *n : {"idle", "sway", "exit"}) list.push_back(std::string(dir) + "animations/cartprisonerc" + n + ".hkx");
    std::string err;
    std::vector<u8> d;
    auto load = [&](const std::string &path, HkxPack &pk) {
        const HkxBsaFile *f = bsa.find(path);
        return f && bsa.extract(*f, d, &err) && pk.parse(d, &err);
    };
    HkxPack sp;
    std::vector<HkxSkeleton> sks;
    if (!load(std::string(dir) + "characterassets/skeletonfirst.hkx", sp) || !hkx_read_skeletons(sp, sks, &err)) {
        std::fprintf(stderr, "first-person skeleton: %s\n", err.c_str());
        return 1;
    }
    const HkxSkeleton *sk = anim_pick_skeleton(sks);
    int cam = -1;
    for (size_t b = 0; b < sk->bones.size(); b++) if (sk->bones[b].find("Camera1st") != std::string::npos) cam = (int)b;
    if (cam < 0 || sk->parents[cam] != 0) { std::fprintf(stderr, "no camera bone under the root\n"); return 1; }
    std::map<std::string, AnimBehaviorData> motion;
    std::vector<AdProject> projects;
    std::string rep;
    const HkxBsaFile *mf = bsa.find("meshes/animationdatasinglefile.txt");
    if (mf && bsa.extract(*mf, d, &err) && ad_parse(std::string(d.begin(), d.end()), projects, &err))
        ad_resolve_project(bsa, projects, "FirstPerson.txt", "meshes/actors/character/_1stperson", motion, &rep, &err);
    std::map<u64, std::vector<f32>> tracks;
    const f32 hz = 30.f;
    for (auto &raw : list) {
        const std::string path = hkx_norm_path(raw);
        HkxPack ap;
        HkxSplineAnim an;
        HkxBinding bd;
        if (!load(path, ap) || !hkx_read_animation(ap, an, bd, &err)) { std::fprintf(stderr, "%s: %s\n", path.c_str(), err.c_str()); return 1; }
        AnimBuildOptions opt;
        std::vector<u8> pl = anim_build_oska(*sk, 0, an, bd, opt, nullptr, &err);
        if (pl.empty()) { std::fprintf(stderr, "%s: %s\n", path.c_str(), err.c_str()); return 1; }
        const AdMotion *mo = motion.count(path) ? motion[path].motion : nullptr;
        std::vector<f32> keys;
        const int n = (int)(an.duration * hz + 0.5f) + 1;
        RefPose rp;
        for (int i = 0; i < n; i++) {
            const double t = std::min((double)an.duration, (double)i / hz);
            rp.init(*sk);
            anim_ref_sample(pl.data(), pl.size(), t, rp);
            f32 k[7];
            for (int c = 0; c < 3; c++) k[c] = (f32)(rp.t[c] + rp.t[cam * 3 + c]); // the root never turns
            for (int c = 0; c < 4; c++) k[3 + c] = (f32)rp.q[cam * 4 + c];
            if (mo && mo->duration > 0.f && !mo->rot.empty()) { // the way it turns him (about the up axis)
                f32 t0 = 0.f, a = 0.f, turn = 0.f;
                for (auto &v : mo->rot) {
                    f32 b = 2.f * std::atan2(v[3], v[4]);
                    while (b - a > 3.14159265f) b -= 6.2831853f;
                    while (b - a < -3.14159265f) b += 6.2831853f;
                    const f32 w = v[0] > t0 ? std::min(1.f, ((f32)t - t0) / (v[0] - t0)) : 1.f;
                    turn = a + (b - a) * w;
                    if (t <= v[0]) break;
                    t0 = v[0], a = b;
                }
                const f32 c = std::cos(turn), s = std::sin(turn), hc = std::cos(turn * 0.5f), hs = std::sin(turn * 0.5f);
                const f32 x = k[0], y = k[1], qx = k[3], qy = k[4], qz = k[5], qw = k[6];
                k[0] = c * x - s * y, k[1] = s * x + c * y;
                k[3] = hc * qx - hs * qy, k[4] = hc * qy + hs * qx, k[5] = hc * qz + hs * qw, k[6] = hc * qw - hs * qz;
            }
            if (mo && mo->duration > 0.f && !mo->trans.empty()) { // keyed from nothing at the start
                f32 t0 = 0.f, a[3] = {0.f, 0.f, 0.f};
                for (auto &v : mo->trans) {
                    if (t <= v[0] || &v == &mo->trans.back()) {
                        const f32 w = v[0] > t0 ? std::min(1.f, ((f32)t - t0) / (v[0] - t0)) : 1.f;
                        for (int c = 0; c < 3; c++) k[c] += a[c] + (v[1 + c] - a[c]) * w;
                        break;
                    }
                    t0 = v[0];
                    for (int c = 0; c < 3; c++) a[c] = v[1 + c];
                }
            }
            keys.insert(keys.end(), k, k + 7);
        }
        std::string third = path;
        third.erase(third.find("_1stperson/"), std::strlen("_1stperson/"));
        std::printf("%s: %d keys%s\n", third.c_str(), n, mo ? ", moves" : "");
        tracks[osk_path_key(third.c_str())] = std::move(keys);
    }
    return write_cam_tracks(tracks, hz, out, OSK_FPCAM_KEY_PATH);
}

// The ways the cameras go that show a finishing move (a NIF each, Camera Shot records): the same payload as fpcam, where the camera
// is and how it is turned; "<path>#fov": x is half the picture's height one unit ahead.
static int cmd_killcam(const char *meshes_bsa, const char *out, const std::vector<std::string> &list) {
    oska::BsaSet ar;
    if (!ar.open_with_plugins(meshes_bsa)) { std::fprintf(stderr, "cannot read %s\n", meshes_bsa); return 1; }
    const f32 hz = 30.f;
    std::map<u64, std::vector<f32>> tracks;
    for (const std::string &name : list) {
        const std::string path = "meshes/cameras/" + name + ".nif";
        const oska::BsaFile *f = ar.find(path);
        std::vector<u8> d;
        std::string err;
        oska::NifFile nif;
        oska::NifParseOptions po;
        if (!f || !ar.extract(path, d, &err) || !oska::nif_parse(d.data(), d.size(), po, nif, err)) { std::fprintf(stderr, "%s: %s\n", path.c_str(), err.c_str()); return 1; }
        const oska::seq::File file{d, nif};
        oska::seq::Track move;
        oska::NifShaderAnim fov;
        f32 half = 0.386f, len = 0.f;
        s32 node = -1, along_at = -1;
        oska::NifShaderAnim line, along; // NiPathInterpolator: a curve, and how far along it the camera is
        for (size_t b = 0; b < nif.blocks.type_of.size(); b++)
            if (nif.blocks.type((s32)b) == "NiPathInterpolator") {
                const u8 *p = file.block((s32)b) + 2 + 12 + 2;
                const s32 at = (s32)oska::seq::rd32(p);
                along_at = (s32)oska::seq::rd32(p + 4);
                if (!nif.blocks.valid(at) || !nif.blocks.valid(along_at)) return 1;
                const u8 *q = file.block(at), *r = file.block(along_at);
                if (!oska::seq::File::keys(q, file.end(at), 3, line) || !oska::seq::File::keys(r, file.end(along_at), 1, along)) return 1;
            }
        for (size_t b = 0; b < nif.blocks.type_of.size(); b++) {
            const std::string t = nif.blocks.type((s32)b);
            const u8 *p = file.block((s32)b);
            if ((s32)b == along_at) continue;
            if (t == "NiCamera") half = oska::seq::rdf(p + 16 + 4 * oska::seq::rd32(p + 4) + 52 + 4 + 2 + 8); // (after the node's own part: its frustum left right top)
            else if (t == "NiTransformInterpolator") { std::string why; if (!file.track((s32)b, move, why)) { std::fprintf(stderr, "%s: %s\n", path.c_str(), why.c_str()); return 1; } }
            else if ((t == "BSFadeNode" || t == "NiNode") && node < 0) node = (s32)b;
            else if (t == "NiFloatData") { const u8 *q = p; if (!oska::seq::File::keys(q, file.end((s32)b), 1, fov)) return 1; }
            else if (t == "NiTransformController") len = oska::seq::rdf(p + 4 + 2 + 12);
        }
        if (node < 0) { std::fprintf(stderr, "%s: no node\n", path.c_str()); return 1; }
        const u8 *p = file.block(node) + 8 + 4 * oska::seq::rd32(file.block(node) + 4) + 4 + 4;
        oska::seq::M own;
        for (int i = 0; i < 3; i++) {
            own[(size_t)i * 4 + 3] = oska::seq::rdf(p + i * 4);
            for (int j = 0; j < 3; j++) own[(size_t)(i * 4 + j)] = oska::seq::rdf(p + 12 + (i * 3 + j) * 4);
        }
        const bool turns = !move.quat.empty() || move.euler[0].key_count || move.euler[1].key_count || move.euler[2].key_count;
        std::vector<f32> keys, zoom;
        const int n = move.move.key_count || turns || line.key_count ? (int)(std::min(len, 11.f) * hz + 0.5f) + 1 : 1;
        std::vector<std::array<f32, 4>> way; // the curve in small steps: where, and how long it is up to there
        for (int i = 0; line.key_count && i <= 1024; i++) {
            const f32 *k0 = line.keys.data(), *k1 = k0 + (size_t)(line.key_count - 1) * line.key_floats();
            f32 v[3];
            oska::nif_anim_value(line, k0[0] + (k1[0] - k0[0]) * (f32)i / 1024.f, v);
            const f32 d = way.empty() ? 0.f : std::sqrt((v[0] - way.back()[0]) * (v[0] - way.back()[0]) + (v[1] - way.back()[1]) * (v[1] - way.back()[1]) + (v[2] - way.back()[2]) * (v[2] - way.back()[2]));
            way.push_back({v[0], v[1], v[2], way.empty() ? 0.f : way.back()[3] + d});
        }
        for (int i = 0; i < n; i++) {
            oska::seq::M m = own;
            move.at((f32)i / hz, m);
            if (!way.empty()) {
                f32 v[3];
                oska::nif_anim_value(along, (f32)i / hz, v);
                const f32 l = std::min(1.f, std::max(0.f, v[0])) * way.back()[3];
                size_t j = 0;
                while (j + 2 < way.size() && way[j + 1][3] < l) j++;
                const f32 w = way[j + 1][3] > way[j][3] ? (l - way[j][3]) / (way[j + 1][3] - way[j][3]) : 0.f;
                for (size_t c = 0; c < 3; c++) m[c * 4 + 3] = way[j][c] + (way[j + 1][c] - way[j][c]) * w;
            }
            if (!turns) m[0] = m[5] = m[10] = 1, m[1] = m[2] = m[4] = m[6] = m[8] = m[9] = 0; // (only the keys turn it off its aim)
            double q[4];
            oska::seq::get_quat(m, q);
            for (size_t k : {3, 7, 11}) keys.push_back((f32)m[k]);
            for (double v : q) keys.push_back((f32)v);
        }
        const f32 zl = fov.key_count ? fov.keys[(size_t)(fov.key_count - 1) * fov.key_floats()] : 0.f;
        for (int i = 0; i <= (int)(zl * hz + 0.5f); i++) {
            f32 v[3] = {half, 0, 0};
            if (fov.key_count) oska::nif_anim_value(fov, (f32)i / hz, v), v[0] *= 0.75f;
            const f32 k[7] = {v[0], 0, 0, 0, 0, 0, 1};
            zoom.insert(zoom.end(), k, k + 7);
        }
        std::printf("%s: %zu keys, at (%.1f %.1f %.1f), half height %.3f\n", path.c_str(), keys.size() / 7, keys[0], keys[1], keys[2], zoom[0]);
        tracks[osk_path_key(path.c_str())] = std::move(keys);
        tracks[osk_path_key((path + "#fov").c_str())] = std::move(zoom);
    }
    return write_cam_tracks(tracks, hz, out, OSK_KILLCAM_KEY_PATH);
}

static int usage() {
    std::fprintf(stderr,
                 "usage: osk-anim list <bsa> [prefix]\n"
                 "       osk-anim dump <bsa> <path.hkx>\n"
                 "       osk-anim convert <bsa> <out.osk> <report.txt> [list.txt] [--meshes <Meshes.bsa>] [--skip-pak <base.osk>]\n"
                 "           [--base <bsa the skeletons are in>] [--patched]\n"
                 "       osk-anim tails <bsa> <out.osk> <pak with the body clips>...\n"
                 "       osk-anim builtin-list [all|sets]\n");
    return 2;
}

static int cmd_dump(const HkxBsa &bsa, const std::string &path) {
    const HkxBsaFile *f = bsa.find(path);
    if (!f) { std::fprintf(stderr, "not found: %s\n", path.c_str()); return 1; }
    std::vector<u8> d;
    std::string err;
    if (!bsa.extract(*f, d, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    HkxPack pk;
    if (!pk.parse(std::move(d), &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::printf("%s: %zu bytes, pointer %u, version '%s'\n", path.c_str(), pk.data().size(), pk.ptr_size(),
                pk.contents_version().c_str());
    for (auto &s : pk.sections())
        std::printf("  section %-16s start %u local %u global %u virt %u exports %u imports %u end %u\n", s.tag.c_str(),
                    s.start, s.local, s.global, s.virt, s.exports, s.imports, s.end);
    std::printf("  root @%u (%s)\n", pk.root(), pk.class_of(pk.root()) ? pk.class_of(pk.root()) : "?");
    for (auto &o : pk.objects()) std::printf("  obj @%u %s\n", o.first, o.second.c_str());
    std::vector<HkxSkeleton> sks;
    if (!hkx_read_skeletons(pk, sks, &err)) std::printf("  skeleton error: %s\n", err.c_str());
    for (auto &s : sks) {
        std::printf("  skeleton '%s' %zu bones\n", s.name.c_str(), s.bones.size());
        for (size_t i = 0; i < s.bones.size(); i++)
            std::printf("    %3zu %-32s parent %3d t(%.3f %.3f %.3f) q(%.4f %.4f %.4f %.4f) s %.3f\n", i,
                        s.bones[i].c_str(), s.parents[i], s.ref_pose[i].t[0], s.ref_pose[i].t[1], s.ref_pose[i].t[2],
                        s.ref_pose[i].q[0], s.ref_pose[i].q[1], s.ref_pose[i].q[2], s.ref_pose[i].q[3],
                        s.ref_pose[i].s[0]);
    }
    if (!pk.of_class("hkaSplineCompressedAnimation").empty()) {
        HkxSplineAnim a;
        HkxBinding b;
        if (!hkx_read_animation(pk, a, b, &err)) { std::printf("  anim error: %s\n", err.c_str()); return 1; }
        std::printf("  anim: duration %.4f tracks %u float %u frames %u blocks %u fpb %u frame_dt %.5f\n", a.duration,
                    a.num_tracks, a.num_float_tracks, a.num_frames, a.num_blocks, a.max_frames_per_block,
                    a.frame_duration);
        std::printf("  rot quant hist: polar32 %u tc40 %u tc48 %u tc24 %u s16 %u raw %u; pos quant 8b %u 16b %u\n",
                    a.rot_quant_hist[0], a.rot_quant_hist[1], a.rot_quant_hist[2], a.rot_quant_hist[3],
                    a.rot_quant_hist[4], a.rot_quant_hist[5], a.pos_quant_hist[0], a.pos_quant_hist[1]);
        std::printf("  rotation control point hemisphere flips fixed: %u\n", a.rot_cp_flips);
        std::printf("  binding skeleton '%s' tracks %zu blend %d\n", b.skeleton_name.c_str(), b.track_to_bone.size(),
                    b.blend_hint);
        for (size_t i = 0; i < a.annotation_tracks.size(); i++)
            for (auto &an : a.annotation_tracks[i])
                std::printf("  event track %zu '%s' t=%.4f '%s'\n", i, a.annotation_track_names[i].c_str(), an.time,
                            an.text.c_str());
        // OSK_ANIM_DUMP_STEP=S: every track every S seconds (else the first four at start, middle, end)
        const char *dstep = std::getenv("OSK_ANIM_DUMP_STEP");
        const double step = dstep ? std::atof(dstep) : 0.0;
        std::vector<double> times;
        if (step > 0.0)
            for (double x = 0.0; x <= (double)a.duration + 1e-6; x += step) times.push_back(x);
        else times = {0.0, (double)a.duration * 0.5, (double)a.duration};
        for (u32 t = 0; t < a.num_tracks && (step > 0.0 || t < 4); t++) {
            if (t < a.annotation_track_names.size()) std::printf("    track %u '%s'\n", t, a.annotation_track_names[t].c_str());
            double tt[3], q[4], s[3];
            for (double time : times) {
                a.eval(t, time, tt, q, s);
                std::printf("    track %u bone %d t=%.3f: T(%.3f %.3f %.3f) Q(%.4f %.4f %.4f %.4f) S %.3f\n", t,
                            b.track_to_bone.empty() ? (int)t : b.track_to_bone[t], time, tt[0], tt[1], tt[2], q[0], q[1],
                            q[2], q[3], s[0]);
            }
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && std::string(argv[1]) == "builtin-list") {
        for (auto &l : anim_builtin_lines(argc > 2 ? argv[2] : "all")) std::printf("%s\n", l.c_str());
        return 0;
    }
    if (argc < 3) return usage();
    std::string cmd = argv[1];
    if (!std::strcmp(argv[1], "killcam") && argc >= 5) return cmd_killcam(argv[2], argv[3], std::vector<std::string>(argv + 4, argv + argc));
    HkxBsa bsa;
    std::string err;
    const bool patched = std::any_of(argv + 2, argv + argc, [](const char *a) { return !std::strcmp(a, "--patched"); });
    if (!bsa.open(argv[2], &err, patched)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    if (cmd == "list") {
        std::string prefix = argc > 3 ? hkx_norm_path(argv[3]) : std::string();
        for (auto &f : bsa.files())
            if (f.path.compare(0, prefix.size(), prefix) == 0) std::printf("%9u %s\n", f.size, f.path.c_str());
        return 0;
    }
    if (cmd == "fpcam" && argc >= 4) return cmd_fpcam(bsa, argv[3], std::vector<std::string>(argv + 4, argv + argc));
    if (cmd == "tails" && argc >= 5) return cmd_tails(bsa, argv[3], std::vector<std::string>(argv + 4, argv + argc));
    if (cmd == "dump" && argc >= 4) return cmd_dump(bsa, argv[3]);
    if (cmd == "motion" && argc >= 5) {  // osk-anim motion <bsa> <Project.txt> <project dir> [anim path]
        const HkxBsaFile *f = bsa.find("meshes/animationdatasinglefile.txt");
        std::vector<u8> d;
        std::vector<AdProject> projects;
        if (!f || !bsa.extract(*f, d, &err) || !ad_parse(std::string(d.begin(), d.end()), projects, &err)) {
            std::fprintf(stderr, "animationdata: %s\n", err.c_str());
            return 1;
        }
        std::map<std::string, AnimBehaviorData> m;
        std::string rep;
        if (!ad_resolve_project(bsa, projects, argv[3], argv[4], m, &rep, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        std::printf("%s", rep.c_str());
        for (auto &kv : m) {
            if (argc > 5 && kv.first != hkx_norm_path(argv[5])) continue;
            const AnimBehaviorData &b = kv.second;
            std::printf("%s <- %s (id %d, %u generators) motion %s", kv.first.c_str(), b.clip_name.c_str(), b.clip_id,
                        b.clip_generators, b.motion ? "yes" : "no");
            if (b.motion) {
                const auto &mo = *b.motion;
                std::printf(" dur %.3f T%zu R%zu", mo.duration, mo.trans.size(), mo.rot.size());
                if (!mo.trans.empty())
                    std::printf(" last T(%.3f: %.2f %.2f %.2f)", mo.trans.back()[0], mo.trans.back()[1], mo.trans.back()[2], mo.trans.back()[3]);
            }
            for (auto &t : b.triggers) std::printf(" [%s@%.3f]", t.name.c_str(), t.time);
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "check" && argc >= 5) {  // osk-anim check <bsa> <skeleton.hkx> <anim.hkx>
        HkxPack sp, ap;
        std::vector<u8> d;
        const HkxBsaFile *sf = bsa.find(argv[3]), *af = bsa.find(argv[4]);
        if (!sf || !af) { std::fprintf(stderr, "not found\n"); return 1; }
        std::vector<HkxSkeleton> sks;
        HkxSplineAnim an;
        HkxBinding bd;
        if (!bsa.extract(*sf, d, &err) || !sp.parse(d, &err) || !hkx_read_skeletons(sp, sks, &err) ||
            !bsa.extract(*af, d, &err) || !ap.parse(d, &err) || !hkx_read_animation(ap, an, bd, &err)) {
            std::fprintf(stderr, "%s\n", err.c_str());
            return 1;
        }
        AnimBuildOptions opt;
        AnimStats st;
        const HkxSkeleton *sk = anim_pick_skeleton(sks);
        std::vector<u8> pl = anim_build_oska(*sk, 0, an, bd, opt, &st, &err);
        if (pl.empty()) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        if (argc > 5) {  // print model-space joint positions (OSKA runtime-equivalent sampling) at N times
            int n = std::atoi(argv[5]);
            RefPose rp;
            std::vector<double> pos;
            for (int i = 0; i < n; i++) {
                double t = an.duration * i / std::max(1, n - 1);
                rp.init(*sk);
                anim_ref_sample(pl.data(), pl.size(), t, rp);
                anim_ref_model_positions(*sk, rp, pos);
                for (size_t b = 0; b < sk->bones.size(); b++)
                    std::printf("P %d %zu %d %.3f %.3f %.3f %s\n", i, b, sk->parents[b], pos[b * 3], pos[b * 3 + 1],
                                pos[b * 3 + 2], sk->bones[b].c_str());
            }
        }
        std::printf("bytes %u rot err %.4f deg (track %u '%s' t=%.4f) trans err %.5f model err %.4f sanitized %u\n",
                    st.out_bytes, st.max_rot_err_deg, st.worst_rot_track, sk->bones[st.worst_rot_track].c_str(),
                    st.worst_rot_time, st.max_trans_err, st.max_model_err, st.sanitized_keys);
        return 0;
    }
    if (cmd == "convert" && argc >= 5) {
        AnimConvertExtra ex;
        const char *list = nullptr;
        for (int i = 5; i < argc; i++) {
            std::string a = argv[i];
            if (a == "--meshes" && i + 1 < argc) ex.meshes_bsa = argv[++i];
            else if (a == "--skip-pak" && i + 1 < argc) ex.skip_pak = argv[++i];
            else if (a == "--base" && i + 1 < argc) ex.base_bsa = argv[++i];
            else if (a == "--patched") continue;
            else if (!list && a.compare(0, 2, "--") != 0) list = argv[i];
            else return usage();
        }
        return anim_convert(bsa, argv[3], argv[4], list, &ex);
    }
    return usage();
}
