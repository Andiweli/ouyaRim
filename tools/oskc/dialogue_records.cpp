// Conditions, dialogue, scenes, story manager. See dialogue_records.h and shared/include/osk/records_dialogue.h.
#include "dialogue_records.h"

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/records_dialogue.h>
#include <osk/records_quest.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace osk {
namespace rec {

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
std::string lower(std::string s) {
    for (auto &c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}

struct Pool {  // string pool, offset 0 = ""
    std::vector<u8> bytes{0};
    std::unordered_map<std::string, u32> idx;
    u32 add(const std::string &s) {
        if (s.empty()) return 0;
        auto it = idx.find(s);
        if (it != idx.end()) return it->second;
        u32 off = (u32)bytes.size();
        bytes.insert(bytes.end(), s.begin(), s.end());
        bytes.push_back(0);
        idx.emplace(s, off);
        return off;
    }
};

struct TableB {  // same layout as quest_records.cpp / records_convert.cpp
    u32 type, row_size;
    std::vector<std::pair<u32, std::vector<u8>>> rows;
    std::vector<u32> lists;
    std::unordered_set<u32> keys;
    TableB(u32 t, u32 rs) : type(t), row_size(rs) {}
    OskRecList list(const std::vector<u32> &flat, u32 width) {
        OskRecList l{};
        if (flat.empty()) return l;
        l.count = (u32)(flat.size() / width);
        while (lists.size() % width) lists.push_back(0);
        l.first = (u32)(lists.size() / width);
        lists.insert(lists.end(), flat.begin(), flat.end());
        return l;
    }
    template <typename Row> bool add(u32 key, const Row &r) {
        if (!keys.insert(key).second) return false;
        std::vector<u8> b(sizeof(Row));
        std::memcpy(b.data(), &r, sizeof(Row));
        rows.emplace_back(key, std::move(b));
        return true;
    }
    world::Payload payload(const char *name) {
        std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        OskRecTableHeader h{};
        h.magic = OSK_RECORDS_MAGIC;
        h.version = OSK_RECORDS_VERSION;
        h.key_kind = OSK_REC_KEY_FORM_ID;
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
        p.bytes.assign(off, 0);
        std::memcpy(p.bytes.data(), &h, sizeof h);
        for (size_t i = 0; i < rows.size(); i++) {
            std::memcpy(p.bytes.data() + h.keys_offset + i * 4, &rows[i].first, 4);
            std::memcpy(p.bytes.data() + h.rows_offset + i * row_size, rows[i].second.data(), row_size);
        }
        if (!lists.empty()) std::memcpy(p.bytes.data() + h.lists_offset, lists.data(), lists.size() * 4);
        p.key = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, type, 0);
        p.type = OSK_ASSET_RECORDS;
        p.name = name;
        return p;
    }
};

world::Payload pool_payload(u32 fourcc, const std::vector<u8> &bytes, u32 count, u32 row_size, const char *name) {
    OskRecTableHeader h{};
    h.magic = OSK_RECORDS_MAGIC;
    h.version = OSK_RECORDS_VERSION;
    h.rec_type = fourcc;
    h.count = count;
    h.row_size = row_size;
    h.rows_offset = (u32)align_up(sizeof h, 16);
    world::Payload p;
    p.bytes.assign(align_up(h.rows_offset + bytes.size(), 16), 0);
    std::memcpy(p.bytes.data(), &h, sizeof h);
    if (!bytes.empty()) std::memcpy(p.bytes.data() + h.rows_offset, bytes.data(), bytes.size());
    p.key = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0);
    p.type = OSK_ASSET_RECORDS;
    p.name = name;
    return p;
}

