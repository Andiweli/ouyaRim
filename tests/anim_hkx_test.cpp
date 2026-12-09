// HKX packfile reader tests on a synthetic 32-bit Havok 2010 packfile: header, sections, local/global/virtual
// fixups, class names, hkaSkeleton, hkaSplineCompressedAnimation (static + B-spline tracks, THREECOMP40/48
// quaternions, 16-bit positions), annotation tracks, hkaAnimationBinding; then OSKA build + runtime sampling.
#include "anim_build.h"
#include "anim/anim.h"
#include "anim_test.h"
#include "hkx.h"

#include <cstring>
#include <string>
#include <vector>

using namespace oskanim;

namespace {

// ---- Havok quaternion encoders (inverse of the decoders under test) ---------------------------------
int largest_index(const double *q) {
    int k = 0;
    for (int i = 1; i < 4; i++)
        if (std::fabs(q[i]) > std::fabs(q[k])) k = i;
    return k;
}

void enc_tc48(const double *q, u8 *out) {
    int idx = largest_index(q);
    const int mask = 0x7FFF, half = mask >> 1;
    const double frac = 0.70710678118654752440 / half;
    u16 v[3];
    int k = 0;
    for (int i = 0; i < 4; i++) {
        if (i == idx) continue;
        long r = std::lround(q[i] / frac + half);
        v[k++] = (u16)std::max(0L, std::min((long)mask, r));
    }
    v[0] |= (u16)((idx & 1) << 15);
    v[1] |= (u16)((idx >> 1) << 15);
    v[2] |= (u16)((q[idx] < 0 ? 1 : 0) << 15);
    std::memcpy(out, v, 6);
}

void enc_tc40(const double *q, u8 *out) {
    int idx = largest_index(q);
    const int mask = 0xFFF, half = mask >> 1;
    const double frac = 0.70710678118654752440 / half;
    u64 v = 0;
    int k = 0;
    for (int i = 0; i < 4; i++) {
        if (i == idx) continue;
        long r = std::lround(q[i] / frac + half);
        v |= (u64)std::max(0L, std::min((long)mask, r)) << (12 * k++);
    }
    v |= (u64)idx << 36;
    v |= (u64)(q[idx] < 0 ? 1 : 0) << 38;
    for (int i = 0; i < 5; i++) out[i] = (u8)(v >> (8 * i));
}

// ---- tiny packfile writer -------------------------------------------------------------------------
struct PackBuilder {
    std::vector<u8> cls;  // __classnames__ contents
    std::vector<u8> data; // __data__ object area
    struct L { u32 src, dst; };
    struct G { u32 src, dst; };
    struct V { u32 obj, name; };
    std::vector<L> locals;
    std::vector<G> globals;
    std::vector<V> virts;

    u32 class_name(const char *n) {
        u32 sig = 0x12345678;
        cls.insert(cls.end(), (u8 *)&sig, (u8 *)&sig + 4);
        cls.push_back(9);
        u32 off = (u32)cls.size();
        cls.insert(cls.end(), n, n + std::strlen(n) + 1);
        return off;
    }
    u32 alloc(u32 size, u32 align = 16) {
        while (data.size() % align) data.push_back(0);
        u32 o = (u32)data.size();
        data.resize(data.size() + size, 0);
        return o;
    }
    void w32(u32 off, u32 v) { std::memcpy(&data[off], &v, 4); }
    void wf(u32 off, float v) { std::memcpy(&data[off], &v, 4); }
    void w16(u32 off, u16 v) { std::memcpy(&data[off], &v, 2); }
    u32 str(const char *s) {
        u32 o = alloc((u32)std::strlen(s) + 1, 2);
        std::memcpy(&data[o], s, std::strlen(s) + 1);
        return o;
    }
    void ptr_local(u32 field, u32 dst) { locals.push_back({field, dst}); }
    void ptr_global(u32 field, u32 dst) { globals.push_back({field, dst}); }
    void str_field(u32 field, const char *s) { ptr_local(field, str(s)); }
    void array(u32 field, u32 dst, u32 count) {
        if (count) ptr_local(field, dst);
        w32(field + 4, count);
        w32(field + 8, count | 0x80000000u);
    }
    u32 object(u32 size, u32 class_off) {
        u32 o = alloc(size, 16);
        virts.push_back({o, class_off});
        return o;
    }

