// T-CHARS4 tests: extended skeletons (beast races = human skeleton + tail bones from the race skeleton NIF) built by
// osk-anim (anim_extend_skeleton + OSK_SKEL_F_EXTENDS), their runtime binding / clip matching, and the shared
// creature anim-set table (osk/anim_sets.h) against the converter's builtin line list.
#include "anim_build.h"
#include "anim/anim.h"
#include "anim_test.h"

#include <osk/anim_sets.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace oskanim;

namespace {

using M34 = std::array<f32, 12>;  // row-major 3x4 (NifFile::node_world_by_name layout)

M34 mat(double yaw_deg, f32 x, f32 y, f32 z) {  // rotation about +Z, then translation
    double a = yaw_deg * 3.14159265358979 / 180.0, c = std::cos(a), s = std::sin(a);
    return {(f32)c, (f32)-s, 0, x, (f32)s, (f32)c, 0, y, 0, 0, 1, z};
}

HkxSkeleton make_chain(u32 n) {  // root at 0, each bone 10 up (identity rotations)
    HkxSkeleton sk;
    sk.name = "chain";
    for (u32 i = 0; i < n; i++) {
        sk.bones.push_back(i == 0 ? "NPC Root [Root]" : "NPC Bone" + std::to_string(i));
        sk.parents.push_back((s16)(i == 0 ? -1 : (int)i - 1));
        HkxQs q;
        q.t[2] = i ? 10.0f : 0.0f;
        sk.ref_pose.push_back(q);
    }
    return sk;
}

HkxSplineAnim make_anim(u32 tracks, u32 frames) {  // constant pose, degree-1 curves
    HkxSplineAnim a;
    a.num_tracks = tracks;
    a.num_frames = frames;
    a.num_blocks = 1;
    a.max_frames_per_block = frames + 1;
    a.frame_duration = 1.f / 30.f;
    a.duration = (frames - 1) / 30.f;
    a.block_duration = a.duration;
    a.blocks.resize(1);
    a.blocks[0].resize(tracks);
    for (u32 t = 0; t < tracks; t++) {
        HkxTrackBlock &tb = a.blocks[0][t];
        HkxCurve *cv[3] = {&tb.pos, &tb.rot, &tb.scl};
        int dims[3] = {3, 4, 3};
        for (int c = 0; c < 3; c++) {
            cv[c]->degree = 1;
            cv[c]->dims = dims[c];
            cv[c]->knots.push_back(0);
            for (u32 f = 0; f < frames; f++) cv[c]->knots.push_back((f32)f);
            cv[c]->knots.push_back((f32)(frames - 1));
        }
        for (u32 f = 0; f < frames; f++) {
            double tt[3] = {0, 0, t ? 10.0 + f : 0.0}, q[4] = {0, 0, 0, 1};
            tb.pos.cps.insert(tb.pos.cps.end(), tt, tt + 3);
            tb.rot.cps.insert(tb.rot.cps.end(), q, q + 4);
            for (int k = 0; k < 3; k++) tb.scl.cps.push_back(1.0);
        }
    }
    return a;
}

std::vector<u8> clip_for(u32 bones) {
    HkxSkeleton sk = make_chain(bones);
    AnimBuildOptions opt;
    opt.adaptive_rate = false;
    AnimStats st;
    std::string err;
    HkxBinding bind;
    std::vector<u8> c = anim_build_oska(sk, bones, make_anim(bones, 6), bind, opt, &st, &err);
    if (c.empty()) std::fprintf(stderr, "clip_for(%u): %s\n", bones, err.c_str());
    return c;
}

void test_extend_skeleton() {
    HkxSkeleton sk = make_chain(3);
    std::map<std::string, M34> world;
    std::map<std::string, std::string> parent;
    world["NPC Root [Root]"] = mat(0, 0, 0, 0);
    world["NPC Bone1"] = mat(0, 0, 0, 10);
    world["NPC Bone2"] = mat(0, 0, 0, 20);
    parent["NPC Bone1"] = "NPC Root [Root]";
    parent["NPC Bone2"] = "NPC Bone1";
    // tail: TailBone01 under Bone1, 5 along +X and turned 90 degrees; TailBone02 under it, 4 along its local +X
    world["TailBone01"] = mat(90, 5, 0, 10);
    world["TailBone02"] = mat(90, 5, 4, 10);  // local +X of TailBone01 is world +Y
    parent["TailBone01"] = "NPC Bone1";
    parent["TailBone02"] = "TailBone01";
    world["SomethingElse"] = mat(0, 1, 2, 3);  // not matching the prefix: ignored
    parent["SomethingElse"] = "NPC Root [Root]";
    double rot = -1, tr = -1;
    std::string err;
    int added = anim_extend_skeleton(sk, world, parent, "TailBone", &rot, &tr, &err);
    ACHECK(added == 2);
    ACHECK(sk.bones.size() == 5 && sk.bones[3] == "TailBone01" && sk.bones[4] == "TailBone02");
    ACHECK(sk.parents[3] == 1 && sk.parents[4] == 3);
    ANEAR(rot, 0.0, 1e-3);  // shared bones: NIF and HKX binds agree
    ANEAR(tr, 0.0, 1e-4);
    ANEAR(sk.ref_pose[3].t[0], 5.0, 1e-4);
    ANEAR(sk.ref_pose[3].t[1], 0.0, 1e-4);
    ANEAR(sk.ref_pose[3].t[2], 0.0, 1e-4);
    ANEAR(std::fabs(sk.ref_pose[3].q[2]), std::sin(3.14159265358979 / 4), 1e-4);  // 90 degrees about Z
    ANEAR(sk.ref_pose[4].t[0], 4.0, 1e-4);  // in TailBone01's frame
    ANEAR(sk.ref_pose[4].t[1], 0.0, 1e-4);
    ANEAR(std::fabs(sk.ref_pose[4].q[3]), 1.0, 1e-4);  // same orientation as its parent

    // a node whose parent chain never reaches the skeleton is an error
    HkxSkeleton sk2 = make_chain(3);
    world["TailBoneX"] = mat(0, 0, 0, 0);
    parent["TailBoneX"] = "Nowhere";
    ACHECK(anim_extend_skeleton(sk2, world, parent, "TailBone", nullptr, nullptr, &err) < 0 && !err.empty());

    // a moved shared bone shows up in the consistency check
    HkxSkeleton sk3 = make_chain(3);
    world.erase("TailBoneX");
    world["NPC Bone2"] = mat(0, 0, 0, 23);
    anim_extend_skeleton(sk3, world, parent, "TailBone", &rot, &tr, &err);
    ANEAR(tr, 3.0, 1e-4);
}

void test_extended_binding_and_clip_match() {
    HkxSkeleton sk = make_chain(3);
    std::map<std::string, M34> world = {{"NPC Root [Root]", mat(0, 0, 0, 0)}, {"NPC Bone1", mat(0, 0, 0, 10)},
                                        {"NPC Bone2", mat(0, 0, 0, 20)}, {"TailBone01", mat(0, 0, -5, 10)},
                                        {"TailBone02", mat(0, 0, -10, 10)}};
    std::map<std::string, std::string> parent = {{"NPC Bone1", "NPC Root [Root]"}, {"NPC Bone2", "NPC Bone1"},
                                                 {"TailBone01", "NPC Bone1"}, {"TailBone02", "TailBone01"}};
    std::string err;
    ACHECK(anim_extend_skeleton(sk, world, parent, "TailBone", nullptr, nullptr, &err) == 2);
    AnimBuildOptions opt;
    opt.extends_clip_bones = 3;
    std::vector<u8> osks = anim_build_osks(sk, opt);
    OskAnimSkeleton s;
    ACHECK(osk_anim_skeleton_bind(&s, osks.data(), (u32)osks.size(), 5) == OSK_OK);
    ACHECK(s.bone_count == 5 && (s.hdr->flags & OSK_SKEL_F_EXTENDS) && s.hdr->clip_bones == 3);
    ACHECK(osk_anim_skeleton_find(&s, osk_anim_name_hash("TailBone02")) == 4);

    std::vector<u8> c3 = clip_for(3), c4 = clip_for(4), c5 = clip_for(5);
    OskAnimClip a3, a4, a5;
    ACHECK(osk_anim_clip_bind(&a3, c3.data(), (u32)c3.size()) == OSK_OK);
    ACHECK(osk_anim_clip_bind(&a4, c4.data(), (u32)c4.size()) == OSK_OK);
    ACHECK(osk_anim_clip_bind(&a5, c5.data(), (u32)c5.size()) == OSK_OK);
    auto base3 = anim_build_osks(make_chain(3), AnimBuildOptions{});
    auto base4 = anim_build_osks(make_chain(4), AnimBuildOptions{});
    OskAnimSkeleton s3, s4;
    ACHECK(osk_anim_skeleton_bind(&s3, base3.data(), (u32)base3.size(), 3) == OSK_OK);
    ACHECK(osk_anim_skeleton_bind(&s4, base4.data(), (u32)base4.size(), 4) == OSK_OK);
    ACHECK(osk_anim_clip_matches(&a3, &s3, &s));   // base skeleton clip (human clips on the beast skeleton)
    ACHECK(osk_anim_clip_matches(&a5, &s, &s));   // own clip
    ACHECK(!osk_anim_clip_matches(&a4, &s4, &s));  // anything else

    // a base clip sampled on the extended skeleton: tail bones keep their bind, shared bones animate
    static OskAnimPose p;
    osk_anim_pose_bind(&s, &p);
    osk_anim_sample(&a3, a3.duration, &p);
    static f32 model[5 * 12];
    osk_anim_model_matrices(&s, &p, (OskAnimMat34 *)model);
    ANEAR(model[1 * 12 + 11], 15.0, 1e-3);  // Bone1 at z 10 + 5 (last frame)
    ANEAR(model[3 * 12 + 7], -5.0, 1e-3);   // TailBone01 rides on Bone1 with its bind offset
    ANEAR(model[3 * 12 + 11], 15.0, 1e-3);

    // without the flag the same skeleton refuses base clips
    AnimBuildOptions plain;
    std::vector<u8> osks2 = anim_build_osks(sk, plain);
    OskAnimSkeleton s2;
    ACHECK(osk_anim_skeleton_bind(&s2, osks2.data(), (u32)osks2.size(), 5) == OSK_OK);
    ACHECK(!osk_anim_clip_matches(&a3, &s3, &s2) && osk_anim_clip_matches(&a5, &s, &s2));
}

void test_extended_bind_validation() {
    HkxSkeleton sk = make_chain(4);
    AnimBuildOptions opt;
    opt.extends_clip_bones = 3;
    std::vector<u8> good = anim_build_osks(sk, opt);
    OskAnimSkeleton s;
    ACHECK(osk_anim_skeleton_bind(&s, good.data(), (u32)good.size(), 4) == OSK_OK);
    const size_t off = offsetof(OskSkelHeader, clip_bones);
    std::vector<u8> bad = good;
    u16 v = 0;
    std::memcpy(&bad[off], &v, 2);  // EXTENDS without a base bone count
    ACHECK(osk_anim_skeleton_bind(&s, bad.data(), (u32)bad.size(), 4) != OSK_OK);
    v = 4;
    std::memcpy(&bad[off], &v, 2);  // base as large as the skeleton: nothing extended
    ACHECK(osk_anim_skeleton_bind(&s, bad.data(), (u32)bad.size(), 4) != OSK_OK);
    v = 9;
    std::memcpy(&bad[off], &v, 2);
    ACHECK(osk_anim_skeleton_bind(&s, bad.data(), (u32)bad.size(), 4) != OSK_OK);
}

// a bone that trails (BSLagBoneController): starts at rest, stays behind at most so far, arrives, and turns with its own speed
void test_trailing_bone() {
    HkxSkeleton sk = make_chain(4);
    AnimBuildOptions opt;
    opt.extends_clip_bones = 3;
    opt.lags["NPC Bone3"] = {2.f, 0.f, 8.f};
    std::vector<u8> d = anim_build_osks(sk, opt);
    OskAnimSkeleton s;
    ACHECK(osk_anim_skeleton_bind(&s, d.data(), (u32)d.size(), 4) == OSK_OK && s.lag_count == 1 && s.lag[0].bone == 3);
    static OskAnimPose p;
    osk_anim_pose_bind(&s, &p);
    static f32 m[4 * 12];
    OskAnimLagState st[OSK_ANIM_LAGS];
    f32 w[12] = {1, 0, 0, 100, 0, 1, 0, 0, 0, 0, 1, 0};
    auto step = [&](f32 dt) { osk_anim_model_matrices(&s, &p, (OskAnimMat34 *)m), osk_anim_lag(&s, st, w, dt, (OskAnimMat34 *)m); };
    step(0.f);
    ANEAR(m[3 * 12 + 3], 0.0, 1e-3);
    ANEAR(m[3 * 12 + 11], 30.0, 1e-3);
    w[3] = 104.f, step(0.1f);             // 4 units on: a fifth of the way is made up
    ANEAR(m[3 * 12 + 3], -3.2, 1e-3);
    w[3] = 204.f, step(0.1f);             // far away: never more than 8 behind, and 2 * 0.1 of these made up too
    ANEAR(m[3 * 12 + 3], -6.4, 1e-3);
    for (int i = 0; i < 200; i++) step(0.1f);
    ANEAR(m[3 * 12 + 3], 0.0, 0.25);
    step(0.f);
    ANEAR(m[3 * 12 + 3], 0.0, 1e-3);

    opt.lags["NPC Bone3"] = {0.f, 5.f, 0.f};
    d = anim_build_osks(sk, opt);
    ACHECK(osk_anim_skeleton_bind(&s, d.data(), (u32)d.size(), 4) == OSK_OK);
    w[3] = 0.f, step(0.f);
    const f32 q[12] = {0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0};
    memcpy(w, q, sizeof w), step(0.1f);   // turned by 90 degrees: it follows half the way
    ANEAR(m[3 * 12 + 0], std::cos(3.14159265 / 4), 1e-3);
    ANEAR(m[3 * 12 + 1], std::sin(3.14159265 / 4), 1e-3);
    ANEAR(m[3 * 12 + 11], 30.0, 1e-3);

    const size_t off = offsetof(OskSkelHeader, lag_offset);
    u32 far = (u32)d.size();
    std::memcpy(&d[off], &far, 4); // a broken table: it plays without trailing
    ACHECK(osk_anim_skeleton_bind(&s, d.data(), (u32)d.size(), 4) == OSK_OK && !s.lag_count);
}

bool lower_hkx_path(const char *p) {
    if (!p || std::strncmp(p, "meshes/actors/", 14) != 0) return false;
    size_t n = std::strlen(p);
    if (n < 5 || std::strcmp(p + n - 4, ".hkx") != 0) return false;
    for (size_t i = 0; i < n; i++)
        if (p[i] >= 'A' && p[i] <= 'Z') return false;  // pak keys hash the lowercase path
    return true;
}

void test_set_table_and_builtin_list() {
    std::vector<std::string> lines = anim_builtin_lines("sets");
    std::set<std::string> have(lines.begin(), lines.end());
    ACHECK(OSK_ANIM_SET_COUNT >= 40);
    std::set<std::string> skels;
    u32 human = 0, dragon = 0, extended = 0;
    for (unsigned i = 0; i < OSK_ANIM_SET_COUNT; i++) {
        const OskAnimSetDesc &d = kOskAnimSets[i];
        if (!lower_hkx_path(d.skeleton)) { std::fprintf(stderr, "set %u: bad skeleton path %s\n", i, d.skeleton ? d.skeleton : "(null)"); g_anim_fail++; continue; }
        ACHECK(skels.insert(d.skeleton).second);  // one row per skeleton
        ACHECK(d.idle[0] != nullptr);
        human += (d.flags & OSK_ASET_HUMAN) != 0;
        dragon += (d.flags & OSK_ASET_DRAGON) != 0;
        std::string cs = d.clip_skeleton ? d.clip_skeleton : d.skeleton;
        if (d.ext_nif) {
            extended++;
            ACHECK(d.clip_skeleton && d.ext_prefix && d.ext_prefix[0]);
            ACHECK(have.count("extend " + std::string(d.skeleton) + "|" + cs + "|" + d.ext_nif + "|" + d.ext_prefix) == 1);
        }
        ACHECK(have.count("skeleton " + cs) == 1);
        const char *const *lists[] = {d.idle, d.walk, d.run, d.attack, d.stagger, d.death};
        const int n[] = {3, 3, 2, 2, 2, 2};
        for (int l = 0; l < 6; l++)
            for (int k = 0; k < n[l] && lists[l][k]; k++) {
                if (!lower_hkx_path(lists[l][k])) { std::fprintf(stderr, "set %s: bad clip %s\n", d.skeleton, lists[l][k]); g_anim_fail++; }
                if (!have.count("anim " + cs + " " + lists[l][k])) { std::fprintf(stderr, "missing anim line %s\n", lists[l][k]); g_anim_fail++; }
            }
        for (const char *t : {d.turn_l, d.turn_r})
            if (t) ACHECK(lower_hkx_path(t) && have.count("anim " + cs + " " + t) == 1);
        if (const OskArmSetDesc *a = osk_arm_set(d.skeleton))  // a weapon in hand: every clip the engine looks for is converted
            for (const char *c : a->clip)
                if (c) ACHECK(lower_hkx_path(c) && have.count("anim " + cs + " " + c) == 1);
    }
    // people, draugr and skeletons, falmer and giants draw what they carry; nobody has a swing without the stance for it
    for (const char *s : {"character/character assets female/skeletonbeast_female.hkx", "draugr/character assets/skeletons.hkx",
                          "draugr/character assets/skeletonf.hkx", "falmer/character assets/skeleton.hkx", "giant/character assets/skeleton.hkx"})
        ACHECK(osk_arm_set((std::string("meshes/actors/") + s).c_str()) != nullptr);
    ACHECK(osk_arm_set("meshes/actors/canine/character assets wolf/skeleton.hkx") == nullptr);
    // a dwarven sphere and a ballista shoot with a part of themselves, nobody else
    const OskArmSetDesc *sphere = osk_arm_set("meshes/actors/dwarvenspherecenturion/character assets/skeleton.hkx");
    ACHECK(sphere && sphere->built_in && sphere->clip[2 * OSK_ARM_CLIPS] && !sphere->clip[0]);
    for (const OskArmSetDesc &a : kOskArmSets) ACHECK(!a.built_in || &a == sphere || &a == osk_arm_set("meshes/actors/dlc02/dwarvenballistacenturion/character assets/skeleton.hkx"));
    for (const OskArmSetDesc &a : kOskArmSets)
        for (int k = 0; k < OSK_ARM_KINDS; k++) ACHECK(!a.clip[k * OSK_ARM_CLIPS] == !a.clip[k * OSK_ARM_CLIPS + 3]);
    ACHECK(human == 4);     // male, female, beast male, beast female
    ACHECK(dragon == 1);
    ACHECK(extended == 2);  // the beast skeletons
    for (const char *c : {OSK_DRAGON_CLIP_LAND, OSK_DRAGON_CLIP_TAKEOFF, OSK_DRAGON_CLIP_BREATH, OSK_DRAGON_CLIP_HOVER_BREATH,
                          OSK_DRAGON_CLIP_DEATH_AIR})
        ACHECK(lower_hkx_path(c) && have.count(std::string("anim meshes/actors/dragon/character assets/skeleton.hkx ") + c) == 1);
    // "all" = the default list + the same set lines, without duplicates
    std::vector<std::string> all = anim_builtin_lines("all");
    std::set<std::string> uniq(all.begin(), all.end());
    ACHECK(uniq.size() == all.size() && all.size() > lines.size());
    for (const std::string &l : lines) ACHECK(uniq.count(l) == 1);
}

}  // namespace

int main() {
    test_extend_skeleton();
    test_extended_binding_and_clip_match();
    test_extended_bind_validation();
    test_trailing_bone();
    test_set_table_and_builtin_list();
    if (g_anim_fail) std::fprintf(stderr, "%d failures\n", g_anim_fail);
    else std::printf("test_anim_chars4: OK\n");
    return g_anim_fail ? 1 : 0;
}
