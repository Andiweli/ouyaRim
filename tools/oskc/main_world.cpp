// osk-world: convert one Skyrim worldspace region into an OSKP world pak. Owner: B2.
//
//   osk-world --data <Skyrim/Data> [--world Tamriel] [--min-x N --min-y N --max-x N --max-y N]
//             [--out /path/world_tamriel.osk] [--mesh-pak meshes.osk] [--lang English] [--plugins a.esm,b.esm]
//
// Opens the install READ-ONLY. Writes next to --out: meshes_needed.txt, textures_needed.txt,
// world_<world>_report.txt, world_<world>_refs.csv. (World mode; --world WhiterunWorld writes
// world_whiterunworld_* and <world>_meshes_needed.txt instead of overwriting the Tamriel lists.)
//
// Interior mode (B3):
//   osk-world --data <Data> --interiors [--cells EDID,EDID,...] [--cell-ids 0x..,0x..] [--all-interiors]
//             [--out interiors.osk] [--mesh-pak meshes.osk]
//   Default cell set (no --cells/--all-interiors): Riverwood interiors, Bleak Falls Barrow, Helgen Keep,
//   Dragonsreach + Whiterun interiors (see kDefaultInteriors). Writes next to --out: interiors_meshes_needed.txt,
//   interiors_textures_needed.txt (texture slots of those meshes, read from the BSAs' NIFs), interiors_report.txt,
//   interiors_refs.csv.
//   osk-world --data <Data> --list-interiors        prints every interior cell (form id, editor id, name).
//
// T-WORLD (whole map):
//   osk-world --data <Data> --list-worlds           prints every worldspace (cells, refs, grid bounds, parent, PNAM).
//   osk-world --data <Data> --world Tamriel --whole  converts the world's full cell bounds.
//   osk-world --data <Data> --all-worlds [--exclude-worlds A,B] [--worlds A,B] [--exclude-pak world_tamriel.osk]
//             --out worlds.osk                      every exterior worldspace (or the listed ones) into one pak, each
//             with its full bounds; payloads whose key is in an --exclude-pak are skipped (parent-world terrain / tree
//             LOD of child worlds). Lists/reports use the --out stem: worlds_meshes_needed.txt, world_worlds_report.txt.
//   osk-world --cell-water cellwater.osk --paks worlds.osk,world_tamriel.osk  the water heights (osk/cellwater.h).
//   osk-world --data <Data> --lights lights.osk  the placed lights' radius and brightness (osk/lightfix.h).
//   osk-world --data <Data> --land-hide landhide.osk  the cells' "force hide land" quadrants (osk/landhide.h).
#include "esm_reader.h"
#include "strings_table.h"
#include "world_bsa_list.h"
#include "world_convert.h"
#include "cell_build.h"
#include "cell_interior.h"
#include "bsa.h"
#include "nif.h"
#include "pak_read.h"

#include "common/pak_writer.h"

#include <osk/cellwater.h>
#include <osk/lightfix.h>
#include <osk/landhide.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

using namespace osk;

// Default region: Riverwood -> Whiterun, measured from Skyrim.esm/Update.esm (see the report's map markers):
//   Riverwood map marker 0x000162A4 at grid (5,-11); Riverwood cells (EDID Riverwood*) span x 3..6, y -13..-9.
//   Whiterun map marker 0x000162CE (in WhiterunWorld, same grid space) at grid (4,-2), Dragonsreach (6,0);
//   WhiterunWorld city cells (Plains/Wind districts, Skyforge; Dragonsreach marker at (6,0)) span x 4..7, y -3..0;
//   Tamriel holds the cells around the walls ("WhiterunExterior*", Whiterun Stables marker at (4,-3)).
// 12 x 14 cells covering both towns plus the road between them.
static int g_min_x = 0, g_min_y = -13, g_max_x = 11, g_max_y = 0;

// Benchmark interiors (editor ids verified against Skyrim.esm, see interiors_report.txt for form ids).
static const char *kDefaultInteriors[] = {
    "RiverwoodSleepingGiantInn", "RiverwoodRiverwoodTrader", "RiverwoodAlvorsHouse",       // Riverwood
    "BleakFallsBarrow01", "BleakFallsBarrow02",                                             // Bleak Falls Temple + Sanctum
    "HelgenKeep01",                                                                         // intro
    "WhiterunDragonsreach", "WhiterunDragonsreachJarlsQuarters", "WhiterunDragonsreachBasement",
    "WhiterunBanneredMare", "WhiterunBreezehome"};