// Parameter kinds of the functions the runtime evaluates. 'F' form (always resolved), 'R' reference (alias id when
// the condition uses aliases), 'I' int, 'A' ref alias id, 'L' location alias id, '-' unused.
struct FuncInfo { u16 index; const char *name; char p1, p2; };
const FuncInfo kFuncs[] = {
    {1, "GetDistance", 'R', '-'}, {5, "GetLocked", '-', '-'}, {14, "GetActorValue", 'I', '-'},
    {18, "GetCurrentTime", '-', '-'}, {32, "GetInSameCell", 'R', '-'}, {35, "GetDisabled", '-', '-'},
    {45, "GetDetected", 'R', '-'}, {46, "GetDead", '-', '-'}, {47, "GetItemCount", 'F', '-'}, {48, "GetGold", '-', '-'},
    {49, "GetSleeping", '-', '-'}, {50, "GetTalkedToPC", '-', '-'}, {56, "GetQuestRunning", 'F', '-'},
    {58, "GetStage", 'F', '-'}, {59, "GetStageDone", 'F', 'I'}, {60, "GetFactionRankDifference", 'F', 'R'},
    {66, "GetShouldAttack", 'R', '-'}, {67, "GetInCell", 'F', '-'}, {68, "GetIsClass", 'F', '-'}, {69, "GetIsRace", 'F', '-'},
    {70, "GetIsSex", 'I', '-'}, {71, "GetInFaction", 'F', '-'}, {72, "GetIsID", 'F', '-'}, {73, "GetFactionRank", 'F', '-'},
    {74, "GetGlobalValue", 'F', '-'}, {77, "GetRandomPercent", '-', '-'}, {79, "GetQuestVariable", 'F', 'I'},
    {80, "GetLevel", '-', '-'}, {84, "GetDeadCount", 'F', '-'}, {122, "GetCrime", 'R', 'I'},
    {129, "GetPCIsClass", 'F', '-'}, {130, "GetPCIsRace", 'F', '-'}, {131, "GetPCIsSex", 'I', '-'},
    {132, "GetPCInFaction", 'F', '-'}, {136, "GetIsReference", 'R', '-'}, {141, "IsTalking", '-', '-'},
    {149, "GetIsCurrentWeather", 'F', '-'}, {161, "GetIsCurrentPackage", 'F', '-'},
    {170, "GetDayOfWeek", '-', '-'}, {172, "GetTalkedToPCParam", 'R', '-'}, {182, "GetEquipped", 'F', '-'},
    {214, "HasMagicEffect", 'F', '-'}, {223, "IsSpellTarget", 'F', '-'}, {230, "GetInCellParam", 'F', 'R'}, {246, "GetIsUsedItem", 'F', '-'},
    {248, "IsScenePlaying", 'F', '-'}, {249, "IsInDialogueWithPlayer", '-', '-'}, {250, "GetLocationCleared", 'F', '-'},
    {264, "HasSpell", 'F', '-'}, {277, "GetBaseActorValue", 'I', '-'}, {289, "IsInCombat", '-', '-'},
    {300, "IsInInterior", '-', '-'}, {310, "GetInWorldspace", 'F', '-'}, {354, "IsEssential", '-', '-'},
    {359, "GetInCurrentLoc", 'F', '-'}, {360, "GetInCurrentLocAlias", 'L', '-'}, {362, "HasLinkedRef", 'F', '-'},
    {365, "IsChild", '-', '-'}, {372, "IsInList", 'F', '-'},
    {375, "GetCrimeGoldViolent", 'F', '-'}, {376, "GetCrimeGoldNonviolent", 'F', '-'},
    {403, "GetRelationshipRank", 'R', '-'}, {408, "IsKiller", 'R', '-'}, {414, "Exists", 'R', '-'},
    {426, "GetIsVoiceType", 'F', '-'}, {444, "GetInCurrentLocFormList", 'F', '-'},
    {448, "HasPerk", 'F', '-'}, {449, "GetFactionRelation", 'R', '-'}, {453, "GetPlayerTeammate", '-', '-'},
    {459, "GetCrimeGold", 'F', '-'}, {497, "CanPayCrimeGold", 'F', '-'}, {513, "IsCombatTarget", 'R', '-'},
    {560, "HasKeyword", 'F', '-'}, {562, "LocationHasKeyword", 'F', '-'}, {565, "GetIsEditorLocation", 'F', '-'},
    {566, "GetIsAliasRef", 'A', '-'}, {567, "GetIsEditorLocAlias", 'L', '-'}, {576, "GetEventData", 'I', 'F'},
    {579, "GetEquippedShout", 'F', '-'}, {590, "IsInScene", '-', '-'},
    {591, "GetRefTypeDeadCount", 'F', 'F'}, {592, "GetRefTypeAliveCount", 'F', 'F'},
    {596, "SpellHasKeyword", 'F', '-'}, {598, "GetLocationAliasCleared", 'L', '-'},
    {600, "GetLocAliasRefTypeDeadCount", 'L', 'F'}, {601, "GetLocAliasRefTypeAliveCount", 'L', 'F'},
    {603, "IsInSameCurrentLocAsRef", 'R', 'F'}, {604, "IsInSameCurrentLocAsRefAlias", 'A', 'F'},
    {605, "LocAliasIsLocation", 'L', 'F'}, {610, "LocAliasHasKeyword", 'L', 'F'},
    {543, "GetQuestCompleted", 'F', '-'}, {550, "IsSceneActionComplete", 'F', 'I'}, {561, "HasRefType", 'F', '-'},
    {563, "LocationHasRefType", 'F', '-'}, {606, "GetKeywordDataForLocation", 'F', 'F'},
    {181, "HasSameEditorLocAsRefAlias", 'A', 'F'}, {624, "GetInContainer", 'R', '-'},
    {629, "GetVMQuestVariable", 'F', '-'}, {630, "GetVMScriptVariable", 'R', '-'},
    {650, "IsLinkedTo", 'R', 'F'}, {651, "GetKeywordDataForCurrentLocation", 'F', '-'},
    {652, "GetInSharedCrimeFaction", 'R', '-'}, {672, "IsCurrentSpell", 'F', 'I'},
    {673, "SpellHasCastingPerk", 'F', '-'}, {681, "HasAssociationType", 'R', 'F'},
    {682, "HasFamilyRelationship", 'R', '-'}, {684, "HasParentRelationship", 'R', '-'},
    {699, "HasMagicEffectKeyword", 'F', '-'}, {707, "GetCombatTargetHasKeyword", 'F', '-'},
    {719, "WornHasKeyword", 'F', '-'}, {726, "EPAlchemyEffectHasKeyword", 'F', '-'},
    {728, "EPMagic_SpellHasKeyword", 'F', '-'}, {731, "IsAttackType", 'F', '-'},
    {741, "HasAssociationTypeAny", 'F', '-'},
};
const FuncInfo *func_info(u16 f) {
    for (const auto &x : kFuncs) if (x.index == f) return &x;
    return nullptr;
}

enum Ctx { CX_ALIAS, CX_QUEST, CX_LOG, CX_TARGET, CX_INFO, CX_SCEN, CX_SM, CX_PACK, CX_COUNT };
const char *kCtx[] = {"alias", "quest", "log", "target", "info", "scene", "storymgr", "package"};

struct FuncCensus {
    int total = 0, focus = 0, ctx[CX_COUNT] = {};
    std::map<std::string, int> p1types, p2types;
};

struct Conv {
    const esm::LoadOrder &lo;
    QuestSink &sink;
    Pool strd;
    std::vector<OskRecCond> conds;
    std::map<u16, FuncCensus> census;
    std::map<int, int> run_on;
    int cond_total = 0, cond_supported = 0;
    Conv(const esm::LoadOrder &l, QuestSink &s) : lo(l), sink(s) {}

    std::string type_of(u32 form) {
        const Record *r = lo.winner(form);
        return r ? esm::tag_str(r->type) : std::string();
    }
    // Parses one CTDA (+ the CIS1/CIS2 that may follow, handled by the caller via add_str).
    void add(const Record &r, const Subrecord &s, Ctx cx, bool focus) {
        if (s.size < 28) return;
        OskRecCond c{};
        u8 type = s.data[0];
        c.op = (u8)(type >> 5);
        c.flags = (u8)(type & 0x1F);
        c.func = rd16(s.data + 8);
        u32 raw1 = rd32(s.data + 12), raw2 = rd32(s.data + 16);
        c.run_on = (u8)rd32(s.data + 20);
        c.reference = rd32(s.data + 24) ? lo.resolve(r.plugin, rd32(s.data + 24)) : 0;
        c.param3 = s.size >= 32 ? (s32)rd32(s.data + 28) : -1;
        if (c.flags & OSK_COND_F_USE_GLOBAL) c.value.glob = lo.resolve(r.plugin, rd32(s.data + 4));
        else c.value.f = rdf(s.data + 4);
        const FuncInfo *fi = func_info(c.func);
        auto conv = [&](u32 raw, char k) -> u32 {
            if (c.flags & OSK_COND_F_USE_PACKDATA) return raw;
            if (k == 'F' || (k == 'R' && !(c.flags & OSK_COND_F_USE_ALIASES))) return raw ? lo.resolve(r.plugin, raw) : 0;
            return raw;
        };
        if (fi) {
            c.param1 = conv(raw1, fi->p1);
            c.param2 = conv(raw2, fi->p2);
            c.kind = OSK_CONDK_FORMS;
            cond_supported++;
        } else {
            c.param1 = raw1;
            c.param2 = raw2;
        }
        conds.push_back(c);
        cond_total++;
        run_on[c.run_on]++;
        FuncCensus &fc = census[c.func];
        fc.total++;
        fc.ctx[cx]++;
        if (focus) fc.focus++;
        auto ptype = [&](u32 raw) -> std::string {
            if (raw == 0) return "0";
            u32 f = lo.resolve(r.plugin, raw);
            std::string t = raw > 0xFFF ? type_of(f) : std::string();
            if (!t.empty()) return t;
            return raw < 0x10000 ? "int" : "?";
        };
        if (fc.p1types.size() < 8 || fc.p1types.count(ptype(raw1))) fc.p1types[ptype(raw1)]++;
        if (fc.p2types.size() < 8 || fc.p2types.count(ptype(raw2))) fc.p2types[ptype(raw2)]++;
    }
    void add_str(const Subrecord &s) {
        if (conds.empty() || !s.size) return;
        conds.back().str = strd.add(std::string((const char *)s.data, strnlen((const char *)s.data, s.size)));
    }
    OskRecCondRef ref_from(u32 first) const { return OskRecCondRef{first, (u32)conds.size() - first}; }
};

