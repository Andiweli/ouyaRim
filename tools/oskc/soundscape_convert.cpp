// Soundscape table builder, see soundscape_convert.h. Owner: H2.
#include "soundscape_convert.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <map>
#include <tuple>
#include <set>
#include <unordered_map>

using namespace osk::esm;

namespace ossc {

namespace {

std::string lower(std::string s) {
    for (auto &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

template <size_t N> void copy_name(char (&dst)[N], const std::string &s) {
    std::memset(dst, 0, N);
    std::memcpy(dst, s.data(), std::min(s.size(), N - 1));
}

std::vector<const Subrecord *> all_of(const RecordData &d, u32 type) {
    std::vector<const Subrecord *> v;
    for (const auto &s : d.subs())
        if (s.type == type) v.push_back(&s);
    return v;
}

u32 rd32(const u8 *p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}
f32 rdf(const u8 *p) {
    f32 v;
    std::memcpy(&v, p, 4);
    return v;
}

// "Data\\Music\\Explore\\MUS_Explore_Day_01.wav" -> "music/explore/mus_explore_day_01.xwm"
std::string music_path(const std::string &anam) {
    std::string s;
    for (char c : anam) s += c == '\\' ? '/' : (char)std::tolower((unsigned char)c);
    while (!s.empty() && s[0] == '/') s.erase(0, 1);
    if (s.rfind("data/", 0) == 0) s.erase(0, 5);
    if (s.size() > 4 && s.compare(s.size() - 4, 4, ".wav") == 0) s.replace(s.size() - 4, 4, ".xwm");
    return s;
}

u8 music_kind(const std::string &edid_in, u32 flags) {
    std::string e = lower(edid_in);
    if (e == "_none") return OSK_SSC_MUS_SILENT;
    if (e.find("combat") != std::string::npos) return OSK_SSC_MUS_COMBAT;
    if (e.find("tavern") != std::string::npos) return OSK_SSC_MUS_TAVERN;
    if (e.find("town") != std::string::npos) return OSK_SSC_MUS_TOWN;
    if (e.find("dungeon") != std::string::npos || e.find("castle") != std::string::npos)
        return OSK_SSC_MUS_DUNGEON;
    if (e.find("explore") != std::string::npos) return OSK_SSC_MUS_EXPLORE;
    if (flags & OSK_SSC_MUSF_PLAYS_ONE) return OSK_SSC_MUS_SPECIAL;
    return OSK_SSC_MUS_OTHER;
}

struct Crc {
    u32 crc;
    const char *name;
};
// SkyrimHavokMaterial CRCs (NifSkope nif.xml enum) -> MATT editor ids. The CRCs present in the converted
// collision.osk (collision_report.txt) are all covered.
const Crc kCrcs[] = {
    {131151687u, "MaterialBrokenStone"},   {365420259u, "MaterialWoodLight"},      {398949039u, "MaterialSnow"},
    {428587608u, "MaterialGravel"},        {438912228u, "MaterialChainMetal"},     {493553910u, "MaterialBottle"},
    {500811281u, "MaterialWoodMedium"},          {591247106u, "MaterialSkin"},           {732141076u, "MaterialBarrel"},
    {781661019u, "MaterialCeramicMedium"}, {790784366u, "MaterialBasket"},         {873356572u, "MaterialIce"},
    {899511101u, "MaterialStairsStone"},   {1024582599u, "MaterialWater"},         {1264672850u, "MaterialBook"},
    {1286705471u, "MaterialCarpet"},       {1288358971u, "MaterialSolidMetal"},    {1440721808u, "MaterialSkinMetalLarge"},
    {1461712277u, "MaterialStairsWood"},   {1486385281u, "MaterialMud"},           {1550912982u, "MaterialBoulderSmall"},
    {1560365355u, "MaterialStairsSnow"},   {1570821952u, "MaterialHeavyStone"},    {1591009235u, "MaterialTrap"},
    {1803571212u, "MaterialWoodAsStairs"}, {1848600814u, "MaterialGrass"},         {1885326971u, "MaterialBoulderLarge"},
    {1886078335u, "MaterialStoneAsStairs"}, {2168343821u, "MaterialSand"},         {2229413539u, "MaterialHeavyMetal"},
    {2892392795u, "MaterialStairsBrokenStone"}, {2974920155u, "MaterialOrganic"},  {3070783559u, "MaterialWoodHeavy"},
    {3106094762u, "MaterialDirt"},         {3739830338u, "MaterialGlass"},         {3741512247u, "MaterialStone"},
    {3839073443u, "MaterialCloth"},        {4283869410u, "MaterialBoulderMedium"},
};

}  // namespace

const char *havok_material_name(u32 crc) {
    for (const Crc &c : kCrcs)
        if (c.crc == crc) return c.name;
    return nullptr;
}

std::vector<std::pair<u32, std::string>> havok_materials() {
    std::vector<std::pair<u32, std::string>> v;
    for (const Crc &c : kCrcs) v.push_back({c.crc, c.name});
    return v;
}

u64 hour_mask_from_ctda(const std::vector<const Subrecord *> &ctda, bool *unknown) {
    if (unknown) *unknown = false;
    if (ctda.empty()) return OSK_SSC_ALL_HOURS;
    u64 mask = 0;
    for (int h = 0; h < 48; h++) {
        const f32 t = (f32)h * 0.5f + 0.25f;
        bool result = true, group = false, open = false;
        for (const Subrecord *s : ctda) {
            if (s->size < 24) continue;
            const u8 op = s->data[0];
            const u16 fn = (u16)(s->data[8] | (s->data[9] << 8));
            bool v = true;
            if (fn == 18 && !(op & 0x04)) { // GetCurrentTime, literal comparison value
                const f32 cv = rdf(s->data + 4);
                switch (op >> 5) {
                case 0: v = t == cv; break;
                case 1: v = t != cv; break;
                case 2: v = t > cv; break;
                case 3: v = t >= cv; break;
                case 4: v = t < cv; break;
                case 5: v = t <= cv; break;
                default: v = true; break;
                }
            } else if (unknown) {
                *unknown = true;
            }
            group = group || v;
            open = true;
            if (!(op & 0x01)) { // not OR: close the group
                result = result && group;
                group = false;
                open = false;
            }
        }
        if (open) result = result && group;
        if (result) mask |= 1ull << h;
    }
    return mask;
}

std::vector<u8> build(const LoadOrder &lo, const Options &opt, Report *rep) {
    Report local;
    Report &R = rep ? *rep : local;
    char line[512];
    auto log = [&](const char *fmt, auto... a) {
        std::snprintf(line, sizeof line, fmt, a...);
        R.text += line;
    };

    std::map<u32, const Record *> musc, must, regn, wthr, sndr_soun;
    std::unordered_map<u32, const Record *> cells;      // CELL form id -> record
    std::unordered_map<u32, bool> loc_town;             // LCTN form id -> LocTypeTown/LocTypeCity keyword
    std::vector<const Record *> refrs;
    std::unordered_map<u32, u32> base_sound;            // base form id -> sound form id
    std::unordered_map<u32, u16> base_kind;
    for (const Record &r : lo.records()) {
        if (lo.winner(r.form_id) != &r || r.deleted()) continue;
        const u32 t = r.type;
        if (t == tag("MUSC")) musc[r.form_id] = &r;
        else if (t == tag("MUST")) must[r.form_id] = &r;
        else if (t == tag("REGN")) regn[r.form_id] = &r;
        else if (t == tag("WTHR")) wthr[r.form_id] = &r;
        else if (t == tag("SNDR")) sndr_soun[r.form_id] = &r;
        else if (t == tag("CELL")) cells[r.form_id] = &r;
        else if (t == tag("LCTN")) {
            RecordData d;
            bool town = false;
            if (lo.read(r, d))
                if (const Subrecord *k = d.find(tag("KWDA")))
                    for (u32 o = 0; o + 4 <= k->size; o += 4) {
                        const Record *kw = lo.winner(lo.resolve(r.plugin, rd32(k->data + o)));
                        RecordData kd;
                        if (!kw || !lo.read(*kw, kd)) continue;
                        std::string e = lower(kd.zstring(tag("EDID")));
                        town = town || e == "loctypetown" || e == "loctypecity";
                    }
            loc_town[r.form_id] = town;
        }
        else if (t == tag("REFR")) refrs.push_back(&r);
        else if (t == tag("SOUN")) { base_sound[r.form_id] = r.form_id; base_kind[r.form_id] = OSK_SSC_EMIT_SOUN; }
        else if (t == tag("ACTI") || t == tag("MSTT") || t == tag("LIGH")) {
            RecordData d;
            u32 s = 0;
            if (!lo.read(r, d) || !d.get(tag("SNAM"), s) || !s) continue;
            // ACTI SNAM = looping sound (VNAM = activation sound); MSTT SNAM = looping sound; LIGH SNAM = sound.
            base_sound[r.form_id] = lo.resolve(r.plugin, s);
            base_kind[r.form_id] = t == tag("ACTI") ? OSK_SSC_EMIT_ACTI : t == tag("MSTT") ? OSK_SSC_EMIT_MSTT
                                                                                           : OSK_SSC_EMIT_LIGH;
        }
    }

    std::vector<u32> refs; // shared REFS section

    // ---------------- music tracks ----------------
    std::vector<OskSscTrack> tracks;
    std::unordered_map<u32, u32> track_index;
    for (auto &kv : must) track_index[kv.first] = (u32)tracks.size(), tracks.push_back(OskSscTrack{});
    std::vector<std::vector<u32>> palette_children(tracks.size());
    {
        u32 i = 0;
        for (auto &kv : must) {
            const Record &r = *kv.second;
            OskSscTrack &t = tracks[i];
            RecordData d;
            t.form_id = r.form_id;
            t.hour_mask = OSK_SSC_ALL_HOURS;
            if (lo.read(r, d)) {
                copy_name(t.name, d.zstring(tag("EDID")));
                u32 cnam = 0;
                d.get(tag("CNAM"), cnam);
                t.type = cnam == 0x23F678C3u ? OSK_SSC_TRK_PALETTE : cnam == 0xA1A9C4D5u ? OSK_SSC_TRK_SILENT
                                                                                          : OSK_SSC_TRK_SINGLE;
                d.get(tag("FLTV"), t.duration);
                d.get(tag("DNAM"), t.fade_out);
                std::string anam = d.zstring(tag("ANAM"));
                if (t.type == OSK_SSC_TRK_SINGLE) {
                    std::string p = music_path(anam);
                    t.key = p.empty() ? 0 : osk_path_key(p.c_str());
                    if (!t.key || (opt.music_exists && !opt.music_exists(t.key))) {
                        t.flags |= OSK_SSC_TRK_MISSING;
                        R.tracks_missing++;
                        log("  track %08X %s missing: %s\n", (unsigned)t.form_id, t.name, p.c_str());
                    }
                }
                bool unknown = false;
                t.hour_mask = hour_mask_from_ctda(all_of(d, tag("CTDA")), &unknown);
                if (unknown) t.flags |= OSK_SSC_TRK_UNKNOWN_COND, R.tracks_unknown_cond++;
                if (const Subrecord *s = d.find(tag("SNAM")))
                    for (u32 o = 0; o + 4 <= s->size; o += 4) {
                        auto it = track_index.find(lo.resolve(r.plugin, rd32(s->data + o)));
                        if (rd32(s->data + o) && it != track_index.end()) palette_children[i].push_back(it->second);
                    }
            }
            i++;
        }
    }
    for (size_t i = 0; i < tracks.size(); i++) {
        tracks[i].first_child = (u32)refs.size();
        tracks[i].child_count = (u32)palette_children[i].size();
        refs.insert(refs.end(), palette_children[i].begin(), palette_children[i].end());
    }

    // ---------------- music types ----------------
    std::vector<OskSscMusicType> types;
    std::unordered_map<u32, u32> type_index;
    for (auto &kv : musc) {
        const Record &r = *kv.second;
        RecordData d;
        if (!lo.read(r, d)) continue;
        OskSscMusicType m{};
        m.form_id = r.form_id;
        std::string edid = d.zstring(tag("EDID"));
        copy_name(m.name, edid);
        d.get(tag("FNAM"), m.flags);
        if (const Subrecord *s = d.find(tag("PNAM")); s && s->size >= 4) {
            m.priority = (u16)(s->data[0] | (s->data[1] << 8));
            m.ducking_cdb = (u16)(s->data[2] | (s->data[3] << 8));
        }
        d.get(tag("WNAM"), m.fade);
        m.first_track = (u32)refs.size();
        if (const Subrecord *s = d.find(tag("TNAM")))
            for (u32 o = 0; o + 4 <= s->size; o += 4) {
                auto it = track_index.find(lo.resolve(r.plugin, rd32(s->data + o)));
                if (it != track_index.end()) refs.push_back(it->second);
            }
        m.track_count = (u32)refs.size() - m.first_track;
        m.kind = music_kind(edid, m.flags);
        type_index[m.form_id] = (u32)types.size();
        types.push_back(m);
    }
    auto type_of = [&](u32 form) { auto it = type_index.find(form); return it == type_index.end() ? OSK_SSC_NONE : it->second; };
    u32 town_type = OSK_SSC_NONE;
    for (auto &t : types)
        if (std::strcmp(t.name, "MUSTownTest") == 0) town_type = (u32)(&t - types.data());

    // ---------------- SNDR hour masks (region sounds) ----------------
    auto sound_mask = [&](u32 id, bool *unknown) -> u64 {
        *unknown = false;
        const Record *r = lo.winner(id);
        if (!r) return OSK_SSC_ALL_HOURS;
        RecordData d;
        if (!lo.read(*r, d)) return OSK_SSC_ALL_HOURS;
        if (r->type == tag("SOUN")) {
            u32 s = 0;
            if (!d.get(tag("SDSC"), s)) return OSK_SSC_ALL_HOURS;
            const Record *sr = lo.winner(lo.resolve(r->plugin, s));
            if (!sr || !lo.read(*sr, d)) return OSK_SSC_ALL_HOURS;
        }
        return hour_mask_from_ctda(all_of(d, tag("CTDA")), unknown);
    };

    // ---------------- regions ----------------
    std::vector<OskSscRegion> regions;
    std::vector<OskSscRegionSound> rsounds;
    std::unordered_map<u32, u32> region_index;
    for (auto &kv : regn) {
        const Record &r = *kv.second;
        RecordData d;
        if (!lo.read(r, d)) continue;
        OskSscRegion g{};
        g.form_id = r.form_id;
        g.music_type = OSK_SSC_NONE;
        u32 w = 0;
        if (d.get(tag("WNAM"), w)) g.world = lo.resolve(r.plugin, w);
        g.first_sound = (u32)rsounds.size();
        bool in_sound = false, any = false;
        for (const Subrecord &s : d.subs()) {
            if (s.type == tag("RDAT") && s.size >= 6) {
                in_sound = rd32(s.data) == 7;
                if (in_sound) g.priority = s.data[5], any = true;
            } else if (in_sound && s.type == tag("RDMO") && s.size >= 4) {
                g.music_type = type_of(lo.resolve(r.plugin, rd32(s.data)));
            } else if (in_sound && s.type == tag("RDSA")) {
                for (u32 o = 0; o + 12 <= s.size; o += 12) {
                    OskSscRegionSound rs{};
                    rs.sound = lo.resolve(r.plugin, rd32(s.data + o));
                    rs.flags = rd32(s.data + o + 4) & 0xFFFFu;
                    rs.chance = rdf(s.data + o + 8);
                    bool unknown = false;
                    rs.hour_mask = sound_mask(rs.sound, &unknown);
                    if (unknown) rs.flags |= OSK_SSC_RS_UNKNOWN_COND;
                    rsounds.push_back(rs);
                }
            }
        }
        if (!any) continue;
        g.sound_count = (u32)rsounds.size() - g.first_sound;
        region_index[g.form_id] = (u32)regions.size();
        regions.push_back(g);
    }

    // ---------------- weather sounds ----------------
    std::vector<OskSscWeatherSound> wsounds;
    for (auto &kv : wthr) {
        RecordData d;
        if (!lo.read(*kv.second, d)) continue;
        for (const Subrecord *s : all_of(d, tag("SNAM")))
            if (s->size >= 8)
                wsounds.push_back({kv.first, lo.resolve(kv.second->plugin, rd32(s->data)), rd32(s->data + 4)});
    }

    // ---------------- cells + emitters ----------------
    struct CellBuild {
        OskSscCell c{};
        std::vector<u32> regions;
        std::vector<OskSscEmitter> emitters;
    };
    std::map<std::tuple<u32, s32, s32, u32>, CellBuild> cb; // (world, gy, gx, form id for interiors)
    std::unordered_map<u32, std::tuple<u32, s32, s32, u32>> cell_key;
    auto in_bounds = [&](u32 world, s32 x, s32 y) {
        for (const auto &b : opt.worlds)
            if (b.world == world && x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1) return true;
        return false;
    };
    for (auto &kv : cells) {
        const Record &r = *kv.second;
        RecordData d;
        if (!lo.read(r, d)) continue;
        u8 flags = 0;
        if (const Subrecord *s = d.find(tag("DATA")); s && s->size >= 1) flags = s->data[0];
        const bool interior = (flags & 1) != 0;
        CellBuild c;
        c.c.form_id = r.form_id;
        c.c.music_type = OSK_SSC_NONE;
        if (interior) {
            if (!opt.interiors) continue;
        } else {
            const Subrecord *x = d.find(tag("XCLC"));
            if (!x || x->size < 8 || !r.parent_world) continue;
            c.c.world = r.parent_world;
            c.c.grid_x = (s16)(s32)rd32(x->data);
            c.c.grid_y = (s16)(s32)rd32(x->data + 4);
            if (!in_bounds(c.c.world, c.c.grid_x, c.c.grid_y)) continue;
        }
        u32 mo = 0;
        if (d.get(tag("XCMO"), mo)) c.c.music_type = type_of(lo.resolve(r.plugin, mo));
        u32 loc = 0;
        if (d.get(tag("XLCN"), loc)) {
            c.c.location = lo.resolve(r.plugin, loc);
            auto lt = loc_town.find(c.c.location);
            if (lt != loc_town.end() && lt->second) c.c.flags |= OSK_SSC_CELL_TOWN;
        }
        // Engine policy [M]: exterior town/city cells without XCMO use the town music type (MUSTownTest, the
        // type 80 Skyrim.esm cells reference via XCMO; it holds the day/night town tracks).
        if (!interior && (c.c.flags & OSK_SSC_CELL_TOWN) && c.c.music_type == OSK_SSC_NONE && town_type != OSK_SSC_NONE) {
            c.c.music_type = town_type;
            c.c.flags |= OSK_SSC_CELL_MUSIC_INFERRED;
            R.cells_town_inferred++;
        }
        if (const Subrecord *s = d.find(tag("XCLR")))
            for (u32 o = 0; o + 4 <= s->size; o += 4) {
                u32 g = lo.resolve(r.plugin, rd32(s->data + o));
                auto it = region_index.find(g);
                if (it != region_index.end()) c.regions.push_back(it->second);
            }
        auto key = std::make_tuple(c.c.world, (s32)c.c.grid_y, (s32)c.c.grid_x, interior ? r.form_id : 0u);
        if (cb.count(key)) { // persistent world cell at 0,0 etc.: keep the first, merge regions
            continue;
        }
        cell_key[r.form_id] = key;
        cb[key] = std::move(c);
    }
    for (const Record *rp : refrs) {
        const Record &r = *rp;
        if (!r.parent_cell) continue;
        RecordData d;
        if (!lo.read(r, d)) continue;
        u32 base = 0;
        if (!d.get(tag("NAME"), base)) continue;
        base = lo.resolve(r.plugin, base);
        auto bs = base_sound.find(base);
        if (bs == base_sound.end()) continue;
        const Subrecord *pos = d.find(tag("DATA"));
        if (!pos || pos->size < 12) continue;
        OskSscEmitter e{};
        for (int k = 0; k < 3; k++) e.pos[k] = rdf(pos->data + 4 * k);
        e.sound = bs->second;
        e.ref_form_id = r.form_id;
        e.base_type = base_kind[base];
        e.flags = (r.flags & REC_INITIALLY_DISABLED) ? 1 : 0;
        // Exterior refs (persistent ones live in the world's persistent cell) go to the cell of their position.
        auto ck = cell_key.find(r.parent_cell);
        std::tuple<u32, s32, s32, u32> key;
        if (r.parent_world) {
            s32 gx = (s32)std::floor(e.pos[0] / 4096.f), gy = (s32)std::floor(e.pos[1] / 4096.f);
            key = std::make_tuple(r.parent_world, gy, gx, 0u);
            if (!cb.count(key)) continue;
        } else {
            if (ck == cell_key.end()) continue;
            key = ck->second;
        }
        cb[key].emitters.push_back(e);
        R.emitters_by_type[e.base_type]++;
    }

    std::vector<OskSscCell> out_cells;
    std::vector<OskSscEmitter> emitters;
    for (auto &kv : cb) {
        CellBuild &c = kv.second;
        // interiors only matter when they carry something
        if (!c.c.world && c.c.music_type == OSK_SSC_NONE && c.emitters.empty() && c.regions.empty()) continue;
        c.c.first_region = (u32)refs.size();
        c.c.region_count = (u32)c.regions.size();
        refs.insert(refs.end(), c.regions.begin(), c.regions.end());
        c.c.first_emitter = (u32)emitters.size();
        c.c.emitter_count = (u32)c.emitters.size();
        emitters.insert(emitters.end(), c.emitters.begin(), c.emitters.end());
        if (c.c.music_type != OSK_SSC_NONE) R.cells_with_music++;
        out_cells.push_back(c.c);
    }

    // ---------------- footsteps ----------------
    std::vector<OskSscFootstep> steps;
    {
        // MATT editor id -> form id and parent
        std::unordered_map<std::string, u32> matt_by_name;
        std::unordered_map<u32, u32> matt_parent;
        for (const Record &r : lo.records()) {
            if (r.type != tag("MATT") || lo.winner(r.form_id) != &r) continue;
            RecordData d;
            if (!lo.read(r, d)) continue;
            matt_by_name[lower(d.zstring(tag("EDID")))] = r.form_id;
            u32 p = 0;
            if (d.get(tag("PNAM"), p)) matt_parent[r.form_id] = lo.resolve(r.plugin, p);
        }
        // FSTP chosen per gait: tag containing "left" from the footstep set's walk / run / sneak groups.
        std::unordered_map<u32, u32> gait_ipds[3]; // unused key; one IPDS per gait
        u32 ipds[3] = {0, 0, 0};
        const Record *fs = lo.winner(opt.footstep_set);
        RecordData d;
        if (fs && lo.read(*fs, d)) {
            const Subrecord *xc = d.find(tag("XCNT"));
            const Subrecord *da = d.find(tag("DATA"));
            if (xc && da && xc->size >= 20) {
                u32 cnt[5], first = 0;
                for (int k = 0; k < 5; k++) cnt[k] = rd32(xc->data + 4 * k);
                const int group_of_gait[3] = {0, 1, 3}; // walk, run, sneak
                u32 starts[5];
                for (int k = 0; k < 5; k++) starts[k] = first, first += cnt[k];
                for (int g = 0; g < 3; g++) {
                    const int k = group_of_gait[g];
                    for (u32 i = 0; i < cnt[k] && (starts[k] + i + 1) * 4 <= da->size; i++) {
                        const Record *fstp = lo.winner(lo.resolve(fs->plugin, rd32(da->data + (starts[k] + i) * 4)));
                        RecordData pd;
                        if (!fstp || !lo.read(*fstp, pd)) continue;
                        std::string t = lower(pd.zstring(tag("ANAM")));
                        u32 ip = 0;
                        if (!pd.get(tag("DATA"), ip)) continue;
                        bool foot = t.find("left") != std::string::npos || t.find("right") != std::string::npos;
                        if (foot && t.find("jump") == std::string::npos && !ipds[g]) {
                            ipds[g] = lo.resolve(fstp->plugin, ip);
                            log("  footstep gait %d: FSTP %08X tag '%s' -> IPDS %08X\n", g, (unsigned)fstp->form_id,
                                t.c_str(), (unsigned)ipds[g]);
                        }
                    }
                }
            }
        }
        (void)gait_ipds;
        // IPDS: MATT -> IPCT -> SNAM (sound)
        std::unordered_map<u32, u32> mat_sound[3];
        for (int g = 0; g < 3; g++) {
            const Record *r = ipds[g] ? lo.winner(ipds[g]) : nullptr;
            RecordData pd;
            if (!r || !lo.read(*r, pd)) continue;
            for (const Subrecord *s : all_of(pd, tag("PNAM"))) {
                if (s->size < 8) continue;
                const Record *ipct = lo.winner(lo.resolve(r->plugin, rd32(s->data + 4)));
                RecordData id;
                u32 snd = 0;
                if (ipct && lo.read(*ipct, id) && id.get(tag("SNAM"), snd) && snd)
                    mat_sound[g][lo.resolve(r->plugin, rd32(s->data))] = lo.resolve(ipct->plugin, snd);
            }
        }
        auto lookup = [&](int g, u32 matt) -> u32 {
            for (int depth = 0; matt && depth < 8; depth++) {
                auto it = mat_sound[g].find(matt);
                if (it != mat_sound[g].end()) return it->second;
                auto p = matt_parent.find(matt);
                matt = p == matt_parent.end() ? 0 : p->second;
            }
            return 0;
        };
        const u32 dirt = matt_by_name.count("materialdirt") ? matt_by_name["materialdirt"] : 0;
        OskSscFootstep def{0, lookup(0, dirt), lookup(1, dirt), lookup(2, dirt)};
        steps.push_back(def);
        for (const Crc &c : kCrcs) {
            auto it = matt_by_name.find(lower(c.name));
            u32 m = it == matt_by_name.end() ? 0 : it->second;
            OskSscFootstep f{c.crc, lookup(0, m), lookup(1, m), lookup(2, m)};
            if (!f.walk) { f.walk = def.walk; f.run = def.run; f.sneak = def.sneak; R.footstep_materials_default++;
                log("  footstep material %u (%s): no MATT/IPDS entry, default\n", c.crc, c.name); }
            if (!f.run) f.run = f.walk;
            if (!f.sneak) f.sneak = f.walk;
            steps.push_back(f);
        }
        std::sort(steps.begin(), steps.end(), [](auto &a, auto &b) { return a.material_crc < b.material_crc; });
    }

    // world default music: the world's region with RDMO is per cell; no WRLD music subrecord in LE (ZNAM?)
    OskSscHeader h{};
    h.magic = OSK_SSC_MAGIC;
    h.version = OSK_SSC_VERSION;
    h.header_size = sizeof h;
    h.world_music_type[0] = 0x3C;
    h.world_music_type[1] = OSK_SSC_NONE;
    for (auto &t : types)
        if (std::strcmp(t.name, "MUSExploreTundra") == 0) h.world_music_type[1] = (u32)(&t - types.data());

    std::vector<u8> out(sizeof h);
    auto put = [&](u32 sec, const void *data, size_t elem, size_t n) {
        while (out.size() % 8) out.push_back(0);
        h.sec[sec].offset = (u32)out.size();
        h.sec[sec].count = (u32)n;
        const u8 *p = (const u8 *)data;
        out.insert(out.end(), p, p + elem * n);
    };
    put(OSK_SSC_SEC_MUSIC_TYPES, types.data(), sizeof(OskSscMusicType), types.size());
    put(OSK_SSC_SEC_TRACKS, tracks.data(), sizeof(OskSscTrack), tracks.size());
    put(OSK_SSC_SEC_REFS, refs.data(), 4, refs.size());
    put(OSK_SSC_SEC_REGIONS, regions.data(), sizeof(OskSscRegion), regions.size());
    put(OSK_SSC_SEC_REGION_SOUNDS, rsounds.data(), sizeof(OskSscRegionSound), rsounds.size());
    std::sort(wsounds.begin(), wsounds.end(), [](auto &a, auto &b) { return a.weather_form_id < b.weather_form_id; });
    put(OSK_SSC_SEC_WEATHER_SOUNDS, wsounds.data(), sizeof(OskSscWeatherSound), wsounds.size());
    put(OSK_SSC_SEC_CELLS, out_cells.data(), sizeof(OskSscCell), out_cells.size());
    put(OSK_SSC_SEC_EMITTERS, emitters.data(), sizeof(OskSscEmitter), emitters.size());
    put(OSK_SSC_SEC_FOOTSTEPS, steps.data(), sizeof(OskSscFootstep), steps.size());
    while (out.size() % 8) out.push_back(0);
    std::memcpy(out.data(), &h, sizeof h);

    R.music_types = (u32)types.size();
    R.tracks = (u32)tracks.size();
    R.regions = (u32)regions.size();
    R.region_sounds = (u32)rsounds.size();
    R.weather_sounds = (u32)wsounds.size();
    R.cells = (u32)out_cells.size();
    R.emitters = (u32)emitters.size();
    R.footsteps = (u32)steps.size();
    return out;
}

}  // namespace ossc