static std::vector<std::string> split_csv(const std::string &a) {
    std::vector<std::string> v;
    size_t p = 0;
    while (p <= a.size()) {
        size_t c = a.find(',', p);
        if (c == std::string::npos) c = a.size();
        if (c > p) v.push_back(a.substr(p, c - p));
        p = c + 1;
    }
    return v;
}

// Texture closure of a mesh list: parse each NIF from the archives and collect its texture-set / effect slots.
static void texture_closure(const std::string &data_dir, const std::set<std::string> &meshes, std::set<std::string> &tex,
                            std::string &report) {
    oska::BsaSet bsas;
    std::string err;
    if (!bsas.open_data_dir(data_dir, {"Meshes", "Textures", "Misc"}, &err)) {
        report += "texture closure: archives not opened (" + err + ")\n";
        return;
    }
    int parsed = 0, missing = 0, failed = 0;
    std::vector<u8> buf;
    for (const auto &m : meshes) {
        if (!bsas.extract(m, buf, &err)) { missing++; continue; }
        oska::NifFile nf;
        if (!oska::nif_parse(buf.data(), buf.size(), nf, err)) { failed++; continue; }
        parsed++;
        for (const auto &g : nf.geoms) {
            for (const auto &t : g.mat.textures)
                if (!t.empty()) tex.insert(esm::normalize_asset_path(t, "textures/"));
            if (!g.mat.effect_source.empty()) tex.insert(esm::normalize_asset_path(g.mat.effect_source, "textures/"));
            if (!g.mat.effect_greyscale.empty()) tex.insert(esm::normalize_asset_path(g.mat.effect_greyscale, "textures/"));
        }
    }
    int tex_missing = 0;
    for (const auto &t : tex) if (!bsas.find(t)) tex_missing++;
    char b[256];
    std::snprintf(b, sizeof b, "texture closure: %d NIFs parsed, %d not in archives, %d parse failures; %zu textures (%d not in archives)\n",
                  parsed, missing, failed, tex.size(), tex_missing);
    report += b;
}

