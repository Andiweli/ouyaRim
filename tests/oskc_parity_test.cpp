// Host tests for the offline-compiler parity pass (records contract v1.6, osk/records_ext.h): issue #9 scripted-ACTI
// refs in 'REFL', quest alias extras ('QALX'), SCRL / LVSP / HAZD / CSTY / ECZN / SPGD / ASPC / REVB / EQUP / DEBR /
// PRKE tables, THREECOMP24 / STRAIGHT16 quaternions, checkerboard terrain occluder cells, --plugins expansion.
// Synthetic records only (tests/oskc_world_builders.h); never Bethesda data.
#include "oskc_world_builders.h"

#include "hkx.h"
#include "occ_terrain.h"
#include "plugin_list.h"
#include "quest_records.h"
#include "records_convert.h"

#include <osk/hash.h>
#include <osk/records_ext.h>
#include <osk/records_magic.h>
#include <osk/records_quest.h>

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <unistd.h>

using namespace osk;
namespace esm = osk::esm;

static const u8 *table(const rec::Result &r, const char (&t)[5]) {
    for (const auto &p : r.payloads) if (p.key == rec::table_key(tag(t))) return p.bytes.data();
    return nullptr;
}
static const char *pstr(const rec::Result &r, u32 off) {
    const u8 *p = table(r, "STRP");
    return (const char *)p + ((const OskRecTableHeader *)p)->rows_offset + off;
}
// VMAD with one script (version 5, object format 2, no properties)
static Bytes vmad(const std::string &script) {
    Bytes b;
    put(b, (s16)5); put(b, (s16)2); put(b, (u16)1);
    put(b, (u16)script.size());
    b.insert(b.end(), script.begin(), script.end());
    b.push_back(0);           // status
    put(b, (u16)0);           // properties
    return b;
}
static Bytes ctda(u8 type, f32 value, u16 func, u32 p1, u32 p2, u32 run_on) {
    Bytes b;
    b.push_back(type); b.insert(b.end(), 3, 0);
    put(b, value); put(b, func); put(b, (u16)0); put(b, p1); put(b, p2); put(b, run_on); put(b, (u32)0); put(b, (s32)-1);
    return b;
}
static Bytes efit(f32 mag, u32 area, u32 dur) { Bytes b; put(b, mag); put(b, area); put(b, dur); return b; }

