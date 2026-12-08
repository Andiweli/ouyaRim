// osk-textail: texture mip-tail sidecar (OSTT, osk/textail.h, T-S1) from converted texture paks.
//   osk-textail [--max-dim N] [--out FILE] PAK...
// Defaults: --max-dim 16, PAKs = actors_static_tex.osk actors_npc_tex.osk textures.osk (the runtime mount order
// reversed: the engine resolves duplicate keys newest-mounted first) in ~/OpenSK-Vita-data,
// output textures_tail.osk there (written to FILE.tmp, then renamed: atomic publish).
// Rebuild after republishing any texture pak (stale entries are ignored at runtime, see textail.h).
#include "textail_build.h"
#include "texture_driver.h"

#include <common/pak_writer.h>
#include <osk/hash.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace oska;

int main(int argc, char **argv) {
    std::string outdir = default_out_dir();
    std::string out;
    u32 max_dim = OSK_TEXTAIL_DEFAULT_MAX_DIM;
    std::vector<std::string> paks;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--max-dim" && i + 1 < argc) max_dim = (u32)std::atoi(argv[++i]);
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "-h" || a == "--help") {
            std::printf("usage: osk-textail [--max-dim N] [--out FILE] PAK...\n");
            return 0;
        } else paks.push_back(a);
    }
    if (!outdir.empty() && outdir.back() != '/') outdir += '/';
    if (paks.empty())
        for (const char *n : {"actors_static_tex.osk", "actors_npc_tex.osk", "textures.osk"}) /* newest-mounted first */ {
            std::string p = outdir + n;
            if (FILE *f = std::fopen(p.c_str(), "rb")) { std::fclose(f); paks.push_back(p); }
        }
    if (out.empty()) out = outdir + "textures_tail.osk";
    if (paks.empty()) { std::fprintf(stderr, "osk-textail: no input paks\n"); return 2; }
    std::vector<u8> blob;
    TexTailReport rep;
    std::string err;
    if (!build_tex_tails(paks, max_dim, blob, &rep, &err)) {
        std::fprintf(stderr, "osk-textail: %s\n", err.c_str());
        return 1;
    }
    std::string tmp = out + ".tmp";
    osk::PakWriter w;
    if (!w.open(tmp) || !w.add(osk_synth_key(OSK_ASSET_TEXTAIL, 0, 0, 0), OSK_ASSET_TEXTAIL, blob.data(), blob.size(),
                               "textures_tail") || !w.finish()) {
        std::fprintf(stderr, "osk-textail: cannot write %s\n", tmp.c_str());
        return 1;
    }
    if (std::rename(tmp.c_str(), out.c_str()) != 0) {
        std::fprintf(stderr, "osk-textail: rename %s -> %s failed\n", tmp.c_str(), out.c_str());
        return 1;
    }
    std::printf("osk-textail: %s: %u textures from %zu paks, %u tails (%u complete, %u progressive), %.1f KB tail data, %.1f KB payload; "
                "skipped cube %u, lod %u, no small level %u, bad %u, duplicates %u (max_dim %u)\n",
                out.c_str(), rep.textures, paks.size(), rep.tails, rep.complete, rep.chain_ok, rep.tail_bytes / 1024.0,
                blob.size() / 1024.0, rep.skipped_cube, rep.skipped_lod, rep.skipped_big, rep.skipped_bad, rep.duplicates, max_dim);
    return 0;
}
