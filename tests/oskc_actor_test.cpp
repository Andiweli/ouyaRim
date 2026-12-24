// Host test for the F3 actor tables (tools/oskc/actor_records.cpp, shared/include/osk/actors.h).
// Synthetic records only (tests/oskc_world_builders.h); never Bethesda data.
#include "oskc_world_builders.h"

#include "actor_records.h"
#include "alt_textures.h"

#include <osk/actors.h>
#include <osk/hash.h>
#include <osk/pak.h>

#include <algorithm>
#include <set>
#include <string>

using namespace osk;
#ifndef CHECK_EQ
#define CHECK_EQ(a, b) CHECK((a) == (b))
#endif
namespace esm = osk::esm;

static Bytes bodt(u32 biped) { return cat({pod(biped), pod((u32)0), pod((u32)0)}); }
static Bytes arma(u32 fid, u32 biped, u32 race, const char *male, const Bytes &textures = {}) {
    Bytes b = cat({sub("BODT", bodt(biped)), sub("RNAM", pod(race)), sub("DNAM", Bytes(12, 0)), sub("MOD2", zs(male))});
    return record("ARMA", 0, fid, textures.empty() ? b : cat({b, sub("MO2S", textures)}));
}
// "alternate textures": SHAPE of the model takes the textures of TXST
static Bytes swap(const char *shape, u32 txst) {
    Bytes b = pod((u32)1);
    put(b, (u32)std::strlen(shape));
    for (const char *c = shape; *c; c++) b.push_back((u8)*c);
    put(b, txst), put(b, (u32)0);
    return b;
}
static Bytes armo(u32 fid, u32 biped, std::initializer_list<u32> addons) {
    Bytes b = sub("BODT", bodt(biped));
    for (u32 a : addons) b = cat({b, sub("MODL", pod(a))});
    return record("ARMO", 0, fid, b);
}
static Bytes acbs(u32 flags, u16 tflags) {
    Bytes b(24, 0);
    std::memcpy(b.data(), &flags, 4);
    std::memcpy(b.data() + 18, &tflags, 2);
    return b;
}
static Bytes achr(u32 fid, u32 flags, u32 base, std::initializer_list<f32> pos_rot) {
    return record("ACHR", flags, fid, cat({sub("NAME", pod(base)), sub("DATA", floats(pos_rot))}));
}

// placed with a level modifier (XLCM) and, when not 0, an encounter zone of its own
static Bytes leveled(u32 fid, u32 base, std::initializer_list<f32> pos_rot, u32 mod, u32 zone) {
    Bytes b = cat({sub("NAME", pod(base)), sub("XLCM", pod(mod))});
    if (zone) b = cat({b, sub("XEZN", pod(zone))});
    return record("ACHR", 0, fid, cat({b, sub("DATA", floats(pos_rot))}));
}
static Bytes zone(u32 fid, u8 min, u8 flags, u8 max) {
    return record("ECZN", 0, fid, sub("DATA", cat({pod((u32)0), pod((u32)0), pod((u8)0), pod(min), pod(flags), pod(max)})));
}