bool is_focus_edid(const std::string &e) {
    static const char *k[] = {"MQ101", "MQ102", "MQ103", "DialogueRiverwood", "DialogueWhiterun", "FreeformRiverwood",
                              "FreeformWhiterun", "DialogueGeneric", "DialogueFollower", "WEPlayerFriend"};
    for (const char *p : k) if (e.compare(0, strlen(p), p) == 0) return true;
    return false;
}

void flat_push(std::vector<u32> &dst, const void *p, size_t bytes) {
    const u32 *u = (const u32 *)p;
    dst.insert(dst.end(), u, u + bytes / 4);
}

}  // namespace

// T-QUEST: one CTDA -> OskRecCond with the same parameter resolution as the dialogue pool (used by osk-questai for
// package conditions). Returns false when the subrecord is too short.
bool ctda_to_cond(const esm::LoadOrder &lo, const esm::Record &r, const esm::Subrecord &s, OskRecCond &c) {
    if (s.size < 28) return false;
    c = OskRecCond{};
    u8 type = s.data[0];
    c.op = (u8)(type >> 5);
    c.flags = (u8)(type & 0x1F);
    c.func = rd16(s.data + 8);
    u32 raw1 = rd32(s.data + 12), raw2 = rd32(s.data + 16);
    c.run_on = (u8)rd32(s.data + 20);
    c.reference = rd32(s.data + 24) ? lo.resolve(r.plugin, rd32(s.data + 24)) : 0;
    c.param3 = s.size >= 32 ? (s32)rd32(s.data + 28) : -1;
    if (c.flags & OSK_COND_F_USE_GLOBAL) c.value.glob = lo.resolve(r.plugin, rd32(s.data + 4));
    else c.value.f = rdf(s.data + 4);
    const FuncInfo *fi = func_info(c.func);
    auto conv = [&](u32 raw, char k) -> u32 {
        if (c.flags & OSK_COND_F_USE_PACKDATA) return raw;
        if (k == 'F' || (k == 'R' && !(c.flags & OSK_COND_F_USE_ALIASES))) return raw ? lo.resolve(r.plugin, raw) : 0;
        return raw;
    };
    if (fi) {
        c.param1 = conv(raw1, fi->p1);
        c.param2 = conv(raw2, fi->p2);
        c.kind = OSK_CONDK_FORMS;
    } else {
        c.param1 = raw1;
        c.param2 = raw2;
    }
    return true;
}

