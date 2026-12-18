// osk-batch: static batching post-pass over a world pak (Agent O1). See batch_build.h.
//
//   osk-batch --world world_tamriel.osk --meshes meshes.osk --out world_tamriel_batched.osk
//             [--data <Skyrim Data>] [--plugins Skyrim.esm,Update.esm] [--max-radius 512] [--split 2]
//             [--min-refs 2] [--no-lod] [--lod-ratio 0.35] [--lod-distance 6144] [--report out.txt] [--overlay]
//
// --overlay writes only the cells that got batches plus the batch meshes: a pak meant to be mounted AFTER the
// world pak it was built from (later mounts win), e.g. world_tamriel_batched.osk next to world_tamriel.osk.
// It must be rebuilt whenever the world pak is (scripts/build_data.sh does).
// Copies every payload of --world, replacing exterior OSKC cells with batched versions (a batched input is
// stripped first, so the pass is idempotent) and adding the batch OSKM payloads. With --data the Skyrim install
// is opened READ-ONLY to veto refs that can change at runtime: only STAT and non-harvestable TREE bases (no PFIG),
// no scripts (VMAD on ref or base), no enable parent (XESP). Without --data only the OskCellRef flags are used.
// The output is written to <out>.tmp and renamed into place when complete.
#include "plugin_list.h"
#include "batch_build.h"
#include "esm_reader.h"
#include "pak_read.h"

#include "common/pak_writer.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

using namespace osk;

static void usage() {
    std::fprintf(stderr,
                 "usage: osk-batch --world in.osk --meshes meshes.osk --out out.osk [--data <Skyrim Data>]\n"
                 "                 [--plugins Skyrim.esm,Update.esm] [--max-radius R] [--split N] [--min-refs N]\n"
                 "                 [--max-tris N] [--no-lod] [--lod-ratio F] [--lod-distance D] [--report file]\n");
}

static bool read_names(const std::string &path, std::unordered_map<u64, std::string> &names) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    OskPakHeader h{};
    bool ok = std::fread(&h, sizeof h, 1, f) == 1 && h.magic == OSK_PAK_MAGIC;
    std::vector<OskPakEntry> toc(ok ? h.entry_count : 0);
    std::vector<char> blob(ok ? (size_t)h.names_size : 0);
    if (ok) ok = std::fseek(f, (long)h.toc_offset, SEEK_SET) == 0 && std::fread(toc.data(), sizeof(OskPakEntry), toc.size(), f) == toc.size();
    if (ok && h.names_offset && h.names_size)
        ok = std::fseek(f, (long)h.names_offset, SEEK_SET) == 0 && std::fread(blob.data(), 1, blob.size(), f) == blob.size();
    std::fclose(f);
    if (!ok) return false;
    for (const auto &e : toc)
        if (e.name_offset != 0xFFFFFFFFu && e.name_offset < blob.size())
            names[e.key] = std::string(blob.data() + e.name_offset, strnlen(blob.data() + e.name_offset, blob.size() - e.name_offset));
    return true;
}