static Bytes make_parity_plugin() {
    // ---- activators: a Standing Stone (scripted base), a plain activator (no VMAD) ----
    Bytes acti = group(label_tag("ACTI"), 0,
                       cat({record("ACTI", 0, 0x100, cat({sub("EDID", zs("TestWarriorStone")), sub("VMAD", vmad("doomstonescript"))})),
                            record("ACTI", 0, 0x101, cat({sub("EDID", zs("TestPlainActivator"))}))}));
    Bytes mgef = group(label_tag("MGEF"), 0, record("MGEF", 0, 0x200, cat({sub("EDID", zs("TestFireDamage"))})));
    Bytes spel = group(label_tag("SPEL"), 0, record("SPEL", 0, 0x210, cat({sub("EDID", zs("TestSpell"))})));
    // ---- SCRL ----
    Bytes spit;
    put(spit, (u32)120); put(spit, (u32)0x1); put(spit, (u32)0); put(spit, 0.5f); put(spit, (u32)1); put(spit, (u32)2);
    put(spit, 0.f); put(spit, 4096.f); put(spit, (u32)0);
    Bytes sdata;
    put(sdata, (u32)87); put(sdata, 0.5f);
    Bytes scrl = group(label_tag("SCRL"), 0,
                       record("SCRL", 0, 0x300,
                              cat({sub("EDID", zs("TestScrollFireball")), sub("FULL", zs("Scroll of Fireball")),
                                   sub("MODL", zs("Clutter\\Scroll.nif")), sub("ETYP", pod((u32)0x13F44)), sub("DESC", zs("Boom")),
                                   sub("DATA", sdata), sub("SPIT", spit),
                                   sub("EFID", pod((u32)0x200)), sub("EFIT", efit(40.f, 15, 0)),
                                   sub("EFID", pod((u32)0x200)), sub("EFIT", efit(10.f, 0, 5)),
                                   sub("CTDA", ctda(0, 1.f, 448, 0, 0, 0))})));
    // ---- LVSP ----
    Bytes lvlo;
    put(lvlo, (u16)10); put(lvlo, (u16)0); put(lvlo, (u32)0x210); put(lvlo, (u16)1); put(lvlo, (u16)0);
    Bytes lvsp = group(label_tag("LVSP"), 0,
                       record("LVSP", 0, 0x310, cat({sub("EDID", zs("TestLvlSpell")), sub("LVLD", {30}), sub("LVLF", {1}),
                                                     sub("LLCT", {1}), sub("LVLO", lvlo)})));
    // ---- HAZD ----
    Bytes hdata;
    put(hdata, (u32)3); put(hdata, 128.f); put(hdata, 10.f); put(hdata, 64.f); put(hdata, 0.3f); put(hdata, (u32)0x10);
    put(hdata, (u32)0x210); put(hdata, (u32)0); put(hdata, (u32)0); put(hdata, (u32)0);
    Bytes hazd = group(label_tag("HAZD"), 0,
                       record("HAZD", 0, 0x320, cat({sub("EDID", zs("TestFireHazard")), sub("FULL", zs("Fire")),
                                                     sub("MODL", zs("Magic\\FireHazard.nif")), sub("DATA", hdata)})));
    // ---- CSTY ----
    Bytes csty = group(label_tag("CSTY"), 0,
                       record("CSTY", 0, 0x330,
                              cat({sub("EDID", zs("TestCombatStyle")), sub("CSGD", floats({0.75f, 0.25f, 1, 1, 0.5f, 2, 0, 0.1f, 0.2f, 0.33f})),
                                   sub("CSMD", floats({1, 2, 3, 4, 5, 6, 7, 8})), sub("CSCR", floats({0.2f, 0.3f, 0.4f, 5})),
                                   sub("CSLR", floats({0.6f})), sub("CSFL", floats({1, 2, 3, 4, 5, 6, 7, 8})),
                                   sub("DATA", pod((u32)OSK_CSTY_F_FLANKING))})));
    // ---- ECZN ----
    Bytes edata;
    put(edata, (u32)0x340); put(edata, (u32)0x341); edata.push_back((u8)(s8)-1); edata.push_back(6); edata.push_back(1);
    edata.push_back(30);
    Bytes eczn = group(label_tag("ECZN"), 0, record("ECZN", 0, 0x342, cat({sub("EDID", zs("TestZone")), sub("DATA", edata)})));
    Bytes fact = group(label_tag("FACT"), 0, record("FACT", 0, 0x340, cat({sub("EDID", zs("TestBandits"))})));
    Bytes lctn = group(label_tag("LCTN"), 0, record("LCTN", 0, 0x341, cat({sub("EDID", zs("TestLocation"))})));
    // ---- SPGD ----
    Bytes gdata;
    for (f32 v : {-1000.f, 0.f, 2.f, 30.f, 0.f, 0.f, 0.f}) put(gdata, v);
    for (u32 v : {1u, 1u, (u32)OSK_SPGD_RAIN, 4096u}) put(gdata, v);
    put(gdata, 800.f);
    Bytes spgd = group(label_tag("SPGD"), 0,
                       record("SPGD", 0, 0x350, cat({sub("EDID", zs("TestRain")), sub("DATA", gdata), sub("ICON", zs("Sky\\RainDrop.dds"))})));
    // ---- ASPC / REVB ----
    Bytes rdata = {0xD0, 0x07, 0x88, 0x13, (u8)(s8)-10, (u8)(s8)-20, (u8)(s8)-3, (u8)(s8)-6, 50, 7, 11, 100, 90, 0};
    Bytes revb = group(label_tag("REVB"), 0, record("REVB", 0, 0x360, cat({sub("EDID", zs("TestCave")), sub("DATA", rdata)})));
    Bytes aspc = group(label_tag("ASPC"), 0,
                       record("ASPC", 0, 0x361, cat({sub("EDID", zs("TestCaveSpace")), sub("BNAM", pod((u32)0x360))})));
    // ---- EQUP ----
    Bytes equp = group(label_tag("EQUP"), 0,
                       cat({record("EQUP", 0, 0x370, cat({sub("EDID", zs("TestEither")), sub("PNAM", cat({pod((u32)0x371), pod((u32)0x372)})),
                                                          sub("DATA", pod((u32)OSK_EQUP_F_USE_ALL_PARENTS))})),
                            record("EQUP", 0, 0x371, cat({sub("EDID", zs("TestLeft")), sub("DATA", pod((u32)0))})),
                            record("EQUP", 0, 0x372, cat({sub("EDID", zs("TestRight")), sub("DATA", pod((u32)0))}))}));
    // ---- DEBR ----
    Bytes d1 = cat({Bytes{25}, zs("Debris\\RockA.nif"), Bytes{1}}), d2 = cat({Bytes{75}, zs("Debris\\RockB.nif"), Bytes{0}});
    Bytes debr = group(label_tag("DEBR"), 0,
                       record("DEBR", 0, 0x380, cat({sub("EDID", zs("TestDebris")), sub("DATA", d1), sub("MODT", Bytes(12, 0)), sub("DATA", d2)})));
    // ---- PERK: availability condition, ability entry, entry point with a tabbed condition + float parameter ----
    Bytes perk = group(label_tag("PERK"), 0,
                       record("PERK", 0, 0x390,
                              cat({sub("EDID", zs("TestPerk")), sub("CTDA", ctda(0, 20.f, 277, 9, 0, 0)), sub("DATA", Bytes{0, 0, 1, 1, 0}),
                                   sub("NNAM", pod((u32)0x391)),
                                   sub("PRKE", Bytes{1, 0, 0}), sub("DATA", pod((u32)0x210)), sub("PRKF", {}),
                                   sub("PRKE", Bytes{2, 0, 1}), sub("DATA", Bytes{0, 3, 2}), sub("PRKC", Bytes{1}),
                                   sub("CTDA", ctda(0, 1.f, 560, 0x20, 0, 0)), sub("EPFT", Bytes{1}), sub("EPF2", zs("Shout")),
                                   sub("EPF3", pod((u16)0)), sub("EPFD", pod(1.25f)), sub("PRKF", {})})));
    Bytes perk2 = group(label_tag("PERK"), 0, record("PERK", 0, 0x391, cat({sub("EDID", zs("TestPerk2"))})));
    // ---- QUST: an alias with spells, inventory, a faction, keywords ----
    Bytes qust = group(label_tag("QUST"), 0,
                       record("QUST", 0, 0x400,
                              cat({sub("EDID", zs("TestQuest")), sub("DNAM", Bytes(12, 0)),
                                   sub("ALST", pod((u32)3)), sub("ALID", zs("Hero")), sub("ALSP", pod((u32)0x210)),
                                   sub("COCT", pod((u32)1)), sub("CNTO", cat({pod((u32)0x300), pod((s32)2)})),
                                   sub("ALFC", pod((u32)0x340)), sub("KSIZ", pod((u32)1)), sub("KWDA", pod((u32)0x20)), sub("ALED", {})})));
    Bytes kywd = group(label_tag("KYWD"), 0, record("KYWD", 0, 0x20, sub("EDID", zs("TestKeyword"))));
    // ---- interior cell: stone ref (non-persistent, no own VMAD), plain activator ref ----
    Bytes icell = record("CELL", 0, 0x500, cat({sub("EDID", zs("TestStoneCell")), sub("DATA", pod((u16)0x1))}));
    Bytes stone = refr(0x501, 0, 0x100, {10, 20, 30, 0, 0, 0});
    Bytes plain = refr(0x502, 0, 0x101, {0, 0, 0, 0, 0, 0});
    // an unscripted activator's trigger box; a ref with an activate parent, and that parent (nothing else names either)
    Bytes vol;
    for (f32 v : {64.f, 32.f, 16.f, 0.f, 0.f, 0.f, 0.f}) put(vol, v);
    put(vol, (u32)1);
    Bytes pos = floats({1, 2, 3, 0, 0, 0});
    Bytes box = record("REFR", 0, 0x503, cat({sub("NAME", pod((u32)0x101)), sub("XPRM", vol), sub("DATA", pos)}));
    Bytes child = record("REFR", 0, 0x504, cat({sub("NAME", pod((u32)0x101)), sub("XAPD", Bytes{1}),
                                                sub("XAPR", cat({pod((u32)0x505), pod(0.5f)})), sub("DATA", pos)}));
    Bytes parent = refr(0x505, 0, 0x101, {4, 5, 6, 0, 0, 0});
    Bytes ich = group(0x500, esm::GRP_CELL_CHILDREN, group(0x500, esm::GRP_CELL_TEMPORARY, cat({stone, plain, box, child, parent})));
    Bytes cells = group(label_tag("CELL"), 0, group(0, esm::GRP_INTERIOR_BLOCK, group(0, esm::GRP_INTERIOR_SUBBLOCK, cat({icell, ich}))));
    return cat({tes4(esm::REC_MASTER, {}), kywd, fact, acti, mgef, spel, scrl, lvsp, hazd, csty, eczn, lctn, spgd, revb, aspc,
                equp, debr, perk, perk2, qust, cells});
}

