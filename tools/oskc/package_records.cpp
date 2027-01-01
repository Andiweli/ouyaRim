// AI packages + schedules + door links + weapon attachments. See package_records.h and shared/include/osk/packages.h.
#include "package_records.h"

#include <osk/anim.h>
#include <osk/cell_ext.h>
#include <osk/hash.h>
#include <osk/packages.h>
#include <osk/pak.h>
#include <osk/world.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace osk {
namespace packages {

using esm::Record;
using esm::RecordData;
using esm::Subrecord;
using esm::tag;

namespace {

void appendf(std::string &s, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) s.append(buf, std::min<size_t>((size_t)n, sizeof buf - 1));
}
inline u32 rd32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
inline u16 rd16(const u8 *p) { u16 v; std::memcpy(&v, p, 2); return v; }
inline f32 rdf(const u8 *p) { f32 v; std::memcpy(&v, p, 4); return v; }
size_t align_up(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }
std::string zstr(const Subrecord &s) { return std::string((const char *)s.data, strnlen((const char *)s.data, s.size)); }
u64 rtab_key(u32 fourcc) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0); }
u32 mix(u32 h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16; return h; }

// Same OSKR layout as records_convert / actor_records (kept local, those builders are file-private).
struct TableBuilder {
    u32 type, row_size;
    u16 key_kind = OSK_REC_KEY_FORM_ID;
    std::vector<std::pair<u32, std::vector<u8>>> rows;
    std::vector<u32> lists;
    TableBuilder(u32 t, u32 rs) : type(t), row_size(rs) {}
    OskRecList list(const std::vector<u32> &flat, u32 width) {
        OskRecList l{};
        if (flat.empty()) return l;
        l.count = (u32)(flat.size() / width);
        while (lists.size() % width) lists.push_back(0);
        l.first = (u32)(lists.size() / width);
        lists.insert(lists.end(), flat.begin(), flat.end());
        return l;
    }
    template <typename Row> void add(u32 key, const Row &r) {
        std::vector<u8> b(sizeof(Row));
        std::memcpy(b.data(), &r, sizeof(Row));
        rows.emplace_back(key, std::move(b));
    }
    world::Payload payload(u64 key, const std::string &name) {
        std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        OskRecTableHeader h{};
        h.magic = OSK_RECORDS_MAGIC;
        h.version = OSK_RECORDS_VERSION;
        h.key_kind = key_kind;
        h.rec_type = type;
        h.count = (u32)rows.size();
        h.row_size = row_size;
        size_t off = align_up(sizeof h, 16);
        h.keys_offset = (u32)off;
        off = align_up(off + rows.size() * 4, 16);
        h.rows_offset = (u32)off;
        off = align_up(off + rows.size() * row_size, 16);
        h.lists_offset = (u32)off;
        h.lists_count = (u32)lists.size();
        off = align_up(off + lists.size() * 4, 16);
        world::Payload p;
        p.key = key;
        p.type = OSK_ASSET_RECORDS;
        p.name = name;
        p.bytes.assign(off, 0);
        std::memcpy(p.bytes.data(), &h, sizeof h);
        for (size_t i = 0; i < rows.size(); i++) {
            std::memcpy(p.bytes.data() + h.keys_offset + i * 4, &rows[i].first, 4);
            std::memcpy(p.bytes.data() + h.rows_offset + i * row_size, rows[i].second.data(), row_size);
        }
        if (!lists.empty()) std::memcpy(p.bytes.data() + h.lists_offset, lists.data(), lists.size() * 4);
        return p;
    }
};

struct Pack {
    u32 form = 0;
    std::string edid;
    u32 pkdt_flags = 0;
    u8 type = 0, speed = 0;
    s8 month = -1, dow = -1, hour = -1, minute = 0;
    u8 date = 0;
    s32 duration = 0;
    u32 tmpl = 0;
    u32 quest = 0;
    bool has_loc = false, has_target = false, has_tree = false;
    s32 loc_type = -1, loc_radius = 0;
    u32 loc_form = 0;          // resolved
    s32 target_type = -1;
    u32 target_form = 0;
    std::vector<u32> links;    // keywords of the linked references its inputs name (0 = the plain link)
    std::vector<std::string> procs;  // procedure types of the tree (PNAM after a branch ANAM)
    std::vector<std::array<u32, 4>> conds;
};

int proc_class(const std::vector<std::string> &procs) {
    auto has = [&](const char *n) {
        for (auto &p : procs)
            if (strcasecmp(p.c_str(), n) == 0) return true;
        return false;
    };
    if (has("Sleep")) return OSK_PROC_SLEEP;
    if (has("Eat")) return OSK_PROC_EAT;
    if (has("Sit")) return OSK_PROC_SIT;
    if (has("Sandbox")) return OSK_PROC_SANDBOX;
    if (has("UseIdleMarker")) return OSK_PROC_IDLE_MARKER;
    if (has("Patrol")) return OSK_PROC_PATROL;
    if (has("Wander")) return OSK_PROC_WANDER;
    if (has("Follow") || has("FollowTo")) return OSK_PROC_FOLLOW;
    if (has("Escort")) return OSK_PROC_ESCORT;
    if (has("Travel")) return OSK_PROC_TRAVEL;
    if (has("Wait") || has("HoldPosition") || has("StayAtLocation") || has("KeepAnEyeOn")) return OSK_PROC_WAIT;
    return procs.empty() ? OSK_PROC_NONE : OSK_PROC_OTHER;
}

struct RefPos {
    bool ok = false;
    u32 cell = 0, world = 0;
    f32 pos[3] = {0, 0, 0};
};

}  // namespace

