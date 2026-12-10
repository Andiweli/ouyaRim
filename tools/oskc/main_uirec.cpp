// osk-uirec: what the menus need from the plugins -> ui_records.osk (osk/records_ui.h). Owner: lead.
//
//   osk-uirec --data <Skyrim/Data> [--out ui_records.osk] [--plugins Skyrim.esm,Update.esm] [--lang English]
//
// Opens the install READ-ONLY.
#include "esm_reader.h"
#include "records_convert.h"
#include "strings_table.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/records_ui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

using namespace osk;
using esm::Record;
using esm::RecordData;
using esm::Subrecord;
using esm::tag;

namespace {

u32 rd32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
f32 rdf(const u8 *p) { f32 v; std::memcpy(&v, p, 4); return v; }
s16 rd16(const u8 *p) { s16 v; std::memcpy(&v, p, 2); return v; }
size_t up16(size_t v) { return (v + 15) & ~(size_t)15; }

std::vector<char> g_pool(1, 0);
std::unordered_map<std::string, u32> g_at;
u32 str(const std::string &s) {
    if (s.empty()) return 0;
    auto it = g_at.find(s);
    if (it != g_at.end()) return it->second;
    u32 off = (u32)g_pool.size();
    g_pool.insert(g_pool.end(), s.begin(), s.end());
    g_pool.push_back(0);
    return g_at[s] = off;
}

struct Table {
    u32 type;
    u32 row_size = 0;
    std::map<u32, std::vector<u8>> rows;
    std::vector<u32> lists;
    explicit Table(u32 t) : type(t) {}
    OskRecList list(const std::vector<u32> &v, u32 width) {
        OskRecList l{};
        if (v.empty()) return l;
        while (lists.size() % width) lists.push_back(0);
        l.first = (u32)(lists.size() / width);
        l.count = (u32)(v.size() / width);
        lists.insert(lists.end(), v.begin(), v.end());
        return l;
    }
    template <typename R> void add(u32 key, const R &r) {
        row_size = sizeof r;
        rows[key].assign((const u8 *)&r, (const u8 *)&r + sizeof r);
    }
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

}  // namespace

int main(int argc, char **argv) {
    std::string data, out = "ui_records.osk", plugins = "Skyrim.esm,Update.esm", lang = "English";
    for (int i = 1; i + 1 < argc; i += 2) {
        std::string a = argv[i];
        if (a == "--data") data = argv[i + 1];
        else if (a == "--out") out = argv[i + 1];
        else if (a == "--plugins") plugins = argv[i + 1];
        else if (a == "--lang") lang = argv[i + 1];
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (data.empty()) { std::fprintf(stderr, "usage: osk-uirec --data <Skyrim/Data> [--out ui_records.osk]\n"); return 2; }
    esm::LoadOrder lo;
    esm::StringTables st;
    std::string err;
    for (size_t p = 0; p < plugins.size();) {
        size_t c = std::min(plugins.find(',', p), plugins.size());
        std::string name = plugins.substr(p, c - p);
        p = c + 1;
        if (!lo.add_file(data + "/" + name, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        st.load_for_plugin(data + "/Strings", name, lang);
    }
    lo.set_strings(&st);
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    auto text = [&](const Record &r, const Subrecord *s) -> u32 {
        if (!s) return 0;
        const esm::Plugin &p = *lo.plugins()[r.plugin];
        std::string t;
        if (!p.localized()) t.assign((const char *)s->data, strnlen((const char *)s->data, s->size));
        else if (s->size >= 4 && rd32(s->data)) st.find(p.name, rd32(s->data), t);
        return str(t);
    };
    auto form = [&](const Record &r, u32 local) { return local ? lo.resolve(r.plugin, local) : 0; };
    auto conds = [&](Table &t, const Record &r, const RecordData &d) {
        std::vector<u32> v;
        for (const Subrecord &s : d.subs()) {
            if (s.type != tag("CTDA") || s.size < 32) continue;
            u32 w[8];
            std::memcpy(w, s.data, 32);
            for (int k : {3, 4, 6}) /* parameters and the reference: the low 24 bits are forms of this load order's masters */
                if (w[k] >> 24 && w[k] != 0xFFFFFFFFu && lo.winner(form(r, w[k]))) w[k] = form(r, w[k]);
            v.insert(v.end(), w, w + 8);
        }
        return t.list(v, OSK_REC_COND_U32);
    };

    Table mgtx(tag("MGTX")), perk(tag("PERK")), tree(tag("PTRE")), cobj(tag("COBJ")), lscr(tag("LSCR")), mesg(tag("MESG")), unam(tag("UNAM")), furn(tag("UFRN")), vend(tag("VEND")), lock(tag("ULCK")), own(tag("UOWN")), harvest(tag("UHRV"));
    RecordData d;
    std::map<u32, int> benches; // the keywords recipes are made at
    for (const Record &r : lo.records())
        if (r.type == tag("COBJ") && lo.winner(r.form_id) == &r && !r.deleted() && lo.read(r, d))
            if (const Subrecord *s = d.find(tag("BNAM")); s && s->size >= 4) benches[form(r, rd32(s->data))]++;
    for (const Record &r : lo.records()) {
        if (lo.winner(r.form_id) != &r || r.deleted()) continue;
        const u32 t = r.type;
        if (t != tag("MGEF") && t != tag("PERK") && t != tag("AVIF") && t != tag("COBJ") && t != tag("LSCR") && t != tag("MESG") && t != tag("CELL") && t != tag("WRLD") &&
            t != tag("DOOR") && t != tag("FURN") && t != tag("FACT") && t != tag("REFR") && t != tag("FLOR") && t != tag("TREE")) continue;
        if (!lo.read(r, d)) continue;
        if (t == tag("REFR") || t == tag("CELL")) {
            if (const Subrecord *s = d.find(tag("XOWN")); s && s->size >= 4) own.add(r.form_id, OskRecOwn{form(r, rd32(s->data))});
            if (const Subrecord *s = t == tag("REFR") ? d.find(tag("XLOC")) : nullptr; s && s->size >= 8)
                lock.add(r.form_id, OskRecLock{s->data[0], form(r, rd32(s->data + 4))});
            if (t == tag("REFR")) continue;
        }
        if (t == tag("MGEF")) {
            OskRecMgtx x{};
            x.desc = text(r, d.find(tag("DNAM")));
            if (x.desc) mgtx.add(r.form_id, x);
        } else if (t == tag("PERK")) {
            OskRecPerk x{};
            x.name = text(r, d.find(tag("FULL")));
            x.desc = text(r, d.find(tag("DESC")));
            if (const Subrecord *s = d.find(tag("DATA")); s && s->size >= 5) x.level = s->data[1], x.ranks = s->data[2], x.hidden = s->data[4];
            if (const Subrecord *s = d.find(tag("NNAM")); s && s->size >= 4) x.next = form(r, rd32(s->data));
            /* only the perk's own conditions: those before its first effect */
            std::vector<u32> v;
            for (const Subrecord &s : d.subs()) {
                if (s.type == tag("PRKE")) break;
                if (s.type != tag("CTDA") || s.size < 32) continue;
                u32 w[8];
                std::memcpy(w, s.data, 32);
                v.insert(v.end(), w, w + 8);
            }
            x.conds = perk.list(v, OSK_REC_COND_U32);
            perk.add(r.form_id, x);
        } else if (t == tag("AVIF")) {
            OskRecTree x{};
            x.name = text(r, d.find(tag("FULL")));
            x.desc = text(r, d.find(tag("DESC")));
            std::vector<u32> nodes, links;
            u32 n[6] = {}, *cur = nullptr;
            std::vector<u32> to;
            auto flush = [&]() {
                if (!cur) return;
                nodes.insert(nodes.end(), n, n + 6);
                for (u32 k : to) links.push_back(n[0]), links.push_back(k);
                to.clear();
                cur = nullptr;
            };
            for (const Subrecord &s : d.subs()) {
                if (s.size < 4) continue;
                if (s.type == tag("PNAM")) {
                    flush();
                    std::memset(n, 0, sizeof n);
                    cur = n;
                    n[1] = form(r, rd32(s.data));
                } else if (!cur) continue;
                else if (s.type == tag("XNAM")) n[2] = rd32(s.data);
                else if (s.type == tag("YNAM")) n[3] = rd32(s.data);
                else if (s.type == tag("HNAM")) n[4] = rd32(s.data);
                else if (s.type == tag("VNAM")) n[5] = rd32(s.data);
                else if (s.type == tag("CNAM")) to.push_back(rd32(s.data));
                else if (s.type == tag("INAM")) n[0] = rd32(s.data);
            }
            flush();
            x.nodes = tree.list(nodes, 6);
            x.links = tree.list(links, 2);
            if (!nodes.empty()) tree.add(r.form_id, x);
        } else if (t == tag("COBJ")) {
            OskRecCobj x{};
            if (const Subrecord *s = d.find(tag("CNAM")); s && s->size >= 4) x.created = form(r, rd32(s->data));
            if (const Subrecord *s = d.find(tag("BNAM")); s && s->size >= 4) x.bench = form(r, rd32(s->data));
            if (const Subrecord *s = d.find(tag("NAM1")); s && s->size >= 2) x.count = (u32)rd16(s->data);
            std::vector<u32> v;
            for (const Subrecord &s : d.subs())
                if (s.type == tag("CNTO") && s.size >= 8) v.push_back(form(r, rd32(s.data))), v.push_back(rd32(s.data + 4));
            x.items = cobj.list(v, 2);
            x.conds = conds(cobj, r, d);
            if (x.created) cobj.add(r.form_id, x);
        } else if (t == tag("LSCR")) {
            OskRecLscr x{};
            x.text = text(r, d.find(tag("DESC")));
            x.scale = 1.f;
            if (const Subrecord *s = d.find(tag("SNAM")); s && s->size >= 4) x.scale = rdf(s->data);
            if (const Subrecord *s = d.find(tag("RNAM")); s && s->size >= 6) for (int k = 0; k < 3; k++) x.rot[k] = rd16(s->data + k * 2);
            if (const Subrecord *s = d.find(tag("ONAM")); s && s->size >= 4) for (int k = 0; k < 2; k++) x.yaw_range[k] = rd16(s->data + k * 2);
            if (const Subrecord *s = d.find(tag("XNAM")); s && s->size >= 12) for (int k = 0; k < 3; k++) x.offset[k] = rdf(s->data + k * 4);
            if (const Subrecord *s = d.find(tag("NNAM")); s && s->size >= 4) {
                RecordData m;
                const Record *b = lo.winner(form(r, rd32(s->data)));
                if (b && lo.read(*b, m)) {
                    std::string path = m.zstring(tag("MODL"));
                    if (!path.empty()) {
                        path = esm::normalize_asset_path(path, "meshes/");
                        x.model = str(path);
                        x.model_key = osk_path_key(path.c_str());
                    }
                }
            }
            x.conds = conds(lscr, r, d);
            lscr.add(r.form_id, x);
        } else if (t == tag("CELL") || t == tag("WRLD") || t == tag("DOOR") || t == tag("FURN")) {
            OskRecUnam x{text(r, d.find(tag("FULL")))};
            if (x.name) unam.add(r.form_id, x);
            if (t != tag("FURN")) continue;
            OskRecFurn f{};
            if (const Subrecord *s = d.find(tag("WBDT")); s && s->size >= 2) f.bench = s->data[0], f.skill = s->data[1];
            for (const Subrecord &s : d.subs())
                if (s.type == tag("FNPR") && s.size >= 2 && s.data[0] == 2) f.sleep = 1; // people lie in it
            if (const Subrecord *s = d.find(tag("KWDA")))
                for (u32 k = 0; k + 4 <= s->size; k += 4) {
                    u32 kw = form(r, rd32(s->data + k));
                    if (benches.count(kw)) f.keyword = kw;
                }
            if (f.bench || f.sleep || f.keyword) furn.add(r.form_id, f);
        } else if (t == tag("FLOR") || t == tag("TREE")) {
            const Subrecord *s = d.find(tag("PFIG"));
            if (!s || s->size < 4 || !rd32(s->data)) continue;
            harvest.add(r.form_id, OskRecHarvest{form(r, rd32(s->data)), text(r, d.find(tag("RNAM")))});
            if (OskRecUnam x{text(r, d.find(tag("FULL")))}; x.name) unam.add(r.form_id, x);
        } else if (t == tag("FACT")) {
            OskRecVend x{};
            if (const Subrecord *s = d.find(tag("VENC")); s && s->size >= 4) {
                x.chest = form(r, rd32(s->data));
                RecordData m;
                const Record *b = lo.winner(x.chest);
                if (b && lo.read(*b, m))
                    if (const Subrecord *n = m.find(tag("NAME")); n && n->size >= 4) x.base = form(*b, rd32(n->data));
            }
            if (const Subrecord *s = d.find(tag("VEND")); s && s->size >= 4) x.list = form(r, rd32(s->data));
            if (const Subrecord *s = d.find(tag("VENV")); s && s->size >= 12) {
                x.from = (u16)(s->data[0] | s->data[1] << 8), x.to = (u16)(s->data[2] | s->data[3] << 8);
                x.only_stolen = s->data[8], x.not_list = s->data[9];
            }
            const Subrecord *s = d.find(tag("DATA"));
            if (s && s->size >= 4 && (rd32(s->data) & 0x4000)) vend.add(r.form_id, x);
        } else {
            OskRecMesg x{};
            x.title = text(r, d.find(tag("FULL")));
            x.text = text(r, d.find(tag("DESC")));
            if (const Subrecord *s = d.find(tag("DNAM")); s && s->size >= 4) x.flags = rd32(s->data);
            std::vector<u32> b;
            for (const Subrecord &s : d.subs())
                if (s.type == tag("ITXT")) b.push_back(text(r, &s));
            x.buttons = mesg.list(b, 1);
            mesg.add(r.form_id, x);
        }
    }

    PakWriter w;
    if (!w.open(out, 0x55495243u)) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    for (Table *t : {&mgtx, &perk, &tree, &cobj, &lscr, &mesg, &unam, &furn, &vend, &lock, &own, &harvest}) {
        std::vector<u8> b = t->bytes();
        w.add(rec::table_key(t->type), OSK_ASSET_RECORDS, b.data(), b.size(), "uirec:" + esm::tag_str(t->type));
        std::printf("%s %zu rows %zu bytes\n", esm::tag_str(t->type).c_str(), t->rows.size(), b.size());
    }
    OskRecTableHeader h{};
    h.magic = OSK_RECORDS_MAGIC;
    h.version = OSK_RECORDS_VERSION;
    h.key_kind = 0xFFFF; /* a pool: no key column */
    h.rec_type = tag("STRU");
    h.count = (u32)g_pool.size();
    h.row_size = 1;
    h.rows_offset = sizeof h;
    std::vector<u8> b(sizeof h + g_pool.size());
    std::memcpy(b.data(), &h, sizeof h);
    std::memcpy(b.data() + sizeof h, g_pool.data(), g_pool.size());
    w.add(rec::table_key(h.rec_type), OSK_ASSET_RECORDS, b.data(), b.size(), "uirec:STRU");
    std::printf("STRU %zu bytes\n", g_pool.size());
    if (!w.finish()) { std::fprintf(stderr, "pak write failed\n"); return 1; }
    return 0;
}