static void test_records_v16() {
    esm::LoadOrder lo;
    lo.add_bytes("Parity.esm", make_parity_plugin());
    std::string err;
    CHECK(lo.build(&err));
    rec::Options opt;
    rec::Result res;
    CHECK(rec::convert_records(lo, nullptr, opt, res, &err));

    // issue #9: the stone ref is in REFL (base script flag), the plain activator ref is not
    const u8 *rl = table(res, "REFL");
    CHECK(rl != nullptr);
    if (rl) {
        const OskRecRefLoc *s = (const OskRecRefLoc *)osk_rec_find(rl, 0x501);
        CHECK(s && s->base == 0x100 && s->cell == 0x500 && (s->flags & OSK_REFL_BASE_SCRIPT) && !(s->flags & OSK_REFL_PERSISTENT));
        CHECK(s && s->pos[0] == 10.f && s->pos[2] == 30.f);
        CHECK(osk_rec_find(rl, 0x502) == nullptr);
        const OskRecRefLoc *b = (const OskRecRefLoc *)osk_rec_find(rl, 0x503), *c = (const OskRecRefLoc *)osk_rec_find(rl, 0x504);
        const OskRecRefLoc *p = (const OskRecRefLoc *)osk_rec_find(rl, 0x505);
        CHECK(b && b->base == 0x101 && b->cell == 0x500 && !b->flags);
        CHECK(c && c->flags == rec::kReflParentActivateOnly);
        CHECK(p && p->pos[1] == 5.f && !p->flags);
    }
    // QALX
    const u8 *qx = table(res, "QALX");
    const OskRecQuestAliasExtras *ax = qx ? (const OskRecQuestAliasExtras *)osk_rec_find(qx, 0x400) : nullptr;
    CHECK(ax && ax->extras.count == 4);
    if (ax) {
        const OskRecQuestAliasExtra *e = (const OskRecQuestAliasExtra *)osk_rec_list(qx, ax->extras, 4);
        CHECK(e[0].alias == 3 && e[0].kind == OSK_QALX_SPELL && e[0].form == 0x210);
        CHECK(e[1].kind == OSK_QALX_ITEM && e[1].form == 0x300 && e[1].count == 2);
        CHECK(e[2].kind == OSK_QALX_FACTION && e[2].form == 0x340);
        CHECK(e[3].kind == OSK_QALX_KEYWORD && e[3].form == 0x20);
    }
    // the alias name stays in QUST (ALID)
    const u8 *qt = table(res, "QUST");
    const OskRecQust *q = qt ? (const OskRecQust *)osk_rec_find(qt, 0x400) : nullptr;
    CHECK(q && q->aliases.count == 1);
    if (q) CHECK(std::string(pstr(res, ((const OskRecQuestAlias *)osk_rec_list(qt, q->aliases, 16))->name)) == "Hero");

    // SCRL
    const u8 *st = table(res, "SCRL");
    const OskRecScrl *sc = st ? (const OskRecScrl *)osk_rec_find(st, 0x300) : nullptr;
    CHECK(sc && std::string(pstr(res, sc->item.name)) == "Scroll of Fireball" && sc->item.value == 87 && sc->item.weight == 0.5f);
    CHECK(sc && std::string(pstr(res, sc->item.model)) == "meshes/clutter/scroll.nif");
    CHECK(sc && sc->base_cost == 120 && sc->flags == 1 && sc->cast_type == 1 && sc->delivery == 2 && sc->range == 4096.f);
    CHECK(sc && sc->equip_type == 0x13F44 && std::string(pstr(res, sc->desc)) == "Boom");
    CHECK(sc && sc->effects.count == 2 && sc->cond_mask == 0x2);
    if (sc) {
        const u32 *e = osk_rec_list(st, sc->effects, 4);
        f32 m;
        std::memcpy(&m, &e[1], 4);
        CHECK(e[0] == 0x200 && m == 40.f && e[2] == 15 && e[7] == 5);
    }
    // LVSP
    const u8 *lt = table(res, "LVSP");
    const OskRecLvsp *lv = lt ? (const OskRecLvsp *)osk_rec_find(lt, 0x310) : nullptr;
    CHECK(lv && lv->chance_none == 30 && lv->flags == 1 && lv->entries.count == 1);
    if (lv) { const u32 *e = osk_rec_list(lt, lv->entries, 3); CHECK(e[0] == 10 && e[1] == 0x210 && e[2] == 1); }
    // HAZD
    const OskRecHazd *hz = (const OskRecHazd *)osk_rec_find(table(res, "HAZD"), 0x320);
    CHECK(hz && hz->limit == 3 && hz->radius == 128.f && hz->lifetime == 10.f && hz->image_space_radius == 64.f);
    CHECK(hz && hz->target_interval == 0.3f && hz->flags == OSK_HAZD_F_DROP_TO_GROUND && hz->spell == 0x210);
    CHECK(hz && hz->model_key == osk_path_key("meshes/magic/firehazard.nif") && std::string(pstr(res, hz->name)) == "Fire");
    // CSTY
    const OskRecCsty *cs = (const OskRecCsty *)osk_rec_find(table(res, "CSTY"), 0x330);
    CHECK(cs && cs->offensive_mult == 0.75f && cs->defensive_mult == 0.25f && cs->equip_ranged == 2.f && cs->avoid_threat_chance == 0.33f);
    CHECK(cs && cs->melee[OSK_CSTY_MELEE_BASH] == 4.f && cs->close_stalk_time == 5.f && cs->long_range_strafe_mult == 0.6f);
    CHECK(cs && cs->flight[OSK_CSTY_FLIGHT_FLYING_ATTACK_CHANCE] == 8.f && cs->flags == OSK_CSTY_F_FLANKING);
    // ECZN
    const OskRecEczn *ez = (const OskRecEczn *)osk_rec_find(table(res, "ECZN"), 0x342);
    CHECK(ez && ez->owner == 0x340 && ez->location == 0x341 && ez->rank == -1 && ez->min_level == 6 && ez->flags == 1 &&
          ez->max_level == 30);
    // SPGD
    const OskRecSpgd *sg = (const OskRecSpgd *)osk_rec_find(table(res, "SPGD"), 0x350);
    CHECK(sg && sg->gravity_velocity == -1000.f && sg->particle_size_y == 30.f && sg->box_size == 4096 && sg->density == 800.f);
    CHECK(sg && sg->type == OSK_SPGD_RAIN && std::string(pstr(res, sg->texture)) == "textures/sky/raindrop.dds");
    // ASPC / REVB
    const OskRecAspc *as = (const OskRecAspc *)osk_rec_find(table(res, "ASPC"), 0x361);
    CHECK(as && as->reverb == 0x360 && as->ambient_sound == 0);
    const OskRecRevb *rv = (const OskRecRevb *)osk_rec_find(table(res, "REVB"), 0x360);
    CHECK(rv && rv->decay_time_ms == 2000 && rv->hf_reference_hz == 5000 && rv->room_filter == -10 && rv->reflect_gain == -3);
    CHECK(rv && rv->reverb_gain == -6 && std::fabs(rv->hf_ratio - 0.5f) < 1e-6f && rv->diffusion == 100 && rv->density == 90);
    // EQUP
    const u8 *eq = table(res, "EQUP");
    const OskRecEqup *ep = eq ? (const OskRecEqup *)osk_rec_find(eq, 0x370) : nullptr;
    CHECK(ep && ep->flags == OSK_EQUP_F_USE_ALL_PARENTS && ep->parents.count == 2);
    if (ep) { const u32 *p = osk_rec_list(eq, ep->parents, 1); CHECK(p[0] == 0x371 && p[1] == 0x372); }
    // DEBR
    const u8 *db = table(res, "DEBR");
    const OskRecDebr *dr = db ? (const OskRecDebr *)osk_rec_find(db, 0x380) : nullptr;
    CHECK(dr && dr->models.count == 2);
    if (dr) {
        const OskRecDebrModel *m = (const OskRecDebrModel *)osk_rec_list(db, dr->models, 5);
        CHECK(m[0].percentage == 25 && m[0].flags == OSK_DEBR_F_HAS_COLLISION && std::string(pstr(res, m[0].model)) == "meshes/debris/rocka.nif");
        const u64 k = osk_path_key("meshes/debris/rockb.nif");
        CHECK(m[1].percentage == 75 && m[1].flags == 0 && m[1].model_key_lo == (u32)k && m[1].model_key_hi == (u32)(k >> 32));
    }
    // PRKE
    const u8 *pk = table(res, "PRKE");
    const OskRecPerkEntries *pe = pk ? (const OskRecPerkEntries *)osk_rec_find(pk, 0x390) : nullptr;
    CHECK(pe && pe->entries.count == 2 && pe->conds.count == 1 && pe->perk_conds.count == 1 && pe->next_perk == 0x391);
    if (pe) {
        const OskRecPerkEntry *e = (const OskRecPerkEntry *)osk_rec_list(pk, pe->entries, 8);
        CHECK(e[0].type == OSK_PERK_ENTRY_ABILITY && e[0].form == 0x210 && e[0].cond_count == 0);
        CHECK(e[1].type == OSK_PERK_ENTRY_POINT && e[1].priority == 1 && e[1].entry_point == 0 && e[1].function == 3 &&
              e[1].cond_tabs == 2);
        CHECK(e[1].param_type == OSK_PERK_PARAM_FLOAT && e[1].value[0] == 1.25f && e[1].cond_first == 0 && e[1].cond_count == 1);
        CHECK(std::string(pstr(res, e[1].label)) == "Shout");
        const OskRecPerkCond *c = (const OskRecPerkCond *)osk_rec_list(pk, pe->conds, 9);
        CHECK(c[0].tab == 1 && c[0].cond.func == 560 && c[0].cond.value.f == 1.f);
        const OskRecCond *pc = (const OskRecCond *)osk_rec_list(pk, pe->perk_conds, 8);
        CHECK(pc[0].func == 277 && pc[0].value.f == 20.f);
    }
    CHECK(osk_rec_find(pk, 0x391) == nullptr);  // no entries, no conditions: no row
    // FDIR: new record types are directed to their tables; perks stay with ui_records.osk
    const u32 *fd = (const u32 *)osk_rec_find(table(res, "FDIR"), 0x300);
    CHECK(fd && *fd == tag("SCRL"));
    CHECK(osk_rec_find(table(res, "FDIR"), 0x390) == nullptr);
    CHECK(res.counts["SCRL"] == 1 && res.counts["HAZD"] == 1 && res.counts["PRKE"] == 1 && res.counts["QALX"] == 1);
    // every table: keys strictly ascending
    for (const auto &p : res.payloads) {
        const OskRecTableHeader *th = (const OskRecTableHeader *)p.bytes.data();
        if (th->magic != OSK_RECORDS_MAGIC || !th->keys_offset) continue;
        const u32 *k = (const u32 *)(p.bytes.data() + th->keys_offset);
        for (u32 i = 1; i < th->count; i++) CHECK(k[i - 1] < k[i]);
    }
}

