// osk-chargen (T-CHARGEN): character creation data -> chargen.osk (+ chargen_tex.osk).
//   osk-chargen [--data DIR] [--out DIR] [--lang English] [--anims anims.osk] [--threads N] [--no-textures]
//   osk-chargen dump [--data DIR]        human-readable dump of the playable races / head parts / presets
// See shared/include/osk/chargen.h for the output format.
#include "chargen_build.h"
#include "texture_driver.h"
#include "util.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

using namespace oska;

int main(int argc, char **argv) {
    ChargenOptions o;
    o.data_dir = default_skyrim_data_dir();
    std::string outdir;
    bool dump = false, textures = true;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "dump") dump = true;
        else if (a == "--data") o.data_dir = next();
        else if (a == "--out") outdir = next();
        else if (a == "--lang") o.lang = next();
        else if (a == "--anims") o.anims_pak = next();
        else if (a == "--threads") o.threads = (unsigned)std::max(1, std::atoi(next().c_str()));
        else if (a == "--no-textures") textures = false;
        else {
            std::fprintf(stderr,
                         "usage: osk-chargen [--data DIR] [--out DIR] [--lang English] [--anims anims.osk] [--threads N] "
                         "[--no-textures]\n       osk-chargen dump [--data DIR]\n");
            return 2;
        }
    }
    if (dump) return chargen_dump(o) ? 0 : 1;
    if (outdir.empty()) {
        std::fprintf(stderr, "--out DIR required (never the slice data folder)\n");
        return 2;
    }
    make_dirs(outdir);
    o.out_pak = outdir + "/chargen.osk";
    o.report = outdir + "/chargen_report.txt";
    ChargenResult r;
    if (!chargen_build(o, r)) return 1;
    if (textures) {
        BsaSet set;
        std::string err;
        if (!set.open_data_dir(o.data_dir, {"Textures"}, &err)) {
            std::fprintf(stderr, "error: %s\n", err.c_str());
            return 1;
        }
        TexOptions to;
        TexBatchSummary s = convert_textures(set, r.textures, outdir + "/chargen_tex.osk", outdir + "/chargen_tex_report",
                                             to, o.threads);
        std::printf("textures: requested %zu converted %zu missing %zu failed %zu, %.1f MB -> %.1f MB\n", s.requested,
                    s.converted, s.missing, s.failed, s.src_bytes / 1048576.0, s.out_bytes / 1048576.0);
    }
    return 0;
}