void convert_dialogue_tables(const esm::LoadOrder &lo, QuestSink &sink, const DialogueOptions &opt,
                             std::vector<world::Payload> &out, std::map<std::string, int> &counts, std::string &rep) {
    Conv cv(lo, sink);
    RecordData d;
    const u32 T_QUST = tag("QUST"), T_DIAL = tag("DIAL"), T_INFO = tag("INFO"), T_SCEN = tag("SCEN"), T_SMQN = tag("SMQN"),
              T_SMBN = tag("SMBN"), T_SMEN = tag("SMEN"), T_VTYP = tag("VTYP"), T_DLBR = tag("DLBR"), T_PACK = tag("PACK"),
              T_FLST = tag("FLST"), T_CTDA = tag("CTDA"), T_CIS1 = tag("CIS1"), T_CIS2 = tag("CIS2");

    // ---- voice file stems from the archive listing: (load-order INFO id) -> "plugin:stem" ----
    std::unordered_map<u32, std::string> voice_stem;
    std::unordered_map<std::string, u16> plugin_index;
    for (const auto &p : lo.plugins()) plugin_index[lower(p->name)] = p->load_index;
    size_t voice_files = 0;
    if (opt.archive_files) {
        for (const std::string &p : *opt.archive_files) {
            if (p.compare(0, 12, "sound/voice/") != 0 || p.size() < 20 || p.compare(p.size() - 4, 4, ".fuz") != 0) continue;
            size_t a = p.find('/', 12), b = a == std::string::npos ? a : p.find('/', a + 1);
            if (b == std::string::npos) continue;
            auto pi = plugin_index.find(p.substr(12, a - 12));
            if (pi == plugin_index.end()) continue;
            std::string file = p.substr(b + 1, p.size() - 4 - b - 1);  // <stem>_<n>
            size_t us = file.find_last_of('_');
            if (us == std::string::npos || us < 9) continue;
            std::string stem = file.substr(0, us);
            if (stem.size() < 9 || stem[stem.size() - 9] != '_') continue;
            u32 id = (u32)std::strtoul(stem.c_str() + stem.size() - 8, nullptr, 16);
            u32 key = ((u32)pi->second << 24) | (id & 0xFFFFFF);
            voice_files++;
            if (!voice_stem.count(key)) voice_stem[key] = p.substr(12, a - 12) + ":" + stem;
        }
    }

    // ---- pass 1: collect winners; INFO -> owning DIAL from file order ----
    std::vector<const Record *> quests, scenes, smnodes, vtyps, dials, packs, flsts;
    std::map<u32, OskRecInfoSound> models; // SOPM: output models
    std::unordered_map<u32, u32> branch_flags, branch_start;
    std::map<u32, std::vector<u32>> topic_infos;  // DIAL -> INFOs (in the topic's order)
    std::unordered_map<u32, u32> info_topic;
    u32 cur_dial = 0;
    for (const Record &r : lo.records()) {
        if (r.type == T_DIAL) { cur_dial = r.form_id; }
        bool win = lo.winner(r.form_id) == &r && !r.deleted();
        if (r.type == T_INFO) {
            if (!cur_dial) continue;
            // A later plugin may put a line under another topic: Hearthfire takes the town houses' "Bedroom furnishings" for
            // the children's bedrooms, and a spouse's "let's live in Whiterun" for its own homes.
            const auto [was, first] = info_topic.try_emplace(r.form_id, cur_dial);
            const bool fresh = first || was->second != cur_dial;
            if (!first && fresh) {
                std::vector<u32> &old = topic_infos[was->second];
                old.erase(std::remove(old.begin(), old.end(), r.form_id), old.end());
                was->second = cur_dial;
            }
            // Its place in the topic (TESV.exe 0x57cf90): without a PNAM at the end, after the line the PNAM names, or first when
            // that is 0 or no line of the topic. The DLCs put theirs between the base game's (the courier's letters before "That's all").
            std::vector<u32> &in = topic_infos[cur_dial];
            const Subrecord *prev = !r.deleted() && lo.read(r, d) ? d.find(tag("PNAM")) : nullptr;
            if (!prev || prev->size < 4) {
                if (fresh) in.push_back(r.form_id);
                continue;
            }
            if (!fresh) in.erase(std::find(in.begin(), in.end(), r.form_id));
            const u32 after = rd32(prev->data) ? lo.resolve(r.plugin, rd32(prev->data)) : 0;
            const auto at = std::find(in.begin(), in.end(), after);
            in.insert(after && at != in.end() ? at + 1 : in.begin(), r.form_id);
            continue;
        }
        if (!win) continue;
        if (r.type == T_QUST) quests.push_back(&r);
        else if (r.type == T_DIAL) dials.push_back(&r);
        else if (r.type == T_SCEN) scenes.push_back(&r);
        else if (r.type == T_SMQN || r.type == T_SMBN || r.type == T_SMEN) smnodes.push_back(&r);
        else if (r.type == T_VTYP) vtyps.push_back(&r);
        else if (r.type == tag("SOPM")) {
            esm::RecordData m;
            const Subrecord *n = lo.read(r, m) ? m.find(tag("NAM1")) : nullptr, *a = n ? m.find(tag("ANAM")) : nullptr;
            if (!n || n->size < 4) continue;
            OskRecInfoSound s{};
            s.send = std::min<u8>(n->data[3], 100), s.positional = (n->data[0] & 1) && a && a->size >= 17;
            if (s.positional) std::memcpy(&s.min_distance, a->data + 4, 8), std::memcpy(s.curve, a->data + 12, 5);
            models[r.form_id] = s;
        }
        else if (r.type == T_PACK) packs.push_back(&r);
        else if (r.type == T_FLST) flsts.push_back(&r);
        else if (r.type == T_DLBR) {
            u32 f = 0, st = 0;
            if (lo.read(r, d)) {
                if (d.get(tag("DNAM"), f)) branch_flags[r.form_id] = f;
                if (d.get(tag("SNAM"), st) && st) branch_start[r.form_id] = lo.resolve(r.plugin, st);
            }
        }
    }
    std::unordered_map<u32, std::string> quest_edid;
    std::unordered_set<u32> focus_quests;
    for (const Record *r : quests) {
        if (!lo.read(*r, d)) continue;
        std::string e = d.zstring(tag("EDID"));
        quest_edid[r->form_id] = e;
        if (is_focus_edid(e)) focus_quests.insert(r->form_id);
    }

    // ---- QCND ----
    TableB tq(tag("QCND"), sizeof(OskRecQcnd));
    int alias_cond = 0, alias_event = 0, alias_hint[5] = {}, log_cond = 0, target_cond = 0;
    for (const Record *r : quests) {
        if (!lo.read(*r, d)) continue;
        sink.set_cur(T_QUST, r->form_id);
        bool focus = focus_quests.count(r->form_id) != 0;
        OskRecQcnd q{};
        std::vector<u32> al, lg, tg;
        enum { TOP, STAGE, LOG, OBJ, TARGET, ALIAS } state = TOP;
        int nexts = 0;
        u32 cur_stage = 0, log_in_stage = 0, cur_obj = 0, target_in_obj = 0;
        u32 first = 0;
        OskRecQuestAliasCond ac{};
        bool alias_open = false;
        auto flush_block = [&]() {  // closes a pending log/target condition block
            u32 n = (u32)cv.conds.size() - first;
            if (!n) return;
            if (state == LOG) {
                OskRecQuestLogCond x{cur_stage, log_in_stage - 1, {first, n}};
                flat_push(lg, &x, sizeof x);
                log_cond++;
            } else if (state == TARGET) {
                OskRecQuestTargetCond x{cur_obj, target_in_obj - 1, {first, n}};
                flat_push(tg, &x, sizeof x);
                target_cond++;
            }
        };
        u32 top_first = (u32)cv.conds.size();
        bool top_open = true;
        for (const Subrecord &s : d.subs()) {
            const u32 t = s.type;
            if (t == T_CTDA) {
                Ctx cx = state == ALIAS ? CX_ALIAS : state == LOG ? CX_LOG : state == TARGET ? CX_TARGET : CX_QUEST;
                if (state == TOP || state == ALIAS || state == LOG || state == TARGET) cv.add(*r, s, cx, focus);
                continue;
            }
            if (t == T_CIS1 || t == T_CIS2) { cv.add_str(s); continue; }
            if (state == TOP && t == tag("NEXT")) {
                if (nexts == 0) { q.dialogue = cv.ref_from(top_first); top_first = (u32)cv.conds.size(); }
                nexts++;
                continue;
            }
            bool leaving_top = state == TOP && (t == tag("INDX") || t == tag("QOBJ") || t == tag("ALST") || t == tag("ALLS") ||
                                                t == tag("ANAM"));
            if (leaving_top && top_open) {
                if (nexts == 0) q.dialogue = cv.ref_from(top_first);
                else q.event = cv.ref_from(top_first);
                top_open = false;
            }
            if (t == tag("INDX") && s.size >= 2) {
                flush_block();
                cur_stage = rd16(s.data);
                log_in_stage = 0;
                state = STAGE;
            } else if (t == tag("QSDT") && (state == STAGE || state == LOG)) {
                flush_block();
                log_in_stage++;
                first = (u32)cv.conds.size();
                state = LOG;
            } else if (t == tag("QOBJ") && s.size >= 2) {
                flush_block();
                cur_obj = rd16(s.data);
                target_in_obj = 0;
                state = OBJ;
            } else if (t == tag("QSTA") && (state == OBJ || state == TARGET)) {
                flush_block();
                target_in_obj++;
                first = (u32)cv.conds.size();
                state = TARGET;
            } else if ((t == tag("ALST") || t == tag("ALLS")) && s.size >= 4) {
                flush_block();
                ac = OskRecQuestAliasCond{};
                ac.alias_id = rd32(s.data);
                ac.kind = t == tag("ALLS") ? OSK_QALIAS_LOC : OSK_QALIAS_REF;
                ac.cond.first = (u32)cv.conds.size();
                alias_open = true;
                state = ALIAS;
            } else if (state == ALIAS && alias_open) {
                if (t == tag("FNAM") && s.size >= 4) ac.flags = rd32(s.data);
                else if (t == tag("ALFD") && s.size >= 4) ac.event_data = rd32(s.data);
                else if (t == tag("ALFE") && s.size >= 4 && !ac.event_data) ac.event_data = 0x80000000u | (rd32(s.data) & 0xFFFFFF);
                else if (t == tag("ALED")) {
                    ac.cond.count = (u32)cv.conds.size() - ac.cond.first;
                    if (!ac.cond.count) ac.cond.first = 0;
                    // match hint: an AND-ed "GetIsID == 1" / HasKeyword / GetInCurrentLoc on the subject
                    bool actor_only = ac.cond.count > 0;
                    for (u32 i = 0; i < ac.cond.count; i++) {
                        const OskRecCond &c = cv.conds[ac.cond.first + i];
                        bool eq1 = c.op == OSK_COND_EQ && !(c.flags & (OSK_COND_F_USE_GLOBAL | OSK_COND_F_OR)) && c.value.f == 1.f &&
                                   c.run_on == OSK_COND_RUN_SUBJECT;
                        if (eq1 && c.func == OSK_CF_GET_IS_ID && ac.hint < OSK_QAHINT_BASE + 1) { ac.hint = OSK_QAHINT_BASE; ac.hint_form = c.param1; }
                        else if (eq1 && c.func == OSK_CF_HAS_KEYWORD && !ac.hint) { ac.hint = OSK_QAHINT_KEYWORD; ac.hint_form = c.param1; }
                        else if (eq1 && c.func == OSK_CF_GET_IN_CURRENT_LOC && !ac.hint) { ac.hint = OSK_QAHINT_LOCATION; ac.hint_form = c.param1; }
                        static const u16 actor_funcs[] = {OSK_CF_GET_IN_FACTION, OSK_CF_GET_IS_RACE, OSK_CF_GET_IS_CLASS,
                                                          OSK_CF_GET_IS_SEX, OSK_CF_GET_DEAD, OSK_CF_GET_RELATIONSHIP_RANK,
                                                          OSK_CF_GET_FACTION_RANK, OSK_CF_IS_CHILD, OSK_CF_GET_IS_VOICE_TYPE,
                                                          OSK_CF_GET_ACTOR_VALUE, OSK_CF_GET_LEVEL};
                        bool af = false;
                        for (u16 f : actor_funcs) af |= c.func == f;
                        if (!af && c.func != OSK_CF_GET_IN_CURRENT_LOC_ALIAS && c.func != OSK_CF_GET_IS_EDITOR_LOC_ALIAS &&
                            c.func != OSK_CF_IS_IN_SAME_CURRENT_LOC_AS_REF_ALIAS)
                            actor_only = false;
                    }
                    if (!ac.hint && actor_only && ac.kind == OSK_QALIAS_REF) ac.hint = OSK_QAHINT_ACTOR;
                    if (ac.cond.count || ac.event_data) {
                        flat_push(al, &ac, sizeof ac);
                        if (ac.cond.count) alias_cond++;
                        if (ac.event_data) alias_event++;
                        alias_hint[ac.hint]++;
                    }
                    alias_open = false;
                    state = TOP;
                }
            } else if (state == TOP && t == tag("FULL")) {
            }
        }
        if (top_open) {
            if (nexts == 0) q.dialogue = cv.ref_from(top_first);
            else q.event = cv.ref_from(top_first);
        }
        flush_block();
        if (!q.dialogue.count) q.dialogue.first = 0;
        if (!q.event.count) q.event.first = 0;
        q.aliases = tq.list(al, 8);
        q.logs = tq.list(lg, 4);
        q.targets = tq.list(tg, 4);
        if (q.dialogue.count || q.event.count || q.aliases.count || q.logs.count || q.targets.count) tq.add(r->form_id, q);
    }

    // ---- DIAL ----
    TableB tdial(T_DIAL, sizeof(OskRecDial));
    std::map<std::string, int> subtypes;
    std::unordered_map<u32, u32> dial_quest;
    for (const Record *r : dials) {
        if (!lo.read(*r, d)) continue;
        sink.set_cur(T_DIAL, r->form_id);
        OskRecDial x{};
        std::string edid = d.zstring(tag("EDID"));
        x.edid = sink.strp(edid);
        if (const Subrecord *s = d.find(tag("FULL"))) x.name = sink.strp(sink.lstr(*r, *s));
        if (const Subrecord *s = d.find(tag("QNAM")); s && s->size >= 4) x.quest = sink.ref(*r, rd32(s->data), "DIAL.QNAM");
        if (const Subrecord *s = d.find(tag("BNAM")); s && s->size >= 4) x.branch = sink.ref(*r, rd32(s->data), "DIAL.BNAM");
        if (const Subrecord *s = d.find(tag("SNAM")); s && s->size >= 4) x.subtype = rd32(s->data);
        if (const Subrecord *s = d.find(tag("PNAM")); s && s->size >= 4) x.priority = rdf(s->data);
        if (const Subrecord *s = d.find(tag("DATA")); s && s->size >= 4) {
            x.dflags = s->data[0];
            x.category = s->data[1];
            x.subtype_id = rd16(s->data + 2);
        }
        if (x.branch) {
            auto it = branch_flags.find(x.branch);
            if (it != branch_flags.end()) x.branch_flags = it->second;
            auto st = branch_start.find(x.branch);
            if (st != branch_start.end() && st->second == r->form_id) x.branch_flags |= 0x80000000u;  // branch's starting topic
        }
        subtypes[esm::tag_str(x.subtype)]++;
        auto it = topic_infos.find(r->form_id);
        if (it != topic_infos.end()) x.infos = tdial.list(it->second, 1);
        dial_quest[r->form_id] = x.quest;
        tdial.add(r->form_id, x);
        sink.note(*r, edid);
    }

    // ---- INFO ----
    TableB tinfo(T_INFO, sizeof(OskRecInfo)), tinso(tag("INSO"), sizeof(OskRecInfoSound));
    int info_voiced = 0, responses = 0, info_with_cond = 0, info_focus = 0, info_focus_voiced = 0;
    for (const auto &kv : info_topic) {
        const Record *r = lo.winner(kv.first);
        if (!r || r->deleted() || !lo.read(*r, d)) continue;
        sink.set_cur(T_INFO, r->form_id);
        bool focus = focus_quests.count(dial_quest[kv.second]) != 0;
        OskRecInfo x{};
        x.topic = kv.second;
        if (const Subrecord *s = d.find(tag("ENAM")); s && s->size >= 4) { x.flags = rd16(s->data); x.reset_hours = rd16(s->data + 2); }
        // T-QUEST7: ~900 older INFOs carry a legacy 8-byte DATA instead of ENAM; their response flags (goodbye,
        // say-once, random, invisible-continue, ...) sit in DATA bytes 2..3 with the same bit meaning as ENAM.
        // Without them e.g. Delphine's MQ201 outro (say-once + invisible-continue) looped forever.
        else if (const Subrecord *s2 = d.find(tag("DATA")); s2 && s2->size >= 4) x.flags = rd16(s2->data + 2);
        if (const Subrecord *s = d.find(tag("RNAM"))) x.prompt = sink.strp(sink.lstr(*r, *s));
        if (const Subrecord *s = d.find(tag("DNAM")); s && s->size >= 4) x.shared = sink.ref(*r, rd32(s->data), "INFO.DNAM");
        if (const Subrecord *s = d.find(tag("ANAM")); s && s->size >= 4) x.speaker = sink.ref(*r, rd32(s->data), "INFO.ANAM");
        if (const Subrecord *s = d.find(tag("PNAM")); s && s->size >= 4) x.prev = lo.resolve(r->plugin, rd32(s->data));
        u32 first = (u32)cv.conds.size();
        std::vector<u32> resp, choices;
        OskRecInfoResponse cur{};
        bool have = false;
        for (const Subrecord &s : d.subs()) {
            if (s.type == T_CTDA) cv.add(*r, s, CX_INFO, focus);
            else if (s.type == T_CIS1 || s.type == T_CIS2) cv.add_str(s);
            else if (s.type == tag("TRDT") && s.size >= 16) {
                if (have) flat_push(resp, &cur, sizeof cur);
                cur = OskRecInfoResponse{};
                cur.emotion = rd32(s.data) | (rd32(s.data + 4) << 8);
                cur.number = s.data[12];
                if (s.size >= 20) cur.sound = rd32(s.data + 16) ? lo.resolve(r->plugin, rd32(s.data + 16)) : 0;
                have = true;
            } else if (s.type == tag("NAM1") && have) {
                // response text: ILSTRINGS id for localized plugins
                cur.text = cv.strd.add(sink.lstr(*r, s));
            } else if (s.type == tag("TCLT") && s.size >= 4) {
                choices.push_back(sink.ref(*r, rd32(s.data), "INFO.TCLT"));
            }
        }
        if (have) flat_push(resp, &cur, sizeof cur);
        x.cond = cv.ref_from(first);
        if (!x.cond.count) x.cond.first = 0;
        else info_with_cond++;
        // voice stem: the INFO's own id; Update.esm overrides keep the original id
        u32 vkey = ((r->form_id >> 24) << 24) | (r->form_id & 0xFFFFFF);
        auto vs = voice_stem.find(vkey);
        if (vs != voice_stem.end()) { x.voice = cv.strd.add(vs->second); info_voiced++; }
        if (focus) { info_focus++; if (x.voice) info_focus_voiced++; }
        x.responses = tinfo.list(resp, 4);
        x.choices = tinfo.list(choices, 1);
        responses += (int)x.responses.count;
        tinfo.add(r->form_id, x);
        if (const Subrecord *s = d.find(tag("ONAM")); s && s->size >= 4)
            if (auto m = models.find(lo.resolve(r->plugin, rd32(s->data))); m != models.end()) tinso.add(r->form_id, m->second);
        sink.note(*r, d.zstring(tag("EDID")));
    }

    // ---- SCEN ----
    TableB tscen(T_SCEN, sizeof(OskRecScen));
    TableB tscax(tag("SCAX"), sizeof(OskRecScax));
    int scen_actions = 0, scen_phases = 0, scax_headtrack = 0;
    std::map<std::string, int> scen_unused; // subrecords of SCEN no table carries (coverage report)
    for (const Record *r : scenes) {
        if (!lo.read(*r, d)) continue;
        sink.set_cur(T_SCEN, r->form_id);
        bool focus = false;
        OskRecScen x{};
        std::vector<u32> actors, phases, actions, actx;
        OskRecSceneActionX ax{};
        bool in_phase = false, in_action = false;
        int phase_next = 0, snam_seen = 0;
        OskRecScenePhase ph{};
        OskRecSceneAction ac{};
        u32 pfirst = 0, scene_first = 0;
        bool scene_conds_open = false;
        for (const Subrecord &s : d.subs()) {
            const u32 t = s.type;
            if (t == tag("PNAM") && s.size >= 4 && !in_action && !in_phase) {
                x.quest = sink.ref(*r, rd32(s.data), "SCEN.PNAM");
                focus = focus_quests.count(x.quest) != 0;
                continue;
            }
            if (t == tag("HNAM")) {
                if (!in_phase) {
                    in_phase = true; phase_next = 0; ph = OskRecScenePhase{}; pfirst = (u32)cv.conds.size();
                } else {
                    if (phase_next == 0) ph.start = cv.ref_from(pfirst);
                    else if (phase_next == 1) ph.done = cv.ref_from(pfirst);
                    if (!ph.start.count) ph.start.first = 0;
                    if (!ph.done.count) ph.done.first = 0;
                    flat_push(phases, &ph, sizeof ph);
                    in_phase = false;
                }
                continue;
            }
            if (in_phase) {
                if (t == tag("NAM0")) ph.name = sink.strp(std::string((const char *)s.data, strnlen((const char *)s.data, s.size)));
                else if (t == T_CTDA && phase_next < 2) cv.add(*r, s, CX_SCEN, focus);
                else if (t == T_CIS1 || t == T_CIS2) cv.add_str(s);
                else if (t == tag("NEXT")) {
                    if (phase_next == 0) { ph.start = cv.ref_from(pfirst); pfirst = (u32)cv.conds.size(); }
                    else if (phase_next == 1) { ph.done = cv.ref_from(pfirst); pfirst = (u32)cv.conds.size(); }
                    phase_next++;
                }
                continue;
            }
            if (t == tag("ANAM")) {
                if (!in_action) {
                    in_action = true; ac = OskRecSceneAction{}; ac.actor = -1; snam_seen = 0;
                    ax = OskRecSceneActionX{}; ax.headtrack = -1;
                    ac.type = s.size >= 2 ? rd16(s.data) : 0;
                } else {
                    flat_push(actions, &ac, sizeof ac);
                    flat_push(actx, &ax, sizeof ax);
                    if (ax.headtrack >= 0 || (ac.flags & OSK_SCEN_AF_HEADTRACK_PLAYER)) scax_headtrack++;
                    in_action = false;
                }
                continue;
            }
            if (in_action) {
                if (t == tag("ALID") && s.size >= 4) ac.actor = (s32)rd32(s.data);
                else if (t == tag("INAM") && s.size >= 4) ac.index = rd32(s.data);
                else if (t == tag("FNAM") && s.size >= 4) ac.flags = rd32(s.data);
                else if (t == tag("SNAM") && s.size >= 4) {
                    if (snam_seen++ == 0) ac.start_phase = rd32(s.data);
                    else ac.timer = rdf(s.data);
                } else if (t == tag("ENAM") && s.size >= 4) ac.end_phase = rd32(s.data);
                else if (t == tag("DATA") && s.size >= 4) ac.topic = sink.ref(*r, rd32(s.data), "SCEN.DATA");
                else if (t == tag("HTID") && s.size >= 4) ax.headtrack = (s32)rd32(s.data);
                else if (t == tag("DMIN") && s.size >= 4) ax.delay_min = rdf(s.data);
                else if (t == tag("DMAX") && s.size >= 4) ax.delay_max = rdf(s.data);
                else if (t == tag("DEMO") && s.size >= 4) ax.emotion = (ax.emotion & ~0xFFu) | (rd32(s.data) & 0xFFu);
                else if (t == tag("DEVA") && s.size >= 4) ax.emotion = (ax.emotion & 0xFFu) | (rd32(s.data) << 8);
                else if (t != tag("NAM0") && t != tag("SCHR") && t != tag("SCDA") && t != tag("SCTX") && t != tag("QNAM") &&
                         t != tag("SCRO") && t != tag("PNAM") && t != tag("PDTO") && t != tag("ESCE") && t != tag("ESCS"))
                    scen_unused["action." + std::string((const char *)&t, 4)]++;
                if (t == tag("PNAM") || t == tag("PDTO") || t == tag("ESCE") || t == tag("ESCS"))
                    scen_unused["action." + std::string((const char *)&t, 4) + " (packages via quest_ai SCAP)"]++;
                continue;
            }
            if (t == tag("ALID") && s.size >= 4) { actors.push_back(rd32(s.data)); actors.push_back(0); }
            else if (t == tag("LNAM") && s.size >= 4 && !actors.empty()) actors.back() = (actors.back() & ~0xFFu) | (rd32(s.data) & 0xFFu);
            else if (t == tag("DNAM") && s.size >= 4 && !actors.empty()) actors.back() = (actors.back() & 0xFFu) | rd32(s.data) << 8;
            else if (t == tag("FNAM") && s.size >= 4) x.flags = rd32(s.data);
            else if (t == T_CTDA) {
                if (!scene_conds_open) { scene_first = (u32)cv.conds.size(); scene_conds_open = true; }
                cv.add(*r, s, CX_SCEN, focus);
            } else if (t == T_CIS1 || t == T_CIS2) cv.add_str(s);
        }
        if (scene_conds_open) x.cond = cv.ref_from(scene_first);
        x.actors = tscen.list(actors, 2);
        x.phases = tscen.list(phases, 6);
        x.actions = tscen.list(actions, 8);
        { OskRecScax sx{}; sx.actions = tscax.list(actx, 4); tscax.add(r->form_id, sx); }
        scen_actions += (int)x.actions.count;
        scen_phases += (int)x.phases.count;
        tscen.add(r->form_id, x);
        sink.note(*r, d.zstring(tag("EDID")));
    }

    // ---- SMQN / SMBN / SMEN ----
    TableB tsm(tag("SMND"), sizeof(OskRecSmnd));
    std::map<std::string, int> sm_events;
    int sm_quests = 0;
    for (const Record *r : smnodes) {
        if (!lo.read(*r, d)) continue;
        sink.set_cur(r->type, r->form_id);
        OskRecSmnd x{};
        x.type = r->type == T_SMQN ? OSK_SM_QUEST : r->type == T_SMBN ? OSK_SM_BRANCH : OSK_SM_EVENT;
        if (const Subrecord *s = d.find(tag("PNAM")); s && s->size >= 4) x.parent = rd32(s->data) ? lo.resolve(r->plugin, rd32(s->data)) : 0;
        if (const Subrecord *s = d.find(tag("SNAM")); s && s->size >= 4) x.prev = rd32(s->data) ? lo.resolve(r->plugin, rd32(s->data)) : 0;
        if (const Subrecord *s = d.find(tag("DNAM")); s && s->size >= 4) x.flags = rd32(s->data);
        if (const Subrecord *s = d.find(tag("ENAM")); s && s->size >= 4) x.event = rd32(s->data);
        if (const Subrecord *s = d.find(tag("XNAM")); s && s->size >= 4) x.max_quests = rd32(s->data);
        if (const Subrecord *s = d.find(tag("MNAM")); s && s->size >= 4) x.max_quests = rd32(s->data);
        u32 first = (u32)cv.conds.size();
        std::vector<u32> qs;
        for (const Subrecord &s : d.subs()) {
            if (s.type == T_CTDA) cv.add(*r, s, CX_SM, false);
            else if (s.type == T_CIS1 || s.type == T_CIS2) cv.add_str(s);
            else if (s.type == tag("NNAM") && s.size >= 4) qs.push_back(sink.ref(*r, rd32(s.data), "SMQN.NNAM"));
        }
        x.cond = cv.ref_from(first);
        if (!x.cond.count) x.cond.first = 0;
        x.quests = tsm.list(qs, 1);
        sm_quests += (int)qs.size();
        if (x.type == OSK_SM_EVENT) sm_events[esm::tag_str(x.event)]++;
        tsm.add(r->form_id, x);
        sink.note(*r, d.zstring(tag("EDID")));
    }

    // ---- VTYP ----
    TableB tvt(T_VTYP, sizeof(OskRecVtyp));
    for (const Record *r : vtyps) {
        if (!lo.read(*r, d)) continue;
        OskRecVtyp v{};
        std::string e = d.zstring(tag("EDID"));
        v.edid = cv.strd.add(lower(e));
        tvt.add(r->form_id, v);
        sink.note(*r, e);
    }

    // ---- FLST (T-QUEST3): form lists for IsInList / GetEventData lists / GetItemCount / inventory filters / FormList
    TableB tfl(T_FLST, sizeof(OskRecFlst));
    size_t flst_entries = 0;
    for (const Record *r : flsts) {
        if (!lo.read(*r, d)) continue;
        std::vector<u32> forms;
        for (const Subrecord &s : d.subs())
            if (s.type == tag("LNAM") && s.size >= 4) {
                u32 f = 0;
                std::memcpy(&f, s.data, 4);
                if (f) forms.push_back(lo.resolve(r->plugin, f));
            }
        OskRecFlst x{};
        x.forms = tfl.list(forms, 1);
        flst_entries += forms.size();
        tfl.add(r->form_id, x);
    }

    // ---- package conditions: census only (packages are the actor module's) ----
    for (const Record *r : packs) {
        if (!lo.read(*r, d)) continue;
        for (const Subrecord &s : d.subs())
            if (s.type == T_CTDA) cv.add(*r, s, CX_PACK, false);
    }
    // package conditions are not kept in the pool (census only): drop them again
    size_t pack_conds = 0;
    for (auto &kv : cv.census) pack_conds += (size_t)kv.second.ctx[CX_PACK];
    cv.conds.resize(cv.conds.size() - pack_conds);

    // ---- payloads ----
    std::vector<u8> cbytes(cv.conds.size() * sizeof(OskRecCond));
    if (!cv.conds.empty()) std::memcpy(cbytes.data(), cv.conds.data(), cbytes.size());
    out.push_back(pool_payload(tag("CNDP"), cbytes, (u32)cv.conds.size(), sizeof(OskRecCond), "records:CNDP"));
    out.push_back(tq.payload("records:QCND"));
    out.push_back(tdial.payload("records:DIAL"));
    out.push_back(tinfo.payload("records:INFO"));
    out.push_back(tinso.payload("records:INSO"));
    out.push_back(tscen.payload("records:SCEN"));
    out.push_back(tscax.payload("records:SCAX"));
    out.push_back(tsm.payload("records:SMND"));
    out.push_back(tvt.payload("records:VTYP"));
    out.push_back(tfl.payload("records:FLST"));
    out.push_back(pool_payload(tag("STRD"), cv.strd.bytes, (u32)cv.strd.bytes.size(), 1, "records:STRD"));
    counts["CNDP"] = (int)cv.conds.size();
    counts["QCND"] = (int)tq.rows.size();
    counts["DIAL"] = (int)tdial.rows.size();
    counts["INFO"] = (int)tinfo.rows.size();
    counts["INSO"] = (int)tinso.rows.size();
    counts["SCEN"] = (int)tscen.rows.size();
    counts["SCAX"] = (int)tscax.rows.size();
    counts["SMND"] = (int)tsm.rows.size();
    counts["VTYP"] = (int)tvt.rows.size();
    counts["FLST"] = (int)tfl.rows.size();
    counts["STRD"] = (int)cv.strd.bytes.size();

    // ---- report ----
    appendf(rep, "\nconditions / dialogue / scenes / story manager (Q2):\n");
    appendf(rep, "  conditions kept %zu (+%zu package conditions counted only); %d of %d with a runtime-known function\n",
            cv.conds.size(), pack_conds, cv.cond_supported, cv.cond_total);
    appendf(rep, "  QCND %zu quests: %d aliases with conditions, %d fill-from-event aliases, %d log blocks, %d target blocks\n",
            tq.rows.size(), alias_cond, alias_event, log_cond, target_cond);
    appendf(rep, "    alias match hints: none %d, base %d, keyword %d, location %d, actor %d\n", alias_hint[0], alias_hint[1],
            alias_hint[2], alias_hint[3], alias_hint[4]);
    appendf(rep, "  DIAL %zu topics, INFO %zu infos (%d with conditions, %d responses), voice stems for %d infos (%zu voice files)\n",
            tdial.rows.size(), tinfo.rows.size(), info_with_cond, responses, info_voiced, voice_files);
    appendf(rep, "    focus quests (MQ101-103, Riverwood/Whiterun, generic/follower): %d infos, %d with a voice stem\n",
            info_focus, info_focus_voiced);
    appendf(rep, "  SCEN %zu scenes, %d phases, %d actions; SMND %zu nodes (%d quest entries), VTYP %zu, STRD %zu bytes\n",
            tscen.rows.size(), scen_phases, scen_actions, tsm.rows.size(), sm_quests, tvt.rows.size(), cv.strd.bytes.size());
    appendf(rep, "  SCAX %zu scenes: %d actions with a headtrack target (HTID / headtrack player)\n", tscax.rows.size(), scax_headtrack);
    appendf(rep, "  SCEN subrecords not carried by any runtime table (coverage):");
    for (auto &kv : scen_unused) appendf(rep, " %s x%d", kv.first.c_str(), kv.second);
    appendf(rep, "\n");
    appendf(rep, "  FLST %zu form lists, %zu entries (T-QUEST3)\n", tfl.rows.size(), flst_entries);
    appendf(rep, "    DIAL subtypes:");
    for (const auto &kv : subtypes) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\n    story manager event nodes by event:");
    for (const auto &kv : sm_events) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\n  run-on:");
    for (const auto &kv : cv.run_on) appendf(rep, " %d:%d", kv.first, kv.second);
    appendf(rep, "\n  condition census (function: total, focus quests, by context, param1/param2 record types; * = runtime-known):\n");
    std::vector<std::pair<int, u16>> order;
    for (const auto &kv : cv.census) order.emplace_back(kv.second.total, kv.first);
    std::sort(order.rbegin(), order.rend());
    for (const auto &o : order) {
        const FuncCensus &fc = cv.census[o.second];
        const FuncInfo *fi = func_info(o.second);
        appendf(rep, "   %c%4u %-28s %6d focus %5d |", fi ? '*' : ' ', o.second, fi ? fi->name : "?", fc.total, fc.focus);
        for (int c = 0; c < CX_COUNT; c++) if (fc.ctx[c]) appendf(rep, " %s:%d", kCtx[c], fc.ctx[c]);
        appendf(rep, " | p1");
        for (const auto &p : fc.p1types) appendf(rep, " %s:%d", p.first.c_str(), p.second);
        appendf(rep, " | p2");
        for (const auto &p : fc.p2types) appendf(rep, " %s:%d", p.first.c_str(), p.second);
        appendf(rep, "\n");
    }
}