static Bytes make_plugin() {
    const u32 RACE = 0x100, SKIN = 0xA00, OUTFIT = 0xB00;
    Bytes race_data(128, 0);
    f32 h[2] = {1.05f, 1.0f};
    std::memcpy(race_data.data() + 16, h, 8);
    Bytes race = record("RACE", 0, RACE,
                        cat({sub("EDID", zs("TestRace")), sub("DATA", race_data), sub("WNAM", pod(SKIN)),
                             sub("MNAM", {}), sub("ANAM", zs("Actors\\Character\\Character Assets\\skeleton.nif")),
                             sub("FNAM", {}), sub("ANAM", zs("Actors\\Character\\Character Assets Female\\skeleton_female.nif")),
                             sub("NAM0", {}), sub("MNAM", {}), sub("HEAD", pod((u32)0xD02))}));
    Bytes armas = cat({arma(0xA10, 0x4, RACE, "Actors\\Character\\Character Assets\\MaleBody_1.nif"),
                       arma(0xA11, 0x8, RACE, "Actors\\Character\\Character Assets\\MaleHands_1.nif"),
                       arma(0xA21, 0x4, RACE, "Clothes\\Shirt_0.nif"), arma(0xA31, 0x80, RACE, "Clothes\\Boots_1.nif", swap("Boots", 0xF10)),
                       arma(0xA41, 0x4, RACE, "Armor\\Plate_1.nif"), arma(0xA51, 0x200, RACE, "Armor\\Shield.nif")});
    Bytes armos = cat({armo(SKIN, 0x4 | 0x8, {0xA10, 0xA11}), armo(0xA20, 0x4, {0xA21}), armo(0xA30, 0x80, {0xA31}), armo(0xA40, 0x4, {0xA41}), armo(0xA50, 0x200, {0xA51})});
    Bytes lvli = record("LVLI", 0, 0xB10,
                        cat({sub("LVLD", pod((u8)0)), sub("LVLF", pod((u8)0x4)),
                             sub("LVLO", cat({pod((u16)1), pod((u16)0), pod((u32)0xA20), pod((u16)1), pod((u16)0)})),
                             sub("LVLO", cat({pod((u16)1), pod((u16)0), pod((u32)0xA30), pod((u16)1), pod((u16)0)}))}));
    Bytes otft = cat({record("OTFT", 0, OUTFIT, sub("INAM", pod((u32)0xB10))), record("OTFT", 0, 0xB01, sub("INAM", cat({pod((u32)0xA40), pod((u32)0xA50)})))});
    Bytes hdpts = cat({record("HDPT", 0, 0xD00, cat({sub("MODL", zs("Actors\\Character\\Character Assets\\MaleHead.nif")),
                                                     sub("DATA", pod((u8)0x2)), sub("PNAM", pod((u32)1)), sub("HNAM", pod((u32)0xD01))})),
                       record("HDPT", 0, 0xD01, cat({sub("MODL", zs("Actors\\Character\\Character Assets\\Eyes.nif")),
                                                     sub("DATA", pod((u8)0xA)), sub("PNAM", pod((u32)2))})),
                       record("HDPT", 0, 0xD02, cat({sub("MODL", zs("Actors\\Character\\Hair\\Hair01.nif")),
                                                     sub("DATA", pod((u8)0x2)), sub("PNAM", pod((u32)3))}))});
    Bytes npcs = cat({record("NPC_", 0, 0xC00,
                             cat({sub("EDID", zs("TestGuard")), sub("ACBS", acbs(0, 0)), sub("RNAM", pod(RACE)), sub("DOFT", pod(OUTFIT)),
                                  sub("PNAM", pod((u32)0xD00)), sub("NAM6", pod(1.1f)), sub("NAM7", pod(80.f)),
                                  sub("HCLF", pod((u32)0xF00)), sub("QNAM", floats({0.8f, 0.6f, 0.5f}))})),
                      record("NPC_", 0, 0xC01,
                             cat({sub("EDID", zs("TestTemplated")), sub("ACBS", acbs(1, 0x101)), sub("RNAM", pod(RACE)),
                                  sub("TPLT", pod((u32)0xC00))})),
                      // placed as somebody from a levelled list: one at level 1, another from level 20 on, in full plate
                      record("NPC_", 0, 0xC10, cat({sub("EDID", zs("TestBandit01")), sub("ACBS", acbs(0, 0)), sub("RNAM", pod(RACE))})),
                      record("NPC_", 0, 0xC11, cat({sub("EDID", zs("TestBandit20")), sub("ACBS", acbs(1, 0)), sub("RNAM", pod(RACE)), sub("DOFT", pod((u32)0xB01))})),
                      record("NPC_", 0, 0xC12, cat({sub("EDID", zs("TestLvlBandit")), sub("ACBS", acbs(0, 0x1FF)), sub("RNAM", pod(RACE)), sub("TPLT", pod((u32)0xC50))}))});
    Bytes lvln = record("LVLN", 0, 0xC50,
                        cat({sub("LVLD", pod((u8)0)), sub("LVLF", pod((u8)0)),
                             sub("LVLO", cat({pod((u16)1), pod((u16)0), pod((u32)0xC10), pod((u16)1), pod((u16)0)})),
                             sub("LVLO", cat({pod((u16)20), pod((u16)0), pod((u32)0xC11), pod((u16)1), pod((u16)0)}))}));
    // Tamriel: persistent world cell with ACHR 0xE00 at grid (2,0); exterior cell (0,0) with disabled ACHR 0xE01.
    Bytes pcell = record("CELL", esm::REC_PERSISTENT, 0xD74, sub("DATA", pod((u16)0)));
    Bytes pchildren = group(0xD74, esm::GRP_CELL_CHILDREN,
                            group(0xD74, esm::GRP_CELL_PERSISTENT, achr(0xE00, esm::REC_PERSISTENT, 0xC00, {2 * 4096.f + 100, 50, 10, 0, 0, 1.5f})));
    Bytes ecell = record("CELL", 0, 0x710, cat({sub("DATA", pod((u16)0)), sub("XCLC", cat({pod((s32)0), pod((s32)0), pod((u32)0)})), sub("XEZN", pod((u32)0xF51))}));
    Bytes echildren = group(0x710, esm::GRP_CELL_CHILDREN,
                            group(0x710, esm::GRP_CELL_TEMPORARY, cat({achr(0xE01, esm::REC_INITIALLY_DISABLED, 0xC01, {300, 400, 5, 0, 0, 0}),
                                                                        leveled(0xE03, 0xC00, {700, 400, 5, 0, 0, 0}, 0, 0)})));
    Bytes block = group(grid_label(0, 0), esm::GRP_EXTERIOR_BLOCK, group(grid_label(0, 0), esm::GRP_EXTERIOR_SUBBLOCK, cat({ecell, echildren})));
    Bytes wrld = record("WRLD", 0, 0x3C, cat({sub("EDID", zs("Tamriel")), sub("XEZN", pod((u32)0xF50))}));
    Bytes wgroup = group(label_tag("WRLD"), 0, cat({wrld, group(0x3C, esm::GRP_WORLD_CHILDREN, cat({pcell, pchildren, block}))}));
    Bytes icell = record("CELL", 0, 0x800, cat({sub("EDID", zs("TestInn")), sub("DATA", pod((u16)0x1)), sub("XEZN", pod((u32)0xF51))}));
    Bytes ichildren = group(0x800, esm::GRP_CELL_CHILDREN, group(0x800, esm::GRP_CELL_TEMPORARY, cat({achr(0xE02, 0, 0xC00, {1, 2, 3, 0, 0, 0}), leveled(0xE04, 0xC00, {1, 2, 3, 0, 0, 0}, 3, 0xF50), achr(0xE05, 0, 0xC12, {1, 2, 3, 0, 0, 0})})));
    Bytes cells = group(label_tag("CELL"), 0, group(0, esm::GRP_INTERIOR_BLOCK, group(0, esm::GRP_INTERIOR_SUBBLOCK, cat({icell, ichildren}))));
    return cat({tes4(esm::REC_MASTER, {}), group(label_tag("ECZN"), 0, cat({zone(0xF50, 6, 1, 0), zone(0xF51, 12, 0, 24)})),
                group(label_tag("TXST"), 0, record("TXST", 0, 0xF10, cat({sub("TX00", zs("Clothes\\Red.dds")), sub("TX01", zs("Clothes\\Red_n.dds"))}))),
                group(label_tag("RACE"), 0, race), group(label_tag("ARMA"), 0, armas),
                group(label_tag("ARMO"), 0, armos), group(label_tag("LVLI"), 0, lvli), group(label_tag("OTFT"), 0, otft),
                group(label_tag("HDPT"), 0, hdpts),
                group(label_tag("CLFM"), 0, record("CLFM", 0, 0xF00, sub("CNAM", cat({pod((u8)0x30), pod((u8)0x20), pod((u8)0x10), pod((u8)0)})))), group(label_tag("NPC_"), 0, npcs), group(label_tag("LVLN"), 0, lvln), wgroup, cells});
}