// ---------------- HKX quaternion codecs ----------------
static double quat_angle_deg(const double a[4], const double b[4]) {
    double d = std::fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
    return 2.0 * std::acos(std::min(1.0, d)) * 57.29577951308232;
}
static void test_hkx_quats() {
    double max24 = 0, max16 = 0;
    u32 seed = 12345;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return ((seed >> 8) & 0xFFFF) / 32767.5 - 1.0; };
    for (int i = 0; i < 2000; i++) {
        double q[4] = {rnd(), rnd(), rnd(), rnd()};
        double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (n < 1e-3) continue;
        for (double &x : q) x /= n;
        u8 b3[3], b2[2];
        double d[4];
        oskanim::hkx_quat_encode_threecomp24(q, b3);
        oskanim::hkx_quat_threecomp24(b3, d);
        max24 = std::max(max24, quat_angle_deg(q, d));
        CHECK(std::fabs(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] + d[3] * d[3] - 1.0) < 0.05);
        oskanim::hkx_quat_encode_straight16(q, b2);
        oskanim::hkx_quat_straight16(b2, d);
        max16 = std::max(max16, quat_angle_deg(q, d));
    }
    CHECK(max24 < 2.5);   // 7-bit components
    CHECK(max16 < 25.0);  // 4-bit components
    // explicit bit layout: identity = all components at centre, largest index 3 (w), positive
    u32 v = 63u | 63u << 7 | 63u << 14 | 3u << 21;
    const u8 id24b[3] = {(u8)v, (u8)(v >> 8), (u8)(v >> 16)};
    double d[4];
    oskanim::hkx_quat_threecomp24(id24b, d);
    CHECK(std::fabs(d[3] - 1.0) < 1e-9 && std::fabs(d[0]) < 1e-9);
    v |= 1u << 23;  // sign: w negative (the same rotation)
    const u8 neg[3] = {(u8)v, (u8)(v >> 8), (u8)(v >> 16)};
    oskanim::hkx_quat_threecomp24(neg, d);
    CHECK(std::fabs(d[3] + 1.0) < 1e-9);
    u16 s = (u16)(7u | 7u << 4 | 7u << 8 | 3u << 12);
    oskanim::hkx_quat_straight16((const u8 *)&s, d);
    CHECK(std::fabs(d[3] - 1.0) < 1e-9);
    // 90 degrees about z: (0, 0, s, s), largest component z (index 2) when w is slightly smaller
    const double qz[4] = {0, 0, 0.7072, 0.7070};
    u8 b[3];
    oskanim::hkx_quat_encode_threecomp24(qz, b);
    oskanim::hkx_quat_threecomp24(b, d);
    CHECK(((b[2] >> 5) & 3) == 2 && quat_angle_deg(qz, d) < 1.0);
}

