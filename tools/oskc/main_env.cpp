// osk-env: convert weather/climate/region/imagespace/interior-lighting records into env.osk. Owner: W.
//
//   osk-env --data <Skyrim/Data> [--out env.osk] [--plugins Skyrim.esm,Update.esm]
//   osk-env --data <Skyrim/Data> --rooms roomenv.osk    only env/rooms.bin (lighting of single rooms)
//
// Opens the install READ-ONLY. Writes next to --out: env_dump.txt, env_textures_needed.txt.
#include "plugin_list.h"
#include "env_convert.h"
#include "world_bsa_list.h"
#include "world_math.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/hash.h>

#include <algorithm>
#include <map>
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>
#include <unordered_set>
#include <vector>

using namespace osk;

static bool write_text(const std::string &path, const std::string &s) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(s.data(), 1, s.size(), f);
    return std::fclose(f) == 0;
}

// osk/env.h "Weather clouds": which weather shows which of the placed cloud banks (WTHR TNAM).
static std::vector<u8> cloud_table(const esm::LoadOrder &lo) {
    std::map<std::vector<u32>, u32> sets;
    std::map<u32, u32> bases, weathers;
    for (const auto &r : lo.records()) {
        if (r.type != esm::tag("WTHR") || lo.winner(r.form_id) != &r || r.deleted()) continue;
        esm::RecordData d;
        if (!lo.read(r, d)) continue;
        std::vector<u32> list;
        for (const auto &s : d.subs())
            if (s.type == esm::tag("TNAM") && s.size >= 4) {
                u32 raw;
                std::memcpy(&raw, s.data, 4);
                if (u32 b = lo.resolve(r.plugin, raw)) list.push_back(b);
            }
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
        auto it = sets.find(list);
        if (it == sets.end()) {
            if (sets.size() >= OSK_ENV_CLOUD_SETS) {
                std::fprintf(stderr, "warning: more than %u cloud lists, WTHR %08X keeps every cloud\n", OSK_ENV_CLOUD_SETS, r.form_id);
                continue;
            }
            it = sets.emplace(list, (u32)sets.size()).first;
        }
        weathers[r.form_id] = it->second;
        for (u32 b : list) bases[b] |= 1u << it->second;
    }
    std::vector<OskEnvCloudRef> refs;
    std::map<u32, u64> model_of;
    for (const auto &r : lo.records()) {
        if (r.type != esm::tag("REFR") || !r.parent_world || r.deleted() || lo.winner(r.form_id) != &r) continue;
        esm::RecordData d;
        if ((r.flags & esm::REC_INITIALLY_DISABLED) || !lo.read(r, d)) continue;
        const auto *n = d.find(esm::tag("NAME")), *p = d.find(esm::tag("DATA"));
        if (!n || n->size < 4 || !p || p->size < 24 || d.find(esm::tag("XESP"))) continue;
        u32 raw;
        std::memcpy(&raw, n->data, 4);
        const u32 base = lo.resolve(r.plugin, raw);
        const auto b = bases.find(base);
        if (b == bases.end()) continue;
        if (!model_of.count(base)) {
            const esm::Record *br = lo.winner(base);
            esm::RecordData bd;
            std::string m = br && lo.read(*br, bd) ? bd.zstring(esm::tag("MODL")) : std::string();
            model_of[base] = m.empty() ? 0 : osk_path_key(esm::normalize_asset_path(m, "meshes/").c_str());
        }
        if (!model_of[base]) continue;
        f32 v[6], scale = 1.f;
        std::memcpy(v, p->data, 24);
        d.get(esm::tag("XSCL"), scale);
        OskEnvCloudRef o{};
        o.mesh_key = model_of[base], o.world_form_id = r.parent_world, o.base = (u32)std::distance(bases.begin(), b);
        world::skyrim_ref_matrix(v, v + 3, scale, o.world);
        refs.push_back(o);
    }
    std::stable_sort(refs.begin(), refs.end(), [](const OskEnvCloudRef &a, const OskEnvCloudRef &b) { return a.world_form_id < b.world_form_id; });
    const OskEnvCloudHeader h = {OSK_ENV_CLOUDS_MAGIC, (u32)bases.size(), (u32)weathers.size(), (u32)refs.size()};
    std::vector<u32> w(4);
    std::memcpy(w.data(), &h, sizeof h);
    for (const auto *m : {&bases, &weathers})
        for (const auto &kv : *m) w.push_back(kv.first), w.push_back(kv.second);
    std::vector<u8> out(w.size() * 4 + refs.size() * sizeof(OskEnvCloudRef));
    std::memcpy(out.data(), w.data(), w.size() * 4);
    if (!refs.empty()) std::memcpy(out.data() + w.size() * 4, refs.data(), refs.size() * sizeof(OskEnvCloudRef));
    std::printf("clouds: %zu cloud banks in %zu lists of %zu weathers, %zu placed\n", bases.size(), sets.size(), weathers.size(), refs.size());
    return out;
}

