// osk-doors: the doors that swing -> doors.osk (osk/records_door.h): tables, a mesh for each moving part and for the
// frame, and the frame's collision. Owner: lead.
//
//   osk-doors --out doors.osk [--data <Skyrim/Data>] [--plugins Skyrim.esm,Update.esm] [--variants mesh_variants.txt] [-v]
//
// Opens the install READ-ONLY.
#include "plugin_list.h"
#include "bsa.h"
#include "collision.h"
#include "esm_reader.h"
#include "hkx.h"
#include "matanim.h"
#include "mesh.h"
#include "mesh_variants.h"
#include "nif_seq.h"
#include "records_convert.h"
#include "texture_driver.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/records_door.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <strings.h>

using namespace osk;
using esm::Record;
using esm::RecordData;
using esm::Subrecord;
using esm::tag;

namespace {

using namespace oska::seq;
size_t up16(size_t v) { return (v + 15) & ~(size_t)15; }

struct Table {
    u32 type, row_size = 4;
    std::map<u32, std::vector<u8>> rows;
    std::vector<u32> lists;
    std::vector<u8> bytes() const {
        OskRecTableHeader h{};
        h.magic = OSK_RECORDS_MAGIC;
        h.version = OSK_RECORDS_VERSION;
        h.rec_type = type;
        h.count = (u32)rows.size();
        h.row_size = row_size;
        size_t off = sizeof h;
        h.keys_offset = (u32)off;
        h.rows_offset = (u32)(off = up16(off + rows.size() * 4));
        h.lists_offset = (u32)(off = up16(off + rows.size() * row_size));
        h.lists_count = (u32)lists.size();
        std::vector<u8> b(up16(off + lists.size() * 4), 0);
        std::memcpy(b.data(), &h, sizeof h);
        size_t i = 0;
        for (auto &r : rows) {
            std::memcpy(b.data() + h.keys_offset + i * 4, &r.first, 4);
            std::memcpy(b.data() + h.rows_offset + i * row_size, r.second.data(), row_size);
            i++;
        }
        if (!lists.empty()) std::memcpy(b.data() + h.lists_offset, lists.data(), lists.size() * 4);
        return b;
    }
};

// The Havok project a model names: dir, its folder. The animation that opens it (gates open, bridges lower, levers go
// down), on characterassets/skeleton.hkx; at most `most` seconds of it.
bool havok_sequence(const oska::BsaSet &bsa, const std::string &dir, f32 most, Sequence &q, std::string &why) {
    std::vector<u8> d;
    oskanim::HkxPack sp, ap;
    std::vector<oskanim::HkxSkeleton> sks;
    oskanim::HkxSplineAnim an;
    oskanim::HkxBinding bind;
    if (!bsa.extract(dir + "characterassets/skeleton.hkx", d, &why) || !sp.parse(d, &why) || !oskanim::hkx_read_skeletons(sp, sks, &why) || sks.empty()) return false;
    d.clear();
    for (const char *n : {"open", "lower", "down"})
        if (bsa.find(dir + "animations/" + n + ".hkx")) {
            if (!bsa.extract(dir + "animations/" + n + ".hkx", d, &why)) return false;
            break;
        }
    if (d.empty() || !ap.parse(d, &why) || !oskanim::hkx_read_animation(ap, an, bind, &why)) return false;
    q.start = 0, q.stop = std::min(an.duration, most);
    const u32 n = std::max(2u, an.num_frames);
    for (u32 k = 0; k < an.num_tracks; k++) {
        const size_t bone = k < bind.track_to_bone.size() ? (size_t)bind.track_to_bone[k] : k;
        if (bone >= sks[0].bones.size() || (sks[0].parents[bone] < 0 && sks[0].bones.size() > 1)) continue;
        Track t;
        t.move.ncomp = 3, t.move.key_type = 1, t.move.key_count = n;
        for (u32 f = 0; f < n; f++) {
            const f32 at = an.duration * (f32)f / (f32)(n - 1);
            double p[3], r[4], s[3];
            an.eval(k, at, p, r, s);
            t.quat.push_back({at, (f32)r[3], (f32)r[0], (f32)r[1], (f32)r[2]});
            for (f32 v : {at, (f32)p[0], (f32)p[1], (f32)p[2]}) t.move.keys.push_back(v);
        }
        q.nodes.emplace(sks[0].bones[bone], t);
    }
    return !q.nodes.empty();
}

// Bounding sphere of some geometry (box centre).
void bound(const oska::NifFile &nif, f32 out[4]) {
    f32 lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (const oska::NifGeom &g : nif.geoms)
        for (size_t i = 0; i < g.pos.size(); i++) lo[i % 3] = std::min(lo[i % 3], g.pos[i]), hi[i % 3] = std::max(hi[i % 3], g.pos[i]);
    f32 r = 0;
    for (int k = 0; k < 3; k++) out[k] = (lo[k] + hi[k]) / 2;
    for (const oska::NifGeom &g : nif.geoms)
        for (size_t i = 0; i + 2 < g.pos.size(); i += 3) {
            f32 s = 0;
            for (int k = 0; k < 3; k++) s += (g.pos[i + k] - out[k]) * (g.pos[i + k] - out[k]);
            r = std::max(r, s);
        }
    out[3] = std::sqrt(r);
}

} // namespace

