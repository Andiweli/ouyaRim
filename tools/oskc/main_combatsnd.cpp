// osk-combatsnd: the sounds of blows, weapons and footsteps -> combatsnd.osk (osk/combatsnd.h).
//   osk-combatsnd --data "<Skyrim>/Data" [--out combatsnd.osk]
// Opens the install READ-ONLY.
#include "plugin_list.h"
#include "esm_reader.h"
#include "bsa.h"
#include "combatsnd_build.h"

#include "common/pak_writer.h"

#include <osk/combatsnd.h>
#include <osk/hash.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace osk::esm;

int main(int argc, char **argv) {
    std::string data, out = "combatsnd.osk";
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else { data.clear(); break; }
    }
    if (data.empty()) { std::fprintf(stderr, "usage: osk-combatsnd --data <Skyrim Data dir> [--out combatsnd.osk]\n"); return 2; }
    LoadOrder lo;
    std::string err;
    for (const std::string &pl : osk::esm::default_plugins(data))  // OSKC_PLUGINS (DLC / mods) or Skyrim + Update
        if (!lo.add_file(data + "/" + pl, &err)) { std::fprintf(stderr, "%s: %s\n", pl.c_str(), err.c_str()); return 1; }
    if (!lo.build(&err)) { std::fprintf(stderr, "load order: %s\n", err.c_str()); return 1; }

    std::string report;
    oska::BsaSet bsa;
    if (!bsa.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "Meshes archives: %s\n", err.c_str()); return 1; }
    const std::vector<u8> blob = osk::combatsnd::build(lo, &report, [&](const std::string &m, std::vector<u8> &nif) { return bsa.extract(m, nif); });
    std::fputs(report.c_str(), stdout);
    OskCsndHeader h;
    std::memcpy(&h, blob.data(), sizeof h);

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