int main(int argc, char **argv) {
    std::string data_dir, rooms, out = OSK_DEFAULT_DATA "/env.osk", plugins = "Skyrim.esm,Update.esm";
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--rooms" && i + 1 < argc) rooms = argv[++i];
        else if (a == "--plugins" && i + 1 < argc) plugins = argv[++i];
        else {
            std::fprintf(stderr, "usage: osk-env --data <Skyrim Data dir> [--out env.osk] [--plugins a.esm,b.esm]\n");
            return a == "-h" || a == "--help" ? 0 : 2;
        }
    }
    if (data_dir.empty()) {
        std::fprintf(stderr, "usage: osk-env --data <Skyrim Data dir> [--out env.osk]\n");
        return 2;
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
    if (!rooms.empty()) {
        std::vector<OskEnvRoom> table;
        if (!lo.build(&err) || !env::read_rooms(lo, table, &err)) {
            std::fprintf(stderr, "error: %s\n", err.c_str());
            return 1;
        }
        std::vector<u8> b(8 + table.size() * sizeof(OskEnvRoom));
        const u32 h[2] = {OSK_ENV_ROOMS_MAGIC, (u32)table.size()};
        std::memcpy(b.data(), h, 8);
        if (!table.empty()) std::memcpy(b.data() + 8, table.data(), table.size() * sizeof(OskEnvRoom));
        PakWriter pw;
        if (!pw.open(rooms) ||
            !pw.add(osk_path_key(OSK_ENV_ROOMS_KEY_PATH), OSK_ASSET_RAW, b.data(), b.size(), OSK_ENV_ROOMS_KEY_PATH) ||
            !pw.finish()) {
            std::fprintf(stderr, "error: cannot write %s\n", rooms.c_str());
            return 1;
        }
        std::printf("wrote %s: %zu rooms with lighting of their own\n", rooms.c_str(), table.size());
        return 0;
    }
    env::Database db;
    if (!lo.build(&err) || !env::convert(lo, db, &err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }
    const std::vector<u8> clouds = cloud_table(lo);
    for (const auto &w : db.warnings) std::printf("warning: %s\n", w.c_str());

    const std::vector<u8> payload = env::serialize(db);
    PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_ENV_KEY_PATH), OSK_ASSET_RAW, payload.data(), payload.size(), OSK_ENV_KEY_PATH) ||
        !pw.add(osk_path_key(OSK_ENV_CLOUDS_KEY_PATH), OSK_ASSET_RAW, clouds.data(), clouds.size(), OSK_ENV_CLOUDS_KEY_PATH) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }

    // Which referenced textures exist in the archives (for the texture converter and as a path check).
    std::vector<std::string> listed;
    for (const std::string &n : oska::list_dir(data_dir)) {
        if (n.size() > 4 && strcasecmp(n.c_str() + n.size() - 4, ".bsa") == 0)
            if (!world::bsa_list_files(data_dir + "/" + n, listed, &err))
                std::fprintf(stderr, "warning: %s: %s\n", n.c_str(), err.c_str());
    }
    std::unordered_set<u64> have;
    for (const auto &f : listed) have.insert(osk_path_key(f.c_str()));
    std::string needed;
    size_t missing = 0;
    for (const auto &kv : db.texture_paths) {
        if (!have.count(osk_path_key(kv.first.c_str()))) {
            std::printf("note: referenced texture not in any BSA: %s (%u uses)\n", kv.first.c_str(), kv.second);
            missing++;
            continue;
        }
        needed += kv.first + "\n";
    }

    std::string dir = ".";
    if (size_t s = out.find_last_of('/'); s != std::string::npos) dir = out.substr(0, s);
    if (!write_text(dir + "/env_dump.txt", env::dump(payload, db)) ||
        !write_text(dir + "/env_textures_needed.txt", needed)) {
        std::fprintf(stderr, "error: cannot write reports in %s\n", dir.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu B payload; %zu weathers, %zu climates, %zu weather regions, %zu imagespaces, "
                "%zu templates, %zu interiors, %zu worlds; %zu textures referenced, %zu missing\n",
                out.c_str(), payload.size(), db.weathers.size(), db.climates.size(), db.regions.size(),
                db.imagespaces.size(), db.templates.size(), db.interiors.size(), db.worlds.size(),
                db.texture_paths.size(), missing);
    return 0;
}
