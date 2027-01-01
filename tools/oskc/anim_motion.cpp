// animationdatasinglefile.txt parser + behaviour clip generator mapping. See anim_motion.h.
//
// animationdatasinglefile.txt (Skyrim LE), line oriented:
//   <project count>, then one "<Name>.txt" line per project.
//   Per project:  <line count A>, then A lines:
//                   "1", <file count>, files (project-relative), <has clip data 0/1>,
//                   clip blocks: name, clip id, playback speed, crop start, crop end, <trigger count>,
//                                "event:time" lines, blank line
//                 if has clip data: <line count B>, then B lines of motion blocks:
//                   clip id, duration, <translation count>, "t x y z" lines,
//                   <rotation count>, "t qx qy qz qw" lines, blank line
#include "anim_motion.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <sstream>

namespace oskanim {

static std::vector<std::string> split_lines(const std::string &t) {
    std::vector<std::string> v;
    std::string cur;
    for (char c : t) {
        if (c == '\n') { v.push_back(cur); cur.clear(); }
        else if (c != '\r') cur.push_back(c);
    }
    if (!cur.empty()) v.push_back(cur);
    return v;
}

static bool to_int(const std::string &s, int &v) {
    char *e = nullptr;
    long x = std::strtol(s.c_str(), &e, 10);
    if (e == s.c_str()) return false;
    v = (int)x;
    return true;
}

// strtod, not istream: Skyrim's files contain denormals ("-2.52234e-044") that make istream fail.
static std::vector<f32> floats(const std::string &s) {
    std::vector<f32> v;
    const char *p = s.c_str();
    for (;;) {
        char *e = nullptr;
        double x = std::strtod(p, &e);
        if (e == p) break;
        v.push_back((f32)x);
        p = e;
    }
    return v;
}

bool ad_parse(const std::string &text, std::vector<AdProject> &out, std::string *err) {
    std::vector<std::string> L = split_lines(text);
    size_t i = 0;
    auto fail = [&](const std::string &m) { if (err) *err = "animationdata line " + std::to_string(i + 1) + ": " + m; return false; };
    int np;
    if (L.empty() || !to_int(L[0], np) || np <= 0 || (size_t)np + 1 > L.size()) return fail("bad project count");
    i = 1;
    for (int p = 0; p < np; p++) out.push_back(AdProject{L[i++], {}, {}, {}});
    for (int p = 0; p < np; p++) {
        AdProject &P = out[p];
        int na;
        if (i >= L.size() || !to_int(L[i], na) || na < 0 || i + 1 + na > L.size()) return fail("bad block A count for " + P.name);
        size_t a = i + 1, aend = a + na;
        i = aend;
        int nfiles;
        if (na < 3 || !to_int(L[a + 1], nfiles) || nfiles < 0 || a + 2 + nfiles >= aend + 1) return fail("bad file list for " + P.name);
        for (int k = 0; k < nfiles; k++) P.files.push_back(L[a + 2 + k]);
        size_t c = a + 2 + nfiles;
        int has = 0;
        if (c < aend) to_int(L[c++], has);
        while (has && c < aend) {
            AdClip cl;
            if (c + 6 > aend) return fail("truncated clip block in " + P.name);
            cl.name = L[c];
            int ntr;
            if (!to_int(L[c + 1], cl.id) || !to_int(L[c + 5], ntr) || ntr < 0) return fail("bad clip block in " + P.name);
            cl.speed = (f32)std::atof(L[c + 2].c_str());
            cl.crop_start = (f32)std::atof(L[c + 3].c_str());
            cl.crop_end = (f32)std::atof(L[c + 4].c_str());
            c += 6;
            for (int k = 0; k < ntr && c < aend; k++, c++) {
                size_t colon = L[c].rfind(':');
                if (colon == std::string::npos) continue;
                cl.triggers.push_back({L[c].substr(0, colon), (f32)std::atof(L[c].c_str() + colon + 1)});
            }
            if (c < aend && L[c].empty()) c++;
            P.clips.push_back(std::move(cl));
        }
        if (!has) continue;
        int nb;
        if (i >= L.size() || !to_int(L[i], nb) || nb < 0 || i + 1 + nb > L.size()) return fail("bad block B count for " + P.name);
        size_t m = i + 1, mend = m + nb;
        i = mend;
        while (m < mend) {
            if (L[m].empty()) { m++; continue; }
            int id, nt, nr;
            if (m + 3 > mend || !to_int(L[m], id) || !to_int(L[m + 2], nt) || nt < 0) return fail("bad motion block in " + P.name);
            AdMotion mo;
            mo.duration = (f32)std::atof(L[m + 1].c_str());
            m += 3;
            for (int k = 0; k < nt && m < mend; k++, m++) {
                mo.trans.push_back(floats(L[m]));
                if (mo.trans.back().size() != 4) { i = m; return fail("bad translation key '" + L[m] + "' in " + P.name); }
            }
            if (m >= mend || !to_int(L[m], nr) || nr < 0) return fail("bad rotation count in " + P.name);
            m++;
            for (int k = 0; k < nr && m < mend; k++) mo.rot.push_back(floats(L[m++]));
            for (auto &v : mo.trans) if (v.size() != 4) return fail("bad translation key in " + P.name);
            for (auto &v : mo.rot) if (v.size() != 5) return fail("bad rotation key in " + P.name);
            P.motion[id] = std::move(mo);
        }
    }
    return true;
}

static bool ends_with_hkx(const std::string &s) {
    if (s.size() < 4) return false;
    std::string e = s.substr(s.size() - 4);
    for (auto &c : e) c = (char)std::tolower((unsigned char)c);
    return e == ".hkx";
}

// Is the clip generator named like the file (stem, lower case), be it with a blank and ".hkx" ("IdlePickaxe Wall.hkx") or
// for the weapon in hand (1HM_SprintForwardSword, mt_sprintforwardsword)?
static bool named_like(const std::string &name, const std::string &stem) {
    std::string n;
    for (char ch : name) n.push_back(ch == ' ' ? '_' : (char)std::tolower((unsigned char)ch));
    if (ends_with_hkx(n)) n.resize(n.size() - 4);
    if (n == stem) return true;
    const size_t a = n.find('_'), b = stem.find('_');
    return a != std::string::npos && b != std::string::npos && n.substr(a) == stem.substr(b);
}
// Steps, sounds, what the work yields: belongs to the clip, whichever node plays it.
static bool is_done(const std::vector<AdTrigger> &t) {
    for (auto &e : t)
        if (!e.name.compare(0, 9, "SoundPlay") || !e.name.compare(0, 4, "Foot") || e.name == "AddToInventory") return true;
    return false;
}

void behavior_clip_generators(const HkxPack &pk, std::vector<std::pair<std::string, std::string>> &out) {
    for (u32 o : pk.of_class("hkbClipGenerator")) {
        std::string name, anim;
        for (auto &s : pk.strings_in(o, pk.object_end(o))) {
            if (ends_with_hkx(s.second)) {
                if (anim.empty()) anim = s.second;
                else if (name.empty()) name = anim, anim = s.second; /* a node called like its file ("CartPrisonerCExit.hkx") */
            }
            else if (name.empty() && !s.second.empty()) name = s.second;
        }
        if (!anim.empty()) out.push_back({name, anim});
    }
}

bool ad_resolve_project(const HkxBsa &bsa, const std::vector<AdProject> &projects, const std::string &project_name,
                        const std::string &project_dir, std::map<std::string, AnimBehaviorData> &out,
                        std::string *report, std::string *err) {
    const AdProject *P = nullptr;
    for (auto &p : projects)
        if (hkx_norm_path(p.name) == hkx_norm_path(project_name)) P = &p;
    if (!P) { if (err) *err = "project " + project_name + " not in animationdata"; return false; }
    std::map<std::string, const AdClip *> by_name;
    for (auto &c : P->clips) by_name.emplace(c.name, &c);
    std::map<AnimBehaviorData *, const AdClip *> named;
    u32 behaviors = 0, generators = 0, unmatched = 0, with_motion = 0;
    for (auto &f : P->files) {
        std::string path = hkx_norm_path(project_dir + "/" + f);
        if (path.find("behavior") == std::string::npos) continue;  // "behaviors/", "behaviors wolf/", ...
        const HkxBsaFile *bf = bsa.find(path);
        if (!bf) continue;
        std::vector<u8> d;
        HkxPack pk;
        std::string e;
        if (!bsa.extract(*bf, d, &e) || !pk.parse(std::move(d), &e)) continue;
        behaviors++;
        std::vector<std::pair<std::string, std::string>> gens;
        behavior_clip_generators(pk, gens);
        for (auto &g : gens) {
            generators++;
            std::string anim = hkx_norm_path(project_dir + "/" + g.second);
            auto it = by_name.find(g.first);
            if (it == by_name.end()) { unmatched++; continue; }
            const AdClip *cl = it->second;
            auto mi = P->motion.find(cl->id);
            const AdMotion *mo = mi == P->motion.end() ? nullptr : &mi->second;
            // a finishing move's file has two: the one who strikes and the one who dies, whose events begin with "2_"
            const bool dies = anim.find("/paired_") != std::string::npos && (anim.find("kill") != std::string::npos || anim.find("cutwrist") != std::string::npos || anim.find("extractwere") != std::string::npos) && !cl->triggers.empty() &&
                              !cl->triggers[0].name.compare(0, 2, "2_");
            AnimBehaviorData &bd = out[(dies ? "2_" : "") + anim];
            bd.clip_generators++;
            // Preference: clip generator named like the file (MT_WalkForward -> mt_walkforward.hkx), then one
            // with motion data, never a mirrored one unless nothing else exists.
            auto score = [&](const AdClip *c, const AdMotion *m) {
                std::string stem = anim.substr(anim.rfind('/') + 1);
                stem = stem.substr(0, stem.size() - 4);
                std::string n;
                for (char ch : c->name) n.push_back((char)std::tolower((unsigned char)ch));
                int sc = 0;
                if (n.find("[mirrored]") == std::string::npos) sc += 4;
                if (n == stem) sc += 2;
                if (m) sc += 1;
                return sc;
            };
            int cur = -1;
            if (bd.clip_id >= 0) {
                auto ci = by_name.find(bd.clip_name);
                cur = ci == by_name.end() ? -1 : score(ci->second, bd.motion);
            }
            bool better = score(cl, mo) > cur;
            if (better) {
                bd.clip_name = cl->name;
                bd.clip_id = cl->id;
                bd.motion = mo;
                bd.triggers = cl->triggers;
            }
            const std::string file = anim.substr(anim.rfind('/') + 1);
            if (is_done(cl->triggers) && named_like(cl->name, file.substr(0, file.size() - 4))) named.emplace(&bd, cl);
        }
    }
    // The node taken says nothing of what the clip does, another one of its name does: ore was mined at a wall or a table
    // without a sound and without any ore, and he who ran with a sword drawn was not heard.
    for (auto &kv : named)
        if (kv.first->triggers.empty() && kv.first->clip_id == kv.second->id) kv.first->triggers = kv.second->triggers;
    for (auto &kv : out) with_motion += kv.second.motion != nullptr;
    if (report) {
        std::ostringstream r;
        r << "- " << project_name << " (" << project_dir << "): " << P->clips.size() << " clips, " << P->motion.size()
          << " motion blocks, " << behaviors << " behaviour graphs, " << generators << " clip generators ("
          << unmatched << " without animationdata entry), " << out.size() << " animation files mapped, " << with_motion
          << " with root motion\n";
        *report += r.str();
    }
    return true;
}

}  // namespace oskanim
