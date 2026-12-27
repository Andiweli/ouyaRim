// Magic records. See magic_records.h and shared/include/osk/records_magic.h. Owner: M1.
#include "dialogue_records.h"
#include "impact_mark.h"
#include "magic_records.h"

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/records_ext.h>
#include <osk/records_magic.h>

#include <algorithm>
#include <cmath>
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

// OSKR table builder (same layout as records_convert.cpp / quest_records.cpp).
struct TableB {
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

struct Effect { u32 mgef; f32 mag; u32 area, dur; bool cond; };

}  // namespace

double magic_effect_cost(double base_cost, double magnitude, double duration, bool concentration) {
    double m = magnitude < 1.0 ? 1.0 : magnitude;
    double d = concentration ? 1.0 : (duration / 10.0 < 1.0 ? 1.0 : duration / 10.0);
    return base_cost * std::pow(m, 1.1) * std::pow(d, 1.1);
}

void convert_magic_tables(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                          std::map<std::string, int> &counts, std::string &rep, MagicStats *stats_out) {
    MagicStats st;
    static const char *kTypes[] = {"SPEL", "MGEF", "ENCH", "SHOU", "WOOP", "PROJ", "LIGH", "ARTO", "EXPL", "IPDS", "IPCT", "HAZD", "DEBR"};
    std::unordered_map<u32, std::vector<const Record *>> by_type;
    for (const char *t : kTypes) by_type[tag(*(const char(*)[5])t)];
    for (const Record &r : lo.records()) {
        auto it = by_type.find(r.type);
        if (it == by_type.end() || lo.winner(r.form_id) != &r || r.deleted()) continue;
        it->second.push_back(&r);
    }
    auto each = [&](const char (&t)[5], const std::function<void(const Record &, const RecordData &, const std::string &)> &fn) {
        RecordData d;
        for (const Record *r : by_type[tag(t)]) {
            if (!lo.read(*r, d)) continue;
            sink.set_cur(r->type, r->form_id);
            std::string edid = d.zstring(tag("EDID"));
            fn(*r, d, edid);
            sink.note(*r, edid);
        }
    };
    auto lstr = [&](const Record &r, const RecordData &d, u32 sub) -> u32 {
        const Subrecord *s = d.find(sub);
        return s ? sink.strp(sink.lstr(r, *s)) : 0;
    };
    auto sref = [&](const Record &r, const RecordData &d, const char (&t)[5]) -> u32 {
        const Subrecord *s = d.find(tag(t));
        return s && s->size >= 4 ? sink.ref(r, rd32(s->data), t) : 0;
    };
    auto model = [&](const RecordData &d, u64 &key) -> u32 {
        std::string m = d.zstring(tag("MODL"));
        if (m.empty()) { key = 0; return 0; }
        m = esm::normalize_asset_path(m, "meshes/");
        key = osk_path_key(m.c_str());
        return sink.strp(m);
    };
    // EFID, EFIT, then that effect's CTDA conditions (until the next EFID)
    auto effects = [&](const Record &r, const RecordData &d, std::vector<u32> &flat, std::vector<Effect> *eff, u32 *cond_mask) {
        u32 mgef = 0, n = 0;
        bool have = false;
        if (cond_mask) *cond_mask = 0;
        for (const auto &s : d.subs()) {
            if (s.type == tag("EFID") && s.size >= 4) { mgef = sink.ref(r, rd32(s.data), "EFID"); have = true; }
            else if (s.type == tag("EFIT") && s.size >= 12 && have) {
                flat.push_back(mgef);
                flat.push_back(rd32(s.data));
                flat.push_back(rd32(s.data + 4));
                flat.push_back(rd32(s.data + 8));
                if (eff) eff->push_back({mgef, rdf(s.data), rd32(s.data + 4), rd32(s.data + 8), false});
                have = false;
                n++;
            } else if (s.type == tag("CTDA") && n > 0 && !have) {
                if (cond_mask && n <= 32) *cond_mask |= 1u << (n - 1);
                if (eff && !eff->empty()) eff->back().cond = true;
            }
        }
    };
    auto keywords = [&](const Record &r, const RecordData &d) {
        std::vector<u32> v;
        if (const Subrecord *s = d.find(tag("KWDA")))
            for (u32 i = 0; i + 4 <= s->size; i += 4) v.push_back(sink.ref(r, rd32(s->data + i), "KWDA"));
        return v;
    };

    // ---- MGEF ----
    TableB mgef(tag("MGEF"), sizeof(OskRecMgef));
    std::unordered_map<u32, OskRecMgef> mgef_rows;  // for the SPEL cost check
    each("MGEF", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecMgef m{};
        m.name = lstr(r, d, tag("FULL"));
        m.skill = m.resist_av = m.actor_value = m.second_av = -1;
        if (const Subrecord *s = d.find(tag("DATA")); s && s->size >= 96) {
            const u8 *p = s->data;
            m.flags = rd32(p);
            m.base_cost = rdf(p + 4);
            m.assoc_item = sink.ref(r, rd32(p + 8), "DATA.assoc");
            m.skill = (s32)rd32(p + 12);
            m.resist_av = (s32)rd32(p + 16);
            m.casting_light = sink.ref(r, rd32(p + 24), "DATA.light");
            m.taper_weight = rdf(p + 28);
            m.hit_shader = sink.ref(r, rd32(p + 32), "DATA.hit_shader");
            m.enchant_shader = sink.ref(r, rd32(p + 36), "DATA.ench_shader");
            m.min_skill = rd32(p + 40);
            m.area = rd32(p + 44);
            m.cast_time = rdf(p + 48);
            m.taper_curve = rdf(p + 52);
            m.taper_duration = rdf(p + 56);
            m.second_av_weight = rdf(p + 60);
            m.archetype = rd32(p + 64);
            m.actor_value = (s32)rd32(p + 68);
            m.projectile = sink.ref(r, rd32(p + 72), "DATA.projectile");
            m.explosion = sink.ref(r, rd32(p + 76), "DATA.explosion");
            m.cast_type = (u8)rd32(p + 80);
            m.delivery = (u8)rd32(p + 84);
            m.second_av = (s32)rd32(p + 88);
            m.casting_art = sink.ref(r, rd32(p + 92), "DATA.casting_art");
            if (s->size >= 100) m.hit_art = sink.ref(r, rd32(p + 96), "DATA.hit_art");
            if (s->size >= 104) m.impact_data = sink.ref(r, rd32(p + 100), "DATA.impact");
            if (s->size >= 108) m.skill_usage_mult = rdf(p + 104);
            if (s->size >= 112) m.dual_cast = sink.ref(r, rd32(p + 108), "DATA.dual");
            if (s->size >= 116) m.dual_cast_scale = rdf(p + 112);
            if (s->size >= 120) m.enchant_art = sink.ref(r, rd32(p + 116), "DATA.ench_art");
            if (s->size >= 132) m.equip_ability = sink.ref(r, rd32(p + 128), "DATA.equip_ability");
            if (s->size >= 136) m.image_space = sink.ref(r, rd32(p + 132), "DATA.imad");
            if (s->size >= 140) m.perk = sink.ref(r, rd32(p + 136), "DATA.perk");
            if (s->size >= 144) m.sound_level = (u8)rd32(p + 140);
        }
        if (const Subrecord *s = d.find(tag("SNDD")))
            for (u32 i = 0; i + 8 <= s->size; i += 8) {
                u32 t = rd32(s->data + i);
                if (t < OSK_MGEF_SND_COUNT) m.sounds[t] = sink.ref(r, rd32(s->data + i + 4), "SNDD");
            }
        int nc = 0;
        for (const auto &x : d.subs()) nc += x.type == tag("CTDA");
        m.conditions = (u8)(nc > 255 ? 255 : nc);
        m.keywords = mgef.list(keywords(r, d), 1);
        m.menu_object = sref(r, d, "MDOB");
        mgef.add(r.form_id, m);
        mgef_rows[r.form_id] = m;
        st.mgef++;
    });

    // ---- SPEL ----
    TableB spel(tag("SPEL"), sizeof(OskRecSpel));
    std::vector<std::string> cost_samples;
    each("SPEL", [&](const Record &r, const RecordData &d, const std::string &edid) {
        OskRecSpel s{};
        s.name = lstr(r, d, tag("FULL"));
        s.desc = lstr(r, d, tag("DESC"));
        if (const Subrecord *x = d.find(tag("SPIT")); x && x->size >= 36) {
            const u8 *p = x->data;
            s.base_cost = rd32(p);
            s.flags = rd32(p + 4);
            s.type = (u8)rd32(p + 8);
            s.charge_time = rdf(p + 12);
            s.cast_type = (u8)rd32(p + 16);
            s.delivery = (u8)rd32(p + 20);
            s.cast_duration = rdf(p + 24);
            s.range = rdf(p + 28);
            s.half_cost_perk = sink.ref(r, rd32(p + 32), "SPIT.perk");
        }
        s.equip_type = sref(r, d, "ETYP");
        s.menu_object = sref(r, d, "MDOB");
        std::vector<u32> flat;
        std::vector<Effect> eff;
        effects(r, d, flat, &eff, &s.cond_mask);
        s.effects = spel.list(flat, 4);
        s.keywords = spel.list(keywords(r, d), 1);
        spel.add(r.form_id, s);
        st.spel++;
        // formula check: auto-calculated player-castable spells (spell / power types with a cost)
        if (!(s.flags & OSK_SPEL_F_MANUAL_COST) && s.type == OSK_SPEL_SPELL && s.base_cost > 0 && !eff.empty()) {
            double c = 0;
            bool ok = true;
            for (const Effect &e : eff) {
                auto it = mgef_rows.find(e.mgef);
                if (it == mgef_rows.end()) { ok = false; break; }
                c += magic_effect_cost(it->second.base_cost, e.mag, e.dur, s.cast_type == OSK_CAST_CONCENTRATION);
            }
            if (ok) {
                st.cost_checked++;
                if (std::fabs(c - (double)s.base_cost) <= 1.0) st.cost_match++;
                else if (cost_samples.size() < 8) {
                    char b[160];
                    std::snprintf(b, sizeof b, "0x%08X %s: stored %u, formula %.2f", r.form_id, edid.c_str(), s.base_cost, c);
                    cost_samples.push_back(b);
                }
            }
        }
    });

    // ---- EFCD: conditions of effects, by themselves and in what has them ----
    TableB efcd(tag("EFCD"), sizeof(OskRecEfcd));
    for (const char *t : {"MGEF", "SPEL", "ENCH", "SCRL", "ALCH", "INGR"}) {
        const u32 want = tag(*(const char(*)[5])t);
        RecordData d;
        for (const Record &r : lo.records()) {
            if (r.type != want || r.deleted() || lo.winner(r.form_id) != &r || !lo.read(r, d)) continue;
            sink.set_cur(r.type, r.form_id);
            std::vector<u32> flat;
            u32 n = 0;
            for (const auto &s : d.subs()) {
                OskRecEffectCond c{};
                if (s.type == tag("EFIT")) n++;
                if (s.type != tag("CTDA") || (want != tag("MGEF") && !n) || !ctda_to_cond(lo, r, s, c.cond)) continue;
                c.effect = n ? n - 1 : 0;
                flat.resize(flat.size() + sizeof c / 4);
                std::memcpy(&flat[flat.size() - sizeof c / 4], &c, sizeof c);
            }
            if (flat.empty()) continue;
            OskRecEfcd e{};
            e.conds = efcd.list(flat, sizeof(OskRecEffectCond) / 4);
            efcd.add(r.form_id, e);
        }
    }

    // ---- ENCH ----
    TableB ench(tag("ENCH"), sizeof(OskRecEnch));
    each("ENCH", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecEnch e{};
        e.name = lstr(r, d, tag("FULL"));
        if (const Subrecord *x = d.find(tag("ENIT")); x && x->size >= 24) {
            const u8 *p = x->data;
            e.cost = (s32)rd32(p);
            e.flags = rd32(p + 4);
            e.cast_type = (u8)rd32(p + 8);
            e.charge = (s32)rd32(p + 12);
            e.delivery = (u8)rd32(p + 16);
            e.type = (u8)rd32(p + 20);
            if (x->size >= 28) e.charge_time = rdf(p + 24);
            if (x->size >= 32) e.base_enchantment = sink.ref(r, rd32(p + 28), "ENIT.base");
            if (x->size >= 36) e.worn_restrictions = sink.ref(r, rd32(p + 32), "ENIT.worn");
        }
        std::vector<u32> flat;
        effects(r, d, flat, nullptr, &e.cond_mask);
        e.effects = ench.list(flat, 4);
        ench.add(r.form_id, e);
        st.ench++;
    });

    // ---- SHOU / WOOP ----
    TableB shou(tag("SHOU"), sizeof(OskRecShou));
    each("SHOU", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecShou s{};
        s.name = lstr(r, d, tag("FULL"));
        s.desc = lstr(r, d, tag("DESC"));
        s.menu_object = sref(r, d, "MDOB");
        int k = 0;
        for (const auto &x : d.subs())
            if (x.type == tag("SNAM") && x.size >= 12 && k < 3) {
                s.words[k] = sink.ref(r, rd32(x.data), "SNAM.word");
                s.spells[k] = sink.ref(r, rd32(x.data + 4), "SNAM.spell");
                s.recovery[k] = rdf(x.data + 8);
                k++;
            }
        shou.add(r.form_id, s);
        st.shou++;
    });
    TableB woop(tag("WOOP"), sizeof(OskRecWoop));
    each("WOOP", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecWoop w{};
        w.name = lstr(r, d, tag("FULL"));
        w.translation = lstr(r, d, tag("TNAM"));
        woop.add(r.form_id, w);
        st.woop++;
    });

    // ---- PROJ ----
    TableB proj(tag("PROJ"), sizeof(OskRecProj));
    each("PROJ", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecProj p{};
        p.model = model(d, p.model_key);
        p.name = lstr(r, d, tag("FULL"));
        if (const Subrecord *x = d.find(tag("DATA")); x && x->size >= 56) {
            const u8 *q = x->data;
            p.flags = rd16(q);
            p.type = rd16(q + 2);
            p.gravity = rdf(q + 4);
            p.speed = rdf(q + 8);
            p.range = rdf(q + 12);
            p.light = sink.ref(r, rd32(q + 16), "DATA.light");
            p.muzzle_light = sink.ref(r, rd32(q + 20), "DATA.muzzle_light");
            p.explosion = sink.ref(r, rd32(q + 36), "DATA.explosion");
            p.sound = sink.ref(r, rd32(q + 40), "DATA.sound");
            p.fade_duration = rdf(q + 48);
            p.impact_force = rdf(q + 52);
            p.proximity = rdf(q + 28);
            if (x->size >= 72) p.cone_spread = rdf(q + 68);
            if (x->size >= 76) p.collision_radius = rdf(q + 72);
            if (x->size >= 80) p.lifetime = rdf(q + 76);
            if (x->size >= 84) p.relaunch_interval = rdf(q + 80);
        }
        proj.add(r.form_id, p);
        st.proj++;
    });

    // ---- LIGH ----
    TableB ligh(tag("LIGH"), sizeof(OskRecLigh));
    each("LIGH", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecLigh l{};
        l.model = model(d, l.model_key);
        l.name = lstr(r, d, tag("FULL"));
        if (const Subrecord *x = d.find(tag("DATA")); x && x->size >= 40) {
            const u8 *q = x->data;
            l.time = (s32)rd32(q);
            l.radius = rd32(q + 4);
            std::memcpy(l.color, q + 8, 4);
            l.flags = rd32(q + 12);
            l.falloff = rdf(q + 16);
            l.fov = rdf(q + 20);
            l.near_clip = rdf(q + 24);
            l.flicker_period = rdf(q + 28);
            l.flicker_intensity = rdf(q + 32);
            l.flicker_movement = rdf(q + 36);
        }
        d.get(tag("FNAM"), l.fade);
        l.sound = sref(r, d, "SNAM");
        ligh.add(r.form_id, l);
        st.ligh++;
    });

    // ---- ARTO ----
    TableB arto(tag("ARTO"), sizeof(OskRecArto));
    each("ARTO", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecArto a{};
        a.model = model(d, a.model_key);
        d.get(tag("DNAM"), a.art_type);
        arto.add(r.form_id, a);
        st.arto++;
    });

    // ---- EXPL ----
    TableB expl(tag("EXPL"), sizeof(OskRecExpl));
    each("EXPL", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecExpl e{};
        e.model = model(d, e.model_key);
        e.name = lstr(r, d, tag("FULL"));
        e.enchantment = sref(r, d, "EITM");
        if (const Subrecord *x = d.find(tag("DATA")); x && x->size >= 40) {
            const u8 *q = x->data;
            e.light = sink.ref(r, rd32(q), "DATA.light");
            e.sound1 = sink.ref(r, rd32(q + 4), "DATA.sound1");
            e.sound2 = sink.ref(r, rd32(q + 8), "DATA.sound2");
            e.impact_data = sink.ref(r, rd32(q + 12), "DATA.impact");
            e.placed_object = sink.ref(r, rd32(q + 16), "DATA.placed");
            e.spawn_projectile = sink.ref(r, rd32(q + 20), "DATA.spawn_proj");
            e.force = rdf(q + 24);
            e.damage = rdf(q + 28);
            e.radius = rdf(q + 32);
            e.is_radius = rdf(q + 36);
            if (x->size >= 44) e.vertical = rdf(q + 40);
            if (x->size >= 48) e.flags = rd32(q + 44);
        }
        e.imod = sref(r, d, "MNAM");
        expl.add(r.form_id, e);
        st.expl++;
    });

    // ---- IPDS: the impact model most materials get (issue #4: spell impacts) ----
    std::unordered_map<u32, std::string> ipct_model;
    each("IPCT", [&](const Record &r, const RecordData &d, const std::string &) {
        std::string m = d.zstring(tag("MODL"));
        if (!m.empty()) ipct_model[r.form_id] = esm::normalize_asset_path(m, "meshes/");
    });
    const auto ipct_mark = impact_marks(lo);
    TableB ipds(tag("IPDS"), sizeof(OskRecIpds));
    each("IPDS", [&](const Record &r, const RecordData &d, const std::string &) {
        std::map<std::string, u32> n;
        std::map<u32, u32> marks;
        for (const auto &x : d.subs())
            if (x.type == tag("PNAM") && x.size >= 8) {
                const u32 impact = sink.ref(r, rd32(x.data + 4), "PNAM.impact");
                auto it = ipct_model.find(impact);
                if (it != ipct_model.end()) n[it->second]++;
                marks[impact]++;
            }
        OskRecIpds e{};
        const std::string *best = nullptr;
        for (const auto &kv : n)
            if (!best || kv.second > e.materials) best = &kv.first, e.materials = kv.second;
        if (best) {
            e.model_key = osk_path_key(best->c_str());
            e.model = sink.strp(*best);
        }
        u32 left = 0, most = 0;
        for (const auto &kv : marks)
            if (kv.second > most) left = kv.first, most = kv.second;
        if (const auto it = ipct_mark.find(left); it != ipct_mark.end()) {
            const ImpactMark &m = it->second;
            e.mark_key = osk_path_key(m.tex.c_str());
            e.mark = sink.strp(m.tex);
            std::memcpy(e.mark_w, m.dodt, 8), std::memcpy(e.mark_h, m.dodt + 8, 8);
            e.mark_flags = m.dodt[29];
            std::memcpy(e.mark_color, m.dodt + 32, 3);
        }
        ipds.add(r.form_id, e);
        st.ipds++;
    });

    // ---- HAZD (records v1.6, osk/records_ext.h): hazards spawned by Spawn Hazard effects and explosions ----
    TableB hazd(tag("HAZD"), sizeof(OskRecHazd));
    int hazd_n = 0;
    each("HAZD", [&](const Record &r, const RecordData &d, const std::string &) {
        OskRecHazd h{};
        h.model = model(d, h.model_key);
        h.name = lstr(r, d, tag("FULL"));
        h.image_space = sref(r, d, "MNAM");
        if (const Subrecord *x = d.find(tag("DATA")); x && x->size >= 24) {
            const u8 *q = x->data;
            h.limit = rd32(q);
            h.radius = rdf(q + 4);
            h.lifetime = rdf(q + 8);
            h.image_space_radius = rdf(q + 12);
            h.target_interval = rdf(q + 16);
            h.flags = rd32(q + 20);
            if (x->size >= 28) h.spell = sink.ref(r, rd32(q + 24), "DATA.spell");
            if (x->size >= 32) h.light = sink.ref(r, rd32(q + 28), "DATA.light");
            if (x->size >= 36) h.impact_set = sink.ref(r, rd32(q + 32), "DATA.impact");
            if (x->size >= 40) h.sound = sink.ref(r, rd32(q + 36), "DATA.sound");
        }
        hazd.add(r.form_id, h);
        hazd_n++;
    });

    // ---- DEBR (records v1.6): debris model sets; DATA = {u8 percentage, zstring model, u8 flags}, repeated ----
    TableB debr(tag("DEBR"), sizeof(OskRecDebr));
    int debr_n = 0, debr_models = 0;
    each("DEBR", [&](const Record &r, const RecordData &d, const std::string &) {
        (void)r;
        std::vector<u32> flat;
        for (const auto &x : d.subs()) {
            if (x.type != tag("DATA") || x.size < 2) continue;
            OskRecDebrModel m{};
            m.percentage = x.data[0];
            size_t n = strnlen((const char *)x.data + 1, x.size - 1);
            std::string path((const char *)x.data + 1, n);
            if (1 + n + 1 < x.size) m.flags = x.data[1 + n + 1];
            if (!path.empty()) {
                path = esm::normalize_asset_path(path, "meshes/");
                const u64 k = osk_path_key(path.c_str());
                m.model = sink.strp(path);
                m.model_key_lo = (u32)k;
                m.model_key_hi = (u32)(k >> 32);
            }
            const u32 *u = (const u32 *)&m;
            flat.insert(flat.end(), u, u + 5);
            debr_models++;
        }
        OskRecDebr e{};
        e.models = debr.list(flat, 5);
        debr.add(r.form_id, e);
        debr_n++;
    });
    counts["HAZD"] = hazd_n;
    counts["DEBR"] = debr_n;
    out.push_back(hazd.payload("records:HAZD"));
    out.push_back(debr.payload("records:DEBR"));
    appendf(rep, "\nhazards / debris (records v1.6): HAZD %d, DEBR %d (%d models)\n", hazd_n, debr_n, debr_models);

    // ---- IMAD (imagespace modifiers: Apply / PopTo / ApplyCrossFade from scripts, magic effects, explosions) ----
    TableB imad(tag("IMAD"), sizeof(OskRecImad));
    int imad_n = 0, imad_keys = 0;
    std::map<int, int> imad_track_use;
    {
        std::vector<const Record *> recs;
        for (const Record &r : lo.records())
            if (r.type == tag("IMAD") && lo.winner(r.form_id) == &r && !r.deleted()) recs.push_back(&r);
        RecordData d;
        for (const Record *r : recs) {
            if (!lo.read(*r, d)) continue;
            sink.set_cur(r->type, r->form_id);
            OskRecImad x{};
            if (const Subrecord *dn = d.find(tag("DNAM")); dn && dn->size >= 8) { x.flags = rd32(dn->data); x.duration = rdf(dn->data + 4); }
            std::vector<OskRecImadKey> keys;
            // colour tracks: (time, r, g, b, a); scalar tracks: (time, value)
            auto colour = [&](u32 sub, u32 track) {
                const Subrecord *c = d.find(sub);
                if (!c) return;
                std::vector<OskRecImadKey> k;
                bool any = false;
                for (u32 o = 0; o + 20 <= c->size; o += 20) {
                    OskRecImadKey e{track, rdf(c->data + o), {rdf(c->data + o + 4), rdf(c->data + o + 8), rdf(c->data + o + 12), rdf(c->data + o + 16)}};
                    any |= e.v[3] > 1e-4f;
                    k.push_back(e);
                }
                if (any) keys.insert(keys.end(), k.begin(), k.end());
            };
            auto scalar = [&](u32 sub, u32 track) {
                const Subrecord *c = d.find(sub);
                if (!c) return;
                std::vector<OskRecImadKey> k;
                bool any = false;
                for (u32 o = 0; o + 8 <= c->size; o += 8) {
                    OskRecImadKey e{track, rdf(c->data + o), {rdf(c->data + o + 4), 0, 0, 0}};
                    any |= std::fabs(e.v[0]) > 1e-4f;
                    k.push_back(e);
                }
                if (any) keys.insert(keys.end(), k.begin(), k.end());
            };
            colour(tag("NAM3"), OSK_IMAD_FADE);
            colour(tag("TNAM"), OSK_IMAD_TINT);
            scalar(tag("BNAM"), OSK_IMAD_BLUR);
            scalar(tag("VNAM"), OSK_IMAD_DOUBLE);
            scalar(tag("RNAM"), OSK_IMAD_RADIAL);
            scalar(tag("WNAM"), OSK_IMAD_DOF);
            scalar(tag("NAM4"), OSK_IMAD_MOTION);
            if (std::any_of(keys.begin(), keys.end(), [](const OskRecImadKey &k) { return k.track == OSK_IMAD_RADIAL; })) {
                scalar(tag("SNAM"), OSK_IMAD_RADIAL_UP);
                scalar(tag("UNAM"), OSK_IMAD_RADIAL_START);
                scalar(tag("NAM1"), OSK_IMAD_RADIAL_DOWN);
                scalar(tag("NAM2"), OSK_IMAD_RADIAL_DOWN_START);
                const Subrecord *c = d.find(tag("DNAM"));
                if (c && c->size >= 212 && rd32(c->data + 200)) x.flags |= OSK_IMAD_F_TARGET;
                if (c && c->size >= 212 && !rd32(c->data + 200) && (rdf(c->data + 204) != 0.5f || rdf(c->data + 208) != 0.5f))
                    keys.push_back({OSK_IMAD_RADIAL_CENTER, 0.f, {rdf(c->data + 204), rdf(c->data + 208), 0, 0}});
            }
            // mult / add pairs: subrecord "<i>IAD" (mult) and "<i + 0x40>IAD" (add), i = HDR / cinematic index
            static const struct { u8 i; u32 track; } kPairs[] = {
                {0, OSK_IMAD_EYE_ADAPT}, {1, OSK_IMAD_BLOOM_RADIUS}, {2, OSK_IMAD_BLOOM_THRESHOLD}, {3, OSK_IMAD_BLOOM_SCALE},
                {4, OSK_IMAD_LUM_MIN}, {5, OSK_IMAD_LUM_MAX}, {6, OSK_IMAD_SUNLIGHT}, {7, OSK_IMAD_SKY},
                {0x11, OSK_IMAD_SATURATION}, {0x12, OSK_IMAD_BRIGHTNESS}, {0x13, OSK_IMAD_CONTRAST}};
            for (const auto &pr : kPairs) {
                const u32 tm = (u32)pr.i | ((u32)'I' << 8) | ((u32)'A' << 16) | ((u32)'D' << 24);
                const u32 ta = (u32)(pr.i + 0x40) | ((u32)'I' << 8) | ((u32)'A' << 16) | ((u32)'D' << 24);
                const Subrecord *m = d.find(tm), *a = d.find(ta);
                std::vector<std::pair<f32, f32>> km, ka;
                for (u32 o = 0; m && o + 8 <= m->size; o += 8) km.push_back({rdf(m->data + o), rdf(m->data + o + 4)});
                for (u32 o = 0; a && o + 8 <= a->size; o += 8) ka.push_back({rdf(a->data + o), rdf(a->data + o + 4)});
                bool any = false;
                for (auto &k : km) any |= std::fabs(k.second - 1.f) > 1e-4f;
                for (auto &k : ka) any |= std::fabs(k.second) > 1e-4f;
                if (!any) continue;
                // both curves sampled at the union of their key times
                auto at = [](const std::vector<std::pair<f32, f32>> &c, f32 t, f32 def) {
                    if (c.empty()) return def;
                    if (t <= c.front().first) return c.front().second;
                    for (size_t i = 1; i < c.size(); i++)
                        if (t <= c[i].first) {
                            const f32 span = c[i].first - c[i - 1].first;
                            const f32 u = span > 1e-6f ? (t - c[i - 1].first) / span : 1.f;
                            return c[i - 1].second + (c[i].second - c[i - 1].second) * u;
                        }
                    return c.back().second;
                };
                std::vector<f32> times;
                for (auto &k : km) times.push_back(k.first);
                for (auto &k : ka) times.push_back(k.first);
                std::sort(times.begin(), times.end());
                times.erase(std::unique(times.begin(), times.end(), [](f32 p, f32 q) { return std::fabs(p - q) < 1e-6f; }), times.end());
                for (f32 t : times) keys.push_back(OskRecImadKey{pr.track, t, {at(km, t, 1.f), at(ka, t, 0.f), 0, 0}});
            }
            std::stable_sort(keys.begin(), keys.end(), [](const OskRecImadKey &p, const OskRecImadKey &q) {
                return p.track != q.track ? p.track < q.track : p.time < q.time;
            });
            for (auto &k : keys) imad_track_use[(int)k.track]++;
            std::vector<u32> flat(keys.size() * 6);
            if (!keys.empty()) std::memcpy(flat.data(), keys.data(), flat.size() * 4);
            x.keys = imad.list(flat, 6);
            imad.add(r->form_id, x);
            imad_n++;
            imad_keys += (int)keys.size();
            sink.note(*r, d.zstring(tag("EDID")));
        }
    }
    counts["IMAD"] = imad_n;
    out.push_back(imad.payload("records:IMAD"));
    appendf(rep, "\nimagespace modifiers: IMAD %d, %d key frames; keys per track:", imad_n, imad_keys);
    for (auto &kv : imad_track_use) appendf(rep, " %d:%d", kv.first, kv.second);
    appendf(rep, "\n");

    auto push = [&](TableB &t, const char *name, int n) {
        counts[name + 8] = n;
        out.push_back(t.payload(name));
    };
    push(spel, "records:SPEL", st.spel);
    push(mgef, "records:MGEF", st.mgef);
    push(ench, "records:ENCH", st.ench);
    push(efcd, "records:EFCD", (int)efcd.rows.size());
    push(shou, "records:SHOU", st.shou);
    push(woop, "records:WOOP", st.woop);
    push(proj, "records:PROJ", st.proj);
    push(ligh, "records:LIGH", st.ligh);
    push(arto, "records:ARTO", st.arto);
    push(expl, "records:EXPL", st.expl);
    push(ipds, "records:IPDS", st.ipds);
    appendf(rep, "\nmagic (M1): SPEL %d, MGEF %d, ENCH %d, SHOU %d, WOOP %d, PROJ %d, LIGH %d, ARTO %d, EXPL %d, IPDS %d\n", st.spel,
            st.mgef, st.ench, st.shou, st.woop, st.proj, st.ligh, st.arto, st.expl, st.ipds);
    appendf(rep, "  spell cost formula vs stored SPIT cost (auto-calc spells): %d / %d within +-1\n", st.cost_match,
            st.cost_checked);
    for (const auto &s : cost_samples) appendf(rep, "      differs: %s\n", s.c_str());
    if (stats_out) *stats_out = st;
}

}  // namespace rec
}  // namespace osk
