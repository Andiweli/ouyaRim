// Subrecord parity tables (records contract v1.8). See subrec_records.h and osk/records_subrec.h.
#include "subrec_records.h"

#include <osk/hash.h>
#include <osk/pak.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace osk {
namespace rec {

using esm::Record;
using esm::RecordData;
using esm::Subrecord;
using esm::tag;

namespace {

inline u32 rd32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
inline u16 rd16(const u8 *p) { u16 v; std::memcpy(&v, p, 2); return v; }
inline f32 rdf(const u8 *p) { f32 v; std::memcpy(&v, p, 4); return v; }
size_t align16(size_t v) { return (v + 15) & ~(size_t)15; }
u32 tag_of(const char *t) { u32 v; std::memcpy(&v, t, 4); return v; }
std::string text(const Subrecord &s) {
    return s.size ? std::string((const char *)s.data, strnlen((const char *)s.data, s.size)) : std::string();
}

// Field kinds, one letter per field; the pattern repeats to the end of the subrecord (arrays):
//   r form id   i 32-bit integer   f float   h / H signed / unsigned 16-bit   b byte   B byte left out when 0   . unused byte
// and, for a whole subrecord:
//   s localized string   z plain string   m mesh path   t texture path   ! marker (value 1 when present)
struct Field { const char *rec, *sub, *kinds; };
const Field kFields[] = {
    // ---- 'FSUB': base forms ----
    {"ACTI", "FNAM", "H"}, {"ACTI", "KNAM", "r"}, {"ACTI", "KWDA", "r"}, {"ACTI", "PNAM", "i"},
    {"ADDN", "DNAM", "HH"},
    {"AMMO", "DESC", "s"},
    {"APPA", "DATA", "if"}, {"APPA", "DESC", "s"}, {"APPA", "FULL", "s"}, {"APPA", "QUAL", "i"},
    {"ARMA", "MOD4", "m"}, {"ARMA", "MOD5", "m"}, {"ARMA", "NAM2", "r"}, {"ARMA", "NAM3", "r"},
    {"ARMO", "DESC", "s"}, {"ARMO", "ETYP", "r"},
    {"AVIF", "ANAM", "z"},
    {"BOOK", "CNAM", "s"},
    {"CLAS", "DESC", "s"},
    {"COLL", "CNAM", "r"}, {"COLL", "DESC", "s"}, {"COLL", "EDID", "z"}, {"COLL", "FNAM", "i"}, {"COLL", "GNAM", "i"},
    {"COLL", "MNAM", "z"},
    {"CONT", "QNAM", "r"}, {"CONT", "SNAM", "r"},
    {"CSTY", "CSME", "f"},
    {"DLBR", "EDID", "z"}, {"DLBR", "QNAM", "r"}, {"DLBR", "TNAM", "i"},
    {"EXPL", "MNAM", "r"},
    {"FLOR", "FNAM", "H"}, {"FLOR", "PFPC", "bbbb"}, {"FLOR", "PNAM", "i"}, {"FLOR", "SNAM", "r"},
    {"FURN", "ENAM", "i"}, {"FURN", "FNAM", "H"}, {"FURN", "FNMK", "r"}, {"FURN", "KNAM", "r"}, {"FURN", "KWDA", "r"}, {"FURN", "MNAM", "i"},
    {"FURN", "NAM0", "HH"}, {"FURN", "PNAM", "i"}, {"FURN", "XMRK", "m"},
    {"IDLE", "ANAM", "rr"}, {"IDLE", "DATA", "bbbbH"}, {"IDLE", "DNAM", "z"}, {"IDLE", "EDID", "z"}, {"IDLE", "ENAM", "z"},
    {"IDLM", "IDLA", "r"}, {"IDLM", "IDLC", "b"}, {"IDLM", "IDLF", "b"}, {"IDLM", "IDLT", "f"},
    {"IMAD", "NAM1", "ff"}, {"IMAD", "NAM2", "ff"}, {"IMAD", "SNAM", "ff"}, {"IMAD", "UNAM", "ff"}, {"IMAD", "XNAM", "ff"},
    {"IMAD", "YNAM", "ff"},
    {"IMGS", "DNAM", "fffHH"},
    {"INFO", "CNAM", "B"}, {"INFO", "LNAM", "r"}, {"INFO", "ONAM", "r"}, {"INFO", "SNAM", "r"}, {"INFO", "TWAT", "r"},
    {"IPCT", "DATA", "fifffbb.."}, {"IPCT", "DNAM", "r"}, {"IPCT", "DODT", "fffffffbb..i"}, {"IPCT", "EDID", "z"},
    {"IPCT", "ENAM", "r"}, {"IPCT", "NAM1", "r"}, {"IPCT", "NAM2", "r"},
    {"KYWD", "CNAM", "i"},
    {"LCTN", "CNAM", "i"}, {"LCTN", "FNAM", "r"}, {"LCTN", "NAM0", "r"}, {"LCTN", "NAM1", "r"}, {"LCTN", "RNAM", "f"},
    {"LTEX", "HNAM", "bb"}, {"LTEX", "SNAM", "b"},
    {"MATT", "BNAM", "f"}, {"MATT", "CNAM", "fff"}, {"MATT", "FNAM", "i"}, {"MATT", "MNAM", "z"},
    {"MESG", "EDID", "z"}, {"MESG", "QNAM", "r"}, {"MESG", "TNAM", "i"},
    {"MISC", "ICON", "t"},
    {"MSTT", "DATA", "b"},
    {"MUST", "BNAM", "z"}, {"MUST", "FNAM", "f"},
    {"NPC_", "ANAM", "r"}, {"NPC_", "CSCR", "r"}, {"NPC_", "CSDC", "b"}, {"NPC_", "CSDI", "r"}, {"NPC_", "CSDT", "i"},
    {"NPC_", "ECOR", "r"}, {"NPC_", "GNAM", "r"}, {"NPC_", "NAM5", "H"}, {"NPC_", "NAM8", "i"}, {"NPC_", "SPOR", "r"},
    {"PACK", "IDLA", "r"}, {"PACK", "IDLC", "b"}, {"PACK", "IDLF", "b"}, {"PACK", "IDLT", "f"}, {"PACK", "INAM", "r"},
    {"PACK", "PFO2", "iiHHb..."}, {"PACK", "PFOR", "iiHH"}, {"PACK", "TNAM", "r"}, {"PACK", "TPIC", "r"},
    {"PROJ", "NAM1", "m"}, {"PROJ", "VNAM", "i"},
    {"RACE", "BOD2", "ii"}, {"RACE", "BODT", "iii"}, {"RACE", "DFTF", "r"}, {"RACE", "DFTM", "r"}, {"RACE", "DNAM", "rr"},
    {"RACE", "GNAM", "r"}, {"RACE", "HCLF", "rr"}, {"RACE", "LNAM", "r"}, {"RACE", "MTNM", "i"}, {"RACE", "MTYP", "r"},
    {"RACE", "NAM7", "r"}, {"RACE", "NAM8", "r"}, {"RACE", "NAME", "z"}, {"RACE", "ONAM", "r"}, {"RACE", "PHTN", "z"},
    {"RACE", "PHWT", "f"}, {"RACE", "PNAM", "f"}, {"RACE", "QNAM", "r"}, {"RACE", "SPED", "f"}, {"RACE", "TINL", "H"}, {"RACE", "UNAM", "f"},
    {"RACE", "UNES", "r"}, {"RACE", "VNAM", "i"},
    {"SCEN", "VNAM", "i"},
    {"SNCT", "FULL", "s"},
    {"SNDR", "CNAM", "i"}, {"SNDR", "FNAM", "z"}, {"SNDR", "SNAM", "r"},
    {"SOPM", "CNAM", "i"}, {"SOPM", "FNAM", "i"}, {"SOPM", "SNAM", "b"},
    {"TACT", "FNAM", "H"}, {"TACT", "KWDA", "r"}, {"TACT", "PNAM", "i"},
    {"TREE", "CNAM", "f"}, {"TREE", "PFPC", "bbbb"}, {"TREE", "SNAM", "r"},
    {"TXST", "DNAM", "H"}, {"TXST", "DODT", "fffffffbb..i"},
    {"VTYP", "DNAM", "b"},
    {"WATR", "DATA", "H"}, {"WATR", "FULL", "s"}, {"WATR", "GNAM", "r"}, {"WATR", "MNAM", "z"},
    {"WEAP", "BIDS", "r"}, {"WEAP", "DESC", "s"}, {"WEAP", "EAMT", "H"}, {"WEAP", "NNAM", "z"}, {"WEAP", "UNAM", "r"},
    {"WEAP", "VNAM", "i"},
    {"WRLD", "LTMP", "r"}, {"WRLD", "MNAM", "iihhhh"}, {"WRLD", "NAM0", "ff"}, {"WRLD", "NAM9", "ff"}, {"WRLD", "NAMA", "f"},
    {"WRLD", "ONAM", "ffff"}, {"WRLD", "TNAM", "t"}, {"WRLD", "UNAM", "t"}, {"WRLD", "WCTR", "hh"}, {"WRLD", "XEZN", "r"},
    {"WRLD", "ZNAM", "r"},
    {"WTHR", "LNAM", "i"}, {"WTHR", "MODL", "m"}, {"WTHR", "TNAM", "r"},
    // quest aliases (entries carry the alias id as their scope)
    {"QUST", "ALCL", "r"}, {"QUST", "ALNA", "i"}, {"QUST", "ALNT", "i"}, {"QUST", "ECOR", "r"}, {"QUST", "SPOR", "r"},
    {"QUST", "VTCK", "r"},
    // ---- 'RSUB': cells and placed references ----
    {"CELL", "LNAM", "i"}, {"CELL", "XEZN", "r"}, {"CELL", "XILL", "r"}, {"CELL", "XNAM", "b"}, {"CELL", "XWEM", "t"},
    {"ACHR", "XAPD", "b"}, {"ACHR", "XAPR", "rf"}, {"ACHR", "XEZN", "r"}, {"ACHR", "XHOR", "r"}, {"ACHR", "XIS2", "!"},
    {"ACHR", "XLCM", "i"}, {"ACHR", "XLCN", "r"}, {"ACHR", "XLRT", "r"}, {"ACHR", "XOWN", "r"}, {"ACHR", "XPRD", "f"},
    {"ACHR", "XRGB", "fff"},
    {"REFR", "XACT", "i"}, {"REFR", "XALP", "bb"}, {"REFR", "XAPD", "b"}, {"REFR", "XAPR", "rf"}, {"REFR", "XCNT", "i"},
    {"REFR", "XCVL", "fif"}, {"REFR", "XCZA", "r"}, {"REFR", "XCZC", "r"}, {"REFR", "XEZN", "r"}, {"REFR", "XFVC", "f"},
    {"REFR", "XHTW", "f"}, {"REFR", "XIS2", "!"}, {"REFR", "XLCM", "i"}, {"REFR", "XLCN", "r"}, {"REFR", "XLIB", "r"},
    {"REFR", "XLRT", "r"}, {"REFR", "XLTW", "r"}, {"REFR", "XMBP", "!"}, {"REFR", "XMBR", "r"}, {"REFR", "XNDP", "rH.."},
    {"REFR", "XOCP", "f"}, {"REFR", "XPRD", "f"}, {"REFR", "XPWR", "r"}, {"REFR", "XRGB", "fff"}, {"REFR", "XRNK", "i"},
    {"REFR", "XSPC", "r"}, {"REFR", "XTNM", "r"}, {"REFR", "XWCN", "i"}, {"REFR", "XWCU", "f"},
};

u32 width_of(char k) { return k == 'r' || k == 'i' || k == 'f' ? 4 : k == 'h' || k == 'H' ? 2 : 1; }

struct Pool {  // string pool, offset 0 = ""
    std::vector<u8> bytes{0};
    std::unordered_map<std::string, u32> idx;
    u32 add(const std::string &s) {
        if (s.empty()) return 0;
        auto [it, fresh] = idx.emplace(s, (u32)bytes.size());
        if (fresh) {
            bytes.insert(bytes.end(), s.begin(), s.end());
            bytes.push_back(0);
        }
        return it->second;
    }
};

world::Payload named(u32 type, std::vector<u8> bytes) {
    world::Payload p;
    p.key = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, type, 0);
    p.type = OSK_ASSET_RECORDS;
    p.bytes = std::move(bytes);
    p.name = "records:" + esm::tag_str(type);
    return p;
}

template <typename Row> struct Table {
    std::vector<std::pair<u32, Row>> rows;
    std::vector<u32> lists;
    template <typename E> OskRecList list(const std::vector<E> &v) {
        OskRecList l{};
        if (v.empty()) return l;
        const u32 width = sizeof(E) / 4;  // only entries of this width go in, so `first` stays aligned
        l.first = (u32)(lists.size() / width);
        l.count = (u32)v.size();
        const size_t at = lists.size();
        lists.resize(at + v.size() * width);
        std::memcpy(&lists[at], v.data(), v.size() * sizeof(E));
        return l;
    }
    void add(u32 key, const Row &r) { rows.emplace_back(key, r); }
    world::Payload payload(const char (&name)[5]) {
        std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        OskRecTableHeader h{};
        h.magic = OSK_RECORDS_MAGIC;
        h.version = OSK_RECORDS_VERSION;
        h.key_kind = OSK_REC_KEY_FORM_ID;
        h.rec_type = tag(name);
        h.count = (u32)rows.size();
        h.row_size = sizeof(Row);
        h.keys_offset = (u32)align16(sizeof h);
        h.rows_offset = (u32)align16(h.keys_offset + rows.size() * 4);
        h.lists_offset = (u32)align16(h.rows_offset + rows.size() * sizeof(Row));
        h.lists_count = (u32)lists.size();
        std::vector<u8> b(align16(h.lists_offset + lists.size() * 4), 0);
        std::memcpy(b.data(), &h, sizeof h);
        for (size_t i = 0; i < rows.size(); i++) {
            std::memcpy(&b[h.keys_offset + i * 4], &rows[i].first, 4);
            std::memcpy(&b[h.rows_offset + i * sizeof(Row)], &rows[i].second, sizeof(Row));
        }
        if (!lists.empty()) std::memcpy(&b[h.lists_offset], lists.data(), lists.size() * 4);
        return named(h.rec_type, std::move(b));
    }
};

// Name of the first script of a VMAD (s16 version, s16 object format, u16 count, then {u16 length, name, ...}).
std::string first_script(const Subrecord &s) {
    if (s.size < 8 || !rd16(s.data + 4)) return {};
    const u32 n = rd16(s.data + 6);
    return 8 + n <= s.size ? std::string((const char *)s.data + 8, n) : std::string();
}

}  // namespace