// ---------------- terrain occluder cells ----------------
static void test_occ_terrain() {
    // a bumpy fine heightfield
    float H[33][33];
    for (int y = 0; y <= 32; y++)
        for (int x = 0; x <= 32; x++) H[y][x] = 100.f * std::sin(x * 0.7f) * std::cos(y * 0.45f) + ((x * 7 + y * 13) % 5) * 9.f;
    CHECK(oska::terrain_quad_odd(1, 0) && !oska::terrain_quad_odd(1, 1) && oska::terrain_quad_odd(2, 3));
    // fine surface follows the checkerboard: the centre of an odd quad is the mean of its SE-NW diagonal
    CHECK(std::fabs(oska::terrain_fine_height(H, 1.5f, 0.5f) - 0.5f * (H[0][2] + H[1][1])) < 1e-4f);
    CHECK(std::fabs(oska::terrain_fine_height(H, 0.5f, 0.5f) - 0.5f * (H[0][0] + H[1][1])) < 1e-4f);
    CHECK(oska::terrain_fine_height(H, 3.f, 7.f) == H[7][3]);
    for (oska::OccTerrainSplit mode : {oska::OccTerrainSplit::Fixed, oska::OccTerrainSplit::Checkerboard, oska::OccTerrainSplit::Both}) {
        float C[5][5];
        for (int y = 0; y < 5; y++)
            for (int x = 0; x < 5; x++) C[y][x] = H[y * 8][x * 8] - 8.f;
        oska::occ_terrain_lower(H, C, 8.f, mode);
        // dense sampling: the coarse surface (for each split the mode covers) is below the fine surface everywhere
        int bad = 0;
        for (int qy = 0; qy < 4; qy++)
            for (int qx = 0; qx < 4; qx++)
                for (int sy = 0; sy <= 32; sy++)
                    for (int sx = 0; sx <= 32; sx++) {
                        const float u = sx / 32.f, v = sy / 32.f;
                        const float fine = oska::terrain_fine_height(H, qx * 8 + u * 8, qy * 8 + v * 8);
                        for (int odd = 0; odd < 2; odd++) {
                            const bool covered = mode == oska::OccTerrainSplit::Both ||
                                                 (mode == oska::OccTerrainSplit::Fixed && !odd) ||
                                                 (mode == oska::OccTerrainSplit::Checkerboard && odd == (int)oska::terrain_quad_odd(qx, qy));
                            if (!covered) continue;
                            if (oska::occ_coarse_height(C, qx, qy, u, v, odd != 0) > fine - 8.f + 1e-3f) bad++;
                        }
                    }
        CHECK(bad == 0);
    }
}