void convert_dialogue_views(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                            std::map<std::string, int> &counts, std::string &rep) {
    RecordData d;
    TableB tview(tag("DLVW"), sizeof(OskRecDlvw));
    size_t links = 0;
    for (const Record &r : lo.records()) {
        if (r.type != tag("DLVW") || r.deleted() || lo.winner(r.form_id) != &r || !lo.read(r, d)) continue;
        sink.set_cur(r.type, r.form_id);
        OskRecDlvw x{};
        std::vector<u32> branches, topics;
        for (const Subrecord &s : d.subs()) {
            if (s.type == tag("QNAM") && s.size >= 4) x.quest = sink.ref(r, rd32(s.data), "QNAM");
            else if (s.type == tag("BNAM") && s.size >= 4) branches.push_back(sink.ref(r, rd32(s.data), "BNAM"));
            else if (s.type == tag("TNAM") && s.size >= 4) topics.push_back(sink.ref(r, rd32(s.data), "TNAM"));
            else if (s.type == tag("ENAM") && s.size >= 4) x.category = rd32(s.data);
            else if (s.type == tag("DNAM") && s.size >= 1) x.show_all_text = s.data[0];
        }
        const std::string e = d.zstring(tag("EDID"));
        x.edid = sink.strp(e);
        x.branches = tview.list(branches, 1);
        x.topics = tview.list(topics, 1);
        links += branches.size() + topics.size();
        tview.add(r.form_id, x);
        sink.note(r, e);
    }
    out.push_back(tview.payload("records:DLVW"));
    counts["DLVW"] = (int)tview.rows.size();
    appendf(rep, "DLVW: %zu dialogue views, %zu branches and topics\n", tview.rows.size(), links);
}

}  // namespace rec
}  // namespace osk