static const world::Payload *find(const std::vector<world::Payload> &v, u64 key) {
    for (const auto &p : v) if (p.key == key) return &p;
    return nullptr;
}
static u64 rtab(u32 f) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, f, 0); }
static u64 mesh_key(const u32 *e) { return (u64)e[0] | ((u64)e[1] << 32); }

// ---- levelled actors: the pick at the placement's level (encounter zone, XLCM, GMST multipliers), the 'LVLN' / 'ALVL' tables ----
static Bytes lvlo(u16 level, u32 form) { return sub("LVLO", cat({pod(level), pod((u16)0), pod(form), pod((u16)1), pod((u16)0)})); }
static Bytes npc_t(u32 fid, const char *edid, u32 tplt) {
    Bytes b = cat({sub("EDID", zs(edid)), sub("ACBS", acbs(0, tplt ? 0x1 : 0))});
    if (tplt) b = cat({b, sub("TPLT", pod(tplt))});
    return record("NPC_", 0, fid, b);
}
static Bytes eczn(u32 fid, s8 min, u8 flags, s8 max) {
    Bytes d(12, 0);
    d[9] = (u8)min, d[10] = flags, d[11] = (u8)max;
    return record("ECZN", 0, fid, sub("DATA", d));
}
static Bytes icell_with(u32 fid, u32 zone, const Bytes &achrs) {
    Bytes body = cat({sub("DATA", pod((u16)0x1))});
    if (zone) body = cat({body, sub("XEZN", pod(zone))});
    return cat({record("CELL", 0, fid, body), group(fid, esm::GRP_CELL_CHILDREN, group(fid, esm::GRP_CELL_TEMPORARY, achrs))});
}
static Bytes make_levelled_plugin() {
    const u32 WOLF = 0xC10, BEAR = 0xC11, SABRE = 0xC12;
    Bytes npcs = cat({npc_t(WOLF, "Wolf", 0), npc_t(BEAR, "Bear", 0), npc_t(SABRE, "Sabre", 0),
                      npc_t(0xC20, "EncZoned", 0xB20), npc_t(0xC21, "EncAllLevels", 0xB21), npc_t(0xC22, "EncNoZone", 0xB20),
                      npc_t(0xC23, "EncMatchPC", 0xB20), npc_t(0xC24, "EncHard", 0xB20), npc_t(0xC25, "EncNested", 0xB22)});
    Bytes lvln = cat({record("LVLN", 0, 0xB20, cat({sub("LVLF", pod((u8)0)), lvlo(1, WOLF), lvlo(6, BEAR), lvlo(12, SABRE)})),
                      record("LVLN", 0, 0xB21, cat({sub("LVLF", pod((u8)1)), sub("LVLD", pod((u8)5)), lvlo(1, WOLF), lvlo(1, BEAR), lvlo(20, SABRE)})),
                      record("LVLN", 0, 0xB22, cat({sub("LVLF", pod((u8)0)), lvlo(3, 0xB20), lvlo(30, SABRE)}))}); // nested: none <= 1: the lowest
    Bytes zones = cat({eczn(0x900, 10, 0, 0), eczn(0x901, 10, 2, 0)});
    Bytes gmst = record("GMST", 0, 0x950, cat({sub("EDID", zs("fLeveledActorMultHard")), sub("DATA", pod(1.5f))}));
    Bytes hard = record("ACHR", 0, 0xE14, cat({sub("NAME", pod((u32)0xC24)), sub("DATA", floats({0, 0, 0, 0, 0, 0})), sub("XLCM", pod((u32)2))}));
    Bytes cells = group(label_tag("CELL"), 0, group(0, esm::GRP_INTERIOR_BLOCK, group(0, esm::GRP_INTERIOR_SUBBLOCK, cat({
        icell_with(0x810, 0x900, cat({achr(0xE10, 0, 0xC20, {0, 0, 0, 0, 0, 0}), hard})),
        icell_with(0x811, 0, cat({achr(0xE11, 0, 0xC21, {0, 0, 0, 0, 0, 0}), achr(0xE12, 0, 0xC22, {0, 0, 0, 0, 0, 0}),
                                  achr(0xE15, 0, 0xC25, {0, 0, 0, 0, 0, 0})})),
        icell_with(0x812, 0x901, achr(0xE13, 0, 0xC23, {0, 0, 0, 0, 0, 0}))}))));
    return cat({tes4(esm::REC_MASTER, {}), group(label_tag("GMST"), 0, gmst), group(label_tag("ECZN"), 0, zones),
                group(label_tag("LVLN"), 0, lvln), group(label_tag("NPC_"), 0, npcs), cells});
}
static u32 traits_of(const std::vector<world::Payload> &v, u32 base) {
    const world::Payload *npca = find(v, rtab(OSK_FOURCC('N', 'P', 'C', 'A')));
    const OskRecNpcLook *L = npca ? (const OskRecNpcLook *)osk_rec_find(npca->bytes.data(), base) : nullptr;
    return L ? L->traits_npc : 0;
}
static void test_levelled() {
    // the chooser alone
    const u32 e[] = {1, 0xA, 1, 6, 0xB, 1, 6, 0xC, 2, 12, 0xD, 1}; // level, form, count
    for (u32 seed = 0; seed < 8; seed++) {
        CHECK(e[osk_lvln_choose(e, 4, 0, 1, seed) * 3 + 1] == 0xA);
        const u32 at7 = e[osk_lvln_choose(e, 4, 0, 7, seed) * 3 + 1];
        CHECK(at7 == 0xB || at7 == 0xC); // the highest level at or below 7: either of the two
        CHECK(e[osk_lvln_choose(e, 4, 0, 99, seed) * 3 + 1] == 0xD);
        CHECK(e[osk_lvln_choose(e + 3, 3, 0, 1, seed) * 3 + 4] != 0xD); // none <= 1: the lowest (6)
        CHECK(e[osk_lvln_choose(e, 4, OSK_LVLF_ALL_LEVELS, 7, seed) * 3 + 1] != 0xD);
    }
    bool a_b = false, b_c = false;
    for (u32 seed = 0; seed < 64; seed++) {
        const u32 f = e[osk_lvln_choose(e, 4, OSK_LVLF_ALL_LEVELS, 7, seed) * 3 + 1];
        a_b |= f == 0xA, b_c |= f == 0xB || f == 0xC;
    }
    CHECK(a_b && b_c && osk_lvln_choose(e, 0, 0, 1, 0) == -1);

    esm::LoadOrder lo;
    lo.add_bytes("Lev.esm", make_levelled_plugin());
    std::string err;
    CHECK(lo.build(&err));
    for (u32 pc : {1u, 30u}) {
        actors::Result res;
        CHECK(actors::convert_actors(lo, nullptr, {}, res, pc));
        const world::Payload *alvl = find(res.payloads, rtab(OSK_FOURCC('A', 'L', 'V', 'L')));
        CHECK(alvl != nullptr && !find(res.payloads, rtab(OSK_FOURCC('L', 'V', 'L', 'N')))); // records.osk has the lists
        if (!alvl) return;
        // a new game (pc 1): the zone's minimum (10) picks the bear; outside any zone the wolf; a zone that matches a
        // player below its minimum the wolf; hard (x1.5 = 15) the sabre cat; "all levels" never the level 20 sabre cat
        CHECK_EQ(traits_of(res.payloads, 0xC20), pc == 1 ? 0xC11u : 0xC12u);
        CHECK_EQ(traits_of(res.payloads, 0xC22), pc == 1 ? 0xC10u : 0xC12u);
        CHECK_EQ(traits_of(res.payloads, 0xC23), pc == 1 ? 0xC10u : 0xC12u);
        CHECK_EQ(traits_of(res.payloads, 0xC24), 0xC12u);
        const u32 all = traits_of(res.payloads, 0xC21);
        CHECK(pc == 30 ? all == 0xC10 || all == 0xC11 || all == 0xC12 : all == 0xC10 || all == 0xC11);
        CHECK_EQ(traits_of(res.payloads, 0xC25), pc == 1 ? 0xC10u : 0xC12u); // nested list, below every entry: the lowest
        const OskRecActorLevel *z = (const OskRecActorLevel *)osk_rec_find(alvl->bytes.data(), 0xE10);
        const OskRecActorLevel *h = (const OskRecActorLevel *)osk_rec_find(alvl->bytes.data(), 0xE14);
        const OskRecActorLevel *n = (const OskRecActorLevel *)osk_rec_find(alvl->bytes.data(), 0xE12);
        CHECK(z && h && !n);
        if (z) CHECK(z->zone == 0x900 && z->min_level == 10 && z->mod == 0);
        if (h) CHECK(h->mod == 3 && h->zone == 0x900);
    }
}

