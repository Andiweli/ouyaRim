// osk-tex: DDS (from BSAs) -> textures.osk (OSKT payloads).
//   osk-tex [--data DIR | --bsa a.bsa ...] [--list file]... [--prefix p]... [--all]
//           [--out textures.osk] [--report PREFIX] [--threads N]
// Defaults: Skyrim LE Data dir (Textures + Update.bsa), output ~/OpenSK-Vita-data/textures.osk.
#include "texture_driver.h"
#include "util.h"

#include <cstdio>
#include <cstring>
#include <thread>

using namespace oska;

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), outdir = default_out_dir();
    std::string out, report;
    std::vector<std::string> bsas, lists, prefixes;
    bool all = false;
    unsigned threads = std::thread::hardware_concurrency();
    TexOptions opt;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); }
            return argv[++i];
        };
        if (a == "--data") data = next();
        else if (a == "--outdir") outdir = next();
        else if (a == "--bsa") bsas.push_back(next());
        else if (a == "--list") lists.push_back(next());
        else if (a == "--prefix") prefixes.push_back(norm_path(next()));
        else if (a == "--all") all = true;
        else if (a == "--out") out = next();
        else if (a == "--report") report = next();
        else if (a == "--threads") threads = (unsigned)std::atoi(next().c_str());
        else if (a == "--cap") {  // --cap class=size, e.g. --cap normal=512
            std::string v = next();
            size_t eq = v.find('=');
            for (u32 c = 0; c < 8 && eq != std::string::npos; c++)
                if (v.substr(0, eq) == tex_class_name(c)) opt.cap[c] = (u32)std::atoi(v.c_str() + eq + 1);
        } else {
            std::fprintf(stderr,
                         "usage: osk-tex [--data DIR | --bsa a.bsa ...] [--list file] [--prefix p] [--all]\n"
                         "               [--out textures.osk] [--report PREFIX] [--threads N] [--cap class=N]\n");
            return 2;
        }
    }
    make_dirs(outdir);
    if (out.empty()) out = outdir + "/textures.osk";
    if (report.empty()) report = outdir + "/textures_report";
    BsaSet set;
    std::string err;
    if (bsas.empty()) {
        if (!set.open_data_dir(data, {"Textures"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    } else {
        for (auto &b : bsas)
            if (!set.add(b, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    }
    std::vector<std::string> paths;
    for (auto &l : lists) {
        auto lines = read_lines(l);
        if (lines.empty()) std::fprintf(stderr, "warning: list %s empty or missing\n", l.c_str());
        for (auto &s : lines) paths.push_back(norm_texture_path(s));
    }
    if (all) prefixes.push_back("textures/");
    for (auto &p : prefixes)
        for (auto &s : set.list(p))
            if (ends_with(s, ".dds")) paths.push_back(s);
    if (paths.empty()) { std::fprintf(stderr, "nothing to convert (use --list/--prefix/--all)\n"); return 2; }
    TexBatchSummary s = convert_textures(set, paths, out, report, opt, threads);
    std::printf("textures: requested %zu converted %zu missing %zu failed %zu | %.1f MB -> %.1f MB | %.2fs\n",
                s.requested, s.converted, s.missing, s.failed, s.src_bytes / 1048576.0, s.out_bytes / 1048576.0,
                s.seconds);
    std::printf("wrote %s, %s.json, %s.txt\n", out.c_str(), report.c_str(), report.c_str());
    return s.failed ? 1 : 0;
}
