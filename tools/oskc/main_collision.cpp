// osk-collision: Havok collision of NIFs (from BSAs) -> collision.osk (OSKH payloads keyed by
// osk_collision_key(mesh key)) + validation report (collision vs render triangle counts and bounds).
//   osk-collision [--data DIR | --bsa a.bsa ...] [--list meshes_needed.txt]... [--prefix p]... [--all]
//                 [--default-set] [--out collision.osk] [--report PREFIX] [--threads N]
//                 [--layers all|default] [--no-hidden] [--no-phantoms]
// Phantoms (bhkSPCollisionObject -> bhkSimpleShapePhantom / bhkAabbPhantom: triggers, acoustic / actor zones) are
// written as separate entries under phantom_collision_key(mesh key) (collision.h), never into the solid payload.
// --default-set = OpenSK-Vita-data/meshes_needed.txt + meshes/architecture/whiterun + meshes/landscape.
#include "bsa.h"
#include "collision.h"
#include "mesh_variants.h"
#include "texture_driver.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/pak.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <thread>

using namespace oska;

static std::string norm_mesh_path(const std::string &s) {
    std::string p = norm_path(s);
    if (!starts_with(p, "meshes/")) p = "meshes/" + p;
    return p;
}

static int usage() {
    std::fprintf(stderr,
                 "usage: osk-collision [--outdir DIR] [--data DIR | --bsa a.bsa ...] [--list file]... [--prefix p]...\n"
                 "                     [--all] [--default-set] [--out collision.osk] [--report PREFIX] [--threads N]\n"
                 "                     [--layers default|all] [--no-hidden] [--no-phantoms] [--keep-dynamic] [--dump mesh]\n");
    return 2;
}

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), outdir = default_out_dir();
    std::string out, report;
    std::vector<std::string> bsas, lists, prefixes;
    bool all = false, default_set = false;
    unsigned threads = oska::default_threads();
    ColOptions opt;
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
        else if (a == "--prefix") prefixes.push_back(norm_mesh_path(next()));
        else if (a == "--all") all = true;
        else if (a == "--default-set") default_set = true;
        else if (a == "--out") out = next();
        else if (a == "--report") report = next();
        else if (a == "--threads") threads = std::max(1, std::atoi(next().c_str()));
        else if (a == "--no-hidden") opt.include_hidden = false;
        else if (a == "--no-phantoms") opt.phantoms = false;
        else if (a == "--keep-dynamic") opt.keep_dynamic = true;
        else if (a == "--dump") {  // print per-object details of one mesh and exit
            const std::string given = next();
            std::string p = norm_mesh_path(given), e;
            std::vector<u8> d;
            if (FILE *f = std::fopen(given.c_str(), "rb")) {  // a NIF taken out of an archive
                std::fseek(f, 0, SEEK_END);
                d.resize((size_t)std::ftell(f));
                std::rewind(f);
                if (std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear();
                std::fclose(f);
            } else {
                BsaSet ds;
                if (!ds.open_data_dir(data, {"Meshes"}, &e)) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }
                if (!ds.extract(p, d, &e)) { std::fprintf(stderr, "%s\n", e.c_str()); return 1; }
            }
            std::vector<u8> pl;
            ColStats st;
            NifFile nif;
            bool okc = convert_collision(d.data(), d.size(), opt, pl, st, e, &nif);
            std::printf("%s: %s %s, %zu bytes, tris %u verts %u parts %u\n", p.c_str(), okc ? "ok" : "FAILED", e.c_str(),
                        pl.size(), st.out_tris, st.out_verts, st.parts);
            for (auto &o : st.object_desc) std::printf("  %s\n", o.c_str());
            for (auto &kv : st.unsupported) std::printf("  unsupported %s x%u\n", kv.first.c_str(), kv.second);
            for (auto &m : st.size_mismatch_types) std::printf("  size mismatch %s\n", m.c_str());
            {
                NifFile n2;  // the trigger volumes' extents, by layer (world_prop_pad.h's rows)
                NifParseOptions po;
                po.collision = true;
                ColSoup soup;
                ColStats s2;
                if (nif_parse(d.data(), d.size(), po, n2, e) && extract_collision(n2, d.data(), d.size(), opt, soup, s2, e))
                    for (int layer = 0; layer < 64; layer++) {
                        f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
                        for (size_t v = 0; v + 2 < soup.phantom_verts.size(); v += 3)
                            if (soup.phantom_layer[v / 9] == layer)
                                for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], soup.phantom_verts[v + k]); mx[k] = std::max(mx[k], soup.phantom_verts[v + k]); }
                        if (mn[0] <= mx[0]) std::printf("  volume layer %d {%.1ff, %.1ff, %.1ff}, {%.1ff, %.1ff, %.1ff}\n", layer, mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
                    }
            }
            for (auto &g : nif.geoms) {
                f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
                for (size_t v = 0; v < g.pos.size(); v += 3)
                    for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], g.pos[v + k]); mx[k] = std::max(mx[k], g.pos[v + k]); }
                std::printf("  render %s '%s' tris %zu min [%.0f %.0f %.0f] max [%.0f %.0f %.0f]\n", g.block_type.c_str(),
                            g.name.c_str(), g.tris.size() / 3, mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
            }
            if (const char *obj = std::getenv("OSK_COL_OBJ")) {  // the solid soup as a Wavefront OBJ (debugging)
                NifFile n2;
                NifParseOptions po;
                po.collision = true;
                ColSoup soup;
                ColStats s2;
                if (nif_parse(d.data(), d.size(), po, n2, e) && extract_collision(n2, d.data(), d.size(), opt, soup, s2, e))
                    if (FILE *f = std::fopen(obj, "w")) {
                        for (size_t v = 0; v + 2 < soup.verts.size(); v += 3)
                            std::fprintf(f, "v %g %g %g\n", soup.verts[v], soup.verts[v + 1], soup.verts[v + 2]);
                        for (size_t t = 0; t < soup.material.size(); t++)
                            std::fprintf(f, "f %zu %zu %zu # layer %u material %u\n", 3 * t + 1, 3 * t + 2, 3 * t + 3, (unsigned)soup.layer[t], soup.material[t]);
                        std::fclose(f);
                    }
            }
            return okc ? 0 : 1;
        }
        else if (a == "--layers") opt.solid_layers = next() == "all" ? ~0ull : default_solid_layers();
        else return usage();
    }
    make_dirs(outdir);
    if (default_set) {
        lists.push_back(outdir + "/meshes_needed.txt");
        prefixes.push_back("meshes/architecture/whiterun/");
        prefixes.push_back("meshes/landscape/");
    }
    if (out.empty()) out = outdir + "/collision.osk";
    if (report.empty()) report = outdir + "/collision_report";

    BsaSet set;
    std::string err;
    if (bsas.empty()) {
        if (!set.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    } else {
        for (auto &b : bsas)
            if (!set.add(b, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    }
    std::vector<std::string> paths;
    for (auto &l : lists) {
        auto lines = read_lines(l);
        if (lines.empty()) std::fprintf(stderr, "warning: list %s empty or missing\n", l.c_str());
        for (auto &s : lines) paths.push_back(norm_mesh_path(s));
    }
    if (all) prefixes.push_back("meshes/");
    for (auto &p : prefixes)
        for (auto &s : set.list(p))
            if (ends_with(s, ".nif")) paths.push_back(s);
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
    if (paths.empty()) { std::fprintf(stderr, "nothing to convert\n"); return usage(); }

    Timer timer;
    osk::PakWriter pak;
    if (!pak.open(out)) { std::fprintf(stderr, "error: cannot create %s\n", out.c_str()); return 1; }

    struct Item {
        std::string path, err;
        bool missing = false, ok = false;
        u64 src = 0;
        std::vector<u8> payload, phantom_payload;
        ColStats st;
        u32 render_tris = 0;
        f32 rmin[3] = {0, 0, 0}, rmax[3] = {0, 0, 0};
        bool has_render = false;
        u32 collision_refs = 0;
    };
    size_t ok = 0, failed = 0, missing = 0, no_collision = 0, emitted = 0, multi_part = 0;
    u64 src_bytes = 0, out_bytes = 0, tot_tris = 0, tot_verts = 0, tot_src = 0, tot_render = 0, tot_dropped = 0;
    u64 tot_degenerate = 0, tot_mismatch = 0, phantoms = 0, hidden_objs = 0, blend = 0, bodies = 0, objects = 0;
    u64 phantom_meshes = 0, phantom_tris = 0, phantom_bytes = 0;
    std::map<std::string, u64> shapes, unsupported, motion, mismatch_types;
    std::map<u32, u64> layer_motion, layer_kept, layer_dropped, materials;
    std::vector<std::string> fail_list, missing_list, flagged, no_col_list, warn_list;
    std::string json = "{\n  \"meshes\": [\n";
    bool first = true;
    const size_t kChunk = 512;
    for (size_t c0 = 0; c0 < paths.size(); c0 += kChunk) {
        size_t cn = std::min(kChunk, paths.size() - c0);
        std::vector<Item> items(cn);
        parallel_for(cn, threads, [&](size_t i) {
            Item &it = items[i];
            it.path = paths[c0 + i];
            const std::string model = oskv::model_of(it.path); // texture-swapped variant: the model's collision
            if (!set.find(model)) { it.missing = true; return; }
            std::vector<u8> d;
            if (!set.extract(model, d, &it.err)) return;
            it.src = d.size();
            NifFile nif;
            it.ok = convert_collision_phantoms(d.data(), d.size(), opt, it.payload, it.phantom_payload, it.st, it.err, &nif);
            if (!it.ok) return;
            it.collision_refs = (u32)nif.collisions.size();
            for (auto &g : nif.geoms) {
                it.render_tris += (u32)(g.tris.size() / 3);
                for (size_t v = 0; v < g.pos.size(); v += 3)
                    for (int k = 0; k < 3; k++) {
                        f32 x = g.pos[v + k];
                        if (!it.has_render) { it.rmin[k] = it.rmax[k] = x; }
                        it.rmin[k] = std::min(it.rmin[k], x);
                        it.rmax[k] = std::max(it.rmax[k], x);
                        if (k == 2) it.has_render = true;
                    }
            }
            if (!it.payload.empty()) {
                // validate in place from an aligned copy (as the runtime would see it)
                std::vector<u32> al((it.payload.size() + 3) / 4);
                std::memcpy(al.data(), it.payload.data(), it.payload.size());
                std::string v = validate_oskh((const u8 *)al.data(), it.payload.size());
                if (!v.empty()) { it.ok = false; it.err = "validation: " + v; }
            }
        });
        for (Item &it : items) {
            if (it.missing) { missing++; missing_list.push_back(it.path); continue; }
            const ColStats &s = it.st;
            for (auto &kv : s.shapes) shapes[kv.first] += kv.second;
            for (auto &kv : s.unsupported) unsupported[kv.first] += kv.second;
            for (auto &kv : s.motion_types) motion[fmt("%u", kv.first)] += kv.second;
            for (auto &kv : s.layer_tris_kept) layer_kept[kv.first] += kv.second;
            for (auto &kv : s.layer_motion_tris) layer_motion[kv.first] += kv.second;
            for (auto &kv : s.layer_tris_dropped) layer_dropped[kv.first] += kv.second;
            for (auto &kv : s.materials) materials[kv.first] += kv.second;
            for (auto &w : s.warnings) warn_list.push_back(it.path + ": " + w);
            tot_mismatch += s.size_mismatch;
            for (auto &m : s.size_mismatch_types) mismatch_types[m]++;
            phantoms += s.phantoms;
            hidden_objs += s.hidden_objects;
            blend += s.blend_objects;
            bodies += s.bodies;
            objects += s.objects;
            if (!it.ok) { failed++; fail_list.push_back(it.path + ": " + it.err); continue; }
            ok++;
            src_bytes += it.src;
            tot_src += s.src_tris;
            tot_render += it.render_tris;
            tot_degenerate += s.degenerate;
            for (auto &kv : s.layer_tris_dropped) tot_dropped += kv.second;
            std::string flags;
            if (it.payload.empty()) {
                no_collision++;
                no_col_list.push_back(it.path + fmt(" (objects %u, src tris %u)", s.objects, s.src_tris));
            } else {
                pak.add(collision_key(osk_path_key(it.path.c_str())), OSK_ASSET_COLLISION, it.payload.data(),
                        it.payload.size(), it.path);
                emitted++;
                out_bytes += it.payload.size();
                tot_tris += s.out_tris;
                tot_verts += s.out_verts;
                multi_part += s.parts > 1;
                // validation flags vs render mesh
                if (it.has_render) {
                    f32 ext = 0;
                    for (int k = 0; k < 3; k++) ext = std::max(ext, it.rmax[k] - it.rmin[k]);
                    f32 tol = std::max(32.f, 0.10f * ext);
                    f32 out_by = 0, short_by = 0;
                    for (int k = 0; k < 3; k++) {
                        out_by = std::max({out_by, it.rmin[k] - s.min[k], s.max[k] - it.rmax[k]});
                        short_by = std::max({short_by, s.min[k] - it.rmin[k], it.rmax[k] - s.max[k]});
                    }
                    if (out_by > tol) flags += fmt("collision_outside_render(%.0f) ", out_by);
                    if (short_by > std::max(64.f, 0.25f * ext)) flags += fmt("collision_smaller_than_render(%.0f) ", short_by);
                } else {
                    flags += "no_render_geometry ";
                }
                if (it.render_tris && s.out_tris > 2 * it.render_tris + 64) flags += "more_collision_than_render_tris ";
            }
            if (!it.phantom_payload.empty()) {  // triggers / zones: own key, never solid
                pak.add(phantom_collision_key(osk_path_key(it.path.c_str())), OSK_ASSET_COLLISION, it.phantom_payload.data(),
                        it.phantom_payload.size(), it.path + "#phantom");
                phantom_meshes++;
                phantom_tris += s.phantom_tris;
                phantom_bytes += it.phantom_payload.size();
            }
            if (!s.unsupported.empty()) {
                for (auto &kv : s.unsupported)
                    if (!opt.phantoms && (kv.first == "bhkSPCollisionObject" || kv.first == "bhkPCollisionObject")) continue;
                    else flags += "unsupported:" + kv.first + " ";
            }
            if (!flags.empty()) flagged.push_back(it.path + ": " + flags);
            std::string lay;
            for (auto &kv : s.layer_tris_kept) lay += fmt("%s+%u:%u", lay.empty() ? "" : " ", kv.first, kv.second);
            for (auto &kv : s.layer_tris_dropped) lay += fmt("%s-%u:%u", lay.empty() ? "" : " ", kv.first, kv.second);
            for (auto &kv : s.unsupported) lay += " unsupported:" + kv.first;
            json += std::string(first ? "" : ",\n") +
                    fmt("    {\"path\":\"%s\",\"objects\":%u,\"bodies\":%u,\"src_tris\":%u,\"kept_tris\":%u,\"tris\":%u,"
                        "\"verts\":%u,\"parts\":%u,\"render_tris\":%u,\"bytes\":%zu,"
                        "\"min\":[%.1f,%.1f,%.1f],\"max\":[%.1f,%.1f,%.1f],"
                        "\"render_min\":[%.1f,%.1f,%.1f],\"render_max\":[%.1f,%.1f,%.1f],\"flags\":\"%s\",\"layers\":\"%s\"}",
                        json_escape(it.path).c_str(), s.objects, s.bodies, s.src_tris, s.kept_tris, s.out_tris,
                        s.out_verts, s.parts, it.render_tris, it.payload.size(), s.min[0], s.min[1], s.min[2], s.max[0],
                        s.max[1], s.max[2], it.rmin[0], it.rmin[1], it.rmin[2], it.rmax[0], it.rmax[1], it.rmax[2],
                        json_escape(flags).c_str(), lay.c_str());
            first = false;
        }
        std::fprintf(stderr, "\r  collision %zu/%zu", std::min(paths.size(), c0 + cn), paths.size());
    }
    std::fprintf(stderr, "\n");
    pak.finish();
    double secs = timer.sec();

    auto jlist = [](const std::vector<std::string> &v) {
        std::string s = "[";
        for (size_t i = 0; i < v.size(); i++) s += (i ? ",\n    " : "\n    ") + std::string("\"") + json_escape(v[i]) + "\"";
        return s + "]";
    };
    json += "\n  ],\n";
    json += "  \"failed\": " + jlist(fail_list) + ",\n";
    json += "  \"flagged\": " + jlist(flagged) + ",\n";
    json += fmt("  \"summary\": {\"requested\":%zu,\"converted\":%zu,\"emitted\":%zu,\"no_collision\":%zu,\"failed\":%zu,"
                "\"missing\":%zu,\"src_bytes\":%llu,\"out_bytes\":%llu,\"tris\":%llu,\"verts\":%llu,\"seconds\":%.2f}\n}\n",
                paths.size(), ok, emitted, no_collision, failed, missing, (unsigned long long)src_bytes,
                (unsigned long long)out_bytes, (unsigned long long)tot_tris, (unsigned long long)tot_verts, secs);
    write_text(report + ".json", json);

    std::string t;
    t += fmt("OSKH collision conversion -> %s\n", out.c_str());
    t += fmt("requested %zu  parsed %zu  emitted %zu  no-solid-collision %zu  failed %zu  missing %zu\n", paths.size(), ok,
             emitted, no_collision, failed, missing);
    t += fmt("NIF %.1f MB -> OSKH %.2f MB (%.2fs, %u threads)\n", src_bytes / 1048576.0, out_bytes / 1048576.0, secs, threads);
    t += fmt("collision objects %llu (bodies %llu, phantoms %llu, blend %llu, under hidden nodes %llu)\n",
             (unsigned long long)objects, (unsigned long long)bodies, (unsigned long long)phantoms,
             (unsigned long long)blend, (unsigned long long)hidden_objs);
    t += fmt("phantom (trigger) collision: %llu meshes, %llu triangles, %.2f MB (phantom_collision_key)\n",
             (unsigned long long)phantom_meshes, (unsigned long long)phantom_tris, phantom_bytes / 1048576.0);
    t += fmt("triangles: havok %llu -> layer-dropped %llu -> degenerate dropped %llu -> out %llu (verts %llu, welded)\n",
             (unsigned long long)tot_src, (unsigned long long)tot_dropped, (unsigned long long)tot_degenerate,
             (unsigned long long)tot_tris, (unsigned long long)tot_verts);
    t += fmt("render triangles of the same meshes: %llu; meshes split into >1 part (>65535 verts): %zu\n",
             (unsigned long long)tot_render, multi_part);
    t += fmt("bhk block size mismatches: %llu\n", (unsigned long long)tot_mismatch);
    for (auto &kv : mismatch_types) t += fmt("  %s x%llu\n", kv.first.c_str(), (unsigned long long)kv.second);
    t += "shape blocks met:\n";
    for (auto &kv : shapes) t += fmt("  %-34s %llu\n", kv.first.c_str(), (unsigned long long)kv.second);
    t += "unsupported / skipped (objects, bodies, shapes):\n";
    for (auto &kv : unsupported) t += fmt("  %-34s %llu\n", kv.first.c_str(), (unsigned long long)kv.second);
    t += "rigid body motion types (bodies):\n";
    for (auto &kv : motion) t += fmt("  %-6s %llu\n", kv.first.c_str(), (unsigned long long)kv.second);
    t += "layer x motion type (triangles before filtering; motion = hkpMotion 2010: 2 sphere, 3 box inertia, 4 keyframed, 5 fixed):\n";
    for (auto &kv : layer_motion)
        t += fmt("  %2u %-24s motion %u: %llu\n", kv.first >> 8, skyrim_layer_name(kv.first >> 8), kv.first & 255,
                 (unsigned long long)kv.second);
    t += "layers kept (triangles):\n";
    for (auto &kv : layer_kept) t += fmt("  %2u %-24s %llu\n", kv.first, skyrim_layer_name(kv.first), (unsigned long long)kv.second);
    t += "layers dropped (triangles):\n";
    for (auto &kv : layer_dropped) t += fmt("  %2u %-24s %llu\n", kv.first, skyrim_layer_name(kv.first), (unsigned long long)kv.second);
    t += fmt("havok materials (CRC -> triangles kept), %zu distinct:\n", materials.size());
    for (auto &kv : materials) t += fmt("  %10u %llu\n", kv.first, (unsigned long long)kv.second);
    t += fmt("flagged (%zu):\n", flagged.size());
    for (auto &f : flagged) t += "  " + f + "\n";
    t += fmt("failed (%zu):\n", fail_list.size());
    for (auto &f : fail_list) t += "  " + f + "\n";
    t += fmt("warnings (%zu):\n", warn_list.size());
    for (size_t i = 0; i < warn_list.size() && i < 100; i++) t += "  " + warn_list[i] + "\n";
    t += fmt("missing (%zu):\n", missing_list.size());
    for (size_t i = 0; i < missing_list.size() && i < 100; i++) t += "  " + missing_list[i] + "\n";
    t += fmt("no solid collision (%zu):\n", no_col_list.size());
    for (auto &f : no_col_list) t += "  " + f + "\n";
    write_text(report + ".txt", t);
    std::printf("collision: requested %zu parsed %zu emitted %zu none %zu failed %zu missing %zu | %.1f MB -> %.2f MB | %.2fs\n",
                paths.size(), ok, emitted, no_collision, failed, missing, src_bytes / 1048576.0, out_bytes / 1048576.0, secs);
    std::printf("wrote %s, %s.txt/.json\n", out.c_str(), report.c_str());
    return failed ? 1 : 0;
}