int main() {
    esm::LoadOrder lo;
    lo.add_bytes("Base.esm", make_plugin());
    std::string err;
    CHECK(lo.build(&err));
    actors::Result res;
    CHECK(actors::convert_actors(lo, nullptr, {}, res));
    CHECK(res.stats.achr == 6 && res.stats.looks == 3 && res.stats.achr_disabled == 1 && res.stats.achr_enabled == 5);
    const world::Payload *achr = find(res.payloads, rtab(OSK_FOURCC('A', 'C', 'H', 'R')));
    const world::Payload *npca = find(res.payloads, rtab(OSK_FOURCC('N', 'P', 'C', 'A')));
    const world::Payload *ct = find(res.payloads, osk_synth_key(OSK_ASSET_RECORDS, OSK_ACTOR_KIND_CELLS, 0x3C, 0));
    const world::Payload *ci = find(res.payloads, osk_synth_key(OSK_ASSET_RECORDS, OSK_ACTOR_KIND_CELLS, 0, 0));
    CHECK(achr && npca && ct && ci && find(res.payloads, rtab(OSK_FOURCC('A', 'R', 'M', 'A'))) &&
          find(res.payloads, rtab(OSK_FOURCC('H', 'D', 'P', 'T'))) && find(res.payloads, rtab(OSK_FOURCC('A', 'S', 'T', 'R'))));
    if (!achr || !npca || !ct || !ci) return 1;

    const OskRecActorRef *a0 = (const OskRecActorRef *)osk_rec_find(achr->bytes.data(), 0xE00);
    const OskRecActorRef *a1 = (const OskRecActorRef *)osk_rec_find(achr->bytes.data(), 0xE01);
    CHECK(a0 && a1);
    if (a0) {
        CHECK(a0->base == 0xC00 && a0->npc == 0xC00 && a0->world == 0x3C && a0->cell == 0xD74);
        CHECK(a0->grid_x == 2 && a0->grid_y == 0);
        CHECK_NEAR(a0->rot[2], 1.5f, 1e-6);
        CHECK(a0->flags == (OSK_ACTOR_F_PERSISTENT | OSK_ACTOR_F_HAS_LOOK | OSK_ACTOR_F_DEFAULT_ENABLED));
    }
    if (a1) CHECK((a1->flags & OSK_ACTOR_F_INITIALLY_DISABLED) && !(a1->flags & OSK_ACTOR_F_DEFAULT_ENABLED));

    // per-cell index: exteriors by grid (persistent-cell actor lands in the grid it stands in), interiors by cell id
    const OskRecTableHeader *cth = (const OskRecTableHeader *)ct->bytes.data();
    CHECK(cth->key_kind == OSK_REC_KEY_GRID && cth->count == 2);
    const OskRecList *l20 = (const OskRecList *)osk_rec_find(ct->bytes.data(), osk_rec_grid_key(2, 0));
    CHECK(l20 && l20->count == 1 && osk_rec_list(ct->bytes.data(), *l20, 1)[0] == 0xE00);
    const OskRecList *li = (const OskRecList *)osk_rec_find(ci->bytes.data(), 0x800);
    CHECK(li && li->count == 3 && osk_rec_list(ci->bytes.data(), *li, 1)[0] == 0xE02);

    // what decides the level of who is placed there: the zone of the ref, else of the cell it stands in, else of the world
    const world::Payload *alvl = find(res.payloads, rtab(OSK_FOURCC('A', 'L', 'V', 'L')));
    auto level = [&](u32 ref, u32 zone, u32 mod, u32 min, u32 max, u32 flags) {
        const OskRecActorLevel *v = alvl ? (const OskRecActorLevel *)osk_rec_find(alvl->bytes.data(), ref) : nullptr;
        return v && v->zone == zone && v->mod == mod && v->min_level == min && v->max_level == max && v->zone_flags == flags;
    };
    CHECK(level(0xE00, 0xF50, 0, 6, 0, 1));   // the world's: its own place has none
    CHECK(level(0xE03, 0xF51, 1, 12, 24, 0)); // the cell's; easy
    CHECK(level(0xE02, 0xF51, 0, 12, 24, 0));
    CHECK(level(0xE04, 0xF50, 4, 6, 0, 1));   // its own; very hard
    CHECK(osk_rec_grid_key(-1, -11) == 0xFFFFFFF5u && osk_rec_grid_key(3, -9) == 0x0003FFF7u);

    // look: hands (body hidden by the shirt), outfit (use-all levelled list), head parts (NPC + race defaults)
    const OskRecNpcLook *L = (const OskRecNpcLook *)osk_rec_find(npca->bytes.data(), 0xC00);
    CHECK(L != nullptr);
    if (L) {
        CHECK(L->skeleton_key == osk_path_key("meshes/actors/character/character assets/skeleton.nif"));
        CHECK(L->skeleton_hkx_key == osk_path_key("meshes/actors/character/character assets/skeleton.hkx"));
        CHECK(L->covered == (0x4u | 0x80u) && L->outfit == 0xB00 && L->race == 0x100);
        CHECK_NEAR(L->height, 1.1f * 1.05f, 1e-5);
        CHECK((L->flags & OSK_LOOK_F_HEAD_PARTS) && !(L->flags & OSK_LOOK_F_FEMALE));
        const u32 *e = osk_rec_list(npca->bytes.data(), L->meshes, 4);
        CHECK(L->meshes.count == 6);
        CHECK(osk_look_head_first(L->flags, L->meshes.count) == 3); /* issue #16: from here on it is his head (a helmet hides parts of it) */
        if (L->meshes.count == 6) {
            CHECK(mesh_key(e + 0) == osk_path_key("meshes/actors/character/character assets/malehands_1.nif") && e[3] == 0xA11);
            CHECK(mesh_key(e + 4) == osk_path_key("meshes/clothes/shirt_1.nif"));  // weight 80 -> _1 variant
            // boots in textures of their own: a mesh of their own, and one for thin people
            const auto red = res.variants.size() == 2 ? res.variants.rbegin()->first : std::string();
            CHECK(res.variants.size() == 2 && res.variants.begin()->first.find("_0.nif") != std::string::npos);
            CHECK(red.rfind("meshes/clothes/boots@", 0) == 0 && oskv::model_of(red) == "meshes/clothes/boots_1.nif");
            CHECK(res.variants[red] == "00000A31\t" + red + "\tmeshes/clothes/boots_1.nif\tBoots\t0\ttextures/clothes/red.dds|textures/clothes/red_n.dds||||||\n");
            CHECK(mesh_key(e + 8) == osk_path_key(red.c_str()) && e[10] == 0x80);
            CHECK(oskv::worn_variant("meshes/a.nif", {}).empty() && oskv::model_of("meshes/a@0123abcd.nif") == "meshes/a.nif" && oskv::model_of("meshes/a_1.nif") == "meshes/a_1.nif");
            CHECK(mesh_key(e + 12) == osk_path_key("meshes/actors/character/character assets/malehead.nif"));
            CHECK(mesh_key(e + 16) == osk_path_key("meshes/actors/character/hair/hair01.nif"));
            CHECK(mesh_key(e + 20) == osk_path_key("meshes/actors/character/character assets/eyes.nif"));
        }
    }
    const OskRecNpcLook *T = (const OskRecNpcLook *)osk_rec_find(npca->bytes.data(), 0xC01);
    CHECK(T && (T->flags & OSK_LOOK_F_TEMPLATED) && T->traits_npc == 0xC00 && !(T->flags & OSK_LOOK_F_FEMALE) && T->outfit == 0xB00);
    // T-CHARS: QNAM skin colour + HCLF hair colour of the traits NPC (the templated NPC inherits them)
    if (L) {
        CHECK(((const OskRecTableHeader *)npca->bytes.data())->row_size == OSK_REC_NPC_LOOK_SIZE);
        CHECK(L->skin_color[0] == 204 && L->skin_color[1] == 153 && L->skin_color[2] == 128 && L->skin_color[3] == 1);
        CHECK(L->hair_color[0] == 0x30 && L->hair_color[1] == 0x20 && L->hair_color[2] == 0x10 && L->hair_color[3] == 1);
    }
    CHECK(T && T->skin_color[3] == 1 && T->hair_color[0] == 0x30);
    // who the game dresses itself: everybody their lists may give, whole under what they wear, and all of it converted
    const world::Payload *body = find(res.payloads, rtab(OSK_FOURCC('B', 'O', 'D', 'Y')));
    auto row = [&](u32 f) { return body ? (const OskRecNpcLook *)osk_rec_find(body->bytes.data(), f) : nullptr; };
    CHECK(row(0xC00) && row(0xC10) && row(0xC11) && !row(0xC01) && !row(0xC12) && res.stats.bodies == 3);
    if (const OskRecNpcLook *b = row(0xC00)) {
        CHECK(!b->covered && !b->outfit && b->race == 0x100 && b->meshes.count == 5); // body, hands, head, hair, eyes
        CHECK(osk_look_head_first(b->flags, b->meshes.count) == 2);
        CHECK(mesh_key(osk_rec_list(body->bytes.data(), b->meshes, 4)) == osk_path_key("meshes/actors/character/character assets/malebody_1.nif"));
    }
    CHECK(row(0xC11) && (row(0xC11)->flags & OSK_LOOK_F_FEMALE));
    CHECK(res.gear == std::set<u32>({0xC00, 0xC10, 0xC11}));
    CHECK(std::count(res.meshes_needed.begin(), res.meshes_needed.end(), "meshes/armor/plate_1.nif") == 1 && res.worn_static == std::set<std::string>({"meshes/armor/shield.nif"}));
    CHECK(res.meshes_needed.size() == 6 + 4 + 2); /* + the four beheading gore meshes, a body and the plate */
    test_levelled();
    std::printf("oskc_actor_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