bool convert_packages(const esm::LoadOrder &lo, actors::Result &A, std::vector<std::string> &static_meshes,
                      Stats *stats_out) {
    Stats S;
    std::string &rep = A.report;
    auto ref = [&](const Record &r, u32 local) -> u32 { return local ? lo.resolve(r.plugin, local) : 0; };
    const char *dbg_env = std::getenv("OSK_PACK_DEBUG");  // NPC_ form id (hex): print its schedule resolution

    // ---- pass 1: PACK, NPC_ (packages + inventory), FLST, WEAP, LVLI, and what says who is an archer: CSTY, CLAS ----
    std::unordered_map<u32, Pack> packs;
    struct Npc { u32 tplt = 0; u16 tflags = 0; std::vector<u32> pkid; u32 dplt = 0; std::vector<u32> items; std::string edid;
                 u32 outfit = 0, style = 0, cls = 0, level = 1; };
    std::unordered_map<u32, Npc> npcs;
    std::unordered_map<u32, std::vector<u32>> flst, otft;
    struct Lvli { u8 none = 0, flags = 0; std::vector<std::pair<u32, u32>> entries; };  // entries: level, form
    std::unordered_map<u32, Lvli> lvli;
    std::unordered_map<u32, std::vector<u32>> lvln;        // LVLN: who is on it
    u32 default_list = 0;                                  // DOBJ PLST: the package list of who names none (DefaultMasterPackageList)
    std::unordered_map<u32, std::pair<f32, f32>> style;    // CSTY: how much a melee / a ranged weapon is liked
    std::unordered_map<u32, std::array<u8, 3>> cls;        // CLAS: weights of One-handed, Two-handed, Archery
    struct Weap { std::string model; u8 anim = 0; u16 damage = 0; bool magic = false; };
    std::unordered_map<u32, Weap> weaps;
    std::unordered_map<u32, f32> ammo, bolts, armor;       // AMMO damage (bolts: those without "non-bolt"); ARMO rating
    RecordData d;
    // (LItemWeapon1HIronAndSteelOnly has the light of a room for its third weapon: whoever rolled it had none)
    auto can_carry = [&](u32 form) {
        const Record *r = lo.winner(form);
        RecordData rd;
        if (!r || r->type != tag("LIGH")) return r != nullptr;
        const Subrecord *s = lo.read(*r, rd) ? rd.find(tag("DATA")) : nullptr;
        return s && s->size >= 16 && (rd32(s->data + 12) & 0x2u) != 0;
    };
    for (const Record &r : lo.records()) {
        if (r.deleted() || (lo.winner(r.form_id) != &r && r.type != tag("DOBJ"))) continue;  // (each file's default objects add to the others')
        const u32 t = r.type;
        if (t != tag("PACK") && t != tag("NPC_") && t != tag("FLST") && t != tag("WEAP") && t != tag("LVLI") &&
            t != tag("LVLN") && t != tag("DOBJ") && t != tag("OTFT") && t != tag("CSTY") && t != tag("CLAS") && t != tag("AMMO") && !(t == tag("ARMO") && A.shields.count(r.form_id)))
            continue;
        if (!lo.read(r, d)) continue;
        if (t == tag("PACK")) {
            Pack p;
            p.form = r.form_id;
            p.edid = d.zstring(tag("EDID"));
            int phase = 0;  // 0 data input values, 1 procedure tree (after XNAM), 2 data input names (UNAM after tree)
            bool after_branch = false;
            for (const auto &s : d.subs()) {
                if (s.type == tag("PKDT") && s.size >= 8) {
                    p.pkdt_flags = rd32(s.data);
                    p.type = s.data[4];
                    p.speed = s.data[6];
                } else if (s.type == tag("PSDT") && s.size >= 12) {
                    p.month = (s8)s.data[0];
                    p.dow = (s8)s.data[1];
                    p.date = s.data[2];
                    p.hour = (s8)s.data[3];
                    p.minute = (s8)s.data[4];
                    std::memcpy(&p.duration, s.data + 8, 4);
                } else if (s.type == tag("CTDA") && s.size >= 24 && phase == 0) {
                    u32 fn = rd16(s.data + 8) | ((u32)s.data[0] << 16);
                    p.conds.push_back({fn, rd32(s.data + 12), rd32(s.data + 16), rd32(s.data + 4)});
                } else if (s.type == tag("QNAM") && s.size >= 4 && phase == 0) {
                    p.quest = ref(r, rd32(s.data));
                } else if (s.type == tag("PKCU") && s.size >= 8) {
                    p.tmpl = ref(r, rd32(s.data + 4));
                } else if (s.type == tag("XNAM")) {
                    if (phase == 0) phase = 1;
                } else if (phase == 0 && s.type == tag("PLDT") && s.size >= 12 && !p.has_loc) {
                    p.has_loc = true;
                    p.loc_type = (s32)rd32(s.data);
                    u32 u = rd32(s.data + 4);
                    if (p.loc_type == OSK_PLOC_NEAR_LINKED_REF) p.links.push_back(ref(r, u));
                    p.loc_form = (p.loc_type == OSK_PLOC_NEAR_REF || p.loc_type == OSK_PLOC_IN_CELL || p.loc_type == OSK_PLOC_OBJECT_ID ||
                                  p.loc_type == OSK_PLOC_NEAR_LINKED_REF)
                                     ? ref(r, u) : u;
                    std::memcpy(&p.loc_radius, s.data + 8, 4);
                } else if (phase == 0 && s.type == tag("PTDA") && s.size >= 12 && !p.has_target) {
                    p.has_target = true;
                    p.target_type = (s32)rd32(s.data);
                    u32 u = rd32(s.data + 4);
                    p.target_form = (p.target_type == 0 || p.target_type == 1) ? ref(r, u) : u;
                    if (p.target_type == 3) p.links.push_back(ref(r, u));
                } else if (phase == 0 && ((s.type == tag("PLDT") && s.size >= 12 && rd32(s.data) == OSK_PLOC_NEAR_LINKED_REF) ||
                                          (s.type == tag("PTDA") && s.size >= 12 && rd32(s.data) == 3))) {
                    p.links.push_back(ref(r, rd32(s.data + 4)));
                } else if (phase >= 1 && s.type == tag("ANAM")) {
                    after_branch = true;
                    p.has_tree = true;
                } else if (phase == 1 && s.type == tag("PNAM") && after_branch) {
                    p.procs.push_back(zstr(s));
                    after_branch = false;
                } else if (phase == 1 && s.type == tag("UNAM")) {
                    phase = 2;
                }
            }
            packs[r.form_id] = std::move(p);
        } else if (t == tag("NPC_")) {
            Npc n;
            n.edid = d.zstring(tag("EDID"));
            if (const Subrecord *s = d.find(tag("TPLT")); s && s->size >= 4) n.tplt = ref(r, rd32(s->data));
            if (const Subrecord *s = d.find(tag("ACBS")); s && s->size >= 20) {
                n.tflags = rd16(s->data + 18);
                // PC Level Mult (0x80): the level is a share of the player's, at least the lowest one given
                n.level = std::max<u32>(1, rd16(s->data + (rd32(s->data) & 0x80u ? 10 : 8)));
            }
            if (const Subrecord *s = d.find(tag("DPLT")); s && s->size >= 4) n.dplt = ref(r, rd32(s->data));
            if (const Subrecord *s = d.find(tag("DOFT")); s && s->size >= 4) n.outfit = ref(r, rd32(s->data));
            if (const Subrecord *s = d.find(tag("ZNAM")); s && s->size >= 4) n.style = ref(r, rd32(s->data));
            if (const Subrecord *s = d.find(tag("CNAM")); s && s->size >= 4) n.cls = ref(r, rd32(s->data));
            for (const auto &s : d.subs()) {
                if (s.type == tag("PKID") && s.size >= 4) n.pkid.push_back(ref(r, rd32(s.data)));
                else if (s.type == tag("CNTO") && s.size >= 4) n.items.push_back(ref(r, rd32(s.data)));
            }
            npcs[r.form_id] = std::move(n);
        } else if (t == tag("DOBJ")) {
            if (const Subrecord *s = d.find(tag("DNAM")))
                for (u32 i = 0; i + 8 <= s->size; i += 8)
                    if (rd32(s->data + i) == tag("PLST") && rd32(s->data + i + 4)) default_list = ref(r, rd32(s->data + i + 4));
        } else if (t == tag("LVLN")) {
            for (const auto &s : d.subs())
                if (s.type == tag("LVLO") && s.size >= 8) lvln[r.form_id].push_back(ref(r, rd32(s.data + 4)));
        } else if (t == tag("FLST")) {
            std::vector<u32> v;
            for (const auto &s : d.subs())
                if (s.type == tag("LNAM") && s.size >= 4) v.push_back(ref(r, rd32(s.data)));
            flst[r.form_id] = std::move(v);
        } else if (t == tag("WEAP")) {
            Weap w;
            w.model = d.zstring(tag("MODL"));
            if (!w.model.empty()) w.model = esm::normalize_asset_path(w.model, "meshes/");
            if (const Subrecord *s = d.find(tag("DNAM")); s && s->size >= 1) w.anim = s->data[0];
            if (const Subrecord *s = d.find(tag("DATA")); s && s->size >= 10) w.damage = rd16(s->data + 8);
            w.magic = d.find(tag("EITM")) != nullptr;
            weaps[r.form_id] = std::move(w);
        } else if (t == tag("AMMO")) {
            if (const Subrecord *s = d.find(tag("DATA")); s && s->size >= 12) {
                ammo[r.form_id] = rdf(s->data + 8);
                if (!(s->data[4] & 4)) bolts[r.form_id] = rdf(s->data + 8);
            }
        } else if (t == tag("ARMO")) {
            if (const Subrecord *s = d.find(tag("DNAM")); s && s->size >= 4) armor[r.form_id] = (f32)rd32(s->data) * 0.01f;
        } else if (t == tag("OTFT")) {
            std::vector<u32> v;
            if (const Subrecord *s = d.find(tag("INAM")))
                for (u32 i = 0; i + 4 <= s->size; i += 4) v.push_back(ref(r, rd32(s->data + i)));
            otft[r.form_id] = std::move(v);
        } else if (t == tag("CSTY")) {
            if (const Subrecord *s = d.find(tag("CSGD")); s && s->size >= 24) style[r.form_id] = {rdf(s->data + 12), rdf(s->data + 20)};
        } else if (t == tag("CLAS")) {
            if (const Subrecord *s = d.find(tag("DATA")); s && s->size >= 9) cls[r.form_id] = {s->data[6], s->data[7], s->data[8]};
        } else {
            Lvli l;
            if (const Subrecord *s = d.find(tag("LVLD")); s && s->size >= 1) l.none = s->data[0];
            if (const Subrecord *s = d.find(tag("LVLF")); s && s->size >= 1) l.flags = s->data[0];
            for (const auto &s : d.subs())
                if (s.type == tag("LVLO") && s.size >= 8)
                    if (const u32 f = ref(r, rd32(s.data + 4)); f && can_carry(f)) l.entries.push_back({rd16(s.data), f});
            lvli[r.form_id] = std::move(l);
        }
    }

    // Template resolution: procedure tree, location and target fall back to the template chain.
    for (auto &kv : packs) {
        Pack &p = kv.second;
        if (p.type == 19 || (!p.tmpl && p.has_tree)) S.templates += p.type == 19;
        const Pack *cur = &p;
        for (int depth = 0; depth < 8 && cur; depth++) {
            if (p.procs.empty() && !cur->procs.empty()) p.procs = cur->procs;
            if (!p.has_loc && cur->has_loc) { p.has_loc = true; p.loc_type = cur->loc_type; p.loc_form = cur->loc_form; p.loc_radius = cur->loc_radius; }
            if (p.links.empty() && !cur->links.empty()) p.links = cur->links;
            if (!p.has_target && cur->has_target) { p.has_target = true; p.target_type = cur->target_type; p.target_form = cur->target_form; }
            if (!cur->tmpl) break;
            auto it = packs.find(cur->tmpl);
            cur = it == packs.end() ? nullptr : &it->second;
        }
    }

    // ---- ACHR rows (from the table actors::convert_actors built) ----
    const world::Payload *achr_pl = nullptr;
    for (auto &pl : A.payloads)
        if (pl.key == rtab_key(OSK_FOURCC('A', 'C', 'H', 'R'))) achr_pl = &pl;
    if (!achr_pl) { appendf(rep, "\n== packages (F4) ==\nno ACHR table: skipped\n"); return false; }
    const OskRecTableHeader *ah = (const OskRecTableHeader *)achr_pl->bytes.data();
    const u32 *akeys = (const u32 *)(achr_pl->bytes.data() + ah->keys_offset);
    const OskRecActorRef *arows = (const OskRecActorRef *)(achr_pl->bytes.data() + ah->rows_offset);

    // ---- reference positions (lazy) ----
    std::unordered_map<u32, RefPos> refpos;
    auto ref_pos = [&](u32 form) -> RefPos {
        auto it = refpos.find(form);
        if (it != refpos.end()) return it->second;
        RefPos rp;
        const Record *r = form ? lo.winner(form) : nullptr;
        RecordData rd;
        if (r && (r->type == tag("REFR") || r->type == tag("ACHR")) && lo.read(*r, rd))
            if (const Subrecord *s = rd.find(tag("DATA")); s && s->size >= 12) {
                rp.ok = true;
                for (int i = 0; i < 3; i++) rp.pos[i] = rdf(s->data + 4 * i);
                rp.world = r->parent_world;
                rp.cell = r->parent_world ? 0 : r->parent_cell;
            }
        refpos[form] = rp;
        return rp;
    };
    // Linked refs (XLKR) of an ACHR: (keyword, reference), keyword 0 = the plain link.
    auto linked_refs = [&](u32 achr) {
        std::vector<std::pair<u32, u32>> out;
        const Record *r = lo.winner(achr);
        RecordData rd;
        if (!r || !lo.read(*r, rd)) return out;
        for (const auto &s : rd.subs())
            if (s.type == tag("XLKR") && s.size >= 8) out.emplace_back(ref(*r, rd32(s.data)), ref(*r, rd32(s.data + 4)));
            else if (s.type == tag("XLKR") && s.size >= 4) out.emplace_back(0u, ref(*r, rd32(s.data)));
        return out;
    };
    auto is_actor_ref = [&](u32 form) {
        const Record *r = form ? lo.winner(form) : nullptr;
        return r && r->type == tag("ACHR");
    };
    // CELL info: interior flag + exterior grid.
    struct CellInfo { bool ok = false, interior = false; s32 gx = 0, gy = 0; u32 world = 0; };
    std::unordered_map<u32, CellInfo> cellinfo;
    auto cell_info = [&](u32 form) -> CellInfo {
        auto it = cellinfo.find(form);
        if (it != cellinfo.end()) return it->second;
        CellInfo ci;
        const Record *r = form ? lo.winner(form) : nullptr;
        RecordData rd;
        if (r && r->type == tag("CELL") && lo.read(*r, rd)) {
            ci.ok = true;
            if (const Subrecord *s = rd.find(tag("DATA")); s && s->size >= 1) ci.interior = (s->data[0] & 1) != 0;
            if (const Subrecord *s = rd.find(tag("XCLC")); s && s->size >= 8) { ci.gx = (s32)rd32(s->data); ci.gy = (s32)rd32(s->data + 4); }
            ci.world = r->parent_world;
        }
        cellinfo[form] = ci;
        return ci;
    };

    // ---- door teleports (all XTEL doors; filtered to the cells schedules use below) ----
    struct Door { u32 ref = 0, cell = 0, world = 0, dest = 0; f32 dpos[3], drot[3]; u32 xtel_flags = 0; bool locked = false, minimal = false; };
    std::unordered_set<u32> minimal_doors;  // DOOR FNAM 0x08 "minimal use"
    for (const Record &r : lo.records()) {
        if (r.type != tag("DOOR") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
        const Subrecord *f = d.find(tag("FNAM"));
        if (f && f->size >= 1 && (f->data[0] & 8)) minimal_doors.insert(r.form_id);
    }
    std::unordered_map<u32, Door> doors;
    for (const Record &r : lo.records()) {
        if (r.type != tag("REFR") || lo.winner(r.form_id) != &r || r.deleted()) continue;
        if (!lo.read(r, d)) continue;
        const Subrecord *x = d.find(tag("XTEL"));
        if (!x || x->size < 28) continue;
        Door dr;
        dr.ref = r.form_id;
        dr.world = r.parent_world;
        dr.cell = r.parent_world ? 0 : r.parent_cell;
        dr.dest = ref(r, rd32(x->data));
        for (int i = 0; i < 3; i++) { dr.dpos[i] = rdf(x->data + 4 + 4 * i); dr.drot[i] = rdf(x->data + 16 + 4 * i); }
        if (x->size >= 32) dr.xtel_flags = rd32(x->data + 28);
        dr.locked = d.find(tag("XLOC")) != nullptr;
        const Subrecord *base = d.find(tag("NAME"));
        dr.minimal = base && base->size >= 4 && minimal_doors.count(ref(r, rd32(base->data)));
        doors[r.form_id] = dr;
    }
    // Entry point of an interior cell: the teleport marker of a door leading into it (first by form id).
    std::unordered_map<u32, u32> cell_entry_door;  // interior cell -> door whose XTEL lands there
    for (auto &kv : doors) {
        auto pit = doors.find(kv.second.dest);
        if (pit == doors.end() || pit->second.world) continue;  // destination door must be in an interior
        u32 c = pit->second.cell;
        auto e = cell_entry_door.find(c);
        if (e == cell_entry_door.end() || kv.first < e->second) cell_entry_door[c] = kv.first;
    }

    // ---- per-NPC package lists (TPLT "use AI packages" 0x20, "use default package list" 0x400) ----
    // A template may be a levelled list (every bandit and necromancer rolled there): whom it picks brings his packages. Most of a list
    // have the same; those are taken.
    std::unordered_map<u32, u32> stands_for;  // LVLN -> the one of them
    std::function<std::vector<u32>(u32, u32 *)> npc_packages;
    auto template_of = [&](const Npc &n) -> u32 {
        if (!n.tplt || npcs.count(n.tplt)) return n.tplt;
        if (auto it = stands_for.find(n.tplt); it != stands_for.end()) return it->second;
        stands_for[n.tplt] = 0;  // (a list on itself)
        std::vector<u32> todo{n.tplt}, who;
        std::set<u32> seen;
        for (size_t k = 0; k < todo.size(); k++) {
            const auto it = lvln.find(todo[k]);
            if (it == lvln.end() || !seen.insert(todo[k]).second) continue;
            for (u32 e : it->second) (npcs.count(e) ? who : todo).push_back(e);
        }
        std::map<std::vector<u32>, std::pair<int, u32>> votes;
        u32 best = 0;
        int most = 0;
        for (u32 w : who) {
            u32 used = 0;
            auto &v = votes[npc_packages(w, &used)];
            if (!v.first++) v.second = w;
            if (v.first > most) most = v.first, best = v.second;
        }
        return stands_for[n.tplt] = best;
    };
    npc_packages = [&](u32 npc, u32 *used_npc) {
        std::vector<u32> out;
        const Npc *n = nullptr;
        u32 cur = npc;
        for (int i = 0; i < 8; i++) {
            auto it = npcs.find(cur);
            if (it == npcs.end()) break;
            n = &it->second;
            const u32 t = n->tflags & 0x20 ? template_of(*n) : 0;
            if (!t) break;
            cur = t;
        }
        if (!n) return out;
        *used_npc = cur;
        out = n->pkid;
        const Npc *dn = &npcs[npc];
        for (int i = 0; i < 8 && (dn->tflags & 0x400); i++) {
            const u32 t = template_of(*dn);
            if (!t) break;
            dn = &npcs[t];
        }
        if (const u32 list = dn->dplt ? dn->dplt : default_list)
            for (u32 p : flst[list])
                if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
        return out;
    };

    // ---- ASCH ----
    TableBuilder sched_t(OSK_FOURCC('A', 'S', 'C', 'H'), sizeof(OskRecActorSched));
    std::set<u32> used_packs, used_cells;
    u32 dbg = dbg_env ? (u32)std::strtoul(dbg_env, nullptr, 16) : 0;
    for (u32 i = 0; i < ah->count; i++) {
        const OskRecActorRef &a = arows[i];
        const u32 achr = akeys[i];
        if (!a.npc || !(a.flags & OSK_ACTOR_F_HAS_LOOK)) continue;
        // T-CHARS4: packages come from the placed base NPC (its own PKID, or its "use AI packages" template chain), not
        // from a.npc: a levelled creature placement's a.npc is the creature its traits template picked (for the look),
        // which would drop the placed NPC's own packages (patrols of encounter wolves, draugr ...)
        const u32 pk_npc = npcs.count(a.base) ? a.base : a.npc;
        u32 used_npc = pk_npc;
        std::vector<u32> plist = npc_packages(pk_npc, &used_npc);
        if (plist.empty()) continue;
        std::vector<u32> flat, my_packs, my_cells;
        int my_stay = 0, my_unresolved = 0;
        bool any_loc = false, moves = false;
        const std::vector<std::pair<u32, u32>> lrefs = linked_refs(achr);
        auto linked = [&](u32 keyword) -> u32 {
            for (const auto &l : lrefs) if (l.first == keyword) return l.second;
            return 0;
        };
        // in another place than he was put, or a walk away from it
        auto elsewhere = [&](const RefPos &rp) {
            if (rp.world != a.world || (!rp.world && rp.cell != a.cell)) return true;
            const f32 dx = rp.pos[0] - a.pos[0], dy = rp.pos[1] - a.pos[1];
            return dx * dx + dy * dy > 1024.f * 1024.f;
        };
        for (u32 pf : plist) {
            auto pit = packs.find(pf);
            if (pit == packs.end()) continue;
            const Pack &p = pit->second;
            // (What orbits, a dragon, is flown by its own logic, not sent to a link of his.)
            const bool orbits = std::any_of(p.procs.begin(), p.procs.end(), [](const std::string &n) { return strcasecmp(n.c_str(), "Orbit") == 0; });
            if (orbits && p.loc_type == OSK_PLOC_NEAR_LINKED_REF) continue;
            OskRecSchedEntry e{};
            e.package = pf;
            e.radius = p.loc_radius > 0 ? (f32)p.loc_radius : 512.f;
            RefPos rp;
            switch (p.has_loc ? p.loc_type : -1) {
            case OSK_PLOC_NEAR_REF:
                rp = ref_pos(p.loc_form);
                break;
            case OSK_PLOC_NEAR_EDITOR:
                rp.ok = true;
                std::memcpy(rp.pos, a.pos, sizeof rp.pos);
                rp.world = a.world;
                rp.cell = a.world ? 0 : a.cell;
                break;
            case OSK_PLOC_NEAR_LINKED_REF:
                rp = ref_pos(linked(p.loc_form));
                if (!rp.ok) e.flags |= OSK_SCHED_F_STAY;  // he has no such link: where he is
                break;
            case OSK_PLOC_IN_CELL: {
                CellInfo ci = cell_info(p.loc_form);
                if (ci.ok && !ci.interior) {
                    rp.ok = true;
                    rp.world = ci.world;
                    rp.pos[0] = ((f32)ci.gx + 0.5f) * OSK_CELL_SIZE;
                    rp.pos[1] = ((f32)ci.gy + 0.5f) * OSK_CELL_SIZE;
                    rp.pos[2] = a.pos[2];
                } else if (ci.ok) {
                    if (!a.world && a.cell == p.loc_form) {  // the actor's own cell: its placement
                        rp.ok = true;
                        std::memcpy(rp.pos, a.pos, sizeof rp.pos);
                        rp.cell = a.cell;
                    } else if (auto ed = cell_entry_door.find(p.loc_form); ed != cell_entry_door.end()) {
                        rp.ok = true;
                        std::memcpy(rp.pos, doors[ed->second].dpos, sizeof rp.pos);
                        rp.cell = p.loc_form;
                        e.flags |= OSK_SCHED_F_FROM_DOOR;
                    }
                }
                break;
            }
            case OSK_PLOC_NEAR_CURRENT: case OSK_PLOC_NEAR_SELF: case OSK_PLOC_OBJECT_TYPE: case OSK_PLOC_AT_PACKAGE_LOC:
            case -1:
                e.flags |= OSK_SCHED_F_STAY;
                break;
            case OSK_PLOC_OBJECT_ID:
                rp = ref_pos(p.loc_form);  // usually a base object: stays unresolved -> stay
                if (!rp.ok) e.flags |= OSK_SCHED_F_STAY;
                break;
            default:
                break;  // aliases: unresolved
            }
            if (rp.ok) {
                std::memcpy(e.pos, rp.pos, sizeof e.pos);
                e.cell = rp.cell;
                e.world = rp.world;
                if (e.world) e.flags |= OSK_SCHED_F_EXTERIOR;
                any_loc = true;
                my_cells.push_back(e.world ? 0 : e.cell);
                if (elsewhere(rp)) moves = true;
            } else if (!(e.flags & OSK_SCHED_F_STAY)) {
                my_unresolved++;
                if (dbg == a.npc || dbg == pk_npc) std::fprintf(stderr, "  [unresolved] %08X %s loc %d %08X\n", pf, p.edid.c_str(), p.loc_type, p.loc_form);
                continue;  // unresolved location (alias, missing ref): the runtime cannot run it
            } else {
                my_stay++;
            }
            // A post the package names through a link instead of its location (AmbushPatrolLinkedRef...'s start, the linked reference
            // DefaultMasterPackage's tree walks to): the tree says at run time whether he goes there. Fort Snowhawk's garrison stands in rows
            // before the gate and is sent to its walls and rooms by nothing else.
            if (!orbits && ((e.flags & OSK_SCHED_F_STAY) || p.loc_type == OSK_PLOC_NEAR_EDITOR || p.loc_type == OSK_PLOC_NEAR_LINKED_REF))
                for (u32 kw : p.links) {
                    const u32 to = linked(kw);
                    if (!to || is_actor_ref(to)) continue;
                    const RefPos at = ref_pos(to);
                    if (!at.ok || !elsewhere(at)) continue;
                    e.flags |= OSK_SCHED_F_TREE;
                    any_loc = moves = true;
                    my_cells.push_back(at.world ? 0 : at.cell);
                    break;
                }
            my_packs.push_back(pf);
            const u32 *w = (const u32 *)&e;
            flat.insert(flat.end(), w, w + 8);
            if (dbg == a.npc || dbg == pk_npc)
                std::fprintf(stderr, "ACHR %08X npc %08X(%s) pack %08X %-40s proc %d hour %d dur %d dow %d loc %d %08X -> cell %08X world %X (%.0f %.0f %.0f) r %.0f fl %x conds %zu quest %08X\n",
                             achr, a.npc, npcs[a.npc].edid.c_str(), pf, p.edid.c_str(), proc_class(p.procs), p.hour, p.duration, p.dow,
                             p.loc_type, p.loc_form, e.cell, e.world, e.pos[0], e.pos[1], e.pos[2], e.radius, e.flags, p.conds.size(), p.quest);
        }
        // Who only stands at his spot (a posted guard, the mannequins of the player's homes) needs his package too: without one he strolls about.
        bool stands = false;
        for (u32 pf : plist) {
            auto pit = packs.find(pf);
            if (pit == packs.end()) continue;
            const Pack &p = pit->second;
            const bool always = p.conds.empty() && p.month < 0 && p.dow < 0 && !p.date && (p.hour < 0 || p.duration >= 1440);
            if (!always) continue;
            const int pc = proc_class(p.procs), lt = p.has_loc ? p.loc_type : -1;
            stands = (pc == OSK_PROC_TRAVEL || pc == OSK_PROC_WAIT) && std::find(my_packs.begin(), my_packs.end(), pf) != my_packs.end() &&
                     (lt == OSK_PLOC_NEAR_EDITOR || lt == OSK_PLOC_NEAR_LINKED_REF || lt == OSK_PLOC_NEAR_SELF || lt == OSK_PLOC_NEAR_CURRENT);
            break;
        }
        if ((!any_loc || !moves) && !stands) continue;  // actors whose packages all stay near the placement: wander covers them
        used_packs.insert(my_packs.begin(), my_packs.end());
        used_cells.insert(my_cells.begin(), my_cells.end());
        S.sched_entries += (int)my_packs.size();
        S.entries_stay += my_stay;
        S.entries_unresolved += my_unresolved;
        OskRecActorSched row{};
        row.npc = used_npc;
        row.flags = moves ? OSK_ASCH_F_MOVES : 0;
        row.entries = sched_t.list(flat, 8);
        sched_t.add(achr, row);
        used_cells.insert(a.world ? 0 : a.cell);
        S.sched_actors++;
        S.sched_moving += moves;
    }
    used_cells.erase(0);

    // ---- PACK rows (only packages some schedule uses; template-resolved) ----
    TableBuilder pack_t(OSK_FOURCC('P', 'A', 'C', 'K'), sizeof(OskRecPackage));
    for (u32 pf : used_packs) {
        const Pack &p = packs[pf];
        OskRecPackage r{};
        r.proc = (u8)proc_class(p.procs);
        r.loc_type = p.has_loc ? (u8)p.loc_type : (u8)OSK_PLOC_NONE;
        r.speed = p.speed;
        r.month = p.month;
        r.day_of_week = p.dow;
        r.date = p.date;
        r.hour = p.hour;
        r.minute = p.minute;
        r.duration = p.duration;
        r.loc_form = p.loc_form;
        r.loc_radius = p.loc_radius;
        r.target_form = p.target_form;
        r.target_type = p.has_target ? p.target_type : -1;
        r.template_form = p.tmpl;
        r.pkdt_flags = p.pkdt_flags;
        if (!p.conds.empty()) r.flags |= OSK_PACKF_CONDITIONS;
        for (auto &c : p.conds) {  // GetQuestRunning / GetStage / GetStageDone: no quest runs at game start
            u32 fn = c[0] & 0xFFFF;
            if (fn == 56 || fn == 58 || fn == 59) r.flags |= OSK_PACKF_COND_STATIC_FALSE;
        }
        if (p.quest) r.flags |= OSK_PACKF_QUEST;
        if (p.tmpl) r.flags |= OSK_PACKF_TEMPLATE;
        if (p.type == 19) r.flags |= OSK_PACKF_IS_TEMPLATE;
        if (p.loc_type == OSK_PLOC_ALIAS_REF || p.loc_type == OSK_PLOC_ALIAS_LOC || p.target_type == 4) r.flags |= OSK_PACKF_ALIAS;
        std::vector<u32> cf;
        for (auto &c : p.conds) cf.insert(cf.end(), c.begin(), c.end());
        r.conditions = pack_t.list(cf, 4);
        pack_t.add(pf, r);
        S.packs++;
        S.proc_count[r.proc]++;
        S.with_conditions += !p.conds.empty();
        S.quest_owned += p.quest != 0;
        S.alias += (r.flags & OSK_PACKF_ALIAS) != 0;
        S.static_false += (r.flags & OSK_PACKF_COND_STATIC_FALSE) != 0;
    }

    // ---- ADOR: doors with either side in a schedule cell, plus their partners ----
    TableBuilder door_t(OSK_FOURCC('A', 'D', 'O', 'R'), sizeof(OskDoorLink));
    std::set<u32> door_set;
    for (auto &kv : doors) {
        const Door &dr = kv.second;
        auto pit = doors.find(dr.dest);
        if (pit == doors.end()) continue;
        bool src_used = !dr.world && used_cells.count(dr.cell);
        bool dst_used = !pit->second.world && used_cells.count(pit->second.cell);
        if (src_used || dst_used) { door_set.insert(kv.first); door_set.insert(dr.dest); }
    }
    for (u32 df : door_set) {
        const Door &dr = doors[df];
        auto pit = doors.find(dr.dest);
        OskDoorLink l{};
        l.ref_form_id = df;
        l.ref_index = 0xFFFF;
        l.dest_door_form_id = dr.dest;
        if (pit == doors.end()) {
            l.flags |= OSK_DOORLINK_DEST_UNRESOLVED;
        } else {
            const Door &pd = pit->second;
            l.dest_world_form_id = pd.world;
            l.dest_cell_form_id = pd.world ? lo.winner(pd.ref)->parent_cell : pd.cell;
            if (!pd.world) {
                l.flags |= OSK_DOORLINK_DEST_INTERIOR;
                l.dest_cell_key = osk_synth_key(OSK_ASSET_CELL, 0, pd.cell, 0);
            } else {
                l.dest_grid_x = (s16)std::floor(dr.dpos[0] / OSK_CELL_SIZE);
                l.dest_grid_y = (s16)std::floor(dr.dpos[1] / OSK_CELL_SIZE);
                l.dest_cell_key = osk_synth_key(OSK_ASSET_CELL, pd.world, (u32)(s32)l.dest_grid_x, (u32)(s32)l.dest_grid_y);
                l.flags |= OSK_DOORLINK_DEST_PERSISTENT_CELL;
            }
        }
        if (dr.xtel_flags & 1) l.flags |= OSK_DOORLINK_NO_ALARM;
        if (dr.locked) l.flags |= OSK_DOORLINK_LOCKED;
        if (dr.minimal) l.flags |= OSK_DOORLINK_MINIMAL_USE;
        std::memcpy(l.dest_pos, dr.dpos, sizeof l.dest_pos);
        std::memcpy(l.dest_rot, dr.drot, sizeof l.dest_rot);
        door_t.add(df, l);
        S.doors++;
    }

    // ---- ATTA: one sheathed weapon per placed NPC look ----
    TableBuilder att_t(OSK_FOURCC('A', 'T', 'T', 'A'), sizeof(OskRecList));
    std::set<std::string> att_meshes;
    std::unordered_set<u32> att_done;
    auto bone_for = [](u8 anim) -> const char * {
        switch (anim) {
        case 1: return "WeaponSword";
        case 2: return "WeaponDagger";
        case 3: return "WeaponAxe";
        case 4: return "WeaponMace";
        case 5: case 6: return "WeaponBack";
        case 7: return "WeaponBow";
        case 9: return "WeaponBow";
        default: return nullptr;  // hand-to-hand, staff (in the hand or not there: no sheath node)
        }
    };
    auto is_staff = [](const Weap &w) { return w.anim == 8 && w.magic && !w.model.empty(); };
    // What an item or levelled list gives (the rules of engine/inventory/loot.c, rolled once and for good): "use all"
    // (0x4) gives every entry up to the level, others one of them, of the highest level only without 0x1.
    std::function<void(u32, u32, u32, int, std::vector<u32> &)> give = [&](u32 form, u32 seed, u32 level, int depth, std::vector<u32> &to) {
        auto it = lvli.find(form);
        if (it == lvli.end()) { to.push_back(form); return; }
        const Lvli &l = it->second;
        if (depth >= 8 || (l.none && mix(seed ^ form) % 100u < l.none)) return;
        u32 top = 0;
        for (auto &e : l.entries) if (e.first <= level) top = std::max(top, e.first);
        std::vector<u32> can;
        for (auto &e : l.entries) if (e.first <= level && ((l.flags & 0x5) || e.first == top)) can.push_back(e.second);
        if (can.empty()) return;
        if (l.flags & 0x4) for (u32 f : can) give(f, seed, level, depth + 1, to);
        else give(can[mix(seed + (u32)depth * 977u) % can.size()], seed, level, depth + 1, to);
    };
    // Every weapon an inventory may turn out to have, at any level: who loots it off the body holds it, so its model has to
    // be there (a weapon no list names and no place shows is in no other pak).
    std::unordered_set<u32> loot_seen;
    std::function<void(u32)> loot_meshes = [&](u32 form) {
        if (!loot_seen.insert(form).second) return;
        if (auto it = lvli.find(form); it != lvli.end()) for (auto &e : it->second.entries) loot_meshes(e.second);
        else if (auto w = weaps.find(form); w != weaps.end() && !w->second.model.empty() && (bone_for(w->second.anim) || is_staff(w->second))) att_meshes.insert(w->second.model);
        else if (auto sh = A.shields.find(form); sh != A.shields.end()) att_meshes.insert(sh->second);
    };
    // The weapon someone fights with. Inventory, combat style and class may come from an NPC_ a levelled list picked: most
    // bandits, soldiers, guards and forsworn are a placeholder in front of one.
    struct Held { u32 weapon = 0, shield = 0, ammo = 0, staff = 0; };
    auto held_by = [&](u32 npc) -> Held {
        auto own = npcs.find(npc);
        if (own == npcs.end()) return {};
        auto pi = A.look_parts.find(npc);
        // (one who looks like somebody else has no look of its own: its templates are followed here)
        auto from = [&](u16 bit) {
            u32 f = npc;
            for (int k = 0; k < 8; k++) {
                auto it = npcs.find(f);
                if (it == npcs.end() || !(it->second.tflags & bit) || !it->second.tplt) break;
                f = it->second.tplt;
            }
            return f;
        };
        const actors::LookParts parts = pi != A.look_parts.end() ? pi->second : actors::LookParts{from(0x100), from(0x10), from(0x2)};
        if (!npcs.count(parts.inventory)) return {};  // a levelled list: dressed at run time
        auto part = [&](u32 f) -> const Npc & { auto it = npcs.find(f); return it == npcs.end() ? own->second : it->second; };
        const Npc &inv = part(parts.inventory);
        for (u32 f : inv.items) loot_meshes(f);
        // the bow first: the combat style says so; when it does not care, an archer's class does
        f32 melee = 1.f, ranged = 1.f;
        if (auto s = style.find(part(parts.ai).style); s != style.end()) melee = s->second.first, ranged = s->second.second;
        if (melee == ranged)
            if (auto c = cls.find(part(parts.stats).cls); c != cls.end() && c->second[2] >= c->second[0] && c->second[2] > c->second[1])
                ranged += 1.f;
        // the level the game fights at (osk_quest_stats_npc: the templates up to a levelled list)
        const Npc *st = &own->second;
        for (int k = 0; k < 8 && (st->tflags & 0x2) && st->tplt; k++) {
            auto it = npcs.find(st->tplt);
            if (it == npcs.end()) break;
            st = &it->second;
        }
        u32 staff = 0;
        for (u32 level : {st->level, std::max(st->level, inv.level)}) {  // (lists that start at the picked one's level)
            std::vector<u32> items;
            for (u32 f : inv.items) give(f, npc, level, 0, items);
            if (auto o = otft.find(inv.outfit); o != otft.end()) for (u32 f : o->second) give(f, npc, level, 0, items);
            u32 best[2] = {0, 0};  // melee, ranged: the one that hurts most, the first of equals
            for (u32 f : items) {
                auto w = weaps.find(f);
                if (w != weaps.end() && !staff && is_staff(w->second)) staff = f;
                if (w == weaps.end() || w->second.model.empty() || !bone_for(w->second.anim)) continue;
                u32 &b = best[w->second.anim == 7 || w->second.anim == 9];
                if (!b || w->second.damage > weaps[b].damage) b = f;
            }
            const int bow = ranged > melee;
            Held h;
            h.weapon = best[bow] ? best[bow] : best[!bow];
            if (!h.weapon) continue;
            h.staff = staff;
            // a shield goes with a one-handed weapon, arrows or bolts with a bow; the best of each, the first of equals
            const u8 a = weaps[h.weapon].anim;
            const std::unordered_map<u32, f32> *with = a >= 1 && a <= 4 ? &armor : a == 7 ? &ammo : a == 9 ? &bolts : nullptr;
            u32 &to = with == &armor ? h.shield : h.ammo;
            f32 top = 0.f;
            if (with)
                for (u32 f : items)
                    if (auto it = with->find(f); it != with->end() && (!to || it->second > top)) to = f, top = it->second;
            return h;
        }
        return {0, 0, 0, staff};
    };
    std::vector<u32> armed;
    for (u32 i = 0; i < ah->count; i++)
        if (arows[i].npc && (arows[i].flags & OSK_ACTOR_F_HAS_LOOK)) armed.push_back(arows[i].npc);
    for (auto &pl : A.payloads) {  // and the people only scripts make
        if (pl.key != rtab_key(OSK_FOURCC('N', 'P', 'C', 'A'))) continue;
        const OskRecTableHeader *nh = (const OskRecTableHeader *)pl.bytes.data();
        const u32 *keys = (const u32 *)(pl.bytes.data() + nh->keys_offset);
        armed.insert(armed.end(), keys, keys + nh->count);
    }
    auto add_held = [&](u32 npc, u32 look, const Held &held) {  // look: whose outfit it wears
        const u32 best = held.weapon;
        std::vector<u32> flat;
        if (best) {
            const Weap &w = weaps[best];
            u64 k = osk_path_key(w.model.c_str());
            flat = {(u32)k, (u32)(k >> 32), osk_anim_name_hash(bone_for(w.anim)), best};
            att_meshes.insert(w.model);
        }
        // the shield of the inventory (an outfit's is in the look)
        if (held.shield && !(A.look_slots[look] & 0x200u)) {
            const std::string &m = A.shields[held.shield];
            const u64 sk = osk_path_key(m.c_str());
            flat.insert(flat.end(), {(u32)sk, (u32)(sk >> 32), osk_anim_name_hash("SHIELD"), held.shield});
            att_meshes.insert(m);
            S.attach_shields++;
        }
        if (held.ammo) flat.insert(flat.end(), {0u, 0u, 0u, held.ammo});  // what the bow shoots: nothing to see
        if (held.staff) {  // no node to hang from: in the hand while it is used
            const std::string &m = weaps[held.staff].model;
            const u64 sk = osk_path_key(m.c_str());
            flat.insert(flat.end(), {(u32)sk, (u32)(sk >> 32), 0u, held.staff});
            att_meshes.insert(m);
            S.attach_staffs++;
        }
        att_t.add(npc, att_t.list(flat, 4));
        S.attach_npcs++;
    };
    for (u32 npc : armed) {
        if (!att_done.insert(npc).second) continue;
        if (npc == 0x000AA7D6u) {  // Helgen's headsman: his axe comes with his clips (ANIO) in the game
            // issue #4: ANIO AnimObjectExecutionerAxe's own model: the same axe (vertex for vertex as
            // weapons/executioner/executioneraxe.nif) plus BloodFx, its blood after the chop (SLSF2 Weapon_Blood)
            const char *axe = "meshes/animobjects/animobjectexecutioneraxeroot.nif";
            u64 k = osk_path_key(axe);
            std::vector<u32> flat = {(u32)k, (u32)(k >> 32), osk_anim_name_hash("AnimObjectR"), 0xBE25Eu};
            att_t.add(npc, att_t.list(flat, 4));
            att_meshes.insert(axe);
            S.attach_npcs++;
            continue;
        }
        const Held held = held_by(npc);
        if (held.weapon || held.staff) add_held(npc, npc, held);
    }
    // People who look like another NPC_ and carry their own things (dragon priests with a staff): a row under their own form
    // where it differs from the other's; an empty one where they carry nothing to fight with.
    std::map<u32, u32> like;
    for (const auto &kv : npcs)
        if ((kv.second.tflags & 1) && !(kv.second.tflags & 0x100) && kv.second.tplt && !att_done.count(kv.first)) like[kv.first] = 0;
    for (u32 i = 0; i < ah->count; i++)
        if (arows[i].base != arows[i].npc && like.count(arows[i].base)) like[arows[i].base] = arows[i].npc;
    for (auto &kv : like) {
        u32 look = kv.second ? kv.second : kv.first;
        for (int k = 0; !kv.second && k < 8 && npcs.count(look) && (npcs[look].tflags & 1) && npcs[look].tplt; k++) look = npcs[look].tplt;
        if (!npcs.count(look)) continue;  // looks picked from a levelled list
        const Held own = held_by(kv.first), its = held_by(look);
        if (own.weapon == its.weapon && own.shield == its.shield && own.ammo == its.ammo && own.staff == its.staff) continue;
        add_held(kv.first, look, own);
        S.attach_own++;
    }
    for (u32 npc : A.gear) {  // what the game may give the people it picks from levelled lists
        auto n = npcs.find(npc);
        if (n == npcs.end()) continue;
        for (u32 f : n->second.items) loot_meshes(f);
        if (auto o = otft.find(n->second.outfit); o != otft.end()) for (u32 f : o->second) loot_meshes(f);
    }
    att_meshes.insert(A.worn_static.begin(), A.worn_static.end());
    {   // NPCA shields (biped slot 0x200 without body 0x4): static NIFs drawn rigidly on the SHIELD node
        std::unordered_map<u64, const std::string *> by_key;
        for (const auto &m : A.meshes_needed) by_key[osk_path_key(m.c_str())] = &m;
        for (auto &pl : A.payloads) {
            if (pl.key != rtab_key(OSK_FOURCC('N', 'P', 'C', 'A'))) continue;
            const OskRecTableHeader *nh = (const OskRecTableHeader *)pl.bytes.data();
            const u32 *lists = (const u32 *)(pl.bytes.data() + nh->lists_offset);
            for (u32 i = 0; i < nh->count; i++) {
                const OskRecNpcLook *row = (const OskRecNpcLook *)(pl.bytes.data() + nh->rows_offset + (size_t)i * nh->row_size);
                for (u32 k = 0; k < row->meshes.count; k++) {
                    const u32 *e = lists + (size_t)(row->meshes.first + k) * 4;
                    if (!osk_look_is_shield(e[2])) continue;
                    auto it = by_key.find((u64)e[0] | ((u64)e[1] << 32));
                    if (it != by_key.end()) att_meshes.insert(*it->second);
                }
            }
        }
    }
    S.attach_meshes = (int)att_meshes.size();
    static_meshes.assign(att_meshes.begin(), att_meshes.end());

    A.payloads.push_back(pack_t.payload(rtab_key(OSK_FOURCC('P', 'A', 'C', 'K')), "records:PACK"));
    A.payloads.push_back(sched_t.payload(rtab_key(OSK_FOURCC('A', 'S', 'C', 'H')), "records:ASCH"));
    A.payloads.push_back(door_t.payload(rtab_key(OSK_FOURCC('A', 'D', 'O', 'R')), "records:ADOR"));
    A.payloads.push_back(att_t.payload(rtab_key(OSK_FOURCC('A', 'T', 'T', 'A')), "records:ATTA"));

    static const char *kProc[] = {"none", "sandbox", "travel", "sleep", "eat", "sit", "idle marker", "patrol", "wander",
                                  "follow", "escort", "wait", "other"};
    appendf(rep, "\n== packages (F4) ==\n");
    appendf(rep, "PACK: %d used by schedules (%d with conditions, %d of them quest-stage/running = false at start, %d quest-owned, "
            "%d alias); classes:", S.packs, S.with_conditions, S.static_false, S.quest_owned, S.alias);
    for (int i = 0; i < 13; i++)
        if (S.proc_count[i]) appendf(rep, " %s %d", kProc[i], S.proc_count[i]);
    {
        std::map<u32, int> fh;
        for (u32 pf : used_packs)
            for (auto &c : packs[pf].conds) fh[c[0] & 0xFFFF]++;
        std::vector<std::pair<int, u32>> v;
        for (auto &kv : fh) v.push_back({kv.second, kv.first});
        std::sort(v.rbegin(), v.rend());
        appendf(rep, "\ncondition functions (index:count):");
        for (size_t i = 0; i < v.size() && i < 24; i++) appendf(rep, " %u:%d", v[i].second, v[i].first);
    }
    appendf(rep, "\nASCH: %d scheduled actors (%d move between cells or > 1024 u), %d entries (%d stay), %d unresolved entries dropped\n",
            S.sched_actors, S.sched_moving, S.sched_entries, S.entries_stay, S.entries_unresolved);
    appendf(rep, "ADOR: %d door links (cells used by schedules: %zu); XTEL doors in load order %zu\n", S.doors, used_cells.size(), doors.size());
    appendf(rep, "ATTA: %d NPC looks with a sheathed weapon (%d of people who look like another NPC_; %d also with a shield of their inventory, %d with a staff); %d static attachment meshes (weapons + NPCA shields) -> "
            "actors_static_needed.txt\n", S.attach_npcs, S.attach_own, S.attach_shields, S.attach_staffs, S.attach_meshes);
    if (stats_out) *stats_out = S;
    return true;
}

}  // namespace packages
}  // namespace osk
