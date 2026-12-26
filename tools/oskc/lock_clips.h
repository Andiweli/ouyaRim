// The lockpicking menu's three models and the clips they are played with -> 'LKCL' of doors.osk (osk/records_door.h).
#pragma once
#include "bsa.h"
#include "nif_seq.h"

#include <osk/records_door.h>

#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace oska {

// rows: key -> where its u32s begin in `lists` and how many there are. False (and why) when a model or a clip is not there.
inline bool lock_clips(const BsaSet &bsa, std::map<u32, OskRecList> &rows, std::vector<u32> &lists, std::string &why) {
    static const struct { const char *file, *node[OSK_LOCK_NODES], *clip[OSK_LOCK_CLIPS]; } models[OSK_LOCK_MODELS] = {
        {"lockpickshiv01.nif", {"LockPickLockTumble", "LockPickLock01", "Shiv"}, {"Intro", "Rotate", nullptr}},
        {"lockpick01.nif", {"LockPickBody", "LockPick01", nullptr}, {"Intro", "PickDamage", "PickBreak"}},
        {"lockpickskeletonkey01.nif", {"SkeletonKey", nullptr, nullptr}, {"Intro", "PickDamage", "PickBreak"}},
    };
    for (u32 m = 0; m < OSK_LOCK_MODELS; m++) {
        std::vector<u8> d;
        NifFile nif;
        NifParseOptions opt;
        opt.node_worlds = true; // whose parent is whose
        if (!bsa.extract(std::string("meshes/interface/lockpicking/") + models[m].file, d, &why) || !nif_parse(d.data(), d.size(), opt, nif, why)) return false;
        const seq::File f{d, nif};
        for (u32 c = 0; c < OSK_LOCK_CLIPS; c++) {
            if (!models[m].clip[c]) continue;
            seq::Sequence q;
            if (!f.sequence(models[m].clip[c], q, why)) { why = std::string(models[m].file) + ": no " + models[m].clip[c]; return false; }
            const u32 frames = (u32)std::lround((q.stop - q.start) * 30) + 1; // as they are keyed
            u32 nodes = 0;
            while (nodes < OSK_LOCK_NODES && models[m].node[nodes]) nodes++;
            const u32 first = (u32)lists.size();
            const auto put = [&](f32 v) { u32 u; std::memcpy(&u, &v, 4); lists.push_back(u); };
            put(q.stop - q.start), lists.push_back(frames), lists.push_back(nodes);
            for (u32 i = 0; i < frames; i++) {
                const auto now = seq::pose_at(q, q.start + (q.stop - q.start) * (f32)i / (f32)(frames - 1), nif.node_local);
                for (u32 n = 0; n < nodes; n++) { // the model's space, from where the node rests in it to where it is now
                    seq::M a = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, b = a;
                    std::string at = models[m].node[n];
                    if (!nif.node_local.count(at)) { why = std::string(models[m].file) + ": no node " + at; return false; }
                    while (nif.node_local.count(at)) {
                        const auto it = now.find(at);
                        a = seq::mul(seq::wide(it != now.end() ? it->second : nif.node_local.at(at)), a);
                        b = seq::mul(seq::wide(nif.node_local.at(at)), b);
                        const auto up = nif.node_parent_by_name.find(at);
                        if (up == nif.node_parent_by_name.end() || up->second == at) break;
                        at = up->second;
                    }
                    for (double v : seq::mul(a, seq::inverse(b))) put((f32)v);
                }
            }
            rows[OSK_LOCK_KEY(m, c)] = OskRecList{first, (u32)lists.size() - first};
        }
    }
    return true;
}

} // namespace oska