std::vector<DestModel> destruction_models(const esm::LoadOrder &lo) {
    std::vector<DestModel> out;
    RecordData d;
    for (const Record &r : lo.records()) {
        if (r.type == tag("REFR") || r.type == tag("ACHR") || r.type == tag("CELL") || r.type == tag("NAVM") ||
            r.type == tag("LAND") || r.type == tag("INFO") || r.type == tag("DIAL"))
            continue;
        if (lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d) || !d.find(tag("DEST"))) continue;
        u32 stages = 0;
        bool in_stage = false;
        DestModel at{};
        for (const Subrecord &s : d.subs()) {
            if (s.type == tag("DSTD") && s.size >= 4) {
                at = DestModel{r.form_id, stages++, s.data[1], s.data[3], s.data[2], {}};
                in_stage = true;
            } else if (s.type == tag("DSTF")) {
                in_stage = false;
            } else if (s.type == tag("DMDL") && in_stage) {
                std::string m = text(s);
                if (m.empty()) continue;
                at.model = esm::normalize_asset_path(m, "meshes/");
                out.push_back(at);
                in_stage = false; // one model a stage
            }
        }
    }
    return out;
}

void convert_subrecord_tables(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                              std::map<std::string, int> &counts, std::string &report) {
    const u32 T_PGRE = tag("PGRE"), T_PHZD = tag("PHZD"), T_QUST = tag("QUST"), T_CELL = tag("CELL"), T_REFR = tag("REFR"),
              T_ACHR = tag("ACHR"), T_NPC = tag("NPC_"), T_LAND = tag("LAND"), T_NAVM = tag("NAVM"), T_GMST = tag("GMST");
    std::unordered_map<u32, std::unordered_map<u32, const Field *>> fields;
    for (const Field &f : kFields) fields[tag_of(f.rec)][tag_of(f.sub)] = &f;

    Table<OskRecPlcd> plcd;
    Table<OskRecDstr> dstr;
    Table<OskRecObnd> obnd;
    Table<OskRecAltx> altx;
    Table<OskRecCoed> coed;
    Table<OskRecFsub> fsub, rsub;
    Pool pool;
    RecordData d;

    for (const Record &r : lo.records()) {
        const u32 t = r.type;
        if (t == T_LAND || t == T_NAVM || t == T_GMST || r.deleted() || lo.winner(r.form_id) != &r) continue;
        if (!lo.read(r, d)) continue;
        sink.set_cur(t, r.form_id);
        auto form = [&](u32 local, const char *what) { return local ? sink.ref(r, local, what) : 0u; };

        // ---- placed hazards and projectiles ----
        if (t == T_PGRE || t == T_PHZD || t == tag("PMIS") || t == tag("PARW") || t == tag("PBEA") || t == tag("PFLA") ||
            t == tag("PCON") || t == tag("PBAR")) {
            OskRecPlcd x{};
            x.type = t;
            x.cell = r.parent_cell;
            x.world = r.parent_world;
            x.scale = 1.f;
            if (r.flags & esm::REC_INITIALLY_DISABLED) x.flags |= OSK_PLCD_DISABLED;
            if (r.flags & esm::REC_PERSISTENT) x.flags |= OSK_PLCD_PERSISTENT;
            for (const Subrecord &s : d.subs()) {
                if (s.type == tag("NAME") && s.size >= 4) x.base = form(rd32(s.data), "NAME");
                else if (s.type == tag("DATA") && s.size >= 24) {
                    std::memcpy(x.pos, s.data, 12);
                    std::memcpy(x.rot, s.data + 12, 12);
                } else if (s.type == tag("XSCL") && s.size >= 4) x.scale = rdf(s.data);
                else if (s.type == tag("XESP") && s.size >= 4) {
                    x.enable_parent = form(rd32(s.data), "XESP");
                    if (s.size >= 5 && (s.data[4] & 1)) x.flags |= OSK_PLCD_EP_OPPOSITE;
                    if (s.size >= 5 && (s.data[4] & 2)) x.flags |= OSK_PLCD_EP_POP_IN;
                } else if (s.type == tag("XOWN") && s.size >= 4) x.owner = form(rd32(s.data), "XOWN");
                else if (s.type == tag("EDID")) x.edid = pool.add(text(s));
                else if (s.type == tag("VMAD")) {
                    x.flags |= OSK_PLCD_HAS_SCRIPT;
                    x.script = pool.add(first_script(s));
                }
            }
            plcd.add(r.form_id, x);
            continue;
        }

        const auto ft = fields.find(t);
        std::vector<OskRecFsubEntry> extra;
        std::vector<OskRecAltTex> alt;
        std::vector<OskRecCoedEntry> owners;
        std::vector<OskRecDstrStage> stages;
        OskRecDstr dst{};
        bool have_dest = false, in_stage = false;
        u32 items = 0;                 // CNTO / LVLO seen so far
        u32 scope = OSK_FSUB_NO_SCOPE;  // QUST alias
        for (const Subrecord &s : d.subs()) {
            const u32 st = s.type;
            if (st == tag("OBND") && s.size >= 12 && t != tag("GRAS")) {
                OskRecObnd b;
                std::memcpy(&b, s.data, 12);
                const OskRecObnd zero{};
                if (std::memcmp(&b, &zero, 12)) obnd.add(r.form_id, b);
            } else if (st == tag("DEST") && s.size >= 8) {
                dst.health = (s32)rd32(s.data);
                dst.vats_targetable = s.data[5];
                have_dest = true;
            } else if (st == tag("DSTD") && s.size >= 20) {
                OskRecDstrStage g{};
                g.health_pct = s.data[0];
                g.index = s.data[1];
                g.model_damage_stage = s.data[2];
                g.flags = s.data[3];
                g.self_damage = (s32)rd32(s.data + 4);
                g.explosion = form(rd32(s.data + 8), "DSTD.explosion");
                g.debris = form(rd32(s.data + 12), "DSTD.debris");
                g.debris_count = (s32)rd32(s.data + 16);
                stages.push_back(g);
                in_stage = true;
            } else if (st == tag("DSTF")) {
                in_stage = false;  // what follows belongs to the record again
            } else if (st == tag("DMDL")) {
                const std::string m = text(s);
                if (in_stage && !m.empty()) stages.back().model = pool.add(esm::normalize_asset_path(m, "meshes/"));
            } else if (st == tag("MODS") || st == tag("MO2S") || st == tag("MO3S") || st == tag("MO4S") || st == tag("MO5S") ||
                       st == tag("DMDS")) {
                if (st == tag("DMDS") && !in_stage) continue;
                u32 o = 4;
                for (u32 i = 0, n = s.size >= 4 ? rd32(s.data) : 0; i < n && o + 4 <= s.size; i++) {
                    const u32 len = rd32(s.data + o);
                    if (len > s.size || o + 4 + len + 8 > s.size) break;
                    OskRecAltTex a{};
                    a.slot = st;
                    a.stage = st == tag("DMDS") ? (u32)stages.size() - 1 : 0;
                    a.node = pool.add(std::string((const char *)s.data + o + 4, strnlen((const char *)s.data + o + 4, len)));
                    a.texture_set = form(rd32(s.data + o + 4 + len), "alternate texture");
                    a.index = rd32(s.data + o + 8 + len);
                    alt.push_back(a);
                    o += 12 + len;
                }
            } else if (st == tag("CNTO") || st == tag("LVLO")) {
                items++;
            } else if (st == tag("COED") && s.size >= 12 && items) {
                OskRecCoedEntry e{};
                e.index = items - 1;
                e.owner = form(rd32(s.data), "COED.owner");
                const Record *o = lo.winner(e.owner);
                e.global_or_rank = o && o->type == T_NPC ? form(rd32(s.data + 4), "COED.global") : rd32(s.data + 4);
                e.condition = rdf(s.data + 8);
                owners.push_back(e);
            } else if (t == T_QUST && (st == tag("ALST") || st == tag("ALLS")) && s.size >= 4) {
                scope = rd32(s.data) & 0xFFFFu;
            } else if (t == T_QUST && st == tag("ALED")) {
                scope = OSK_FSUB_NO_SCOPE;
            }
            if (ft == fields.end()) continue;
            const auto fs = ft->second.find(st);
            if (fs == ft->second.end()) continue;
            if (t == T_QUST && scope == OSK_FSUB_NO_SCOPE) continue;  // the same tags before the aliases mean something else
            u16 at = 0;
            for (const auto &e : extra) if (e.tag == st && e.scope == scope) at++;
            const size_t first = extra.size();
            bool empty = true;  // null forms and empty strings only
            auto add = [&](u32 v) { extra.push_back({st, (u16)scope, at++, v}); };
            const char *k = fs->second->kinds;
            if (*k == '!') { add(1); empty = false; }
            else if (*k == 's' || *k == 'z' || *k == 'm' || *k == 't') {
                std::string v = *k == 's' ? sink.lstr(r, s) : text(s);
                if (!v.empty() && *k == 'm') v = esm::normalize_asset_path(v, "meshes/");
                if (!v.empty() && *k == 't') v = esm::normalize_asset_path(v, "textures/");
                add(pool.add(v));
                empty = v.empty();
            } else {
                for (u32 o = 0, i = 0; o + width_of(k[i]) <= s.size; ) {
                    const u8 *p = s.data + o;
                    if (k[i] == 'r') { const u32 v = form(rd32(p), fs->second->sub); add(v); empty = empty && !v; }
                    else if (k[i] != '.') {
                        add(k[i] == 'i' || k[i] == 'f' ? rd32(p) : k[i] == 'h' ? (u32)(s32)(s16)rd16(p) : k[i] == 'H' ? rd16(p) : *p);
                        empty = empty && k[i] == 'B' && !*p;
                    }
                    o += width_of(k[i]);
                    if (!k[++i]) i = 0;
                }
            }
            if (empty) extra.resize(first);
        }
        if (have_dest) {
            dst.stages = dstr.list(stages);
            dstr.add(r.form_id, dst);
        }
        if (!alt.empty()) altx.add(r.form_id, {altx.list(alt)});
        if (!owners.empty()) coed.add(r.form_id, {coed.list(owners)});
        if (!extra.empty()) {
            auto &to = t == T_CELL || t == T_REFR || t == T_ACHR ? rsub : fsub;
            to.add(r.form_id, {to.list(extra)});
        }
    }

    const size_t first = out.size();
    counts["PLCD"] = (int)plcd.rows.size();
    counts["DSTR"] = (int)dstr.rows.size();
    counts["OBND"] = (int)obnd.rows.size();
    counts["ALTX"] = (int)altx.rows.size();
    counts["COED"] = (int)coed.rows.size();
    counts["FSUB"] = (int)fsub.rows.size();
    counts["RSUB"] = (int)rsub.rows.size();
    counts["STRX"] = (int)pool.bytes.size();
    out.push_back(plcd.payload("PLCD"));
    out.push_back(dstr.payload("DSTR"));
    out.push_back(obnd.payload("OBND"));
    out.push_back(altx.payload("ALTX"));
    out.push_back(coed.payload("COED"));
    out.push_back(fsub.payload("FSUB"));
    out.push_back(rsub.payload("RSUB"));
    OskRecTableHeader h{};
    h.magic = OSK_RECORDS_MAGIC;
    h.version = OSK_RECORDS_VERSION;
    h.rec_type = tag("STRX");
    h.count = (u32)pool.bytes.size();
    h.row_size = 1;
    h.rows_offset = (u32)align16(sizeof h);
    std::vector<u8> b(align16(h.rows_offset + pool.bytes.size()), 0);
    std::memcpy(b.data(), &h, sizeof h);
    std::memcpy(&b[h.rows_offset], pool.bytes.data(), pool.bytes.size());
    out.push_back(named(h.rec_type, std::move(b)));

    report += "\nrecords v1.8 (subrecord parity):";
    for (size_t i = first; i < out.size(); i++) {
        const u32 t = ((const OskRecTableHeader *)out[i].bytes.data())->rec_type;
        char line[64];
        std::snprintf(line, sizeof line, " %s %d rows %zu bytes;", esm::tag_str(t).c_str(), counts[esm::tag_str(t)], out[i].bytes.size());
        report += line;
    }
    report += "\n";
}

}  // namespace rec
}  // namespace osk