int main(int argc, char **argv) {
    std::string in, meshes_path, out, data_dir, report, plugins = "Skyrim.esm,Update.esm";
    batch::Options opt;
    bool overlay = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char * {
            if (i + 1 >= argc) { usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--world") in = next();
        else if (a == "--meshes") meshes_path = next();
        else if (a == "--out") out = next();
        else if (a == "--data") data_dir = next();
        else if (a == "--plugins") plugins = next();
        else if (a == "--max-radius") opt.max_radius = (f32)std::atof(next());
        else if (a == "--split") opt.split = std::atoi(next());
        else if (a == "--min-refs") opt.min_refs = std::atoi(next());
        else if (a == "--max-tris") opt.max_tris_per_ref = (u32)std::atoi(next());
        else if (a == "--no-lod") opt.lod = false;
        else if (a == "--lod-ratio") opt.lod_ratio = (f32)std::atof(next());
        else if (a == "--lod-distance") opt.lod_distance = (f32)std::atof(next());
        else if (a == "--report") report = next();
        else if (a == "--overlay") overlay = true;
        else if (a == "-h" || a == "--help") { usage(); return 0; }
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); usage(); return 2; }
    }
    if (in.empty() || meshes_path.empty() || out.empty()) { usage(); return 2; }
    auto t0 = std::chrono::steady_clock::now();
    auto secs = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

    oska::PakReader world, meshes;
    std::string err;
    if (!world.open(in, &err) || !meshes.open(meshes_path, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::unordered_map<u64, std::string> names;
    read_names(in, names);

    // optional ESM veto
    esm::LoadOrder lo;
    bool have_esm = false;
    if (!data_dir.empty()) {
        size_t p = 0;
        bool ok = true;
        plugins = osk::esm::resolve_plugins_or_die(data_dir, plugins);  // auto / @plugins.txt / masters first
        while (p <= plugins.size() && ok) {
            size_t c = plugins.find(',', p);
            if (c == std::string::npos) c = plugins.size();
            std::string n = plugins.substr(p, c - p);
            p = c + 1;
            if (!n.empty()) ok = lo.add_file(data_dir + "/" + n, &err);
        }
        if (ok) ok = lo.build(&err);
        if (!ok) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        have_esm = true;
    }
    std::map<std::string, int> veto;
    std::unordered_map<u32, bool> base_ok;
    batch::RefFilter filter = [&](const OskCellRef &r) -> bool {
        if (!have_esm) return true;
        const esm::Record *rr = lo.winner(r.form_id);
        if (!rr) { veto["ref not in ESM"]++; return false; }
        esm::RecordData d;
        if (!lo.read(*rr, d)) { veto["ref unreadable"]++; return false; }
        if (d.find(esm::tag("XESP"))) { veto["enable parent (XESP)"]++; return false; }
        if (d.find(esm::tag("VMAD"))) { veto["ref script (VMAD)"]++; return false; }
        auto bit = base_ok.find(r.base_form_id);
        if (bit == base_ok.end()) {
            bool ok = false;
            const esm::Record *br = lo.winner(r.base_form_id);
            esm::RecordData bd;
            if (br && lo.read(*br, bd) && !bd.find(esm::tag("VMAD"))) {
                if (br->type == esm::tag("STAT")) ok = true;
                else if (br->type == esm::tag("TREE")) ok = !bd.find(esm::tag("PFIG")); // harvestable trees change
            }
            bit = base_ok.emplace(r.base_form_id, ok).first;
        }
        if (!bit->second) { veto["base type / script / harvestable"]++; return false; }
        return true;
    };
    std::unordered_map<u64, std::vector<u8>> mesh_cache;
    batch::MeshLookup lookup = [&](u64 key) -> const std::vector<u8> * {
        auto it = mesh_cache.find(key);
        if (it != mesh_cache.end()) return it->second.empty() ? nullptr : &it->second;
        std::vector<u8> b;
        if (!meshes.read(key, b)) b.clear();
        auto &slot = mesh_cache[key];
        slot = std::move(b);
        return slot.empty() ? nullptr : &slot;
    };

    const std::string tmp = out + ".tmp";
    PakWriter w;
    if (!w.open(tmp, 0x0B470001u)) { std::fprintf(stderr, "error: cannot write %s\n", tmp.c_str()); return 1; }
    batch::Stats st;
    int stripped = 0, invalid = 0;
    size_t in_bytes = 0, out_bytes = 0;
    std::vector<batch::MeshOut> batch_meshes;
    for (const auto &e : world.entries()) {
        std::vector<u8> b;
        if (!world.read(e.key, b, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        in_bytes += b.size();
        auto nit = names.find(e.key);
        std::string name = nit != names.end() ? nit->second : std::string();
        if (e.type == OSK_ASSET_MESH && b.size() >= 4 && names.count(e.key) && name.rfind("batch/", 0) == 0) continue; // old batch
        bool batched = false;
        if (e.type == OSK_ASSET_CELL) {
            stripped += batch::strip_cell(b);
            std::vector<batch::MeshOut> ms;
            if (!batch::batch_cell(b, lookup, filter, opt, ms, st, &err)) {
                std::fprintf(stderr, "warning: %s: %s (copied unbatched)\n", name.c_str(), err.c_str());
            } else if (!batch::validate_cell(b, &err)) {
                std::fprintf(stderr, "error: %s: batch table invalid: %s\n", name.c_str(), err.c_str());
                invalid++;
            }
            batched = !ms.empty();
            for (auto &m : ms) batch_meshes.push_back(std::move(m));
        }
        if (overlay && !batched) continue;
        if (!w.add(e.key, e.type, b.data(), b.size(), name, e.flags)) std::fprintf(stderr, "warning: duplicate %s\n", name.c_str());
        out_bytes += b.size();
    }
    for (const auto &m : batch_meshes) {
        if (!w.add(m.key, OSK_ASSET_MESH, m.bytes.data(), m.bytes.size(), m.name)) std::fprintf(stderr, "warning: duplicate %s\n", m.name.c_str());
        out_bytes += m.bytes.size();
    }
    if (invalid || !w.finish()) {
        std::remove(tmp.c_str());
        std::fprintf(stderr, "error: %s\n", invalid ? "invalid batch tables, nothing published" : "pak write failed");
        return 1;
    }
    if (std::rename(tmp.c_str(), out.c_str()) != 0) { std::fprintf(stderr, "error: rename %s\n", out.c_str()); return 1; }

    char buf[2048];
    std::snprintf(buf, sizeof buf,
                  "osk-batch %s -> %s (%.2fs)\n"
                  "options: %s max_radius %.0f split %d min_refs %d max_tris %u lod %d (ratio %.2f, distance %.0f), esm filter %s\n"
                  "cells %d (batched %d, re-batched/stripped %d)\n"
                  "refs with mesh %d: eligible %d, batched %d into %d batches (%d submeshes)\n"
                  "rejected: flags %d radius %d filter %d mesh %d material %d tris %d small-group %d\n"
                  "batched refs: %d submesh draws -> %d batch submeshes (%.2fx)\n"
                  "batch meshes: %.2f MB, %llu tris; LOD meshes %.2f MB, %llu tris\n"
                  "pak bytes: in %.2f MB, out %.2f MB\n",
                  in.c_str(), out.c_str(), secs(), overlay ? "overlay" : "full copy", opt.max_radius, opt.split, opt.min_refs, opt.max_tris_per_ref, (int)opt.lod,
                  opt.lod_ratio, opt.lod_distance, have_esm ? "on" : "off", st.cells, st.cells_batched, stripped, st.refs,
                  st.refs_eligible, st.refs_batched, st.batches, st.submeshes, st.rejected_flags, st.rejected_radius,
                  st.rejected_filter, st.rejected_mesh, st.rejected_material, st.rejected_tris, st.rejected_group,
                  st.ref_draws_before, st.ref_draws_after,
                  st.ref_draws_after ? (double)st.ref_draws_before / st.ref_draws_after : 0.0, st.batch_bytes / 1048576.0,
                  (unsigned long long)st.tris, st.lod_bytes / 1048576.0, (unsigned long long)st.lod_tris, in_bytes / 1048576.0,
                  out_bytes / 1048576.0);
    std::string rep = buf;
    for (const auto &v : veto) rep += "  esm veto: " + v.first + " " + std::to_string(v.second) + "\n";
    std::fputs(rep.c_str(), stdout);
    if (!report.empty()) {
        if (FILE *f = std::fopen(report.c_str(), "wb")) { std::fputs(rep.c_str(), f); std::fclose(f); }
    }
    return 0;
}
