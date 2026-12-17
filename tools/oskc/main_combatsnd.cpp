// osk-combatsnd: the sounds of blows, weapons and footsteps -> combatsnd.osk (osk/combatsnd.h).
//   osk-combatsnd --data "<Skyrim>/Data" [--out combatsnd.osk]
// Opens the install READ-ONLY.
#include "esm_reader.h"
#include "soundscape_convert.h"

#include "common/pak_writer.h"

#include <osk/combatsnd.h>
#include <osk/hash.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <sys/stat.h>
#include <unordered_map>
#include <vector>

using namespace osk::esm;

namespace {

u32 fcc(const char *s) { u32 v; std::memcpy(&v, s, 4); return v; }
u32 rd32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
std::string lower(std::string s) { for (auto &c : s) c = (char)std::tolower((unsigned char)c); return s; }

struct Builder {
    LoadOrder lo;
    std::vector<u32> mats;                    // MATT form per index
    std::unordered_map<u32, u16> mat_of;      // form -> index
    std::unordered_map<std::string, u16> mat_name;
    std::unordered_map<u32, u32> mat_parent;
    std::vector<u32> sounds{0};
    std::unordered_map<u32, u16> sound_of;
    std::vector<std::vector<u16>> sets;       // [set][mat]
    std::unordered_map<u32, u16> set_of;

    // A form id subrecord, resolved (0 = none).
    u32 ref(const Record &r, const RecordData &d, const char *sub) {
        const Subrecord *s = d.find(fcc(sub));
        return s && s->size >= 4 && rd32(s->data) ? lo.resolve(r.plugin, rd32(s->data)) : 0;
    }
    u16 sound(u32 form) {
        if (!form) return 0;
        auto it = sound_of.find(form);
        if (it != sound_of.end()) return it->second;
        sounds.push_back(form);
        return sound_of[form] = (u16)(sounds.size() - 1);
    }
    u16 mat(u32 form) {
        auto it = mat_of.find(form);
        return it == mat_of.end() ? (u16)OSK_CSND_NONE : it->second;
    }
    u16 mat_by(const char *n) {
        auto it = mat_name.find(lower(n));
        return it == mat_name.end() ? (u16)OSK_CSND_NONE : it->second;
    }
    u16 set(u32 form) {
        if (!form) return OSK_CSND_NONE;
        auto it = set_of.find(form);
        if (it != set_of.end()) return it->second;
        const Record *r = lo.winner(form);
        RecordData d;
        if (!r || r->type != fcc("IPDS") || !lo.read(*r, d)) return set_of[form] = OSK_CSND_NONE;
        std::unordered_map<u32, u16> got;
        for (const Subrecord &s : d.subs()) {
            if (s.type != fcc("PNAM") || s.size < 8) continue;
            const Record *i = lo.winner(lo.resolve(r->plugin, rd32(s.data + 4)));
            RecordData id;
            if (i && lo.read(*i, id)) got[lo.resolve(r->plugin, rd32(s.data))] = sound(ref(*i, id, "SNAM"));
        }
        std::vector<u16> row(mats.size(), 0);
        for (size_t m = 0; m < mats.size(); m++) {
            u32 f = mats[m];
            for (int depth = 0; f && depth < 8; depth++) {
                auto g = got.find(f);
                if (g != got.end()) { row[m] = g->second; break; }
                auto p = mat_parent.find(f);
                f = p == mat_parent.end() ? 0 : p->second;
            }
        }
        sets.push_back(row);
        return set_of[form] = (u16)(sets.size() - 1);
    }
    template <typename F> void each(const char *type, F f) {
        for (const Record &r : lo.records()) {
            if (r.type != fcc(type) || lo.winner(r.form_id) != &r) continue;
            RecordData d;
            if (lo.read(r, d)) f(r, d);
        }
    }
};

}  // namespace