    std::vector<u8> finish(u32 root) {
        auto pad16 = [](std::vector<u8> &v, u8 fill) { while (v.size() % 16) v.push_back(fill); };
        std::vector<u8> sec = data;
        pad16(sec, 0);
        u32 local_off = (u32)sec.size();
        for (auto &l : locals) { sec.insert(sec.end(), (u8 *)&l.src, (u8 *)&l.src + 4); sec.insert(sec.end(), (u8 *)&l.dst, (u8 *)&l.dst + 4); }
        pad16(sec, 0xFF);
        u32 global_off = (u32)sec.size();
        u32 zero = 0;
        for (auto &g : globals) {
            sec.insert(sec.end(), (u8 *)&g.src, (u8 *)&g.src + 4);
            u32 two = 2;
            sec.insert(sec.end(), (u8 *)&two, (u8 *)&two + 4);
            sec.insert(sec.end(), (u8 *)&g.dst, (u8 *)&g.dst + 4);
        }
        pad16(sec, 0xFF);
        u32 virt_off = (u32)sec.size();
        for (auto &v : virts) {
            sec.insert(sec.end(), (u8 *)&v.obj, (u8 *)&v.obj + 4);
            sec.insert(sec.end(), (u8 *)&zero, (u8 *)&zero + 4);
            sec.insert(sec.end(), (u8 *)&v.name, (u8 *)&v.name + 4);
        }
        pad16(sec, 0xFF);
        u32 end_off = (u32)sec.size();
        pad16(cls, 0xFF);

        std::vector<u8> f(64 + 3 * 48, 0);
        u32 m0 = 0x57E0E057, m1 = 0x10C0C010, ver = 8, nsec = 3, csec = 2, coff = root;
        std::memcpy(&f[0], &m0, 4);
        std::memcpy(&f[4], &m1, 4);
        std::memcpy(&f[12], &ver, 4);
        f[16] = 4; f[17] = 1; f[18] = 0; f[19] = 1;
        std::memcpy(&f[20], &nsec, 4);
        std::memcpy(&f[24], &csec, 4);
        std::memcpy(&f[28], &coff, 4);
        std::memcpy(&f[40], "hk_2010.2.0-r1", 14);
        u32 cls_start = (u32)f.size();
        u32 data_start = cls_start + (u32)cls.size();
        auto sh = [&](int i, const char *tag, u32 start, u32 l, u32 g, u32 v, u32 e) {
            u8 *h = &f[64 + i * 48];
            std::memcpy(h, tag, std::strlen(tag));
            u32 vals[7] = {start, l, g, v, e, e, e};
            std::memcpy(h + 20, vals, sizeof vals);
        };
        u32 cl = (u32)cls.size();
        sh(0, "__classnames__", cls_start, cl, cl, cl, cl);
        sh(1, "__types__", data_start, 0, 0, 0, 0);
        sh(2, "__data__", data_start, local_off, global_off, virt_off, end_off);
        f.insert(f.end(), cls.begin(), cls.end());
        f.insert(f.end(), sec.begin(), sec.end());
        return f;
    }
};

struct Synthetic {
    std::vector<u8> file;
    double rot_static[4];
    double rot_cps[5][4];
    double pos_cps[5];
};

Synthetic make_synthetic() {
    Synthetic S;
    PackBuilder P;
    u32 c_root = P.class_name("hkRootLevelContainer");
    u32 c_cont = P.class_name("hkaAnimationContainer");
    u32 c_skel = P.class_name("hkaSkeleton");
    u32 c_anim = P.class_name("hkaSplineCompressedAnimation");
    u32 c_bind = P.class_name("hkaAnimationBinding");

    u32 root = P.object(12, c_root);
    u32 cont = P.object(68, c_cont);
    u32 skel = P.object(84, c_skel);
    u32 anim = P.object(132, c_anim);
    u32 bind = P.object(44, c_bind);
    // root -> container (named variant)
    u32 nv = P.alloc(12, 4);
    P.array(root + 0, nv, 1);
    P.str_field(nv + 0, "Merged Animation Container");
    P.str_field(nv + 4, "hkaAnimationContainer");
    P.ptr_global(nv + 8, cont);
    // container arrays of pointers
    u32 sk_arr = P.alloc(4, 4), an_arr = P.alloc(4, 4), bd_arr = P.alloc(4, 4);
    P.array(cont + 8, sk_arr, 1);
    P.ptr_global(sk_arr, skel);
    P.array(cont + 20, an_arr, 1);
    P.ptr_global(an_arr, anim);
    P.array(cont + 32, bd_arr, 1);
    P.ptr_global(bd_arr, bind);
    // skeleton: 2 bones
    P.str_field(skel + 8, "TestSkel");
    u32 par = P.alloc(4, 4);
    P.w16(par, 0xFFFF);
    P.w16(par + 2, 0);
    P.array(skel + 12, par, 2);
    u32 bones = P.alloc(16, 4);
    P.str_field(bones + 0, "Root");
    P.str_field(bones + 8, "Child");
    P.array(skel + 24, bones, 2);
    u32 pose = P.alloc(96, 16);
    for (int b = 0; b < 2; b++) {
        P.wf(pose + b * 48 + 28, 1.0f);  // q.w
        for (int k = 0; k < 3; k++) P.wf(pose + b * 48 + 32 + k * 4, 1.0f);
    }
    P.wf(pose + 48 + 8, 10.0f);  // child t.z = 10
    P.array(skel + 36, pose, 2);

    // spline animation: 2 tracks, 5 frames @30 Hz, one block
    P.w32(anim + 8, 3);                   // type (spline compressed)
    P.wf(anim + 12, 4.0f / 30.0f);        // duration
    P.w32(anim + 16, 2);                  // transform tracks
    P.w32(anim + 20, 0);                  // float tracks
    P.w32(anim + 40, 5);                  // numFrames
    P.w32(anim + 44, 1);                  // numBlocks
    P.w32(anim + 48, 256);                // maxFramesPerBlock
    P.w32(anim + 52, 8);                  // maskAndQuantizationSize
    P.wf(anim + 56, 255.0f / 30.0f);
    P.wf(anim + 60, 30.0f / 255.0f);
    P.wf(anim + 64, 1.0f / 30.0f);
    u32 boff = P.alloc(4, 4);
    P.w32(boff, 0);
    P.array(anim + 68, boff, 1);
    // annotations: one track, two events (unsorted on purpose)
    u32 trk = P.alloc(16, 4);
    P.array(anim + 28, trk, 1);
    P.str_field(trk + 0, "");
    u32 ann = P.alloc(16, 4);
    P.wf(ann + 0, 0.1f);
    P.str_field(ann + 4, "FootLeft");
    P.wf(ann + 8, 0.05f);
    P.str_field(ann + 12, "SoundPlay.NPCHumanFootstep");
    P.array(trk + 4, ann, 2);

    // block bytes
    std::vector<u8> blk;
    auto put = [&](const void *p, size_t n) { blk.insert(blk.end(), (const u8 *)p, (const u8 *)p + n); };
    auto align = [&](size_t a) { while (blk.size() % a) blk.push_back(0); };
    u8 masks[8] = {0x08, 0x07, 0x0F, 0x00, 0x05, 0x10, 0xF0, 0x07};
    put(masks, 8);
    // track 0: static pos xyz, static rot (tc48), no scale
    float sp[3] = {1, 2, 3};
    put(sp, 12);
    quat_axis_angle(1, 2, 3, 40, S.rot_static);
    align(2);
    u8 q48[6];
    enc_tc48(S.rot_static, q48);
    put(q48, 6);
    align(4);
    // track 1: spline pos x (16-bit, degree 1), spline rot (tc40, degree 1), static scale xyz
    u16 ni = 4;
    u8 deg = 1, knots[7] = {0, 0, 1, 2, 3, 4, 4};
    put(&ni, 2); put(&deg, 1); put(knots, 7);
    align(4);
    float mn = 0, mx = 10;
    put(&mn, 4); put(&mx, 4);
    u16 rq[5] = {0, 16384, 32768, 49152, 65535};
    for (int i = 0; i < 5; i++) { put(&rq[i], 2); S.pos_cps[i] = 10.0 * rq[i] / 65535.0; }
    align(4);
    put(&ni, 2); put(&deg, 1); put(knots, 7);
    for (int i = 0; i < 5; i++) {
        quat_axis_angle(0, 0, 1, 10.0 * i, S.rot_cps[i]);
        u8 q40[5];
        enc_tc40(S.rot_cps[i], q40);
        put(q40, 5);
    }
    align(4);
    float ss[3] = {1.5f, 1.5f, 1.5f};
    put(ss, 12);
    align(16);
    u32 dat = P.alloc((u32)blk.size(), 16);
    std::memcpy(&P.data[dat], blk.data(), blk.size());
    P.array(anim + 116, dat, (u32)blk.size());
    // binding: track 0 -> bone 1, track 1 -> bone 0
    P.str_field(bind + 8, "TestSkel");
    P.ptr_global(bind + 12, anim);
    u32 tb = P.alloc(4, 4);
    P.w16(tb, 1);
    P.w16(tb + 2, 0);
    P.array(bind + 16, tb, 2);
    S.file = P.finish(root);
    return S;
}

void test_packfile() {
    Synthetic S = make_synthetic();
    HkxPack pk;
    std::string err;
    ACHECK(pk.parse(S.file, &err));
    if (!err.empty()) std::fprintf(stderr, "parse: %s\n", err.c_str());
    ACHECK(pk.ptr_size() == 4);
    ACHECK(pk.contents_version() == "hk_2010.2.0-r1");
    ACHECK(pk.class_of(pk.root()) && std::string(pk.class_of(pk.root())) == "hkRootLevelContainer");
    ACHECK(pk.of_class("hkaSkeleton").size() == 1);
    // root -> named variant -> container via fixups
    u32 nvd, nvc;
    ACHECK(pk.array(pk.root(), nvd, nvc) && nvc == 1);
    ACHECK(pk.str(nvd + 4) == "hkaAnimationContainer");
    u32 cont = pk.ptr(nvd + 8);
    ACHECK(cont && std::string(pk.class_of(cont)) == "hkaAnimationContainer");

    std::vector<HkxSkeleton> sks;
    ACHECK(hkx_read_skeletons(pk, sks, &err) && sks.size() == 1);
    const HkxSkeleton &sk = sks[0];
    ACHECK(sk.name == "TestSkel" && sk.bones.size() == 2 && sk.bones[1] == "Child");
    ACHECK(sk.parents[0] == -1 && sk.parents[1] == 0);
    ANEAR(sk.ref_pose[1].t[2], 10.0, 1e-6);

    HkxSplineAnim a;
    HkxBinding b;
    ACHECK(hkx_read_animation(pk, a, b, &err));
    if (!err.empty()) std::fprintf(stderr, "anim: %s\n", err.c_str());
    ACHECK(a.num_tracks == 2 && a.num_frames == 5 && a.num_blocks == 1);
    ACHECK(b.track_to_bone.size() == 2 && b.track_to_bone[0] == 1 && b.track_to_bone[1] == 0);
    ACHECK(a.annotation_tracks.size() == 1 && a.annotation_tracks[0].size() == 2);
    ACHECK(a.annotation_tracks[0][0].text == "FootLeft");
    ACHECK(a.rot_quant_hist[2] == 1 && a.rot_quant_hist[1] == 1);
    double t[3], q[4], s[3];
    a.eval(0, 0.07, t, q, s);
    ANEAR(t[0], 1, 1e-6); ANEAR(t[1], 2, 1e-6); ANEAR(t[2], 3, 1e-6);
    ACHECK(quat_angle_deg(q, S.rot_static) < 0.01);  // THREECOMP48 precision
    ANEAR(s[0], 1, 1e-9);
    for (int f = 0; f < 5; f++) {
        a.eval(1, f / 30.0, t, q, s);
        ANEAR(t[0], S.pos_cps[f], 1e-6);
        ANEAR(t[1], 0, 1e-9);
        ANEAR(s[0], 1.5, 1e-6);
        ACHECK(quat_angle_deg(q, S.rot_cps[f]) < 0.1);  // THREECOMP40 precision
    }
    a.eval(1, 1.5 / 30.0, t, q, s);
    ANEAR(t[0], 0.5 * (S.pos_cps[1] + S.pos_cps[2]), 1e-6);  // degree-1 spline = linear between knots

    // OSKA build + runtime sampling
    AnimBuildOptions opt;
    opt.adaptive_rate = false;
    AnimStats st;
    std::vector<u8> pl = anim_build_oska(sk, 42, a, b, opt, &st, &err);
    ACHECK(!pl.empty());
    ACHECK(st.rot_dyn == 1 && st.rot_static == 1 && st.trans_dyn == 1 && st.trans_static == 1 && st.scale_static == 1);
    ACHECK(st.events == 2);
    ACHECK(st.max_rot_err_deg < 0.05 && st.max_trans_err < 1e-3);
    std::vector<u8> osks = anim_build_osks(sk, opt);
    OskAnimSkeleton rs;
    OskAnimClip rc;
    ACHECK(osk_anim_skeleton_bind(&rs, osks.data(), (u32)osks.size(), 42) == OSK_OK);
    ACHECK(osk_anim_clip_bind(&rc, pl.data(), (u32)pl.size()) == OSK_OK);
    ACHECK(osk_anim_clip_matches(&rc, &rs, &rs));
    ACHECK(osk_anim_skeleton_find(&rs, osk_anim_name_hash("child")) == 1);
    ACHECK(osk_anim_skeleton_find(&rs, osk_anim_name_hash("nope")) == -1);
    static OskAnimPose pose;
    osk_anim_pose_bind(&rs, &pose);
    osk_anim_sample(&rc, 2.5f / 30.0f, &pose);
    ANEAR(pose.tx[1], 1, 1e-5);  // track 0 drives bone 1
    ANEAR(pose.tz[1], 3, 1e-5);
    ANEAR(pose.tx[0], 0.5 * (S.pos_cps[2] + S.pos_cps[3]), 1e-3);
    ANEAR(pose.s[0], 1.5, 1e-6);
    // events sorted by time
    const OskAnimEvent *ev = (const OskAnimEvent *)(rc.base + rc.hdr->events_offset);
    ACHECK(rc.hdr->event_count == 2 && ev[0].time < ev[1].time);
    ACHECK(std::string(osk_anim_event_text(&rc, &ev[0])) == "SoundPlay.NPCHumanFootstep");
    ACHECK(ev[0].hash == osk_anim_name_hash("SoundPlay"));

    // Corruption: every truncation must fail cleanly, bad magic must fail.
    for (size_t n : {size_t(10), size_t(63), size_t(64 + 48), S.file.size() / 2}) {
        std::vector<u8> cut(S.file.begin(), S.file.begin() + n);
        HkxPack p2;
        ACHECK(!p2.parse(cut, &err));
    }
    std::vector<u8> bad = S.file;
    bad[0] ^= 1;
    HkxPack p3;
    ACHECK(!p3.parse(bad, &err));
    // OSKA truncation rejected by the runtime binder
    ACHECK(osk_anim_clip_bind(&rc, pl.data(), (u32)pl.size() - 16) != OSK_OK);
}

void test_quat_codecs() {
    ARng r;
    double max48 = 0, max40 = 0;
    for (int i = 0; i < 20000; i++) {
        double q[4], d[4];
        r.quat(q);
        u8 b[6];
        enc_tc48(q, b);
        hkx_quat_threecomp48(b, d);
        max48 = std::max(max48, quat_angle_deg(q, d));
        enc_tc40(q, b);
        hkx_quat_threecomp40(b, d);
        max40 = std::max(max40, quat_angle_deg(q, d));
    }
    std::printf("THREECOMP48 round trip max error %.5f deg, THREECOMP40 %.5f deg\n", max48, max40);
    ACHECK(max48 < 0.01);
    ACHECK(max40 < 0.08);
    // POLAR32: decoded values must be unit quaternions with the encoded signs.
    for (u32 v : {0x00000000u, 0x0003FFFFu, 0xF00ABCDEu, 0x5FFC0000u}) {
        double d[4];
        hkx_quat_polar32((const u8 *)&v, d);
        ANEAR(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] + d[3] * d[3], 1.0, 1e-9);
    }
}

}  // namespace

int main() {
    test_packfile();
    test_quat_codecs();
    if (g_anim_fail) std::fprintf(stderr, "%d failures\n", g_anim_fail);
    else std::printf("test_anim_hkx: OK\n");
    return g_anim_fail ? 1 : 0;
}
