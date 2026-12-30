// osk-particles: NIF particle systems of every placed base object -> particles.osk (osk/particles.h, T-PARTICLES).
//
//   osk-particles --data <Skyrim/Data> [--out particles.osk] [--plugins Skyrim.esm,Update.esm] [--mesh path.nif]...
//                 [--only-meshes list.txt] [--keep-event-fx] [--menu list.txt]
//
// Opens the install READ-ONLY. For every winning base record with a world model (osk::cell::type_has_world_model), the
// model NIF is parsed with particle systems (NifParseOptions::particles); BSValueNode add-on nodes pull in the ADDN
// record whose DATA matches the node's Value. --only-meshes restricts the scan to a mesh list (e.g. meshes_needed.txt
// of the converted region, so the texture list stays small); --mesh adds a mesh without a base (magic FX, tests).
// Of event FX (furniture in use, traps, collapses, animated doors, word walls, spells; kEventFx) only what the clips of the
// model start is taken, unless --keep-event-fx.
// Writes next to --out: particles_report.txt, particles_dump.txt, particles_textures_needed.txt (for osk-tex --list).
#include "plugin_list.h"
#include "bsa.h"
#include "efsh_bake.h"
#include "cell_build.h"
#include "esm_reader.h"
#include "nif_parts.h"
#include "nif_chain.h"
#include "particles_build.h"
#include "placed_models.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/particles.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace osk;
using namespace oska;
using esm::tag;

namespace {

u32 rd_u32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }

std::string dir_of(const std::string &p) {
    size_t s = p.find_last_of('/');
    return s == std::string::npos ? std::string(".") : p.substr(0, s);
}

struct SetOut {
    std::string mesh;
    std::vector<PsysEmitterOut> emitters;
    std::vector<std::string> sources;  // per emitter: "<nif>:<system name>"
    bool addon = false;
    bool event = false;                // an event model: at rest until a clip starts it
    f32 lasts = 0.f;                   // its SpecialIdle_AreaEffect, seconds
};

const f32 kIdentity[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

}  // namespace