int main(int argc, char **argv) {
    std::string data, out = "combatsnd.osk";
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else { data.clear(); break; }
    }
    if (data.empty()) { std::fprintf(stderr, "usage: osk-combatsnd --data <Skyrim Data dir> [--out combatsnd.osk]\n"); return 2; }
    Builder b;
    std::string err;
    if (!b.lo.add_file(data + "/Skyrim.esm", &err)) { std::fprintf(stderr, "Skyrim.esm: %s\n", err.c_str()); return 1; }
    struct stat sb;
    if (!stat((data + "/Update.esm").c_str(), &sb) && !b.lo.add_file(data + "/Update.esm", &err))
        std::fprintf(stderr, "Update.esm skipped: %s\n", err.c_str());
    if (!b.lo.build(&err)) { std::fprintf(stderr, "load order: %s\n", err.c_str()); return 1; }

    b.each("MATT", [&](const Record &r, const RecordData &d) {
        b.mat_of[r.form_id] = b.mat_name[lower(d.zstring(fcc("EDID")))] = (u16)b.mats.size();
        b.mats.push_back(r.form_id);
        if (u32 p = b.ref(r, d, "PNAM")) b.mat_parent[r.form_id] = p;
    });

    std::vector<OskCsndWeapon> weapons;
    u32 arrow_ipds = 0;
    b.each("WEAP", [&](const Record &r, const RecordData &d) {
        OskCsndWeapon w{};
        w.form = r.form_id;
        // a weapon made from another (CNAM) has that one's look and sounds where its own are missing
        const Record *tr = &r;
        RecordData td;
        const RecordData *t = &d;
        if (u32 c = b.ref(r, d, "CNAM"))
            if (const Record *cr = b.lo.winner(c)) if (cr->type == r.type && b.lo.read(*cr, td)) t = &td, tr = cr;
        auto get = [&](const char *s) { u32 v = b.ref(r, d, s); return v ? v : b.ref(*tr, *t, s); };
        w.swing = b.sound(get("TNAM"));
        w.draw = b.sound(get("NAM9"));
        w.sheathe = b.sound(get("NAM8"));
        w.set = b.set(get("INAM"));
        w.block_mat = b.mat(get("BAMT"));
        weapons.push_back(w);
        if (d.zstring(fcc("EDID")) == "HuntingBow") arrow_ipds = get("INAM");
    });
    std::sort(weapons.begin(), weapons.end(), [](auto &x, auto &y) { return x.form < y.form; });

    std::vector<OskCsndArmor> armors;
    b.each("ARMO", [&](const Record &r, const RecordData &d) {
        const u32 m = b.ref(r, d, "BAMT");
        if (m) armors.push_back({r.form_id, b.mat(m), b.set(b.ref(r, d, "BIDS"))});
    });
    std::sort(armors.begin(), armors.end(), [](auto &x, auto &y) { return x.form < y.form; });

    // footstep sets
    std::unordered_map<u32, u16> feet_of;
    std::unordered_map<std::string, u16> feet_name;
    std::vector<OskCsndStep> steps;
    b.each("FSTS", [&](const Record &r, const RecordData &d) {
        const u16 id = (u16)feet_of.size();
        feet_of[r.form_id] = id;
        feet_name[d.zstring(fcc("EDID"))] = id;
        const Subrecord *xc = d.find(fcc("XCNT")), *da = d.find(fcc("DATA"));
        if (!xc || !da || xc->size < 20) return;
        for (u32 g = 0, at = 0; g < 5; g++) {
            const u32 n = rd32(xc->data + 4 * g);
            for (u32 i = 0; i < n && (at + 1) * 4 <= da->size; i++, at++) {
                const Record *f = b.lo.winner(b.lo.resolve(r.plugin, rd32(da->data + at * 4)));
                RecordData fd;
                if (!f || !b.lo.read(*f, fd)) continue;
                OskCsndStep s{};
                s.feet = id;
                s.gait = (u8)g;
                s.set = b.set(b.ref(*f, fd, "DATA"));
                s.tag = osk_csnd_tag(fd.zstring(fcc("ANAM")).c_str());
                if (s.set != OSK_CSND_NONE) steps.push_back(s);
            }
        }
    });
    auto step_key = [](const OskCsndStep &s) { return ((u64)s.feet << 48) | ((u64)s.gait << 40) | s.tag; };
    std::sort(steps.begin(), steps.end(), [&](auto &x, auto &y) { return step_key(x) < step_key(y); });

    // races: the bare feet are those of the skin armour's addon for the race
    std::vector<OskCsndRace> races;
    b.each("RACE", [&](const Record &r, const RecordData &d) {
        OskCsndRace o{r.form_id, b.mat(b.ref(r, d, "NAM4")), b.set(b.ref(r, d, "NAM5")), (u16)OSK_CSND_NONE, 0};
        const Record *skin = b.lo.winner(b.ref(r, d, "WNAM"));
        RecordData sd;
        int best = -1;
        if (skin && b.lo.read(*skin, sd))
            for (const Subrecord &s : sd.subs()) {
                if (s.type != fcc("MODL") || s.size != 4) continue;
                const Record *aa = b.lo.winner(b.lo.resolve(skin->plugin, rd32(s.data)));
                RecordData ad;
                if (!aa || aa->type != fcc("ARMA") || !b.lo.read(*aa, ad)) continue;
                const u32 sn = b.ref(*aa, ad, "SNDD");
                if (!sn || !feet_of.count(sn)) continue;
                int score = 0;
                if (b.ref(*aa, ad, "RNAM") == r.form_id) score = 2;
                for (const Subrecord &x : ad.subs())
                    if (x.type == fcc("MODL") && x.size == 4 && b.lo.resolve(aa->plugin, rd32(x.data)) == r.form_id) score = std::max(score, 1);
                if (score > best) best = score, o.feet = feet_of[sn];
            }
        races.push_back(o);
    });
    std::sort(races.begin(), races.end(), [](auto &x, auto &y) { return x.form < y.form; });

    // what a loose thing of each material does to what it lands on (MATT HNAM)
    std::vector<u16> havok(b.mats.size(), (u16)OSK_CSND_NONE);
    u32 havok_n = 0;
    b.each("MATT", [&](const Record &r, const RecordData &d) {
        const u16 m = b.mat(r.form_id);
        if (m == OSK_CSND_NONE) return;
        havok[m] = b.set(b.ref(r, d, "HNAM"));
        havok_n += havok[m] != OSK_CSND_NONE;
    });
    for (size_t m = 0; m < b.mats.size(); m++) { // a material without its own takes its parent's
        u32 f = b.mats[m];
        for (int depth = 0; havok[m] == OSK_CSND_NONE && f && depth < 8; depth++) {
            auto p = b.mat_parent.find(f);
            f = p == b.mat_parent.end() ? 0 : p->second;
            if (f && b.mat(f) != OSK_CSND_NONE) havok[m] = havok[b.mat(f)];
        }
    }

    std::vector<OskCsndGround> ground;
    for (const auto &[crc, name] : ossc::havok_materials()) {
        const u16 m = b.mat_by(name.c_str());
        if (m != OSK_CSND_NONE) ground.push_back({crc, m});
        else std::printf("ground %u (%s): no such material\n", crc, name.c_str());
    }
    std::sort(ground.begin(), ground.end(), [](auto &x, auto &y) { return x.crc < y.crc; });

    std::map<u64, u32> land_mat;
    b.each("LTEX", [&](const Record &r, const RecordData &d) {
        const Record *t = b.lo.winner(b.ref(r, d, "TNAM"));
        const u16 m = b.mat(b.ref(r, d, "MNAM"));
        RecordData td;
        if (!t || m == OSK_CSND_NONE || !b.lo.read(*t, td)) return;
        std::string p = lower(td.zstring(fcc("TX00")));
        if (p.empty()) return;
        for (auto &c : p) if (c == '\\') c = '/';
        if (p.rfind("textures/", 0) != 0) p = "textures/" + p;
        land_mat[osk_path_key(p.c_str())] = m;
    });
    std::vector<OskCsndLand> land;
    for (auto &[k, m] : land_mat) land.push_back({k, m, 0});

    OskCsndHeader h{};
    h.magic = OSK_CSND_MAGIC;
    h.version = OSK_CSND_VERSION;
    h.arrow_set = b.set(arrow_ipds);
    h.mat_dirt = b.mat_by("MaterialDirt");
    h.mat_wood = b.mat_by("MaterialWoodMedium");
    h.mat_stone = b.mat_by("MaterialStone");
    auto feet = [&](const char *n) { auto it = feet_name.find(n); return it == feet_name.end() ? (u16)OSK_CSND_NONE : it->second; };
    h.feet_default = feet("DefaultFootstepSet");
    h.feet_light = feet("FSTArmorLightFootstepSet");
    h.feet_bare = feet("FSTBarefootFootstepSet");
    h.set_count = (u32)b.sets.size(); // (after the havok sets were added above)
    h.mat_count = (u32)b.mats.size();
    std::vector<u16> matrix;
    for (auto &r : b.sets) matrix.insert(matrix.end(), r.begin(), r.end());
    std::vector<u8> blob(sizeof h);
    auto put = [&](u32 &off, u32 *count, const void *p, size_t elem, size_t n) {
        while (blob.size() % 8) blob.push_back(0);
        off = (u32)blob.size();
        if (count) *count = (u32)n;
        blob.insert(blob.end(), (const u8 *)p, (const u8 *)p + elem * n);
    };
    put(h.matrix_offset, nullptr, matrix.data(), 2, matrix.size());
    put(h.sound_offset, &h.sound_count, b.sounds.data(), 4, b.sounds.size());
    put(h.weapon_offset, &h.weapon_count, weapons.data(), sizeof weapons[0], weapons.size());
    put(h.armor_offset, &h.armor_count, armors.data(), sizeof armors[0], armors.size());
    put(h.race_offset, &h.race_count, races.data(), sizeof races[0], races.size());
    put(h.ground_offset, &h.ground_count, ground.data(), sizeof ground[0], ground.size());
    put(h.land_offset, &h.land_count, land.data(), sizeof land[0], land.size());
    put(h.step_offset, &h.step_count, steps.data(), sizeof steps[0], steps.size());
    put(h.havok_offset, nullptr, havok.data(), 2, havok.size());
    std::printf("loose things: %u of %zu materials have a Havok impact set\n", havok_n, b.mats.size());
    std::memcpy(blob.data(), &h, sizeof h);

    const std::string tmp = out + ".tmp";
    osk::PakWriter w;
    if (!w.open(tmp) || !w.add(osk_path_key(OSK_CSND_KEY_PATH), OSK_ASSET_RAW, blob.data(), blob.size(), OSK_CSND_KEY_PATH) ||
        !w.finish() || std::rename(tmp.c_str(), out.c_str()) != 0) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu bytes; %u sets x %u materials, %u sounds, %u weapons, %u shields, %u races, %u grounds, "
                "%u land textures, %u steps\n",
                out.c_str(), blob.size(), h.set_count, h.mat_count, h.sound_count, h.weapon_count, h.armor_count,
                h.race_count, h.ground_count, h.land_count, h.step_count);
    return 0;
}
