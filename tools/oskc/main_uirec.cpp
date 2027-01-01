// osk-uirec: what the menus need from the plugins -> ui_records.osk (osk/records_ui.h). Owner: lead.
//
//   osk-uirec --data <Skyrim/Data> [--out ui_records.osk] [--plugins Skyrim.esm,Update.esm] [--lang English]
//             [--have a.osk,b.osk --missing list.txt]
//
// --missing writes the models the menus show (items, spells, loading screens, title) that are in none of the --have
// paks, one path a line: osk-mesh --list converts them.
//
// Opens the install READ-ONLY.
#include "plugin_list.h"
#include "records_convert.h"
#include "ui_records.h"
#include "oskview/pak_view.h"

#include "common/pak_writer.h"

#include <osk/hash.h>

#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace osk;

int main(int argc, char **argv) {
    std::string data, out = "ui_records.osk", plugins = "Skyrim.esm,Update.esm", lang = "English", have, missing, models;
    for (int i = 1; i + 1 < argc; i += 2) {
        std::string a = argv[i];
        if (a == "--data") data = argv[i + 1];
        else if (a == "--out") out = argv[i + 1];
        else if (a == "--plugins") plugins = argv[i + 1];
        else if (a == "--lang") lang = argv[i + 1];
        else if (a == "--have") have = argv[i + 1];
        else if (a == "--missing") missing = argv[i + 1];
        else if (a == "--models") models = argv[i + 1];
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (data.empty()) { std::fprintf(stderr, "usage: osk-uirec --data <Skyrim/Data> [--out ui_records.osk]\n"); return 2; }
    plugins = esm::resolve_plugins_or_die(data, plugins);  // auto / @plugins.txt / masters first
    esm::LoadOrder lo;
    esm::StringTables st;
    std::string err;
    for (size_t p = 0; p < plugins.size();) {
        size_t c = std::min(plugins.find(',', p), plugins.size());
        std::string name = plugins.substr(p, c - p);
        p = c + 1;
        if (!lo.add_file(data + "/" + name, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        st.load_for_plugin(data, name, lang);
    }
    lo.set_strings(&st);
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    oska::BsaSet bsa;
    if (!bsa.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    uirec::Result ui;
    uirec::build(lo, &st, bsa, ui);
    PakWriter w;
    if (!w.open(out, 0x55495243u)) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    for (const uirec::TableOut &t : ui.tables) {
        w.add(rec::table_key(t.type), OSK_ASSET_RECORDS, t.bytes.data(), t.bytes.size(), "uirec:" + esm::tag_str(t.type));
        if (&t == &ui.tables.back()) std::printf("%s %zu bytes\n", esm::tag_str(t.type).c_str(), t.rows);
        else std::printf("%s %zu rows %zu bytes\n", esm::tag_str(t.type).c_str(), t.rows, t.bytes.size());
    }
    for (const std::string &b : ui.books) std::printf("book %s\n", b.c_str());
    for (const std::string &b : ui.notes) std::printf("note %s\n", b.c_str());
    for (const std::string &m : ui.screens) std::printf("screen %s\n", m.c_str());  // posed art: osk-mesh --node-pose-list
    std::printf("%zu models (%u missing), %zu with the scabbard left out, %u loading screen cameras not read\n", ui.model_count,
                (unsigned)ui.no_model, ui.scabbards, (unsigned)ui.bad_cameras);
    if (!models.empty()) { /* what anybody can carry, for osk-physics: dropped, it falls */
        FILE *f = std::fopen(models.c_str(), "w");
        if (!f) { std::fprintf(stderr, "cannot write %s\n", models.c_str()); return 1; }
        for (const std::string &m : ui.models) std::fprintf(f, "%s\n", m.c_str());
        std::fclose(f);
    }
    if (!missing.empty()) {
        std::vector<PakView> paks(1 + (size_t)std::count(have.begin(), have.end(), ','));
        for (size_t p = 0, k = 0; p < have.size(); k++) {
            size_t c = std::min(have.find(',', p), have.size());
            if (!paks[k].open(have.substr(p, c - p))) { std::fprintf(stderr, "cannot read %s\n", have.substr(p, c - p).c_str()); return 1; }
            p = c + 1;
        }
        std::set<std::string> want = {"meshes/interface/logo/logo.nif", "meshes/interface/intmenufogparticles.nif"};
        want.insert(ui.models.begin(), ui.models.end());
        want.insert(ui.screens.begin(), ui.screens.end());
        FILE *f = std::fopen(missing.c_str(), "w");
        if (!f) { std::fprintf(stderr, "cannot write %s\n", missing.c_str()); return 1; }
        size_t n = 0;
        for (const std::string &m : want)
            if (std::none_of(paks.begin(), paks.end(), [&](const PakView &k) { return k.count() && k.find(osk_path_key(m.c_str())); })) std::fprintf(f, "%s\n", m.c_str()), n++;
        std::fclose(f);
        std::printf("%zu of %zu models are not in those paks\n", n, want.size());
    }
    if (!w.finish()) { std::fprintf(stderr, "pak write failed\n"); return 1; }
    return 0;
}