// ---------------- --plugins expansion ----------------
struct FakeData { std::map<std::string, Bytes> files; };
static bool fake_header(void *user, const std::string &name, std::vector<u8> &out) {
    auto &f = ((FakeData *)user)->files;
    for (auto &kv : f) {
        std::string a = kv.first, b = name;
        for (auto &c : a) c = (char)std::tolower((unsigned char)c);
        for (auto &c : b) c = (char)std::tolower((unsigned char)c);
        if (a == b) { out = kv.second; return true; }
    }
    return false;
}
static void test_plugin_list() {
    FakeData fd;
    fd.files["Skyrim.esm"] = tes4(esm::REC_MASTER, {});
    fd.files["Update.esm"] = tes4(esm::REC_MASTER, {"Skyrim.esm"});
    fd.files["Dawnguard.esm"] = tes4(esm::REC_MASTER, {"Skyrim.esm", "Update.esm"});
    fd.files["HearthFires.esm"] = tes4(esm::REC_MASTER, {"Skyrim.esm", "Update.esm"});
    fd.files["Dragonborn.esm"] = tes4(esm::REC_MASTER, {"Skyrim.esm", "Update.esm"});
    fd.files["MyMod.esp"] = tes4(0, {"Skyrim.esm", "Dawnguard.esm"});
    esm::PluginListResult r;
    std::string err;
    CHECK(esm::expand_plugin_list("/data", "auto", r, &err, fake_header, &fd));
    CHECK(r.plugins == std::vector<std::string>({"Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"}));
    // default list unchanged
    CHECK(esm::expand_plugin_list("/data", esm::kDefaultPlugins, r, &err, fake_header, &fd));
    CHECK(r.plugins == std::vector<std::string>({"Skyrim.esm", "Update.esm"}) && r.notes.empty());
    // a mod listed first: its masters (Dawnguard pulled in) come before it, ESMs before ESPs
    CHECK(esm::expand_plugin_list("/data", "MyMod.esp,Skyrim.esm", r, &err, fake_header, &fd));
    CHECK(r.plugins.size() == 4 && r.plugins.back() == "MyMod.esp" && r.plugins[0] == "Skyrim.esm");
    bool dg_before = false;
    for (size_t i = 0; i + 1 < r.plugins.size(); i++) dg_before |= r.plugins[i] == "Dawnguard.esm";
    CHECK(dg_before && !r.notes.empty());
    // duplicates (case-insensitive) collapse; missing plugin / master is an error
    CHECK(esm::expand_plugin_list("/data", "Skyrim.esm,skyrim.ESM,Update.esm", r, &err, fake_header, &fd) && r.plugins.size() == 2);
    CHECK(!esm::expand_plugin_list("/data", "Skyrim.esm,Nope.esp", r, &err, fake_header, &fd) && !err.empty());
    fd.files["Broken.esp"] = tes4(0, {"Missing.esm"});
    CHECK(!esm::expand_plugin_list("/data", "Skyrim.esm,Broken.esp", r, &err, fake_header, &fd) && err.find("Missing.esm") != std::string::npos);
    // plugins.txt with '*' markers and comments
    char dir[] = "/tmp/osk-plugins-XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    const std::string txt = std::string(dir) + "/plugins.txt";
    if (FILE *f = std::fopen(txt.c_str(), "wb")) {
        std::fputs("# load order\r\n*Skyrim.esm\r\n*Update.esm\r\n\r\n*Dragonborn.esm\r\n", f);
        std::fclose(f);
    }
    CHECK(esm::expand_plugin_list(dir, "@plugins.txt", r, &err, fake_header, &fd));
    CHECK(r.plugins == std::vector<std::string>({"Skyrim.esm", "Update.esm", "Dragonborn.esm"}));
    CHECK(esm::expand_plugin_list("/elsewhere", txt, r, &err, fake_header, &fd) && r.plugins.size() == 3);
    std::remove(txt.c_str());
    rmdir(dir);
    // a LoadOrder built from the expansion resolves DLC form ids to their load index
    esm::LoadOrder lo;
    lo.add_bytes("Skyrim.esm", cat({tes4(esm::REC_MASTER, {}), group(label_tag("KYWD"), 0, record("KYWD", 0, 0x10, sub("EDID", zs("A"))))}));
    lo.add_bytes("Update.esm", tes4(esm::REC_MASTER, {"Skyrim.esm"}));
    lo.add_bytes("Dawnguard.esm", cat({tes4(esm::REC_MASTER, {"Skyrim.esm", "Update.esm"}),
                                       group(label_tag("KYWD"), 0, record("KYWD", 0, 0x02000800, sub("EDID", zs("DLC1Kw"))))}));
    CHECK(lo.build(&err));
    CHECK(lo.winner(0x02000800) != nullptr && lo.resolve(2, 0x00000010) == 0x00000010);
}

int main() {
    test_records_v16();
    test_hkx_quats();
    test_occ_terrain();
    test_plugin_list();
    std::printf("oskc_parity_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