// MODS alternate textures of every base record -> mesh_variants.h list. Swaps that change nothing (the model already
// uses those textures) are left out, so the base keeps sharing the plain mesh.
static int write_mesh_variants(const esm::LoadOrder &lo, const std::string &data_dir, const std::string &out) {
    oska::BsaSet bsas;
    std::string err;
    if (!bsas.open_data_dir(data_dir, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    auto rd32 = [](const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; };
    // TXST TX00..TX07 -> BSShaderTextureSet slot
    static const int kSlot[8] = {0, 1, 5, 2, 3, 4, 6, 7};
    std::string text;
    size_t bases = 0, noop = 0, bad = 0, lines = 0;
    std::set<std::string> uniq;
    std::unordered_map<std::string, oska::NifFile> nifs;
    esm::RecordData d, td;
    for (const esm::Record &r : lo.records()) {
        const u32 t = r.type;
        if (t == esm::tag("REFR") || t == esm::tag("CELL") || t == esm::tag("LAND") || t == esm::tag("NAVM") || t == esm::tag("INFO") ||
            t == esm::tag("ARMO") || t == esm::tag("ARMA") || t == esm::tag("ACHR"))
            continue;
        if (r.deleted() || lo.winner(r.form_id) != &r || !lo.read(r, d)) continue;
        const auto *mods = d.find(esm::tag("MODS"));
        std::string m = d.zstring(esm::tag("MODL"));
        if (!mods || mods->size < 4 || m.empty()) continue;
        const std::string model = esm::normalize_asset_path(m, "meshes/");
        if (model.size() < 5 || model.compare(model.size() - 4, 4, ".nif") != 0) continue;
        bases++;
        auto ni = nifs.find(model);
        if (ni == nifs.end()) {
            std::vector<u8> buf;
            oska::NifFile nf;
            if (bsas.extract(model, buf, &err)) oska::nif_parse(buf.data(), buf.size(), nf, err);
            ni = nifs.emplace(model, std::move(nf)).first;
        }
        if (ni->second.geoms.empty()) { bad++; continue; }
        const u8 *p = mods->data, *e = mods->data + mods->size;
        u32 n = rd32(p);
        p += 4;
        bool change = false;
        std::vector<std::string> rows;
        for (u32 i = 0; i < n && p + 4 <= e; i++) {
            u32 nl = rd32(p);
            p += 4;
            if (p + nl + 8 > e) break;
            std::string shape((const char *)p, nl);
            while (!shape.empty() && shape.back() == 0) shape.pop_back();
            p += nl;
            u32 txst = lo.resolve(r.plugin, rd32(p)), ix = rd32(p + 4);
            p += 8;
            const esm::Record *tr = lo.winner(txst);
            if (!tr || tr->type != esm::tag("TXST") || !lo.read(*tr, td)) continue;
            std::string slot[8];
            for (int k = 0; k < 8; k++) {
                char tg[5] = {'T', 'X', '0', (char)('0' + k), 0};
                std::string tp = td.zstring(esm::tag(tg));
                if (!tp.empty()) slot[kSlot[k]] = esm::normalize_asset_path(tp, "textures/");
            }
            const oska::NifGeom *g = nullptr;
            for (const auto &q : ni->second.geoms) if (q.name == shape) { g = &q; break; }
            if (!g && ix < ni->second.geoms.size()) g = &ni->second.geoms[ix];
            if (!g) { bad++; continue; }
            auto own = [&](int k) { return g->mat.textures[k].empty() ? std::string() : esm::normalize_asset_path(g->mat.textures[k], "textures/"); };
            if (!((slot[0].empty() || slot[0] == own(0)) && (slot[1].empty() || slot[1] == own(1)))) change = true;
            std::string row = shape + "\t" + std::to_string(ix) + "\t";
            for (int k = 0; k < 8; k++) row += slot[k] + (k < 7 ? "|" : "");
            rows.push_back(row);
        }
        if (rows.empty() || !change) { noop++; continue; }
        std::sort(rows.begin(), rows.end());
        u32 h = 2166136261u;
        for (const auto &x : rows) for (unsigned char ch : x + "\n") h = (h ^ ch) * 16777619u;
        char suffix[16];
        std::snprintf(suffix, sizeof suffix, "@%08x.nif", h);
        const std::string vp = model.substr(0, model.size() - 4) + suffix;
        uniq.insert(vp);
        char form[12];
        std::snprintf(form, sizeof form, "%08X", r.form_id);
        for (const auto &x : rows) { text += std::string(form) + "\t" + vp + "\t" + model + "\t" + x + "\n"; lines++; }
    }
    FILE *f = std::fopen(out.c_str(), "wb");
    if (!f || std::fwrite(text.data(), 1, text.size(), f) != text.size() || std::fclose(f)) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    std::printf("wrote %s: %zu bases with alternate textures, %zu no-op, %zu unresolved, %zu variants (%zu lines)\n", out.c_str(), bases, noop, bad,
                uniq.size(), lines);
    return 0;
}

static void usage() {
    std::fprintf(stderr,
                 "usage: osk-world --data <Skyrim Data dir> [--world Tamriel] [--min-x N --min-y N --max-x N --max-y N]\n"
                 "                 [--out world.osk] [--mesh-pak meshes.osk] [--lang English] [--plugins Skyrim.esm,Update.esm]\n"
                 "                 [--placeholder-radius R] [--no-lod] [--no-tree-lod] [--no-grass] [--no-water]\n"
                 "                 [--tree-lod-margin N] [--grass-spacing U] [--grass-radius U]\n"
                 "       osk-world --data <Data> --interiors [--cells EDID,...] [--cell-ids 0x..,...] [--all-interiors]\n"
                 "                 [--out interiors.osk] [--mesh-pak meshes.osk]\n"
                 "       osk-world --data <Data> --list-interiors\n");
}

static bool write_text(const std::string &path, const std::string &s) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(s.data(), 1, s.size(), f);
    return std::fclose(f) == 0;
}

static int write_lights(const esm::LoadOrder &lo, const std::string &out) {
    std::vector<OskLightFixEntry> v;
    cell::BaseCache bases(lo);
    esm::RecordData d;
    for (const esm::Record &r : lo.records()) {
        if (r.type != esm::tag("REFR") || r.deleted() || lo.winner(r.form_id) != &r || !lo.read(r, d)) continue;
        const bool own = d.find(esm::tag("XRDS")) || d.find(esm::tag("XLIG"));
        cell::RefOut ro;
        if (!cell::decode_ref(lo, r, d, bases, ro) || !ro.has_light) continue;
        const f32 flicker = (ro.light.color[3] & 0xC8u) && ro.light_ext.intensity_amplitude > 0.f ? ro.light_ext.intensity_amplitude : 0.f;
        if (own || flicker > 0.f) v.push_back({r.form_id, ro.light.radius, ro.light.fade, flicker, ro.light_ext.flicker_period_inv});
    }
    std::sort(v.begin(), v.end(), [](const OskLightFixEntry &a, const OskLightFixEntry &b) { return a.form_id < b.form_id; });
    OskLightFixHeader h{OSK_LIGHTFIX_MAGIC, OSK_LIGHTFIX_VERSION, (u16)sizeof(OskLightFixEntry), (u32)v.size(), 0};
    std::vector<u8> b(sizeof h + v.size() * sizeof(OskLightFixEntry));
    std::memcpy(b.data(), &h, sizeof h);
    if (!v.empty()) std::memcpy(b.data() + sizeof h, v.data(), v.size() * sizeof(OskLightFixEntry));
    PakWriter w;
    if (!w.open(out) || !w.add(osk_synth_key(OSK_ASSET_RAW, OSK_LIGHTFIX_MAGIC, 0, 0), OSK_ASSET_RAW, b.data(), b.size(), "lights") ||
        !w.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu lights\n", out.c_str(), v.size());
    return 0;
}

static int write_cell_water(const std::vector<std::string> &paks, const std::string &out) {
    std::vector<OskCellWaterEntry> v;
    for (const auto &p : paks) {
        oska::PakReader r;
        std::string err;
        if (!r.open(p, &err)) { std::fprintf(stderr, "error: %s: %s\n", p.c_str(), err.c_str()); return 1; }
        std::vector<u8> b;
        for (const OskPakEntry &e : r.entries()) {
            if (e.type != OSK_ASSET_CELL || !r.read(e.key, b) || b.size() < sizeof(OskCellHeader)) continue;
            OskCellHeader h;
            std::memcpy(&h, b.data(), sizeof h);
            if (h.magic != OSK_CELL_MAGIC || !h.world_form_id || (h.flags & OSK_CELLF_INTERIOR) || !(h.flags & OSK_CELLF_HAS_WATER))
                continue;
            if (!(h.water_height > h.bounds_min[2] - 1.f) || !(h.water_height < 1e6f)) continue; /* below the whole cell */
            v.push_back({h.world_form_id, h.grid_x, h.grid_y, h.water_height, h.water_form_id});
        }
    }
    std::stable_sort(v.begin(), v.end(), [](const OskCellWaterEntry &a, const OskCellWaterEntry &b) {
        return std::tie(a.world_form_id, a.grid_y, a.grid_x) < std::tie(b.world_form_id, b.grid_y, b.grid_x);
    });
    v.erase(std::unique(v.begin(), v.end(), [](const OskCellWaterEntry &a, const OskCellWaterEntry &b) {
                return a.world_form_id == b.world_form_id && a.grid_x == b.grid_x && a.grid_y == b.grid_y;
            }), v.end());
    OskCellWaterHeader h{OSK_CELLWATER_MAGIC, OSK_CELLWATER_VERSION, (u16)sizeof(OskCellWaterEntry), (u32)v.size(), 0};
    std::vector<u8> b(sizeof h + v.size() * sizeof(OskCellWaterEntry));
    std::memcpy(b.data(), &h, sizeof h);
    if (!v.empty()) std::memcpy(b.data() + sizeof h, v.data(), v.size() * sizeof(OskCellWaterEntry));
    PakWriter w;
    if (!w.open(out) || !w.add(osk_synth_key(OSK_ASSET_RAW, OSK_CELLWATER_MAGIC, 0, 0), OSK_ASSET_RAW, b.data(), b.size(), "cellwater") ||
        !w.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu cells with water\n", out.c_str(), v.size());
    return 0;
}

int main(int argc, char **argv) {
    std::string data_dir, out = "/Users/jwalr/OpenSK-Vita-data/world_tamriel.osk", mesh_pak, lang = "English";
    std::string plugins_arg = "Skyrim.esm,Update.esm";
    world::Options opt;
    opt.min_x = g_min_x; opt.min_y = g_min_y; opt.max_x = g_max_x; opt.max_y = g_max_y;
    bool no_lod = false, interiors = false, all_interiors = false, list_int = false, out_set = false, radius_set = false;
    std::string land_hide, mesh_variants, cell_water, lights;
    std::vector<std::string> water_paks;
    bool list_worlds = false, whole = false, all_worlds = false; // T-WORLD
    std::vector<std::string> world_list;
    std::set<std::string> world_excl;
    std::vector<std::string> exclude_paks;
    std::vector<std::string> cells_arg;
    std::vector<u32> cell_ids;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char * {
            if (i + 1 >= argc) { usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--data") data_dir = next();
        else if (a == "--world") opt.world = next();
        else if (a == "--min-x") opt.min_x = std::atoi(next());
        else if (a == "--min-y") opt.min_y = std::atoi(next());
        else if (a == "--max-x") opt.max_x = std::atoi(next());
        else if (a == "--max-y") opt.max_y = std::atoi(next());
        else if (a == "--out") { out = next(); out_set = true; }
        else if (a == "--interiors") interiors = true;
        else if (a == "--all-interiors") { interiors = true; all_interiors = true; }
        else if (a == "--list-interiors") list_int = true;
        else if (a == "--list-worlds") list_worlds = true;
        else if (a == "--mesh-variants") mesh_variants = next();
        else if (a == "--land-hide") land_hide = next();
        else if (a == "--cell-water") cell_water = next();
        else if (a == "--lights") lights = next();
        else if (a == "--paks") { for (auto &c : split_csv(next())) water_paks.push_back(c); }
        else if (a == "--whole") whole = true;
        else if (a == "--worlds") { for (auto &c : split_csv(next())) world_list.push_back(c); }
        else if (a == "--all-worlds") all_worlds = true;
        else if (a == "--exclude-pak") exclude_paks.push_back(next());
        else if (a == "--exclude-worlds") { for (auto &c : split_csv(next())) world_excl.insert(c); }
        else if (a == "--cells") { interiors = true; for (auto &c : split_csv(next())) cells_arg.push_back(c); }
        else if (a == "--cell-ids") { interiors = true; for (auto &c : split_csv(next())) cell_ids.push_back((u32)std::strtoul(c.c_str(), nullptr, 16)); }
        else if (a == "--mesh-pak") opt.mesh_pak = next();
        else if (a == "--lang") lang = next();
        else if (a == "--plugins") plugins_arg = next();
        else if (a == "--placeholder-radius") { opt.placeholder_radius = (f32)std::atof(next()); radius_set = true; }
        else if (a == "--no-lod") no_lod = true;
        else if (a == "--no-tree-lod") opt.tree_lod = false;
        else if (a == "--no-grass") opt.grass = false;
        else if (a == "--no-water") opt.water = false;
        else if (a == "--tree-lod-margin") opt.tree_lod_margin = std::atoi(next());
        else if (a == "--grass-spacing") opt.grass_spacing = (f32)std::atof(next());
        else if (a == "--grass-radius") opt.grass_radius = (f32)std::atof(next());
        else if (a == "-h" || a == "--help") { usage(); return 0; }
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); usage(); return 2; }
    }
    if (!cell_water.empty()) return write_cell_water(water_paks, cell_water);
    if (data_dir.empty()) { usage(); return 2; }
    if (opt.min_x > opt.max_x || opt.min_y > opt.max_y) { std::fprintf(stderr, "empty region\n"); return 2; }
    if (interiors && !out_set) out = "/Users/jwalr/OpenSK-Vita-data/interiors.osk";
    if (!interiors && !out_set && opt.world != "Tamriel") {
        std::string wl = opt.world;
        for (auto &c : wl) c = (char)std::tolower((unsigned char)c);
        if (wl.size() > 5 && wl.compare(wl.size() - 5, 5, "world") == 0) wl = wl.substr(0, wl.size() - 5);
        out = "/Users/jwalr/OpenSK-Vita-data/world_" + wl + ".osk";
    }
    std::string out_dir = ".";
    if (size_t s = out.find_last_of('/'); s != std::string::npos) out_dir = out.substr(0, s);
    if (opt.mesh_pak.empty()) {
        std::string def = out_dir + "/meshes.osk";
        if (FILE *f = std::fopen(def.c_str(), "rb")) { std::fclose(f); opt.mesh_pak = def; }
    }

    auto t0 = std::chrono::steady_clock::now();
    auto secs = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

    esm::LoadOrder lo;
    esm::StringTables st;
    std::string err;
    size_t p = 0;
    while (p <= plugins_arg.size()) {
        size_t c = plugins_arg.find(',', p);
        if (c == std::string::npos) c = plugins_arg.size();
        std::string name = plugins_arg.substr(p, c - p);
        p = c + 1;
        if (name.empty()) continue;
        if (!lo.add_file(data_dir + "/" + name, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        int n = st.load_for_plugin(data_dir + "/Strings", name, lang);
        std::printf("plugin %s: %d string tables\n", name.c_str(), n);
    }
    lo.set_strings(&st);
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    double t_index = secs();
    std::printf("indexed %llu records, %llu groups in %.2fs; %zu strings\n", (unsigned long long)lo.stats_records(),
                (unsigned long long)lo.stats_groups(), t_index, st.size());

    if (!mesh_variants.empty()) return write_mesh_variants(lo, data_dir, mesh_variants);
    if (cell::load_mesh_variants(out_dir + "/mesh_variants.txt")) std::printf("texture-swapped models: %s/mesh_variants.txt\n", out_dir.c_str());
    if (!lights.empty()) return write_lights(lo, lights);
    if (!land_hide.empty()) {
        std::vector<OskLandHideEntry> v;
        esm::RecordData d;
        for (const esm::Record &r : lo.records()) {
            if (r.type != esm::tag("CELL") || !r.parent_world || r.deleted() || (r.flags & esm::REC_PERSISTENT)) continue;
            if (lo.winner(r.form_id) != &r || !lo.read(r, d)) continue;
            const auto *x = d.find(esm::tag("XCLC"));
            if (!x || x->size < 12) continue;
            s32 gx, gy;
            u32 fl;
            std::memcpy(&gx, x->data, 4);
            std::memcpy(&gy, x->data + 4, 4);
            std::memcpy(&fl, x->data + 8, 4);
            if (fl & 15u) v.push_back({r.parent_world, (s16)gx, (s16)gy, fl & 15u});
        }
        std::sort(v.begin(), v.end(), [](const OskLandHideEntry &a, const OskLandHideEntry &b) {
            return std::tie(a.world_form_id, a.grid_y, a.grid_x) < std::tie(b.world_form_id, b.grid_y, b.grid_x);
        });
        OskLandHideHeader h{OSK_LANDHIDE_MAGIC, OSK_LANDHIDE_VERSION, (u16)sizeof(OskLandHideEntry), (u32)v.size(), 0};
        std::vector<u8> b(sizeof h + v.size() * sizeof(OskLandHideEntry));
        std::memcpy(b.data(), &h, sizeof h);
        if (!v.empty()) std::memcpy(b.data() + sizeof h, v.data(), v.size() * sizeof(OskLandHideEntry));
        PakWriter w;
        if (!w.open(land_hide) || !w.add(osk_synth_key(OSK_ASSET_RAW, OSK_LANDHIDE_MAGIC, 0, 0), OSK_ASSET_RAW, b.data(), b.size(), "landhide") ||
            !w.finish()) {
            std::fprintf(stderr, "error: cannot write %s\n", land_hide.c_str());
            return 1;
        }
        std::printf("wrote %s: %zu cells with hidden land\n", land_hide.c_str(), v.size());
        return 0;
    }
    if (list_worlds) {
        for (const auto &w : world::list_worlds(lo))
            std::printf("0x%08X %-32s cells %5d refs %6d grid x[%d..%d] y[%d..%d] parent 0x%08X pnam 0x%04X %s\n", w.form_id,
                        w.edid.c_str(), w.cells, w.refs, w.min_x, w.max_x, w.min_y, w.max_y, w.parent, w.use_parent, w.name.c_str());
        return 0;
    }
    if (list_int) {
        for (const auto &e : cell::list_interiors(lo)) std::printf("0x%08X %-48s %s\n", e.form_id, e.edid.c_str(), e.name.c_str());
        return 0;
    }
    if (interiors) {
        cell::InteriorOptions io;
        io.all = all_interiors;
        io.edids = cells_arg;
        io.form_ids = cell_ids;
        if (!all_interiors && cells_arg.empty() && cell_ids.empty())
            for (const char *e : kDefaultInteriors) io.edids.push_back(e);
        io.mesh_pak = opt.mesh_pak;
        if (radius_set) io.placeholder_radius = opt.placeholder_radius;
        cell::InteriorResult ir;
        if (!cell::convert_interiors(lo, io, ir, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        PakWriter w;
        if (!w.open(out, 0xB3000001u)) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
        size_t bytes = 0;
        for (const auto &pl : ir.payloads) {
            if (!w.add(pl.key, pl.type, pl.bytes.data(), pl.bytes.size(), pl.name))
                std::fprintf(stderr, "warning: duplicate/failed payload %s\n", pl.name.c_str());
            bytes += pl.bytes.size();
        }
        if (!w.finish()) { std::fprintf(stderr, "error: pak write failed\n"); return 1; }
        std::set<std::string> tex(ir.extra_textures.begin(), ir.extra_textures.end());
        texture_closure(data_dir, ir.meshes, tex, ir.report);
        std::string ml, tl;
        for (const auto &m : ir.meshes) ml += m + "\n";
        for (const auto &t : tex) tl += t + "\n";
        char timing[256];
        std::snprintf(timing, sizeof timing, "\ntiming: total %.2fs; payloads %zu (%zu bytes)\n", secs(), ir.payloads.size(), bytes);
        ir.report += timing;
        std::string stem = out;
        if (size_t sl = stem.find_last_of('/'); sl != std::string::npos) stem = stem.substr(sl + 1);
        if (size_t dot = stem.find_last_of('.'); dot != std::string::npos) stem = stem.substr(0, dot);
        // "interiors.osk.tmp" (atomic publish by the scripts) -> "interiors"
        if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".osk") == 0) stem = stem.substr(0, stem.size() - 4);
        bool ok = write_text(out_dir + "/" + stem + "_meshes_needed.txt", ml) && write_text(out_dir + "/" + stem + "_textures_needed.txt", tl) &&
                  write_text(out_dir + "/" + stem + "_report.txt", ir.report) && write_text(out_dir + "/" + stem + "_refs.csv", ir.refs_csv);
        if (!ok) { std::fprintf(stderr, "error: writing reports\n"); return 1; }
        std::printf("wrote %s: %zu payloads (%zu interior cells, %d refs, %d rendered), %zu meshes, %zu textures in %.2fs\n", out.c_str(),
                    ir.payloads.size(), ir.cells.size(), ir.total_refs, ir.total_rendered, ir.meshes.size(), tex.size(), secs());
        for (const auto &m : ir.missing) std::fprintf(stderr, "warning: not found: %s\n", m.c_str());
        return ir.missing.empty() ? 0 : 3;
    }

    if (!no_lod) {
        DIR *dir = opendir(data_dir.c_str());
        if (dir) {
            while (dirent *e = readdir(dir)) {
                std::string n = e->d_name;
                if (n.size() > 4 && strcasecmp(n.c_str() + n.size() - 4, ".bsa") == 0) {
                    size_t before = opt.archive_files.size();
                    if (!world::bsa_list_files(data_dir + "/" + n, opt.archive_files, &err))
                        std::fprintf(stderr, "warning: %s: %s\n", n.c_str(), err.c_str());
                    else
                        std::printf("listed %s: %zu files\n", n.c_str(), opt.archive_files.size() - before);
                }
            }
            closedir(dir);
        }
    }

    // [B6] archive reader for tree LOD (.btt/.lst)
    oska::BsaSet lod_bsas;
    if (!no_lod) {
        std::string e;
        if (lod_bsas.open_data_dir(data_dir, {"Meshes", "Textures", "Misc"}, &e))
            opt.read_archive = [&](const std::string &path, std::vector<u8> &buf) { return lod_bsas.extract(path, buf); };
        else std::fprintf(stderr, "warning: tree LOD disabled: %s\n", e.c_str());
    }
    // T-WORLD: one or many worldspaces into one pak. --whole / --all-worlds take each world's full cell bounds.
    std::vector<std::string> worlds = world_list;
    const auto infos = world::list_worlds(lo);
    if (all_worlds)
        for (const auto &w : infos)
            if (w.cells > 0 && !world_excl.count(w.edid)) worlds.push_back(w.edid);
    if (worlds.empty()) worlds.push_back(opt.world);
    if (worlds.size() > 1) whole = true;
    std::set<u64> exclude_keys; // payloads already in another pak (e.g. Tamriel terrain / tree LOD of child worlds)
    for (const auto &xp : exclude_paks) {
        oska::PakReader pr;
        std::string e;
        if (!pr.open(xp, &e)) { std::fprintf(stderr, "error: --exclude-pak %s: %s\n", xp.c_str(), e.c_str()); return 1; }
        for (const auto &en : pr.entries()) exclude_keys.insert(en.key);
        std::printf("exclude pak %s: %zu keys\n", xp.c_str(), pr.entries().size());
    }
    PakWriter w;
    if (!w.open(out, 0xB2000001u)) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    size_t bytes = 0, excluded = 0;
    std::set<std::string> all_meshes, all_textures;
    std::string all_report, all_csv;
    double t_conv = t_index;
    for (const auto &wname : worlds) {
        world::Options o = opt;
        o.world = wname;
        if (whole) {
            const world::WorldInfo *wi = nullptr;
            for (const auto &x : infos) if (x.edid == wname) wi = &x;
            if (!wi || wi->cells == 0) { std::fprintf(stderr, "error: worldspace %s has no exterior cells\n", wname.c_str()); return 1; }
            o.min_x = wi->min_x; o.max_x = wi->max_x; o.min_y = wi->min_y; o.max_y = wi->max_y;
        }
        world::Result res;
        if (!world::convert_world(lo, o, res, &err)) { std::fprintf(stderr, "error: %s: %s\n", wname.c_str(), err.c_str()); return 1; }
        size_t wb = 0;
        for (const auto &pl : res.payloads) {
            if (exclude_keys.count(pl.key)) { excluded++; continue; }
            if (!w.add(pl.key, pl.type, pl.bytes.data(), pl.bytes.size(), pl.name)) {
                if (worlds.size() == 1) std::fprintf(stderr, "warning: duplicate/failed payload %s\n", pl.name.c_str());
                continue;
            }
            wb += pl.bytes.size();
        }
        bytes += wb;
        all_meshes.insert(res.meshes.begin(), res.meshes.end());
        all_textures.insert(res.textures.begin(), res.textures.end());
        all_report += res.report;
        if (all_csv.empty()) all_csv = res.refs_csv;
        else if (size_t nl = res.refs_csv.find('\n'); nl != std::string::npos) all_csv += res.refs_csv.substr(nl + 1);
        t_conv = secs();
        std::printf("world %s x[%d..%d] y[%d..%d]: %zu payloads, %zu bytes (%zu cells, %d refs, %d rendered, %d LOD entries), "
                    "%zu meshes, %zu textures; tree LOD %d blocks, %d enable parents\n",
                    wname.c_str(), o.min_x, o.max_x, o.min_y, o.max_y, res.payloads.size(), wb, res.cells.size(), res.total_refs,
                    res.total_rendered, res.lod_entries, res.meshes.size(), res.textures.size(), res.tree_lod_blocks,
                    res.enable_parents);
    }
    if (!w.finish()) { std::fprintf(stderr, "error: pak write failed\n"); return 1; }

    std::string ml, tl;
    for (const auto &m : all_meshes) ml += m + "\n";
    for (const auto &t : all_textures) tl += t + "\n";
    // report / list names: single world as before (Tamriel: meshes_needed.txt, others <world>_meshes_needed.txt);
    // several worlds: the --out stem (worlds.osk -> worlds_meshes_needed.txt, world_worlds_report.txt)
    std::string wl = worlds.size() == 1 ? worlds[0] : std::string();
    if (wl.empty()) {
        wl = out;
        if (size_t sl = wl.find_last_of('/'); sl != std::string::npos) wl = wl.substr(sl + 1);
        while (true) {
            size_t dot = wl.find_last_of('.');
            if (dot == std::string::npos) break;
            std::string ext = wl.substr(dot);
            if (ext != ".osk" && ext != ".tmp") break;
            wl = wl.substr(0, dot);
        }
    }
    for (auto &c : wl) c = (char)std::tolower((unsigned char)c);
    char timing[256];
    std::snprintf(timing, sizeof timing, "\ntiming: index %.2fs, convert %.2fs, total %.2fs; payloads %zu (%zu bytes, %zu excluded)\n",
                  t_index, t_conv - t_index, secs(), w.entry_count(), bytes, excluded);
    all_report += timing;
    const std::string list_prefix = wl == "tamriel" ? std::string() : wl + "_";
    bool ok = write_text(out_dir + "/" + list_prefix + "meshes_needed.txt", ml) && write_text(out_dir + "/" + list_prefix + "textures_needed.txt", tl) &&
              write_text(out_dir + "/world_" + wl + "_report.txt", all_report) &&
              write_text(out_dir + "/world_" + wl + "_refs.csv", all_csv);
    if (!ok) { std::fprintf(stderr, "error: writing reports\n"); return 1; }
    std::printf("wrote %s: %zu payloads from %zu world(s), %zu bytes, %zu meshes, %zu textures in %.2fs\n", out.c_str(),
                w.entry_count(), worlds.size(), bytes, all_meshes.size(), all_textures.size(), secs());
    return 0;
}
