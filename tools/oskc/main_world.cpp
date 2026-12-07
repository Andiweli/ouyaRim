// osk-world: convert one Skyrim worldspace region into an OSKP world pak. Owner: B2.
//
//   osk-world --data <Skyrim/Data> [--world Tamriel] [--min-x N --min-y N --max-x N --max-y N]
//             [--out /path/world_tamriel.osk] [--mesh-pak meshes.osk] [--lang English] [--plugins a.esm,b.esm]
//
// Opens the install READ-ONLY. Writes next to --out: meshes_needed.txt, textures_needed.txt,
// world_<world>_report.txt, world_<world>_refs.csv.
#include "esm_reader.h"
#include "strings_table.h"
#include "world_bsa_list.h"
#include "world_convert.h"

#include "common/pak_writer.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <string>
#include <vector>

using namespace osk;

// Default region: Riverwood -> Whiterun, measured from Skyrim.esm/Update.esm (see the report's map markers):
//   Riverwood map marker 0x000162A4 at grid (5,-11); Riverwood cells (EDID Riverwood*) span x 3..6, y -13..-9.
//   Whiterun map marker 0x000162CE (in WhiterunWorld, same grid space) at grid (4,-2), Dragonsreach (6,0);
//   WhiterunWorld city cells (Plains/Wind districts, Skyforge; Dragonsreach marker at (6,0)) span x 4..7, y -3..0;
//   Tamriel holds the cells around the walls ("WhiterunExterior*", Whiterun Stables marker at (4,-3)).
// 12 x 14 cells covering both towns plus the road between them.
static int g_min_x = 0, g_min_y = -13, g_max_x = 11, g_max_y = 0;

static void usage() {
    std::fprintf(stderr,
                 "usage: osk-world --data <Skyrim Data dir> [--world Tamriel] [--min-x N --min-y N --max-x N --max-y N]\n"
                 "                 [--out world.osk] [--mesh-pak meshes.osk] [--lang English] [--plugins Skyrim.esm,Update.esm]\n"
                 "                 [--placeholder-radius R] [--no-lod]\n");
}

static bool write_text(const std::string &path, const std::string &s) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(s.data(), 1, s.size(), f);
    return std::fclose(f) == 0;
}

int main(int argc, char **argv) {
    std::string data_dir, out = "/Users/jwalr/OpenSK-Vita-data/world_tamriel.osk", mesh_pak, lang = "English";
    std::string plugins_arg = "Skyrim.esm,Update.esm";
    world::Options opt;
    opt.min_x = g_min_x; opt.min_y = g_min_y; opt.max_x = g_max_x; opt.max_y = g_max_y;
    bool no_lod = false;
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
        else if (a == "--out") out = next();
        else if (a == "--mesh-pak") opt.mesh_pak = next();
        else if (a == "--lang") lang = next();
        else if (a == "--plugins") plugins_arg = next();
        else if (a == "--placeholder-radius") opt.placeholder_radius = (f32)std::atof(next());
        else if (a == "--no-lod") no_lod = true;
        else if (a == "-h" || a == "--help") { usage(); return 0; }
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); usage(); return 2; }
    }
    if (data_dir.empty()) { usage(); return 2; }
    if (opt.min_x > opt.max_x || opt.min_y > opt.max_y) { std::fprintf(stderr, "empty region\n"); return 2; }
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

    world::Result res;
    if (!world::convert_world(lo, opt, res, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    double t_conv = secs();

    PakWriter w;
    if (!w.open(out, 0xB2000001u)) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    size_t bytes = 0;
    for (const auto &pl : res.payloads) {
        if (!w.add(pl.key, pl.type, pl.bytes.data(), pl.bytes.size(), pl.name))
            std::fprintf(stderr, "warning: duplicate/failed payload %s\n", pl.name.c_str());
        bytes += pl.bytes.size();
    }
    if (!w.finish()) { std::fprintf(stderr, "error: pak write failed\n"); return 1; }

    std::string ml, tl;
    for (const auto &m : res.meshes) ml += m + "\n";
    for (const auto &t : res.textures) tl += t + "\n";
    std::string wl = opt.world;
    for (auto &c : wl) c = (char)std::tolower((unsigned char)c);
    char timing[256];
    std::snprintf(timing, sizeof timing, "\ntiming: index %.2fs, convert %.2fs, total %.2fs; payloads %zu (%zu bytes)\n", t_index,
                  t_conv - t_index, secs(), res.payloads.size(), bytes);
    res.report += timing;
    bool ok = write_text(out_dir + "/meshes_needed.txt", ml) && write_text(out_dir + "/textures_needed.txt", tl) &&
              write_text(out_dir + "/world_" + wl + "_report.txt", res.report) &&
              write_text(out_dir + "/world_" + wl + "_refs.csv", res.refs_csv);
    if (!ok) { std::fprintf(stderr, "error: writing reports\n"); return 1; }
    std::printf("wrote %s: %zu payloads (%zu cells, %d refs, %d rendered, %d LOD entries), %zu meshes, %zu textures in %.2fs\n",
                out.c_str(), res.payloads.size(), res.cells.size(), res.total_refs, res.total_rendered, res.lod_entries,
                res.meshes.size(), res.textures.size(), secs());
    return 0;
}
