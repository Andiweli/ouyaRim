// osk-bodyfx: what scripts make a body's own model do, and on which bone a visual effect's art hangs (osk/bodyfx.h).
//
//   osk-bodyfx [--data <Data>] --bodies meshes.txt [--variants actors_variants.txt] --arts models.txt --out bodyfx.osk
//
// Of the bodies those count that have a sequence for their shaders; of the arts those that name a bone.
#include "bsa.h"
#include "esm_reader.h"
#include "matanim.h"
#include "mesh.h"
#include "nif_parts.h"
#include "nif_seq.h"
#include "texture_driver.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/anim.h>
#include <osk/bodyfx.h>
#include <osk/hash.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

using namespace oska;

namespace {

struct Out {
    std::vector<OskBodyFxModel> models;
    std::vector<OskBodyFxClip> clips;
    std::vector<OskBodyFxTrack> tracks;
    std::vector<OskMatAnimKey> keys; // (time, value x 3)
};

int part_of(const NifGeom &g) {
    std::vector<std::string> tex;
    MeshStats st;
    const u32 f = build_material(g.mat, !g.col.empty(), false, MeshOptions(), tex, st).flags;
    return f & OSK_MAT_ALPHA_BLEND ? OSK_BODYFX_BLENDED : f & OSK_MAT_ALPHA_TEST ? OSK_BODYFX_CUTOUT : OSK_BODYFX_SOLID;
}

bool clips_of(const std::string &path, const std::vector<u8> &d, const NifFile &nif, Out &o, OskBodyFxModel &m, std::string &err) {
    const seq::File f{d, nif};
    std::set<std::string> names;
    for (size_t b = 0; b < nif.blocks.type_of.size(); b++)
        if (f.is_sequence(b)) names.insert(f.sequence_name(b));
    std::string blood; // UniqueBehaviors\\DragonBloodHead: its events are HeadBleed01.., BloodFade and BloodReset
    for (const std::string &s : nif.blocks.strings) {
        const size_t a = s.find("\\DragonBlood");
        if (a != std::string::npos) blood = s.substr(a + 12, s.find('\\', a + 1) - a - 12);
    }
    m.clip_first = (u32)o.clips.size();
    for (const std::string &n : names) {
        const std::vector<std::string> one = {n};
        NifParseOptions po;
        po.sequences = &one, po.skinned = true;
        NifFile in;
        if (!nif_parse(d.data(), d.size(), po, in, err)) return false;
        struct Row { std::vector<OskMatAnimKey> keys; size_t tris; bool mixed; };
        std::map<std::pair<int, int>, Row> rows; // (part, target)
        f32 stop = 0;
        for (const NifGeom &g : in.geoms)
            for (const NifShaderAnim &a : g.mat.anims) {
                if (a.sequence != n) continue;
                const int t = matanim_target(a);
                const int target = t == OSK_MATANIM_ALPHA_TEST_REF ? OSK_BODYFX_CUT : t == OSK_MATANIM_EMISSIVE_MULT ? OSK_BODYFX_GLOW :
                                   t == OSK_MATANIM_EMISSIVE_COLOR ? OSK_BODYFX_GLOW_COLOR : t == OSK_MATANIM_ALPHA ? OSK_BODYFX_ALPHA : -1;
                std::vector<OskMatAnimKey> k;
                if (target < 0 || !sample_shader_anim(a, false, target == OSK_BODYFX_CUT ? 0.5f : 0.01f, 64, k)) continue;
                stop = std::max(stop, a.stop - a.start);
                for (OskMatAnimKey &x : k) x.time -= a.start;
                auto [at, fresh] = rows.emplace(std::make_pair(part_of(g), target), Row{k, g.tris.size(), false});
                Row &r = at->second;
                if (fresh || (r.keys.size() == k.size() && !std::memcmp(r.keys.data(), k.data(), k.size() * sizeof k[0]))) continue;
                r.mixed = true; // several shapes, each with a curve of its own: the largest one's
                if (g.tris.size() > r.tris) r.keys = k, r.tris = g.tris.size();
            }
        for (int part = 0; part < 3; part++) { // the multiple and the colour go together: what the clip leaves alone rests
            const bool m1 = rows.count({part, OSK_BODYFX_GLOW}) != 0, c1 = rows.count({part, OSK_BODYFX_GLOW_COLOR}) != 0;
            if (m1 == c1) continue;
            for (const NifGeom &g : in.geoms) {
                if (part_of(g) != part) continue;
                const f32 *e = g.mat.kind == NifMaterial::EFFECT ? g.mat.effect_emissive : g.mat.emissive;
                const Row &o1 = rows[{part, m1 ? OSK_BODYFX_GLOW : OSK_BODYFX_GLOW_COLOR}];
                Row rest{{OskMatAnimKey{0, {m1 ? e[0] : g.mat.emissive_mult, m1 ? e[1] : 0, m1 ? e[2] : 0}}}, o1.tris, o1.mixed};
                rows[{part, m1 ? OSK_BODYFX_GLOW_COLOR : OSK_BODYFX_GLOW}] = rest;
                break;
            }
        }
        for (auto r = rows.begin(); r != rows.end();) // (a spriggan's leaves come and go shape by shape: they stay as they are)
            r = r->second.mixed && r->first.first == OSK_BODYFX_BLENDED ? rows.erase(r) : std::next(r);
        if (rows.empty()) continue;
        OskBodyFxClip c{};
        c.name = osk_bodyfx_name(n.c_str()), c.track_first = (u32)o.tracks.size(), c.stop = stop;
        if (!blood.empty() && !n.compare(0, 5, "Blood")) {
            const std::string bled = blood + "Bleed" + n.substr(n.size() - 2);
            const bool fade = !n.compare(0, 9, "BloodFade");
            c.name = osk_bodyfx_name(fade ? "BloodFade" : n == "Blood00" ? "BloodReset" : bled.c_str());
            if (fade) c.after = osk_bodyfx_name(bled.c_str());
        }
        for (const auto &r : rows) {
            OskBodyFxTrack t{};
            t.part = (u8)r.first.first, t.target = (u8)r.first.second;
            t.key_first = (u32)o.keys.size(), t.key_count = (u16)r.second.keys.size();
            o.keys.insert(o.keys.end(), r.second.keys.begin(), r.second.keys.end());
            o.tracks.push_back(t);
        }
        c.track_count = (u32)o.tracks.size() - c.track_first;
        o.clips.push_back(c);
    }
    m.clip_count = (u32)o.clips.size() - m.clip_first;
    return true;
}

std::vector<std::string> list(const std::string &file) {
    std::vector<std::string> r;
    if (!file.empty())
        for (const std::string &l : read_lines(file)) if (!l.empty()) r.push_back(osk::esm::normalize_asset_path(l, "meshes/"));
    return r;
}

}  // namespace

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), bodies, arts, variants, out;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (i + 1 < argc && a == "--data") data = argv[++i];
        else if (i + 1 < argc && a == "--bodies") bodies = argv[++i];
        else if (i + 1 < argc && a == "--variants") variants = argv[++i];
        else if (i + 1 < argc && a == "--arts") arts = argv[++i];
        else if (i + 1 < argc && a == "--out") out = argv[++i];
        else { std::fprintf(stderr, "usage: osk-bodyfx [--data <Data>] --bodies meshes.txt [--variants actors_variants.txt] --arts models.txt --out bodyfx.osk\n"); return 2; }
    }
    BsaSet bsa;
    std::string err;
    if (!bsa.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::map<std::string, std::string> source; // a body with other textures -> the file it is made from
    if (!variants.empty())
        for (const std::string &l : read_lines(variants)) {
            std::vector<std::string> v;
            for (size_t a = 0, b; a <= l.size(); a = b + 1) { b = std::min(l.find('\t', a), l.size()); v.push_back(l.substr(a, b - a)); }
            if (v.size() > 2) source[v[1]] = v[2];
        }
    std::map<std::string, bool> paths; // -> it is an art
    for (const std::string &p : list(bodies)) paths[p] = false;
    for (const std::string &p : list(arts)) paths.emplace(p, true);
    Out o;
    u32 failed = 0;
    for (const auto &[p, art] : paths) {
        std::vector<u8> d;
        const auto from = source.find(p);
        std::string file = from != source.end() ? from->second : p;
        const int part = split_part(file);
        if (!bsa.find(file) || !bsa.extract(file, d, &err)) continue;
        static const char kSeq[] = "NiControllerSequence", kNode[] = "NamedNode&", kMulti[] = "MultiTechnique", kSkin[] = "SkinInstance";
        const bool seqs = std::search(d.begin(), d.end(), kSeq, kSeq + sizeof kSeq - 1) != d.end();
        const bool node = std::search(d.begin(), d.end(), kNode, kNode + sizeof kNode - 1) != d.end();
        static const char kBody[] = "NPC ";
        // parts on several bones (each is a model of its own, nif_parts.h), or a skin for the whole body: nothing that hangs on one
        const bool spread = art && (std::search(d.begin(), d.end(), kMulti, kMulti + sizeof kMulti - 1) != d.end() ||
                                    (!node && std::search(d.begin(), d.end(), kSkin, kSkin + sizeof kSkin - 1) != d.end() &&
                                     std::search(d.begin(), d.end(), kBody, kBody + sizeof kBody - 1) != d.end()));
        if (art ? !node && !spread : !seqs) continue;
        OskBodyFxModel m{};
        m.key = osk_path_key(p.c_str());
        NifFile nif;
        if (!nif_parse(d.data(), d.size(), nif, err)) { std::printf("%s: FAILED %s\n", p.c_str(), err.c_str()), failed++; continue; }
        if (part >= 0) {
            const std::vector<NifPart> parts = nif_parts(d, nif.blocks);
            if ((size_t)part >= parts.size()) { std::printf("%s: FAILED no such part\n", p.c_str()), failed++; continue; }
            m.node = osk_anim_name_hash(parts[(size_t)part].bone.c_str());
            o.models.push_back(m);
            continue;
        }
        if (art) { // (NiStringsExtraData "AttachT": the length, then the text)
            const auto at = std::search(d.begin(), d.end(), kNode, kNode + sizeof kNode - 1);
            u32 n = 0;
            if (!spread && at - d.begin() >= 4) std::memcpy(&n, &*at - 4, 4);
            if (spread) m.node = OSK_BODYFX_NODE_NONE;
            else if (n > sizeof kNode - 1 && n < 128 && (long)n <= d.end() - at) m.node = osk_anim_name_hash(std::string(at + (sizeof kNode - 1), at + (long)n).c_str());
        } else if (!clips_of(p, d, nif, o, m, err)) { std::printf("%s: FAILED %s\n", p.c_str(), err.c_str()), failed++; continue; }
        if (m.node || m.clip_count) o.models.push_back(m);
    }
    if (o.models.empty()) { std::fprintf(stderr, "error: nothing found\n"); return 1; }
    std::sort(o.models.begin(), o.models.end(), [](const OskBodyFxModel &a, const OskBodyFxModel &b) { return a.key < b.key; });
    std::vector<u8> b(sizeof(OskBodyFxHeader));
    OskBodyFxHeader h{};
    h.magic = OSK_BODYFX_MAGIC, h.version = OSK_BODYFX_VERSION;
    auto put = [&](const void *p, size_t n, size_t size, u32 &count, u32 &off) {
        while (b.size() & 7u) b.push_back(0);
        count = (u32)n, off = (u32)b.size();
        b.insert(b.end(), (const u8 *)p, (const u8 *)p + n * size);
    };
    put(o.models.data(), o.models.size(), sizeof(OskBodyFxModel), h.model_count, h.model_offset);
    put(o.clips.data(), o.clips.size(), sizeof(OskBodyFxClip), h.clip_count, h.clip_offset);
    put(o.tracks.data(), o.tracks.size(), sizeof(OskBodyFxTrack), h.track_count, h.track_offset);
    put(o.keys.data(), o.keys.size(), sizeof(OskMatAnimKey), h.key_count, h.key_offset);
    std::memcpy(b.data(), &h, sizeof h);
    std::vector<u64> aligned((b.size() + 7) / 8);
    std::memcpy(aligned.data(), b.data(), b.size());
    OskBodyFxTable t;
    if (const char *e = osk_bodyfx_open(&t, aligned.data(), (u32)b.size())) { std::fprintf(stderr, "error: %s\n", e); return 1; }
    osk::PakWriter pak;
    if (!pak.open(out)) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    pak.add(osk_path_key(OSK_BODYFX_KEY_PATH), OSK_ASSET_RAW, b.data(), b.size(), OSK_BODYFX_KEY_PATH);
    if (!pak.finish()) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    std::printf("bodyfx: %u models, %u clips, %u tracks, %u keys, %zu bytes, %u failed\n", h.model_count, h.clip_count, h.track_count, h.key_count, b.size(), failed);
    return failed != 0;
}