int main(int argc, char **argv) {
    std::string data = oska::default_skyrim_data_dir(), out, plugins = "Skyrim.esm,Update.esm", variants_file;
    bool verbose = false;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "-v") verbose = true;
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a == "--plugins" && i + 1 < argc) plugins = argv[++i];
        else if (a == "--variants" && i + 1 < argc) variants_file = argv[++i];
        else { std::fprintf(stderr, "usage: osk-doors --out doors.osk [--data DIR] [--plugins a,b] [--variants mesh_variants.txt] [-v]\n"); return 2; }
    }
    if (out.empty()) { std::fprintf(stderr, "--out?\n"); return 2; }
    std::string err;
    oskv::Variants variants;
    if (!variants_file.empty() && !variants.load(variants_file)) { std::fprintf(stderr, "cannot read %s\n", variants_file.c_str()); return 1; }
    esm::LoadOrder lo;
    plugins = osk::esm::resolve_plugins_or_die(data, plugins);  // auto / @plugins.txt / masters first
    for (size_t p = 0; p < plugins.size();) {
        const size_t c = std::min(plugins.find(',', p), plugins.size());
        if (!lo.add_file(data + "/" + plugins.substr(p, c - p), &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        p = c + 1;
    }
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    oska::BsaSet bsa;
    if (!bsa.open_data_dir(data, {"Meshes", "Animations"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    PakWriter w;
    if (!w.open(out, 0x524F4F44u)) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    Table anim{tag("DRAN"), sizeof(OskRecDoorAnim), {}, {}}, open{tag("DROP"), 4, {}, {}}, automatic{tag("DAUT"), 4, {}, {}};
    std::map<std::string, std::pair<bool, OskRecDoorAnim>> models;
    std::set<u32> doors;
    u32 bad = 0, still = 0;
    RecordData d;
    auto form = [&](const Record &r, u32 local) { return local ? lo.resolve(r.plugin, local) : 0; };
    auto form_of = [&](const Record &r, const char (&t)[5]) -> u32 {
        const Subrecord *s = d.find(tag(t));
        return s && s->size >= 4 ? form(r, rd32(s->data)) : 0;
    };
    for (const Record &r : lo.records()) {
        const bool act = r.type == tag("FURN") || r.type == tag("ACTI");
        if ((r.type != tag("DOOR") && !act) || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
        std::string model = esm::normalize_asset_path(std::string(d.zstring(tag("MODL"))), "meshes/"), path = model;
        const bool wall = act && model.find("wallcollapse") != std::string::npos; // a dragon comes through it: its Havok "Open" animation
        if (model.empty()) continue;
        if (!act) doors.insert(r.form_id);
        if (const Subrecord *s = act ? nullptr : d.find(tag("FNAM")); s && s->size && s->data[0] & 2) { // walked into, it is gone through
            const u32 one = 1;
            automatic.rows[r.form_id].assign((const u8 *)&one, (const u8 *)&one + 4);
        }
        const auto v = variants.by_base.find(r.form_id);
        if (v != variants.by_base.end()) path = v->second;
        auto it = models.find(path);
        if (it == models.end()) {
            it = models.emplace(path, std::make_pair(false, OskRecDoorAnim{})).first;
            OskRecDoorAnim &x = it->second.second;
            std::vector<u8> nd;
            oska::NifFile nif;
            oska::NifParseOptions po;
            po.collision = true;
            if (!bsa.find(model) || !bsa.extract(model, nd, &err) || !oska::nif_parse(nd.data(), nd.size(), po, nif, err)) { bad++; std::printf("bad %s\n", model.c_str()); continue; }
            Sequence op, cl;
            std::string why;
            File f{nd, nif};
            std::string dir;
            for (size_t k = 0; act && k < nif.blocks.type_of.size(); k++)
                if (nif.blocks.type((s32)k) == "BSBehaviorGraphExtraData" && nif.blocks.sizes[k] >= 8)
                    dir = esm::normalize_asset_path(f.str(rd32(f.block((s32)k) + 4)), "meshes/");
            if (!(!dir.empty() && havok_sequence(bsa, dir.substr(0, dir.rfind('/') + 1), wall ? 1.5f : 60.f, op, why)) && !f.sequence("Open", op, why)) { still++; if (verbose) std::printf("still %s\n", model.c_str()); continue; }
            x.open_s = op.stop - op.start;
            x.close_s = f.sequence("Close", cl, why) ? cl.stop - cl.start : x.open_s;
            why.clear();
            std::set<std::string> names;
            for (auto &n : op.nodes) names.insert(n.first);
            po.moving = &names;
            nif = oska::NifFile();
            oska::nif_parse(nd.data(), nd.size(), po, nif, err);
            if (v != variants.by_base.end()) oska::apply_variant(nif, variants.by_path[path]);
            oska::MeshOptions mo;
            bool shifted = false, ends_at_rest = true; // where the opening begins / ends against the model as it is
            auto emit = [&](const std::string &node, const std::string &name, u32 key[2], f32 sphere[4]) {
                oska::NifFile part = nif;
                part.geoms.clear();
                for (const oska::NifGeom &g : nif.geoms)
                    if (g.moving == node && oska::classify_shape(g) == oska::ShapeClass::Render) part.geoms.push_back(g);
                if (part.geoms.empty()) return false;
                oska::MeshResult res;
                if (!oska::build_mesh(part, model, mo, res, err)) { std::printf("%s: %s\n", name.c_str(), err.c_str()); return false; }
                if (const std::string e = oska::validate_oskm(res.payload.data(), res.payload.size()); !e.empty()) { std::printf("%s: %s\n", name.c_str(), e.c_str()); return false; }
                const u64 k = osk_path_key(name.c_str());
                w.add(k, OSK_ASSET_MESH, res.payload.data(), res.payload.size(), name);
                key[0] = (u32)k, key[1] = (u32)(k >> 32);
                bound(part, sphere);
                return true;
            };
            std::vector<std::string> part_node;
            for (auto &m : nif.moving) {
                if (x.parts == OSK_DOOR_PARTS) { why = "too many parts"; break; }
                OskRecDoorPart &p = x.part[x.parts];
                if (!emit(m.first, path + "#" + std::to_string(x.parts), p.mesh, p.sphere)) continue;
                p.keys = (u32)anim.lists.size();
                const M parent = wide(m.second.parent), rest = wide(m.second.local), back = inverse(mul(parent, rest));
                double turn = 0, off = 0;
                for (int k = 0; k < OSK_DOOR_KEYS; k++) {
                    M l = rest;
                    const double s = std::sqrt(rest[0] * rest[0] + rest[4] * rest[4] + rest[8] * rest[8]);
                    op.nodes[m.first].at(op.start + x.open_s * (f32)k / (OSK_DOOR_KEYS - 1), l);
                    if (std::fabs(s - 1) > 1e-3)
                        for (int i = 0; i < 12; i++) l[i] *= i % 4 == 3 ? 1 : s / std::sqrt(l[0] * l[0] + l[4] * l[4] + l[8] * l[8]);
                    const M rel = mul(mul(parent, l), back);
                    double q[4];
                    get_quat(rel, q);
                    const f32 v7[7] = {(f32)rel[3], (f32)rel[7], (f32)rel[11], (f32)q[0], (f32)q[1], (f32)q[2], (f32)q[3]};
                    for (f32 c : v7) anim.lists.push_back(rd32((const u8 *)&c));
                    const double ang = 2 * std::acos(std::min(1.0, std::fabs(q[3]))) * 57.29578;
                    const double mv = std::sqrt(rel[3] * rel[3] + rel[7] * rel[7] + rel[11] * rel[11]);
                    if (!k) off = ang + mv, shifted |= off > 2;
                    if (k == OSK_DOOR_KEYS - 1) ends_at_rest &= ang + mv <= 2;
                    turn = std::max(turn, ang);
                }
                part_node.push_back(m.first);
                x.parts++;
                if (verbose || off > 1) std::printf("%-70s %-22s turns %5.1f%s\n", path.c_str(), m.first.c_str(), turn, off > 1 ? "  NOT AT REST WHEN SHUT" : "");
            }
            // what moves is in the way where it stands: its collision, in the model's space as the mesh is
            auto emit_collision = [&](const std::string &node, const std::string &name) {
                oska::NifFile part = nif;
                part.collisions.erase(std::remove_if(part.collisions.begin(), part.collisions.end(), [&](const oska::NifCollisionRef &c) { return c.moving != node; }), part.collisions.end());
                oska::ColSoup soup;
                oska::ColStats st;
                std::vector<u8> col;
                if (oska::extract_collision(part, nd.data(), nd.size(), oska::ColOptions(), soup, st, err) && oska::build_collision_payload(soup, col, st, err) && !col.empty())
                    w.add(oska::collision_key(osk_path_key(name.c_str())), OSK_ASSET_COLLISION, col.data(), col.size(), name);
            };
            if (act && shifted && ends_at_rest && x.parts) { // the model has it open (a bridge down): the keys backwards
                x.flags = OSK_DOORF_REVERSED;
                for (u32 p = 0; p < x.parts; p++) {
                    u32 *key = &anim.lists[x.part[p].keys];
                    for (int k = 0; k < OSK_DOOR_KEYS / 2; k++) std::swap_ranges(key + k * 7, key + k * 7 + 7, key + (OSK_DOOR_KEYS - 1 - k) * 7);
                    emit_collision(part_node[p], path + "#" + std::to_string(p));
                }
                if (verbose) std::printf("%-70s rests open: kept backwards\n", path.c_str());
            } else if (act && shifted) x.parts = 0; // it starts the game elsewhere than its model has it: left as it is
            if (!why.empty()) std::printf("%s: %s\n", path.c_str(), why.c_str());
            const std::string frame = path + "#f";
            emit("", frame, x.frame, x.frame_sphere);
            emit_collision("", frame);
            const u64 fk = osk_path_key(frame.c_str());
            x.frame[0] = (u32)fk, x.frame[1] = (u32)(fk >> 32);
            if (x.frame_sphere[3] <= 0) x.frame_sphere[3] = -1; // nothing to draw
            it->second.first = x.parts > 0;
        }
        if (!it->second.first) continue;
        OskRecDoorAnim x = it->second.second;
        const u32 reversed = x.flags;
        if (const Subrecord *s = d.find(tag("FNAM")); s && s->size) x.flags = s->data[0];
        if (act) x.flags = OSK_DOORF_HIDDEN | (wall ? OSK_DOORF_WALL : OSK_DOORF_SCRIPTED) | reversed; // nobody's to open
        if (!act) x.open_sound = form_of(r, "SNAM"), x.close_sound = form_of(r, "ANAM");
        anim.rows[r.form_id].assign((const u8 *)&x, (const u8 *)&x + sizeof x);
    }
    Table pull{tag("DXAP"), sizeof(OskRecList), {}, {}};
    std::map<u32, std::vector<u32>> kids;
    std::map<u32, bool> scripted;
    for (const Record &r : lo.records()) {
        if (r.type != tag("REFR") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d) || !d.find(tag("XAPR"))) continue;
        const u32 base = form_of(r, "NAME");
        if (!anim.rows.count(base) || d.find(tag("VMAD")) || d.find(tag("XTEL"))) continue;
        std::vector<std::pair<u32, u32>> parents;
        for (const Subrecord &s : d.subs())
            if (s.type == tag("XAPR") && s.size >= 4) parents.emplace_back(form(r, rd32(s.data)), s.size >= 8 ? rd32(s.data + 4) : 0u);
        if (!scripted.count(base)) {
            const Record *b = lo.winner(base);
            scripted[base] = b && lo.read(*b, d) && d.find(tag("VMAD"));
        }
        if (scripted[base]) continue; // records.osk has it
        for (auto &p : parents)
            if (p.first && p.first != r.form_id) kids[p.first].insert(kids[p.first].end(), {r.form_id, base, p.second});
    }
    for (auto &k : kids) {
        const OskRecList l{(u32)pull.lists.size() / 3, (u32)k.second.size() / 3};
        pull.lists.insert(pull.lists.end(), k.second.begin(), k.second.end());
        pull.rows[k.first].assign((const u8 *)&l, (const u8 *)&l + sizeof l);
    }
    for (const Record &r : lo.records()) {
        if (r.type != tag("REFR") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d) || !d.find(tag("ONAM"))) continue;
        const u32 base = form_of(r, "NAME"), one = 1;
        if (doors.count(base)) open.rows[r.form_id].assign((const u8 *)&one, (const u8 *)&one + 4);
    }
    // the invisible walls: CollisionMarker boxes of a layer the character controller runs into
    Table wall{tag("DWAL"), 4, {}, {}};
    std::map<u32, bool> layer_stops;
    for (const Record &r : lo.records()) {
        if (r.type != tag("COLL") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
        const Subrecord *b = d.find(tag("BNAM"));
        if (!b || b->size < 4) continue;
        bool &stops = layer_stops[rd32(b->data)];
        for (const Subrecord &c : d.subs())
            if (c.type == tag("CNAM"))
                for (u32 k = 0; k + 4 <= c.size; k += 4) stops |= form(r, rd32(c.data + k)) == 0x8877Fu; // L_CHARCONTROLLER
    }
    for (const Record &r : lo.records()) {
        if (r.type != tag("REFR") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d) || form_of(r, "NAME") != 0x21u) continue;
        const Subrecord *prim = d.find(tag("XPRM")), *layer = d.find(tag("XTRI"));
        if (!prim || prim->size < 32 || (rd32(prim->data + 28) != 1 && rd32(prim->data + 28) != 3)) continue;
        const u32 l = layer && layer->size >= 4 ? rd32(layer->data) : 1; // L_STATIC
        if (layer_stops[l]) wall.rows[r.form_id].assign((const u8 *)&l, (const u8 *)&l + 4);
    }
    for (Table *t : {&anim, &open, &pull, &wall, &automatic}) {
        const std::vector<u8> b = t->bytes();
        w.add(rec::table_key(t->type), OSK_ASSET_RECORDS, b.data(), b.size(), "doors:" + esm::tag_str(t->type));
        std::printf("%s %zu rows %zu bytes\n", esm::tag_str(t->type).c_str(), t->rows.size(), b.size());
    }
    std::printf("%zu models, %u without an Open sequence, %u not read\n", models.size(), still, bad);
    if (!w.finish()) { std::fprintf(stderr, "pak write failed\n"); return 1; }
    return 0;
}