int main(int argc, char **argv) {
    std::string data_dir, out = "particles.osk", plugins = "Skyrim.esm,Update.esm", only_list;
    bool keep_event_fx = false;
    std::string menu_list; // only these models, for the menus (menu_particles.osk)
    std::vector<std::string> extra_meshes;
    std::string shader_out; // --shader-textures LIST: the textures of every effect shader (EFSH), for osk-tex
    std::string bakes_out; // --shader-bakes PAK: their particles, palettes looked up (osk/efsh_bake.h)
    std::string magic_out; // --magic-art LIST: every magic effect's art models (issue #4), written to LIST for osk-mesh
    std::string placed_out, placed_pak; // --placed LIST PAK: what scripts place: its models, and the table of them (placed_models.h)
    std::set<std::string> magic_art; // ... the ones that came from it (many are meshes only: no warning)
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--plugins" && i + 1 < argc) plugins = argv[++i];
        else if (a == "--mesh" && i + 1 < argc) extra_meshes.push_back(argv[++i]);
        else if (a == "--only-meshes" && i + 1 < argc) only_list = argv[++i];
        else if (a == "--menu" && i + 1 < argc) menu_list = argv[++i];
        else if (a == "--keep-event-fx") keep_event_fx = true;
        else if (a == "--magic-art" && i + 1 < argc) magic_out = argv[++i];
        else if (a == "--shader-textures" && i + 1 < argc) shader_out = argv[++i];
        else if (a == "--shader-bakes" && i + 1 < argc) bakes_out = argv[++i];
        else if (a == "--placed" && i + 2 < argc) placed_out = argv[++i], placed_pak = argv[++i];
        else {
            std::fprintf(stderr,
                         "usage: osk-particles --data <Skyrim Data dir> [--out particles.osk] [--plugins a,b] [--mesh m.nif]...\n"
                         "                     [--only-meshes list.txt] [--keep-event-fx] [--menu list.txt]\n"
                         "                     [--magic-art models_out.txt] [--shader-textures out.txt] [--shader-bakes out.osk] [--placed models_out.txt table_out.osk]\n");
            return a == "-h" || a == "--help" ? 0 : 2;
        }
    }
    if (data_dir.empty()) {
        std::fprintf(stderr, "usage: osk-particles --data <Skyrim Data dir> [--out particles.osk]\n");
        return 2;
    }
    std::set<std::string> only;
    if (!only_list.empty()) {
        FILE *f = std::fopen(only_list.c_str(), "rb");
        if (!f) { std::fprintf(stderr, "error: cannot read %s\n", only_list.c_str()); return 1; }
        char line[1024];
        while (std::fgets(line, sizeof line, f)) {
            std::string s = line;
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
            if (!s.empty()) only.insert(norm_path(s));
        }
        std::fclose(f);
    }
    if (!menu_list.empty()) {
        FILE *f = std::fopen(menu_list.c_str(), "rb");
        if (!f) { std::fprintf(stderr, "error: cannot read %s\n", menu_list.c_str()); return 1; }
        char line[1024];
        while (std::fgets(line, sizeof line, f)) {
            line[std::strcspn(line, "\r\n ")] = 0;
            if (line[0]) extra_meshes.push_back(line);
        }
        std::fclose(f);
    }
    esm::LoadOrder lo;
    std::string err;
    plugins = osk::esm::resolve_plugins_or_die(data_dir, plugins);  // auto / @plugins.txt / masters first
    for (size_t p = 0; p <= plugins.size();) {
        size_t c = plugins.find(',', p);
        if (c == std::string::npos) c = plugins.size();
        const std::string name = plugins.substr(p, c - p);
        p = c + 1;
        if (!name.empty() && !lo.add_file(data_dir + "/" + name, &err)) {
            std::fprintf(stderr, "error: %s\n", err.c_str());
            return 1;
        }
    }
    if (!lo.build(&err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }
    BsaSet bsa;
    if (!bsa.open_data_dir(data_dir, {"Meshes"}, &err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }

    // ADDN: DATA (node index) -> model
    std::map<u32, std::string> addn_model;
    std::map<u32, std::string> addn_edid;
    for (const auto &r : lo.records()) {
        if (r.type != tag("ADDN") || lo.winner(r.form_id) != &r || r.deleted()) continue;
        esm::RecordData d;
        if (!lo.read(r, d)) continue;
        const esm::Subrecord *s = d.find(tag("DATA"));
        std::string m = d.zstring(tag("MODL"));
        if (!s || s->size < 4 || m.empty()) continue;
        u32 idx = rd_u32(s->data);
        addn_model[idx] = esm::normalize_asset_path(m, "meshes/");
        addn_edid[idx] = d.zstring(tag("EDID"));
    }

    // parse cache: model -> parsed NIF (particles + value nodes), or failure
    struct Parsed {
        bool ok = false;
        std::string err;
        NifFile nif;
    };
    std::map<std::string, Parsed> cache;
    auto parse = [&](const std::string &model) -> const Parsed & {
        auto it = cache.find(model);
        if (it != cache.end()) return it->second;
        Parsed &p = cache[model];
        std::vector<u8> bytes;
        if (!extract_model(bsa, model, bytes, &p.err)) return p;
        NifParseOptions po;
        po.particles = true;
        p.ok = nif_parse(bytes.data(), bytes.size(), po, p.nif, p.err);
        if (std::getenv("OSK_PSYS_DEBUG")) {
            std::fprintf(stderr, "[dbg] %s ok=%d psys=%zu value_nodes=%zu err=%s\n", model.c_str(), (int)p.ok, p.nif.psys.size(),
                         p.nif.value_nodes.size(), p.err.c_str());
            for (auto &kv : p.nif.stats.unhandled) std::fprintf(stderr, "[dbg]   unhandled %s %u\n", kv.first.c_str(), kv.second);
        }
        if (p.ok) seq::psys_places(bytes, p.nif);
        if (p.ok) {  // only keep what we need
            p.nif.geoms.clear();
            p.nif.blocks = NifBlockTable();
        }
        return p;
    };

    PsysBuildStats st;
    std::map<std::string, u32> parse_fail;
    std::map<std::string, SetOut> sets;      // by mesh path
    std::map<std::string, bool> mesh_has;    // mesh path -> has a set
    std::map<u32, u32> addon_uses, addon_missing;
    std::vector<std::string> notes;
    // Event FX: NIFs whose particles play on a gameplay / animation trigger (furniture in use, traps, collapses, doors,
    // spells, dragon deaths). They are at rest until a clip of the model starts them (OskPsysClip); what no clip starts is
    // left out (listed in the report). [INF] path list from the dump of the whole game; --keep-event-fx keeps all.
    static const char *const kEventFx[] = {"/dragonfurniture/", "/animated/", "/traps/", "animating", "fxpoisongaswithonoff",
                                           "milllogpile", "meshes/magic/", "impact", "dragondeath", "fxalduinexplosion",
                                           "cwfxcatapult", "fxcobwebexplosion", "fxdragonscales", "greybeardwords/",
                                           "powerword"};
    std::map<std::string, u32> event_skips;
    auto event_fx = [&](const std::string &path) -> bool {
        for (const char *k : kEventFx)
            if (path.find(k) != std::string::npos) return true;
        return false;
    };
    auto is_event_fx = [&](const std::string &path) { return !keep_event_fx && event_fx(path); };
    auto build_set = [&](const std::string &model) -> bool {
        auto it = mesh_has.find(model);
        if (it != mesh_has.end()) return it->second;

        const Parsed &p = parse(model);
        if (!p.ok) {
            parse_fail[p.err]++;
            return mesh_has[model] = false;
        }
        SetOut so;
        so.mesh = model;
        auto add_systems = [&](const NifFile &nif, const std::string &src, const f32 place[12], const NifValueNode *addon) {
            for (NifParticleSystem ps : nif.psys) {
                // The one system in the game that hangs on a node a Havok clip moves: the flames of the Dwemer pillar, on its
                // ring: up by 186.1, and round once in eight seconds. Their clip takes six: three quarters of it, and the four look alike.
                if (!addon && model.find("/dwefirepillar/") != std::string::npos)
                    for (NifParticleSystem::Clip &c : ps.clips) {
                        c.place.clear();
                        for (int i = 0; i <= 96; i++) {
                            const f32 t = (f32)i / 16.f, a = -6.2831853f * t / 8.f;
                            c.place.push_back({t, std::cos(a), -std::sin(a), 0.f, 0.f, std::sin(a), std::cos(a), 0.f, 0.f, 0.f, 0.f, 1.f, 186.1f});
                        }
                    }
                if (addon) ps.ball = addon->ball;
                if (addon) // the model's sequences carry it along and hide it (Fire Storm's flames run outwards)
                    for (const NifParticleSystem::Clip &c : addon->clips) {
                        auto own = std::find_if(ps.clips.begin(), ps.clips.end(), [&](const auto &x) { return !strcasecmp(x.name.c_str(), c.name.c_str()); });
                        if (own == ps.clips.end()) own = ps.clips.insert(own, NifParticleSystem::Clip()), own->name = c.name;
                        own->place = c.place, own->place_out = true;
                        if (own->alpha.interp_type.empty() && own->rate.interp_type.empty()) own->seq_cycle = c.seq_cycle, own->seq_frequency = c.seq_frequency, own->seq_start = c.seq_start, own->seq_stop = c.seq_stop;
                        if (!c.seen.empty()) own->seen = c.seen;
                    }
                PsysEmitterOut eo;
                std::string why;
                if (!psys_convert(ps, place, addon != nullptr, eo, why, st)) {
                    notes.push_back(src + ":" + ps.name + ": skipped (" + why + ")");
                    continue;
                }
                bool births = false; // some clip starts it, or lights what is dark at rest
                for (const auto &c : eo.clips) births |= c.c.rate_count != 0;
                const bool dark = !eo.clips.empty() && eo.clips[0].c.name == OSK_PSYS_CLIP_REST && eo.clips[0].c.alpha_count && eo.clips[0].keys[0][1] < 0.01f;
                if (births && (event_fx(model) || eo.e.flags & OSK_PSYS_F_BURST)) { // nothing before that
                    if (eo.clips.empty() || eo.clips[0].c.name != OSK_PSYS_CLIP_REST) eo.clips.insert(eo.clips.begin(), PsysEmitterOut::Clip());
                    PsysEmitterOut::Clip &c = eo.clips[0];
                    c.c.name = OSK_PSYS_CLIP_REST, c.c.frequency = 1.f, c.c.rate_count = 1;
                    c.keys.resize(c.c.alpha_count), c.keys.push_back({0.f, 0.f});
                } else if (is_event_fx(model) && !dark) {
                    notes.push_back(src + ":" + ps.name + ": left out (no clip starts it)");
                    continue;
                }
                for (auto &n : eo.notes) notes.push_back(src + ":" + ps.name + ": " + n);
                so.emitters.push_back(std::move(eo));
                so.sources.push_back(src + ":" + ps.name);
                so.addon |= addon != nullptr;
            }
        };
        add_systems(p.nif, model, kIdentity, nullptr);
        for (const NifValueNode &vn : p.nif.value_nodes) {
            auto am = addn_model.find(vn.value);
            if (am == addn_model.end()) {
                addon_missing[vn.value]++;
                continue;
            }
            addon_uses[vn.value]++;
            const Parsed &ap = parse(am->second);
            if (!ap.ok) {
                parse_fail[ap.err]++;
                continue;
            }
            if (!ap.nif.psys.empty() && is_event_fx(am->second)) {
                event_skips[am->second]++;
                continue;
            }
            add_systems(ap.nif, am->second + "@" + vn.name, vn.world, &vn);
        }
        bool has = !so.emitters.empty();
        if (!has && !p.nif.psys.empty() && is_event_fx(model)) event_skips[model]++;
        so.event = event_fx(model);
        so.lasts = p.nif.area_effect_s;
        if (has) sets[model] = std::move(so);
        return mesh_has[model] = has;
    };

    std::map<u32, std::string> base_model;   // base form id -> model with a set
    std::map<std::string, u32> base_types;
    u32 bases_scanned = 0;
    for (const auto &r : lo.records()) {
        if (!cell::type_has_world_model(r.type) || lo.winner(r.form_id) != &r || r.deleted()) continue;
        esm::RecordData d;
        if (!lo.read(r, d)) continue;
        std::string m = d.zstring(r.type == tag("ARMO") ? tag("MOD2") : tag("MODL"));
        if (m.empty() || !menu_list.empty()) continue;
        m = esm::normalize_asset_path(m, "meshes/");
        if (!only.empty() && !only.count(m)) continue;
        bases_scanned++;
        if (build_set(m)) {
            base_model[r.form_id] = m;
            base_types[esm::tag_str(r.type)]++;
        }
    }
    if (!magic_out.empty()) { // the models the game shows for magic effects: MGEF casting / hit art (ARTO), projectile
        // (PROJ), explosion (EXPL), and the impact set's (IPDS -> IPCT) models; the app draws them
        // where spells are cast, fly and land (engine/app/app_magic.c, app/fx_art.h)
        std::map<u32, std::string> model_of; // ARTO / PROJ / EXPL / IPCT -> model
        std::map<u32, u32> bursts; // PROJ -> the explosion it ends in
        std::map<u32, std::vector<u32>> ipds; // IPDS -> IPCT per material
        std::vector<const esm::Record *> blasts;
        for (const auto &r : lo.records()) {
            if (r.type == tag("EXPL")) blasts.push_back(&r);
            const bool art = r.type == tag("ARTO") || r.type == tag("PROJ") || r.type == tag("EXPL") || r.type == tag("IPCT");
            if ((!art && r.type != tag("IPDS")) || lo.winner(r.form_id) != &r || r.deleted()) continue;
            esm::RecordData d;
            if (!lo.read(r, d)) continue;
            if (art) {
                std::string m = d.zstring(tag("MODL"));
                if (!m.empty()) model_of[r.form_id] = esm::normalize_asset_path(m, "meshes/");
                if (const esm::Subrecord *x = d.find(tag("DATA")); r.type == tag("PROJ") && x && x->size >= 40) bursts[r.form_id] = lo.resolve(r.plugin, rd_u32(x->data + 36));
                continue;
            }
            for (const auto &x : d.subs())
                if (x.type == tag("PNAM") && x.size >= 8) ipds[r.form_id].push_back(lo.resolve(r.plugin, rd_u32(x.data + 4)));
        }
        std::set<std::string> art;
        auto add = [&](u32 form) {
            auto it = model_of.find(form);
            if (it != model_of.end()) art.insert(it->second);
        };
        for (const auto &r : lo.records()) {
            if (r.type != tag("MGEF") || lo.winner(r.form_id) != &r || r.deleted()) continue;
            esm::RecordData d;
            if (!lo.read(r, d)) continue;
            const esm::Subrecord *x = d.find(tag("DATA"));
            if (!x || x->size < 120) continue;
            auto ref = [&](u32 off) { const u32 v = rd_u32(x->data + off); return v ? lo.resolve(r.plugin, v) : 0u; };
            add(ref(72)), add(ref(76)), add(ref(92)), add(ref(96)), add(ref(116)); // projectile, explosion, casting / hit / enchant art
            if (const auto b = bursts.find(ref(72)); b != bursts.end()) add(b->second);
            auto ip = ipds.find(ref(100));
            if (ip != ipds.end()) for (u32 c : ip->second) add(c); // on every material (osk/combatsnd.h v4)
        }
        for (const esm::Record *r : blasts) { // what explosions do to what is about them
            esm::RecordData d;
            if (lo.winner(r->form_id) != r || r->deleted() || !lo.read(*r, d)) continue;
            add(r->form_id); // (scripts, weapons and traps set them off as well)
            const esm::Subrecord *x = d.find(tag("DATA"));
            const auto ip = x && x->size >= 16 ? ipds.find(lo.resolve(r->plugin, rd_u32(x->data + 12))) : ipds.end();
            if (ip != ipds.end()) for (u32 c : ip->second) add(c);
        }
        for (const auto &r : lo.records()) { // what scripts play (PlayImpactEffect): the sets a record's script properties name
            const bool k = r.type == tag("NPC_") || r.type == tag("RACE") || r.type == tag("ACTI") || r.type == tag("QUST") ||
                           r.type == tag("MGEF") || r.type == tag("TACT") || r.type == tag("FURN");
            esm::RecordData d;
            if (!k || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
            const esm::Subrecord *x = d.find(tag("VMAD"));
            for (u32 i = 0; x && i + 4 <= x->size; i++) {
                const u32 v = rd_u32(x->data + i);
                const auto ip = v ? ipds.find(lo.resolve(r.plugin, v)) : ipds.end();
                if (ip != ipds.end()) for (u32 c : ip->second) add(c);
            }
        }
        for (const auto &r : lo.records()) { // what weapons do to what they strike (osk/combatsnd.h impacts)
            const bool race = r.type == tag("RACE");
            if ((!race && r.type != tag("WEAP")) || lo.winner(r.form_id) != &r || r.deleted()) continue;
            esm::RecordData d;
            if (!lo.read(r, d)) continue;
            const esm::Subrecord *x = d.find(race ? tag("NAM5") : tag("INAM"));
            const auto ip = x && x->size >= 4 ? ipds.find(lo.resolve(r.plugin, rd_u32(x->data))) : ipds.end();
            if (ip != ipds.end()) for (u32 c : ip->second) add(c);
        }
        for (const auto &r : lo.records()) { // hazards: what impacts, spells and explosions leave, and what stands in the world
            if (r.type != tag("HAZD") || lo.winner(r.form_id) != &r || r.deleted()) continue;
            esm::RecordData d;
            if (!lo.read(r, d)) continue;
            const std::string m = d.zstring(tag("MODL"));
            if (!m.empty()) art.insert(esm::normalize_asset_path(m, "meshes/"));
        }
        for (const auto &r : lo.records()) { // what scripts hang on somebody (VisualEffect.Play)
            if (r.type != tag("RFCT") || lo.winner(r.form_id) != &r || r.deleted()) continue;
            esm::RecordData d;
            if (!lo.read(r, d)) continue;
            const esm::Subrecord *x = d.find(tag("DATA"));
            if (x && x->size >= 12 && rd_u32(x->data)) add(lo.resolve(r.plugin, rd_u32(x->data)));
        }
        for (const std::string &m : std::vector<std::string>(art.begin(), art.end())) { // what hangs on several bones: each part by itself
            std::vector<u8> b;
            NifFile nif;
            if (!bsa.extract(m, b, &err) || !nif_parse(b.data(), b.size(), nif, err)) continue;
            const size_t parts = nif_parts(b, nif.blocks).size();
            for (size_t k = 0; k < parts; k++) art.insert(m + "@" + std::to_string(k));
        }
        FILE *f = std::fopen(magic_out.c_str(), "wb");
        if (!f) { std::fprintf(stderr, "error: cannot write %s\n", magic_out.c_str()); return 1; }
        for (const std::string &m : art) {
            std::fprintf(f, "%s\n", m.c_str());
            extra_meshes.push_back(m);
        }
        magic_art = art;
        std::fclose(f);
        std::printf("osk-particles: %zu magic effect models -> %s\n", art.size(), magic_out.c_str());
    }
    if (!shader_out.empty()) {
        std::set<std::string> tex;
        for (const auto &r : lo.records()) {
            if (r.type != tag("EFSH") || lo.winner(r.form_id) != &r || r.deleted()) continue;
            esm::RecordData d;
            if (!lo.read(r, d)) continue;
            for (const u32 sub : {tag("ICON"), tag("ICO2"), tag("NAM7"), tag("NAM8"), tag("NAM9")}) {
                const std::string t = d.zstring(sub);
                if (!t.empty()) tex.insert(esm::normalize_asset_path(t, "textures/"));
            }
        }
        std::set<u32> marks; // ... and what impacts leave on what is hit (IPCT DNAM -> TXST)
        for (const auto &r : lo.records()) {
            esm::RecordData d;
            if (r.type != tag("IPCT") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
            if (const esm::Subrecord *x = d.find(tag("DNAM")); x && x->size >= 4) marks.insert(lo.resolve(r.plugin, rd_u32(x->data)));
        }
        for (const auto &r : lo.records()) {
            esm::RecordData d;
            if (r.type != tag("TXST") || !marks.count(r.form_id) || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
            for (const u32 sub : {tag("TX00"), tag("TX01"), tag("TX03")}) // the picture, its relief, its glow
                if (const std::string t = d.zstring(sub); !t.empty()) tex.insert(esm::normalize_asset_path(t, "textures/"));
        }
        std::string list;
        for (const std::string &t : tex) list += t + "\n";
        write_text(shader_out, list);
        std::printf("osk-particles: %zu textures of effect shaders -> %s\n", tex.size(), shader_out.c_str());
    }
    if (!bakes_out.empty()) {
        BsaSet textures;
        if (!textures.open_data_dir(data_dir, {"Textures"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        std::map<u64, EfshBake> bakes;
        for (const auto &r : lo.records()) {
            esm::RecordData d;
            if (r.type != tag("EFSH") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
            const esm::Subrecord *x = d.find(tag("DATA"));
            if (!x) continue;
            OskRecEfsh e{};
            std::memcpy(&e.d, x->data, std::min<size_t>(x->size, sizeof e.d));
            const std::string tex = esm::normalize_asset_path(d.zstring(tag("ICO2")), "textures/"), pal = esm::normalize_asset_path(d.zstring(tag("NAM9")), "textures/");
            if (d.zstring(tag("ICO2")).empty() || d.zstring(tag("NAM9")).empty()) continue;
            e.texture_key[OSK_EFSH_TEX_PARTICLE] = osk_path_key(tex.c_str()), e.texture_key[OSK_EFSH_TEX_PARTICLE_PALETTE] = osk_path_key(pal.c_str());
            const u64 key = osk_efsh_bake_key(&e);
            if (!key || bakes.count(key)) continue;
            EfshBake b;
            std::string why;
            if (bake_efsh(textures, e, tex, pal, b, why)) bakes[key] = std::move(b);
            else std::printf("osk-particles: shader %08x not baked: %s\n", r.form_id, why.c_str());
        }
        PakWriter pw;
        bool ok = pw.open(bakes_out);
        for (const auto &[key, b] : bakes) ok = ok && pw.add(key, OSK_ASSET_TEXTURE, b.payload.data(), b.payload.size(), b.name);
        std::vector<OskEfshSquares> table;
        for (const auto &[key, b] : bakes) table.push_back(b.squares);
        ok = ok && pw.add(osk_path_key(OSK_EFSH_BAKE_TABLE), OSK_ASSET_RAW, table.data(), table.size() * sizeof table[0], OSK_EFSH_BAKE_TABLE);
        if (!ok || !pw.finish()) { std::fprintf(stderr, "error: cannot write %s\n", bakes_out.c_str()); return 1; }
        std::printf("osk-particles: particles of %zu effect shaders baked -> %s\n", bakes.size(), bakes_out.c_str());
    }
    if (!placed_out.empty()) {
        const PlacedModels pm = placed_models(lo);
        std::string list;
        for (const std::string &m : pm.models) {
            list += m + "\n";
            extra_meshes.push_back(m);
            magic_art.insert(m);
        }
        write_text(placed_out, list);
        PakWriter pw;
        if (!pw.open(placed_pak) || !pw.add(pm.key, OSK_ASSET_RECORDS, pm.table.data(), pm.table.size(), "PLCM") || !pw.finish()) {
            std::fprintf(stderr, "error: cannot write %s\n", placed_pak.c_str());
            return 1;
        }
        std::printf("osk-particles: scripts place %zu bases, %zu models -> %s (%zu VMAD not read)\n", pm.bases, pm.models.size(),
                    placed_out.c_str(), pm.bad_vmad);
    }
    keep_event_fx = true; // --mesh is explicit (magic FX, tests): never filtered
    for (std::string m : extra_meshes) {
        m = norm_path(m);
        if (m.compare(0, 7, "meshes/") != 0) m = "meshes/" + m;
        mesh_has.erase(m); // a world model met above was judged with the event filter on: judge it again
        if (!build_set(m) && menu_list.empty() && !magic_art.count(m)) std::fprintf(stderr, "warning: --mesh %s has no convertible particle system\n", m.c_str());
    }

    // ---- write ----
    std::vector<std::pair<u64, const SetOut *>> order;
    for (auto &kv : sets) order.push_back({osk_path_key(kv.first.c_str()), &kv.second});
    std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (size_t i = 1; i < order.size(); i++)
        if (order[i].first == order[i - 1].first) {
            std::fprintf(stderr, "error: mesh key collision %s / %s\n", order[i].second->mesh.c_str(), order[i - 1].second->mesh.c_str());
            return 1;
        }
    std::vector<OskPsysSet> out_sets;
    std::vector<OskPsysEmitter> out_em;
    std::vector<OskMaterial> mats;
    std::vector<f32> points;
    std::vector<std::array<u16, 4>> uvs;
    std::vector<OskPsysForce> forces;
    std::vector<OskPsysClip> clips;
    std::vector<OskPsysDrive> drives;
    std::vector<std::array<f32, 2>> clip_keys;
    std::set<std::string> textures;
    std::map<std::string, u32> set_index_of;
    std::string dump;
    for (auto &o : order) {
        const SetOut &so = *o.second;
        OskPsysSet s{};
        s.mesh_key = o.first;
        s.emitter_first = (u32)out_em.size();
        s.emitter_count = (u16)std::min<size_t>(so.emitters.size(), 0xFFFF);
        s.flags = (u16)((so.addon ? 1 : 0) | (so.event ? OSK_PSYS_SETF_EVENT : 0) | (u32)std::lround(std::min(so.lasts, 100.f) * 10.f) << OSK_PSYS_SET_LASTS_SHIFT);
        f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
        cell::appendf(dump, "set %zu %016llx %s (%u emitters)\n", out_sets.size(), (unsigned long long)o.first, so.mesh.c_str(),
                      (unsigned)s.emitter_count);
        for (size_t i = 0; i < s.emitter_count; i++) {
            const PsysEmitterOut &eo = so.emitters[i];
            OskPsysEmitter e = eo.e;
            u32 mi = 0;
            for (; mi < mats.size(); mi++)
                if (!std::memcmp(&mats[mi], &eo.mat, sizeof eo.mat)) break;
            if (mi == mats.size()) mats.push_back(eo.mat);
            e.material = (u16)mi;
            e.point_first = (u32)(points.size() / 4);
            points.insert(points.end(), eo.points.begin(), eo.points.end());
            e.uv_first = (u32)uvs.size();
            uvs.insert(uvs.end(), eo.uvs.begin(), eo.uvs.end());
            for (auto &t : eo.textures) textures.insert(t);
            for (int k = 0; k < 3; k++) {
                mn[k] = std::min(mn[k], e.sphere[k] - e.sphere[3]);
                mx[k] = std::max(mx[k], e.sphere[k] + e.sphere[3]);
            }
            cell::appendf(dump, "  [%zu] %s mat %u\n      %s\n", i, so.sources[i].c_str(), mi, psys_describe(e, eo.mat).c_str());
            for (OskPsysForce f : eo.forces) {
                f.emitter = (u32)out_em.size();
                forces.push_back(f);
                cell::appendf(dump, "      force %u fade %u points %u at %.1f %.1f %.1f axis %.2f %.2f %.2f strength %.3f decay %.4g falloff %.4g\n", f.kind, f.fade, f.points,
                              f.center[0], f.center[1], f.center[2], f.axis[0], f.axis[1], f.axis[2], f.strength, f.decay, f.falloff);
            }
            for (const auto &x : eo.clips) {
                OskPsysClip c = x.c;
                c.emitter = (u32)out_em.size();
                c.key_first = (u32)clip_keys.size();
                clip_keys.insert(clip_keys.end(), x.keys.begin(), x.keys.end());
                clips.push_back(c);
                for (const auto &v : x.drives) {
                    OskPsysDrive w{};
                    w.emitter = c.emitter, w.name = c.name, w.key_first = (u32)clip_keys.size(), w.key_count = (u8)v.keys.size(), w.what = v.what;
                    clip_keys.insert(clip_keys.end(), v.keys.begin(), v.keys.end());
                    drives.push_back(w);
                    cell::appendf(dump, "      drives %u in %08x:", w.what, w.name);
                    for (const auto &k : v.keys) cell::appendf(dump, " %.2f:%.3g", k[0], k[1]);
                    dump += "\n";
                }
                cell::appendf(dump, "      clip %08x %.2f..%.2f cycle %u, alpha", c.name, c.start, c.stop, c.cycle);
                for (size_t k = 0; k < x.keys.size(); k++) cell::appendf(dump, "%s %.2f:%.3g", k == c.alpha_count ? " rate" : "", x.keys[k][0], x.keys[k][1]);
                dump += "\n";
            }
            out_em.push_back(e);
        }
        for (int k = 0; k < 3; k++) s.sphere[k] = 0.5f * (mn[k] + mx[k]);
        f32 d[3] = {mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]};
        s.sphere[3] = 0.5f * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        set_index_of[so.mesh] = (u32)out_sets.size();
        out_sets.push_back(s);
    }
    std::vector<OskPsysBase> out_bases;
    for (auto &kv : base_model) out_bases.push_back({kv.first, set_index_of[kv.second]});  // std::map: sorted

    auto align16 = [](std::vector<u8> &v) { while (v.size() & 15u) v.push_back(0); };
    std::vector<u8> payload(sizeof(OskPsysHeader));
    OskPsysHeader h{};
    h.magic = OSK_PSYS_MAGIC;
    h.version = OSK_PSYS_VERSION;
    auto put = [&](const void *src, size_t bytes, u32 &off) {
        align16(payload);
        off = (u32)payload.size();
        const u8 *b = (const u8 *)src;
        payload.insert(payload.end(), b, b + bytes);
    };
    h.set_count = (u32)out_sets.size();
    put(out_sets.data(), out_sets.size() * sizeof(OskPsysSet), h.set_offset);
    h.base_count = (u32)out_bases.size();
    put(out_bases.data(), out_bases.size() * sizeof(OskPsysBase), h.base_offset);
    h.emitter_count = (u32)out_em.size();
    put(out_em.data(), out_em.size() * sizeof(OskPsysEmitter), h.emitter_offset);
    h.material_count = (u32)mats.size();
    put(mats.data(), mats.size() * sizeof(OskMaterial), h.material_offset);
    h.point_count = (u32)(points.size() / 4);
    put(points.data(), points.size() * sizeof(f32), h.point_offset);
    h.uv_count = (u32)uvs.size();
    put(uvs.data(), uvs.size() * 8, h.uv_offset);
    OskPsysMore more{};
    more.force_count = (u32)forces.size();
    put(forces.data(), forces.size() * sizeof(OskPsysForce), more.force_offset);
    more.clip_count = (u32)clips.size();
    put(clips.data(), clips.size() * sizeof(OskPsysClip), more.clip_offset);
    more.drive_count = (u32)drives.size();
    put(drives.data(), drives.size() * sizeof(OskPsysDrive), more.drive_offset);
    more.key_count = (u32)clip_keys.size();
    put(clip_keys.data(), clip_keys.size() * 8, more.key_offset);
    put(&more, sizeof more, h.more_offset);
    h.flags = OSK_PSYS_HF_EXACT;
    align16(payload);
    std::memcpy(payload.data(), &h, sizeof h);
    std::string v = validate_osps(payload.data(), payload.size());
    if (!v.empty()) {
        std::fprintf(stderr, "error: invalid OSPS payload: %s\n", v.c_str());
        return 1;
    }
    PakWriter pw;
    const char *const key = menu_list.empty() ? OSK_PSYS_KEY_PATH : OSK_PSYS_MENU_KEY_PATH;
    if (!pw.open(out) || !pw.add(osk_path_key(key), OSK_ASSET_RAW, payload.data(), payload.size(), key) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    const std::string dir = dir_of(out);
    std::string tl;
    for (auto &t : textures) tl += t + "\n";
    write_text(dir + "/particles_textures_needed.txt", tl);
    write_text(dir + "/particles_dump.txt", dump);
    std::string rep;
    cell::appendf(rep, "osk-particles (T-PARTICLES) %s\n", out.c_str());
    cell::appendf(rep, "bases scanned %u (with a model%s), bases with particles %zu, sets %zu, emitters %zu, materials %zu, "
                       "mesh points %u, sub-texture rects %zu, textures %zu, payload %zu B\n",
                  bases_scanned, only.empty() ? "" : ", restricted by --only-meshes", out_bases.size(), out_sets.size(),
                  out_em.size(), mats.size(), h.point_count, uvs.size(), textures.size(), payload.size());
    cell::appendf(rep, "particle systems %u, converted %u, add-on emitters %u, birth keyed %u (burst %u), visibility keyed %u, "
                       "flipbook %u\n",
                  st.systems, st.converted, st.addon, st.birth_keyed, st.burst, st.vis_keyed, st.subtex);
    rep += "bases by type:\n";
    for (auto &kv : base_types) cell::appendf(rep, "  %-6s %u\n", kv.first.c_str(), kv.second);
    rep += "emitter types:\n";
    for (auto &kv : st.emitters) cell::appendf(rep, "  %-36s %u\n", kv.first.c_str(), kv.second);
    rep += "modifiers on converted systems:\n";
    for (auto &kv : st.modifiers) cell::appendf(rep, "  %-36s %u\n", kv.first.c_str(), kv.second);
    rep += "skipped systems:\n";
    for (auto &kv : st.skipped) cell::appendf(rep, "  %-60s %u\n", kv.first.c_str(), kv.second);
    cell::appendf(rep, "event FX left out (need a gameplay / animation trigger; --keep-event-fx keeps them): %zu NIFs with particles\n",
                  event_skips.size());
    for (auto &kv : event_skips) cell::appendf(rep, "  %s\n", kv.first.c_str());
    rep += "not converted (modifiers / controllers):\n";
    for (auto &kv : st.unhandled) cell::appendf(rep, "  %-60s %u\n", kv.first.c_str(), kv.second);
    cell::appendf(rep, "add-on nodes: %zu ADDN records, %zu indices used, %zu value-node indices without an ADDN\n",
                  addn_model.size(), addon_uses.size(), addon_missing.size());
    for (auto &kv : addon_uses)
        cell::appendf(rep, "  ADDN %u %-40s %s (%u nodes)\n", kv.first, addn_edid[kv.first].c_str(), addn_model[kv.first].c_str(), kv.second);
    for (auto &kv : addon_missing) cell::appendf(rep, "  value %u: no ADDN (%u nodes)\n", kv.first, kv.second);
    rep += "parse failures:\n";
    for (auto &kv : parse_fail) cell::appendf(rep, "  %-60s %u\n", kv.first.c_str(), kv.second);
    rep += "notes:\n";
    for (auto &n : notes) rep += "  " + n + "\n";
    write_text(dir + "/particles_report.txt", rep);
    std::printf("osk-particles: %zu bases, %zu sets, %zu emitters, %zu materials, %zu textures, %zu B -> %s\n", out_bases.size(),
                out_sets.size(), out_em.size(), mats.size(), textures.size(), payload.size(), out.c_str());
    return 0;
}
