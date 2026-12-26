// osk-skin: skinned NIFs (characters, creatures, armour) -> actors.osk (OSKM, OSK_VF_SKINNED + skin extension,
// docs/skin/skin_format.h) + report.
//   osk-skin [--data DIR | --bsa a.bsa ...] [--list file]... [--prefix p]... [--default-set]
//            [--out actors.osk] [--report PREFIX] [--palette N] [--threads N] [--no-optimize] [--lip] [--bows] [--matanim]
// --lip (issue 4): FaceGen shapes get jaw bones from their head part's expression .tri (HDPT NAM0 1, read
//       from Skyrim.esm / Update.esm in --data): the runtime opens it while the actor speaks (osk/skin.h).
// --matanim: with the animation of their materials (without: at rest).
// --bows: the meshes are bows, stored under osk_path_key ^ OSK_BOW_SKIN_KEY (osk/skin.h): the plain key is the rigid mesh.
#include "plugin_list.h"
#include "bsa.h"
#include "esm_reader.h"
#include "pak_read.h"
#include "skin.h"
#include "texture_driver.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/skin.h>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <thread>

using namespace oska;
using namespace osk::esm;

static const char *kDefaultSet[] = {
    "meshes/actors/character/character assets/malebody_0.nif",
    "meshes/actors/character/character assets/malebody_1.nif",
    "meshes/actors/character/character assets/femalebody_0.nif",
    "meshes/actors/character/character assets/femalebody_1.nif",
    "meshes/actors/character/character assets/malehead.nif",
    "meshes/actors/character/character assets/femalehead.nif",
    "meshes/actors/character/character assets/malehands_0.nif",
    "meshes/actors/character/character assets/malehands_1.nif",
    "meshes/actors/character/character assets/femalehands_0.nif",
    "meshes/actors/character/character assets/femalehands_1.nif",
    "meshes/actors/character/character assets/malefeet_0.nif",
    "meshes/actors/character/character assets/malefeet_1.nif",
    "meshes/actors/character/character assets/femalefeet_0.nif",
    "meshes/actors/character/character assets/femalefeet_1.nif",
    "meshes/armor/iron/male/cuirassheavy_0.nif",
    "meshes/armor/iron/male/cuirassheavy_1.nif",
    "meshes/armor/iron/male/boots_0.nif",
    "meshes/armor/iron/male/boots_1.nif",
    "meshes/armor/iron/male/gauntlets_0.nif",
    "meshes/armor/iron/male/gauntlets_1.nif",
    "meshes/armor/iron/male/helmet.nif",
    "meshes/armor/iron/f/cuirassheavy_0.nif",
    "meshes/armor/iron/f/boots_0.nif",
    "meshes/armor/iron/f/gauntlets_0.nif",
    "meshes/armor/iron/f/helmet.nif",
    // common villager clothes (Riverwood / Whiterun NPC outfits)
    "meshes/clothes/farmclothes01/torsom_0.nif",
    "meshes/clothes/farmclothes01/torsom_1.nif",
    "meshes/clothes/farmclothes01/torsof_0.nif",
    "meshes/clothes/farmclothes01/torsof_1.nif",
    "meshes/clothes/farmclothes01/bootsm_0.nif",
    "meshes/clothes/farmclothes01/bootsm_1.nif",
    "meshes/clothes/farmclothes01/shoesf_0.nif",
    "meshes/clothes/farmclothes01/shoesf_1.nif",
    "meshes/clothes/farmclothes02/f/dress_0.nif",
    "meshes/clothes/farmclothes02/f/dress_1.nif",
    "meshes/actors/canine/character assets wolf/wolf.nif",
    "meshes/actors/draugr/character assets/draugrmale.nif",
    "meshes/actors/draugr/character assets/draugrfemale.nif",
    "meshes/actors/draugr/character assets/draugrmale01.nif",
};

