// The beast races' tails: see tails_build.h, osk/tails.h.
#include "tails_build.h"

#include "anim_build.h"
#include "hkx.h"
#include "hkx_bsa.h"

#include "common/pak_writer.h"
#include "pak_read.h"

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/tails.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace oskanim {

static bool starts(const std::string &s, const char *p) { return s.compare(0, std::strlen(p), p) == 0; }

std::string tail_clip_for(const std::string &body, bool (*has)(void *, const std::string &), void *user, bool *hold) {
    *hold = false;
    if (has(user, body)) return body;
    // the game's tail project has nothing under that name: the nearest it has
    auto pick = [&](const std::string &n) { return has(user, n) ? n : std::string(); };
    if (starts(body, "chair_") || starts(body, "idlechair")) { *hold = true; return pick("chair_frontentervar1"); }
    if (starts(body, "cartprisoner")) return pick("carttravelplayeridle");
    if (starts(body, "cartdriver")) return pick("carttraveldriveridle");
    if (starts(body, "swim")) return pick("swimforward");
    if (starts(body, "sneak")) {
        if (body.find("run") != std::string::npos) return pick("sneakrun_forward");
        if (body.find("walk") != std::string::npos) return pick("sneakwalk_forward");
        return pick("sneakmtidle");
    }
    for (const char *w : {"1hm_", "2hm_", "2hw_", "h2h_", "bow_", "mt_"}) {
        if (!starts(body, w)) continue;
        const std::string rest = body.substr(std::strlen(w));
        for (const char *o : {"1hm_", "mt_"})
            if ((starts(rest, "run") || starts(rest, "walk") || starts(rest, "sprint")) && has(user, o + rest)) return o + rest;
        if (std::strcmp(w, "mt_") && (starts(rest, "idle") || starts(rest, "attack") || starts(rest, "block"))) return pick(starts(body, "2h") ? "2hm_idle" : "1hm_idle");
    }
    return std::string();
}

// One clip of the tail project; false when it is none (carttraveldriverenter is a whole body's).
static bool tail_read(const HkxBsa &bsa, const std::string &path, HkxPack &pk, HkxSplineAnim &an, HkxBinding &bd, std::string *err) {
    const HkxBsaFile *f = bsa.find(path);
    std::vector<u8> d;
    if (!f || !bsa.extract(*f, d, err) || !pk.parse(std::move(d), err) || !hkx_read_animation(pk, an, bd, err)) return false;
    if (bd.track_to_bone.empty()) for (u32 t = 0; t < an.num_tracks; t++) bd.track_to_bone.push_back((s16)t);
    for (s16 b : bd.track_to_bone) if (b < 0 || b >= (int)OSK_TAILS_BONES) { *err = "not a tail's"; return false; }
    return true;
}

int cmd_tails(const HkxBsa &bsa, const char *out, const std::vector<std::string> &paks) {
    static const char dir[] = "meshes/auxbones/tail/animations/", body_dir[] = "meshes/actors/character/animations/";
    static const char beast[] = "meshes/actors/character/character assets/skeletonbeast.hkx";
    std::string err;
    // where the tail's bones are in the beast skeleton, and how they rest there
    std::set<u64> played;
    std::vector<u8> sk;
    for (auto &p : paks) {
        oska::PakReader r;
        if (!r.open(p, &err)) { std::fprintf(stderr, "cannot read %s: %s\n", p.c_str(), err.c_str()); return 1; }
        for (auto &e : r.entries()) {
            if (e.type == OSK_ASSET_ANIM) played.insert(e.key);
            if (sk.empty() && e.key == osk_path_key(beast) && !r.read(e.key, sk, &err)) { std::fprintf(stderr, "%s: %s\n", beast, err.c_str()); return 1; }
        }
    }
    if (sk.size() < sizeof(OskSkelHeader)) { std::fprintf(stderr, "no %s in the paks given\n", beast); return 1; }
    const OskSkelHeader *sh = (const OskSkelHeader *)sk.data();
    const u32 *hash = (const u32 *)(sk.data() + sh->name_hash_offset);
    const f32 *bind = (const f32 *)(sk.data() + sh->bind_offset);
    OskTailsHeader h{};
    h.magic = OSK_TAILS_MAGIC, h.version = OSK_TAILS_VERSION, h.first_bone = sh->bone_count;
    for (u32 b = 0; b < OSK_TAILS_BONES; b++) h.bone[b] = osk_anim_name_hash(("TailBone0" + std::to_string(b + 1)).c_str());
    for (u32 b = 0; b < sh->bone_count; b++) if (hash[b] == h.bone[0]) h.first_bone = b;
    for (u32 b = 0; b < OSK_TAILS_BONES; b++)
        if (h.first_bone + b >= sh->bone_count || hash[h.first_bone + b] != h.bone[b]) { std::fprintf(stderr, "%s: TailBone01..05 do not follow each other\n", beast); return 1; }
    HkxSkeleton tail; // the beast skeleton as far as the clips need it: the right numbers, the tail's rest pose
    tail.name = "tail";
    for (u32 b = 0; b < h.first_bone + OSK_TAILS_BONES; b++) {
        const u32 st = sh->bone_stride;
        tail.ref_pose.emplace_back();
        HkxQs *q = &tail.ref_pose.back();
        for (int c = 0; c < 4; c++) q->q[c] = bind[c * st + b];
        for (int c = 0; c < 3; c++) q->t[c] = bind[(4 + c) * st + b], q->s[c] = bind[7 * st + b];
        tail.bones.push_back(b < h.first_bone ? "" : "TailBone0" + std::to_string(b - h.first_bone + 1));
        tail.parents.push_back(b <= h.first_bone ? -1 : (int)b - 1);
    }
    std::set<std::string> names;
    std::map<u64, std::string> bodies; // key -> name
    for (auto &f : bsa.files()) {
        if (f.path.size() < 5 || f.path.compare(f.path.size() - 4, 4, ".hkx")) continue;
        const std::string n = f.path.substr(f.path.rfind('/') + 1, f.path.size() - f.path.rfind('/') - 5);
        if (starts(f.path, dir)) {
            HkxPack pk;
            HkxSplineAnim an;
            HkxBinding bd;
            if (tail_read(bsa, f.path, pk, an, bd, &err)) names.insert(n);
            else std::printf("tails: %s left out: %s\n", n.c_str(), err.c_str());
        }
        else if (starts(f.path, body_dir) && played.count(osk_path_key(f.path.c_str())))
            bodies[osk_path_key(f.path.c_str())] = f.path.find("/horse_rider/") != std::string::npos ? "horse_" + n : n;
    }
    for (auto &n : names) { // the rider's: getting on and off, and with a weapon out (clips of another archive)
        if (!starts(n, "horse_")) continue;
        const std::string rider = std::string(body_dir) + "horse_rider/", rest = n.substr(6);
        for (const std::string &p : {rider + rest + ".hkx", rider + "patch/mc_1hm_" + rest + ".hkx"}) {
            const u64 k = osk_path_key(p.c_str());
            if (played.count(k)) bodies[k] = n;
        }
    }
    std::map<std::string, u32> index;
    std::vector<std::string> order;
    auto use = [&](const std::string &n) {
        auto it = index.find(n);
        if (it == index.end()) it = index.emplace(n, (u32)order.size()).first, order.push_back(n);
        return it->second;
    };
    if (!names.count("mt_idle")) { std::fprintf(stderr, "no tail clips in the archive\n"); return 1; }
    h.idle = use("mt_idle");
    std::vector<OskTailsRow> rows;
    u32 own = 0;
    for (auto &b : bodies) { // (ascending keys)
        bool hold = false;
        const std::string t = tail_clip_for(b.second, [](void *u, const std::string &n) { return ((std::set<std::string> *)u)->count(n) != 0; }, &names, &hold);
        if (t.empty()) continue;
        own += t == b.second;
        rows.push_back({b.first, use(t), hold ? (u32)OSK_TAIL_HOLD : 0u});
    }
    std::vector<std::vector<u8>> clips;
    AnimBuildOptions opt;
    double secs = 0;
    for (auto &n : order) {
        HkxPack pk;
        HkxSplineAnim an;
        HkxBinding bd;
        if (!tail_read(bsa, dir + n + ".hkx", pk, an, bd, &err)) { std::fprintf(stderr, "%s: %s\n", n.c_str(), err.c_str()); return 1; }
        for (auto &b : bd.track_to_bone) b = (s16)(b + h.first_bone);
        AnimStats st;
        std::vector<u8> pl = anim_build_oska(tail, osk_path_key(beast), an, bd, opt, &st, &err);
        if (pl.empty()) { std::fprintf(stderr, "%s: %s\n", n.c_str(), err.c_str()); return 1; }
        secs += st.duration;
        clips.push_back(std::move(pl));
    }
    h.row_count = (u32)rows.size(), h.clip_count = (u32)clips.size();
    std::vector<OskTailsClip> table;
    size_t at = sizeof h + rows.size() * sizeof(OskTailsRow) + clips.size() * sizeof(OskTailsClip);
    for (auto &c : clips) at = (at + 15) & ~(size_t)15, table.push_back({(u32)at, (u32)c.size()}), at += c.size();
    h.total_size = (u32)at;
    std::vector<u8> b(at, 0);
    std::memcpy(b.data(), &h, sizeof h);
    std::memcpy(b.data() + sizeof h, rows.data(), rows.size() * sizeof(OskTailsRow));
    std::memcpy(b.data() + sizeof h + rows.size() * sizeof(OskTailsRow), table.data(), table.size() * sizeof(OskTailsClip));
    for (size_t i = 0; i < clips.size(); i++) std::memcpy(b.data() + table[i].offset, clips[i].data(), clips[i].size());
    osk::PakWriter pw;
    if (!pw.open(out) || !pw.add(osk_path_key(OSK_TAILS_KEY_PATH), OSK_ASSET_RAW, b.data(), b.size(), OSK_TAILS_KEY_PATH) || !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out);
        return 1;
    }
    std::printf("tails: %zu clips (%.0f s), %u body clips with a tail of their own, %zu with the nearest, %zu with the idle one; %zu bytes\n", clips.size(), secs, own,
                rows.size() - own, bodies.size() - rows.size(), b.size());
    return 0;
}

}  // namespace oskanim
