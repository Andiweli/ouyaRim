// osk-navmesh: NAVM navmeshes + furniture markers -> navmesh.osk (osk/navmesh.h). Owner: F5.
//
//   osk-navmesh --data <Skyrim/Data> --out navmesh.osk [--interiors-pak interiors.osk] [--cells EDID,EDID]
//               [--world EDID:minx:maxx:miny:maxy ...] [--plugins Skyrim.esm,Update.esm]
//   Default region: Tamriel x 0..11, y -13..0 and WhiterunWorld x 4..7, y -3..0 (the converted worlds), plus every
//   interior cell present in interiors.osk (entry names "cell:interior:<EDID>"), plus the interiors whose teleport doors
//   lead out of those cells (2 hops; --no-door-interiors disables). Writes <out> directly (callers
//   publish via temp + rename) and navmesh_report.txt next to it.
#include "plugin_list.h"
#include "bsa.h"
#include "esm_reader.h"
#include "navmesh_convert.h"

#include "common/pak_writer.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace osk;

static std::vector<std::string> split(const std::string &s, char c) {
    std::vector<std::string> v;
    size_t p = 0;
    while (p <= s.size()) {
        size_t q = s.find(c, p);
        if (q == std::string::npos) q = s.size();
        if (q > p) v.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return v;
}

// Interior editor ids from a pak's entry names ("cell:interior:<EDID>").
static std::vector<std::string> pak_interiors(const std::string &path) {
    std::vector<std::string> out;
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    OskPakHeader h{};
    if (std::fread(&h, sizeof h, 1, f) == 1 && h.magic == OSK_PAK_MAGIC && h.names_offset && h.names_size) {
        std::vector<char> names(h.names_size);
        std::fseek(f, (long)h.names_offset, SEEK_SET);
        if (std::fread(names.data(), 1, names.size(), f) == names.size()) {
            size_t p = 0;
            while (p < names.size()) {
                const char *s = names.data() + p;
                size_t n = strnlen(s, names.size() - p);
                if (std::strncmp(s, "cell:interior:", 14) == 0) out.emplace_back(s + 14, n - 14);
                p += n + 1;
            }
        }
    }
    std::fclose(f);
    return out;
}

// The converted data, as every host test names it: $OSK_DATA, else the folder the build was configured with
// (OSK_DEFAULT_DATA, which a release build keeps relative so no folder of the build machine goes out with it).
static std::string data_dir() {
    if (const char *d = std::getenv("OSK_DATA")) {
        if (*d) return std::string(d) + "/";
    }
    return std::string(OSK_DEFAULT_DATA) + "/";
}

int main(int argc, char **argv) {
    std::string data, out = data_dir() + "navmesh.osk", plugins = "Skyrim.esm,Update.esm";
    std::string ipak = data_dir() + "interiors.osk";
    std::vector<std::string> cells;
    nav::Options opt;
    bool worlds_set = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--data") data = next();
        else if (a == "--out") out = next();
        else if (a == "--plugins") plugins = next();
        else if (a == "--interiors-pak") ipak = next();
        else if (a == "--cells") for (auto &c : split(next(), ',')) cells.push_back(c);
        else if (a == "--no-door-interiors") opt.door_interiors = false;
        else if (a == "--world") {
            auto p = split(next(), ':');
            if (p.size() != 5) { std::fprintf(stderr, "--world EDID:minx:maxx:miny:maxy\n"); return 2; }
            opt.worlds.push_back({p[0], std::atoi(p[1].c_str()), std::atoi(p[2].c_str()), std::atoi(p[3].c_str()), std::atoi(p[4].c_str())});
            worlds_set = true;
        } else { std::fprintf(stderr, "unknown argument %s\n", a.c_str()); return 2; }
    }
    if (data.empty()) { std::fprintf(stderr, "usage: osk-navmesh --data <Skyrim/Data> [--out navmesh.osk] ...\n"); return 2; }
    if (!worlds_set) {
        opt.worlds.push_back({"Tamriel", 0, 11, -13, 0});
        opt.worlds.push_back({"WhiterunWorld", 4, 7, -3, 0});
    }
    auto t0 = std::chrono::steady_clock::now();
    esm::LoadOrder lo;
    std::string err;
    plugins = osk::esm::resolve_plugins_or_die(data, plugins);  // auto / @plugins.txt / masters first
    for (auto &p : split(plugins, ','))
        if (!lo.add_file(data + "/" + p, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    if (cells.empty()) cells = pak_interiors(ipak);
    std::string rep;
    for (auto &e : cells) {
        const esm::Record *r = lo.find_by_editor_id(esm::tag("CELL"), e);
        if (r) opt.interior_cells.push_back(r->form_id);
        else rep += "interior not found: " + e + "\n";
    }
    oska::BsaSet bsa;
    if (bsa.open_data_dir(data, {"Meshes"}, &err)) opt.meshes = &bsa;
    else rep += "meshes BSA not opened (" + err + "): furniture markers synthesised\n";
    std::vector<nav::Payload> pls;
    nav::Stats st;
    if (!nav::convert(lo, opt, pls, st, rep, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    PakWriter w;
    if (!w.open(out)) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    for (auto &p : pls) w.add(p.key, OSK_ASSET_RECORDS, p.bytes.data(), p.bytes.size(), p.name);
    if (!w.finish()) { std::fprintf(stderr, "write failed %s\n", out.c_str()); return 1; }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    char buf[160];
    std::snprintf(buf, sizeof buf, "interior cells requested %zu, time %.2f s\n", cells.size(), secs);
    rep += buf;
    std::string dir = out.substr(0, out.find_last_of('/') + 1);
    if (FILE *f = std::fopen((dir + "navmesh_report.txt").c_str(), "wb")) { std::fwrite(rep.data(), 1, rep.size(), f); std::fclose(f); }
    std::fputs(rep.c_str(), stdout);
    return 0;
}