static std::string lower(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

static std::string norm_mesh_path(const std::string &s) {
    std::string p = norm_path(s);
    if (!starts_with(p, "meshes/")) p = "meshes/" + p;
    return p;
}

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), outdir = default_out_dir(), out, report, anims;
    std::vector<std::string> bsas, lists, prefixes, paths;
    bool default_set = false, lip = false, bows = false;
    unsigned threads = std::thread::hardware_concurrency();
    SkinOptions opt;
    oskv::Variants variants;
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
        else if (a == "--variants") { if (!variants.load(next())) { std::fprintf(stderr, "cannot read --variants\n"); return 1; } }
        else if (a == "--prefix") prefixes.push_back(norm_mesh_path(next()));
        else if (a == "--default-set") default_set = true;
        else if (a == "--anims") anims = anims.empty() ? next() : anims + "|" + next(); /* T-CHARS4: repeatable */
        else if (a == "--out") out = next();
        else if (a == "--report") report = next();
        else if (a == "--palette") opt.max_palette = (u32)std::atoi(next().c_str());
        else if (a == "--threads") threads = std::max(1, std::atoi(next().c_str()));
        else if (a == "--no-optimize") opt.optimize = false;
        else if (a == "--no-subsurface") opt.subsurface = false;  // T-CHARS2: pre-v1.8 materials
        else if (a == "--lip") lip = true;
        else if (a == "--bows") bows = opt.matanim = true;
        else if (a == "--matanim") opt.matanim = true;
        else if (a[0] != '-') paths.push_back(norm_mesh_path(a));
        else {
            std::fprintf(stderr, "usage: osk-skin [--outdir D] [--data D|--bsa B...] [--list F] [--variants F] [--prefix P] [--default-set] "
                                 "[--out actors.osk] [--report PREFIX] [--palette N] [--threads N] [--anims anims.osk] [--lip] [--bows] [--matanim] "
                                 "[mesh.nif ...]\n");
            return 2;
        }
    }
    make_dirs(outdir);
    if (out.empty()) out = outdir + "/actors.osk";
    if (report.empty()) report = outdir + "/actors_report";
    BsaSet set;
    std::string err;
    if (bsas.empty()) {
        if (!set.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    } else {
        for (auto &b : bsas)
            if (!set.add(b, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    }
    if (default_set)
        for (const char *p : kDefaultSet) paths.push_back(p);
    for (auto &l : lists)
        for (auto &s : read_lines(l)) paths.push_back(norm_mesh_path(s));
    for (auto &p : prefixes)
        for (auto &s : set.list(p))
            if (ends_with(s, ".nif")) paths.push_back(s);
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
    if (paths.empty()) { std::fprintf(stderr, "nothing to convert\n"); return 2; }

    // reference skeletons for the bind-pose check: <actor folder>/character assets*/skeleton.nif, characters /
    // armour / clothes -> actors/character/character assets/skeleton(_female).nif
    auto skeleton_for = [&](const std::string &p) -> std::string {
        bool female = p.find("/f/") != std::string::npos || p.find("female") != std::string::npos;
        std::string chr = female ? "meshes/actors/character/character assets female/skeleton_female.nif"
                                 : "meshes/actors/character/character assets/skeleton.nif";
        if (!starts_with(p, "meshes/actors/") || starts_with(p, "meshes/actors/character/")) return chr;
        size_t a = p.find('/', 14);
        if (a == std::string::npos) return std::string();
        std::string dir = p.substr(0, a + 1);
        size_t ca = p.find("/character assets", a);
        if (ca != std::string::npos) {
            size_t e = p.find('/', ca + 1);
            if (e != std::string::npos && set.find(p.substr(0, e + 1) + "skeleton.nif")) return p.substr(0, e + 1) + "skeleton.nif";
        }
        for (auto &c : set.list(dir))
            if (ends_with(c, "/skeleton.nif") && c.find("character assets") != std::string::npos) return c;
        return std::string();
    };
    // OSKS skeletons (anims.osk, F2) for the v1.3 skeleton-index palette binding; key = skeleton .nif -> .hkx
    if (anims.empty()) anims = outdir + "/anims.osk";
    // T-CHARS4: --anims may be given several times (anims.osk + anims_chars4.osk): first pak holding the skeleton wins
    std::vector<std::unique_ptr<PakReader>> anims_paks;
    std::string anims_err;
    for (size_t b = 0; b <= anims.size();) {
        size_t e = anims.find('|', b);
        if (e == std::string::npos) e = anims.size();
        auto pr = std::make_unique<PakReader>();
        std::string pe;
        if (pr->open(anims.substr(b, e - b), &pe)) anims_paks.push_back(std::move(pr));
        else anims_err += pe + " ";
        b = e + 1;
    }
    bool have_anims = !anims_paks.empty();
    if (!have_anims) std::fprintf(stderr, "note: no OSKS binding (%s)\n", anims_err.c_str());
    std::map<std::string, SkelBinding> bindings;  // by skeleton .nif path
    std::map<std::string, std::string> binding_note;
    std::map<std::string, std::map<std::string, std::array<f32, 12>>> skeletons;
    std::map<std::string, std::string> skel_of;
    for (auto &p : paths) {
        std::string sp = skeleton_for(p);
        skel_of[p] = sp;
        if (sp.empty() || skeletons.count(sp)) continue;
        std::vector<u8> d;
        NifFile sn;
        NifParseOptions po;
        po.ref_root = false; // skeleton / body part space
        po.node_worlds = true;
        std::string e;
        if (set.extract(sp, d, &e) && nif_parse(d.data(), d.size(), po, sn, e)) skeletons[sp] = sn.node_world_by_name;
        else skeletons[sp] = {};
        if (have_anims) {
            std::string hk = sp.substr(0, sp.size() - 4) + ".hkx";
            u64 key = osk_path_key(hk.c_str());
            std::vector<u8> pd;
            SkelBinding sb;
            std::string pe;
            bool got = false;
            for (auto &ap : anims_paks)
                if (ap->read(key, pd, &pe)) { got = true; break; }
            if (got && parse_osks(pd.data(), pd.size(), key, sb, pe)) {
                bindings[sp] = std::move(sb);
                binding_note[sp] = hk;
            } else {
                binding_note[sp] = hk + " NOT BOUND (" + pe + ")";
            }
        }
    }

    // --lip: HDPT editor id (lowercase) -> expression .tri; the .tri files parsed on first use (shared by the threads)
    std::map<std::string, std::string> head_tri;
    std::map<std::string, std::unique_ptr<TriFile>> tris;
    std::mutex tri_mu;
    if (lip) {
        LoadOrder lo;
        for (const std::string &p : osk::esm::default_plugins(data)) {  // OSKC_PLUGINS or Skyrim + Update
            std::string fp = data + "/" + p;
            if (file_exists(fp) && !lo.add_file(fp, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        }
        if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        RecordData d;
        for (const Record &r : lo.records()) {
            if (r.type != tag("HDPT") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
            u32 nam0 = 0xFFFFFFFFu;
            for (const auto &sr : d.subs()) {
                if (sr.type == tag("NAM0") && sr.size >= 4) std::memcpy(&nam0, sr.data, 4);
                else if (sr.type == tag("NAM1") && nam0 == 1) {
                    std::string tp((const char *)sr.data, strnlen((const char *)sr.data, sr.size));
                    head_tri[lower(d.zstring(tag("EDID")))] = normalize_asset_path(tp, "meshes/");
                }
            }
        }
        std::printf("lip: %zu head parts with an expression .tri\n", head_tri.size());
        opt.expression_tri = [&](const std::string &shape) -> const TriFile * {
            auto it = head_tri.find(lower(shape));
            if (it == head_tri.end()) return nullptr;
            std::lock_guard<std::mutex> g(tri_mu);
            auto &slot = tris[it->second];
            if (!slot) {
                slot = std::make_unique<TriFile>();
                std::vector<u8> td;
                std::string te;
                if (!set.extract(it->second, td, &te) || !tri_parse(td.data(), td.size(), *slot, te)) slot->vertex_count = 0;
            }
            return slot->vertex_count ? slot.get() : nullptr;
        };
    }

    Timer timer;
    struct Item {
        std::string path, err;
        bool missing = false, ok = false;
        size_t src = 0;
        SkinResult res;
    };
    std::vector<Item> items(paths.size());
    parallel_for(paths.size(), threads, [&](size_t i) {
        Item &it = items[i];
        it.path = paths[i];
        SkinOptions o = opt;
        const std::string model = oskv::model_of(it.path);
        if (model != it.path) {
            auto v = variants.by_path.find(it.path);
            if (v == variants.by_path.end()) { it.missing = true; return; }
            o.variant = &v->second;
        }
        if (!set.find(model)) { it.missing = true; return; }
        std::vector<u8> d;
        if (!set.extract(model, d, &it.err)) return;
        it.src = d.size();
        auto sk = skeletons.find(skel_of[it.path]);
        if (sk != skeletons.end() && !sk->second.empty()) o.skeleton = &sk->second;
        auto bd = bindings.find(skel_of[it.path]);
        if (bd != bindings.end()) o.skel_binding = &bd->second;
        it.ok = convert_skinned_nif(d.data(), d.size(), it.path, o, it.res, it.err);
        if (it.ok) {
            std::vector<u32> al((it.res.payload.size() + 3) / 4);
            std::memcpy(al.data(), it.res.payload.data(), it.res.payload.size());
            std::string v = validate_skinned_oskm((const u8 *)al.data(), it.res.payload.size());
            if (!v.empty()) { it.ok = false; it.err = "validation: " + v; }
        }
    });
    osk::PakWriter pak;
    if (!pak.open(out)) { std::fprintf(stderr, "error: cannot create %s\n", out.c_str()); return 1; }
    size_t ok = 0, failed = 0, missing = 0;
    u64 src_bytes = 0, out_bytes = 0;
    std::string t, json = "{\n  \"meshes\": [\n";
    std::set<std::string> tex;
    bool first = true;
    for (Item &it : items) {
        if (it.missing) { missing++; t += "MISSING " + it.path + "\n"; continue; }
        if (!it.ok) { failed++; t += "FAILED " + it.path + ": " + it.err + "\n"; continue; }
        ok++;
        const SkinStats &s = it.res.stats;
        pak.add(osk_path_key(it.path.c_str()) ^ (bows ? OSK_BOW_SKIN_KEY : 0), OSK_ASSET_MESH, it.res.payload.data(), it.res.payload.size(), it.path);
        src_bytes += it.src;
        out_bytes += it.res.payload.size();
        for (auto &x : it.res.textures) tex.insert(x);
        std::string bp;
        for (auto &kv : s.body_parts) bp += fmt("%s%u:%u", bp.empty() ? "" : " ", kv.first, kv.second);
        t += fmt("%s\n  geoms %u (static ignored %u)  partitions %u (split %u, none %u)  submeshes %u  bones %u  "
                 "palette max %u (src partition max %u)\n  verts %u (src %u) tris %u (src %u)  max weights/vertex %u  "
                 "truncated %u  unweighted %u  generated normals %u\n  bind check: max %.4f mean %.5f units  invbind-vs-node %.2e  "
                 "overall!=I %u  bones w/o node %u  dup binds %u  weight quant err %.4f  pos quant err %.4f\n"
                 "  skeleton check (%s): max %.4f mean %.5f units, bones missing %u\n"
                 "  body parts (id:submeshes) %s  %zu bytes\n"
                 "  OSKS binding (%s): resolved %u, unresolved %u%s%s\n%s",
                 it.path.c_str(), s.skinned_geoms, s.static_geoms_ignored, s.partitions, s.partitions_split,
                 s.no_partition_geoms, s.submeshes, s.bones, s.max_palette, s.src_max_partition_bones, s.vertices,
                 s.src_vertices, s.indices / 3, s.src_triangles, s.max_weights_per_vertex, s.weights_truncated,
                 s.unweighted_vertices, s.generated_normal_geoms, s.bind_check_max_err, s.bind_check_mean_err, s.invbind_vs_node_max_err,
                 s.overall_not_identity, s.bones_without_node, s.duplicate_bone_binds, s.weight_quant_max_err,
                 s.quant_max_err, skel_of[it.path].c_str(), s.skel_check_max_err, s.skel_check_mean_err,
                 s.skel_missing_bones, bp.c_str(), it.res.payload.size(),
                 binding_note.count(skel_of[it.path]) ? binding_note[skel_of[it.path]].c_str() : "none", s.osks_resolved,
                 s.osks_unresolved, s.osks_unresolved ? ": " : "", [&]() {
                     static thread_local std::string u;
                     u.clear();
                     for (size_t k = 0; k < s.osks_unresolved_names.size(); k++) u += (k ? ", " : "") + s.osks_unresolved_names[k];
                     return u.c_str();
                 }(),
                 s.jaw_vertices ? fmt("  jaw (lip sync): %u vertices, BigAah %.3f rad about (y %.2f, z %.2f), .tri order err %.3f\n",
                                      s.jaw_vertices, s.jaw_angle, s.jaw_hinge[0], s.jaw_hinge[1], s.jaw_tri_err).c_str() : "");
        std::string names;
        for (size_t b = 0; b < s.bone_names.size(); b++)
            names += (b ? ",\"" : "\"") + json_escape(s.bone_names[b]) + "\"";
        json += std::string(first ? "" : ",\n") +
                fmt("    {\"path\":\"%s\",\"submeshes\":%u,\"bones\":%u,\"max_palette\":%u,\"verts\":%u,\"tris\":%u,"
                    "\"bind_check_max\":%.5f,\"skeleton_check_max\":%.5f,\"bytes\":%zu,\"body_parts\":\"%s\",\"bone_names\":[%s]}",
                    json_escape(it.path).c_str(), s.submeshes, s.bones, s.max_palette, s.vertices, s.indices / 3,
                    s.bind_check_max_err, s.skel_check_max_err, it.res.payload.size(), bp.c_str(), names.c_str());
        first = false;
    }
    pak.finish();
    double secs = timer.sec();
    std::string tl;
    for (auto &x : tex) tl += x + "\n";
    write_text(outdir + "/actors_textures_referenced.txt", tl);
    std::string head = fmt("OSKM skinned conversion -> %s (palette limit %u)\nrequested %zu converted %zu failed %zu missing %zu"
                           " | NIF %.2f MB -> %.2f MB | %.2fs | textures referenced %zu\n\n",
                           out.c_str(), opt.max_palette, paths.size(), ok, failed, missing, src_bytes / 1048576.0,
                           out_bytes / 1048576.0, secs, tex.size());
    write_text(report + ".txt", head + t);
    write_text(report + ".json", json + "\n  ]\n}\n");
    std::printf("%s", head.c_str());
    return failed ? 1 : 0;
}
