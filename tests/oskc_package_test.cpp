// F4: AI package / schedule / door / attachment tables (tools/oskc/package_records.cpp, osk/packages.h) converted from
// a synthetic plugin, then run through the runtime schedule logic (engine/actor/schedule.c) end to end.
// Synthetic records only (tests/oskc_world_builders.h); never Bethesda data.
#include "oskc_world_builders.h"

#include "actor_records.h"
#include "package_records.h"

#include <osk/anim.h>
#include <osk/hash.h>
#include <osk/pak.h>

#include <algorithm>
#include <chrono>
#include <osk/packages.h>

extern "C" {
#include "actor/schedule.h"
}

using namespace osk;
namespace esm = osk::esm;

static Bytes pkdt(u8 type, u8 speed) {
    Bytes b(12, 0);
    b[4] = type;
    b[6] = speed;
    return b;
}
static Bytes psdt(s8 hour, s32 minutes, s8 dow = -1) {
    Bytes b(12, 0);
    b[0] = (u8)-1;
    b[1] = (u8)dow;
    b[3] = (u8)hour;
    std::memcpy(b.data() + 8, &minutes, 4);
    return b;
}
static Bytes pldt(s32 type, u32 form, s32 radius) { return cat({pod(type), pod(form), pod(radius)}); }
static Bytes pkcu(u32 tmpl) { return cat({pod((u32)1), pod(tmpl), pod((u32)0)}); }
static Bytes tree(const char *proc) { return cat({sub("XNAM", {}), sub("ANAM", zs("Procedure")), sub("PNAM", zs(proc))}); }
static Bytes ctda(u16 fn) {
    Bytes b(32, 0);
    std::memcpy(b.data() + 8, &fn, 2);
    return b;
}
static Bytes xtel(u32 dest, f32 x, f32 y, f32 z) { return cat({pod(dest), floats({x, y, z, 0, 0, 0}), pod((u32)0)}); }

enum : u32 {
    RACE = 0x100, NPC = 0xC00, HOME = 0x800, EXT_CELL = 0x710, MARKER = 0x900, DOOR_EXT = 0x901, DOOR_INT = 0x902,
    P_SLEEP = 0xF00, P_WORK = 0xF01, P_QUEST = 0xF02, P_HOME = 0xF03, P_CARRY = 0xF04, T_SANDBOX = 0xF10, WEAP = 0xA50,
    ACTOR = 0xE02,
    // who carries what (test_weapons): a placeholder in front of a levelled list of archers, a soldier, a guard
    W_DAGGER = 0xA60, W_BOW = 0xA61, W_BIGBOW = 0xA62, W_AXE = 0xA63, SHIELD = 0xA64, LAMP = 0xA65,
    L_BOWS = 0xA70, L_ARCHER = 0xA71, L_SOLDIER = 0xA72, L_GUARD = 0xA73, L_LAMP = 0xA74, L_NEVER = 0xA75,
    ARCHER = 0xC10, ARCHERS = 0xC11, LVL_ARCHER = 0xC12, SOLDIER = 0xC13, GUARD = 0xC14, UNLUCKY = 0xC15, UNARMED = 0xC16,
    DRAUGR = 0xC17, CS_ARCHER = 0xD00, CS_ANY = 0xD01, CL_SOLDIER = 0xD10, CL_ARCHER = 0xD11, TARGE = 0xA66, AA_SHIELD = 0xA67, AA_TARGE = 0xA68, ARROW = 0xA69, GOOD_ARROW = 0xA6A,
    W_STAFF = 0xA6B, W_BLANK = 0xA6C, MAGE = 0xC18, PRIEST = 0xC19
};

static Bytes lvl(const char *t, u32 form, u8 none, u8 flags, std::vector<std::pair<u16, u32>> entries) {
    Bytes b = cat({sub("LVLD", pod(none)), sub("LVLF", pod(flags))});
    for (auto &e : entries) b = cat({b, sub("LVLO", cat({pod((u32)e.first), pod(e.second), pod((u32)1)}))});
    return record(t, 0, form, b);
}
static Bytes weapon(u32 form, u8 anim, u16 damage) {
    Bytes dnam(100, 0);
    dnam[0] = anim;
    char model[32];
    std::snprintf(model, sizeof model, "Weapons\\%X.nif", (unsigned)form);
    return record("WEAP", 0, form, cat({sub("MODL", zs(model)), sub("DATA", cat({pod((u32)1), floats({1}), pod(damage)})), sub("DNAM", dnam)}));
}
static Bytes staff(u32 form, bool enchanted) {
    Bytes dnam(100, 0);
    dnam[0] = 8;
    Bytes b = cat({sub("MODL", zs(enchanted ? "Weapons\\Staff.nif" : "Weapons\\Blank.nif")), sub("DATA", cat({pod((u32)1), floats({1}), pod((u16)0)})), sub("DNAM", dnam)});
    return record("WEAP", 0, form, enchanted ? cat({b, sub("EITM", pod((u32)0x333))}) : b);
}
static Bytes shield(u32 form, u32 addon, u32 rating) {
    return record("ARMO", 0, form, cat({sub("BOD2", cat({pod((u32)0x200), pod((u32)0)})), sub("MODL", pod(addon)), sub("DNAM", pod(rating * 100))}));
}
static Bytes shield_addon(u32 form, const char *model) {
    return record("ARMA", 0, form, cat({sub("BOD2", cat({pod((u32)0x200), pod((u32)0)})), sub("RNAM", pod((u32)RACE)), sub("MOD2", zs(model))}));
}
static Bytes arrow(u32 form, f32 damage) { return record("AMMO", 0, form, sub("DATA", cat({pod((u32)0), pod((u32)0), pod(damage), pod((u32)1)}))); }
static Bytes fighter(u32 form, u32 tmpl, std::vector<u32> items, u32 style, u32 cls) {
    Bytes acbs(24, 0);
    const u16 level = 1, tflags = tmpl ? 0x1FFF : 0;
    std::memcpy(acbs.data() + 8, &level, 2), std::memcpy(acbs.data() + 18, &tflags, 2);
    Bytes b = cat({sub("ACBS", acbs), sub("RNAM", pod((u32)RACE))});
    if (tmpl) b = cat({b, sub("TPLT", pod(tmpl))});
    for (u32 i : items) b = cat({b, sub("CNTO", cat({pod(i), pod((s32)1)}))});
    if (cls) b = cat({b, sub("CNAM", pod(cls))});
    if (style) b = cat({b, sub("ZNAM", pod(style))});
    return record("NPC_", 0, form, b);
}
// looks like `like` (its traits), but carries things of its own
static Bytes double_of(u32 form, u32 like, std::vector<u32> items) {
    Bytes acbs(24, 0);
    const u16 level = 1, tflags = 0x1;
    std::memcpy(acbs.data() + 8, &level, 2), std::memcpy(acbs.data() + 18, &tflags, 2);
    Bytes b = cat({sub("ACBS", acbs), sub("RNAM", pod((u32)RACE)), sub("TPLT", pod(like))});
    for (u32 i : items) b = cat({b, sub("CNTO", cat({pod(i), pod((s32)1)}))});
    return record("NPC_", 0, form, b);
}
static Bytes combat_style(u32 form, f32 melee, f32 ranged) {
    return record("CSTY", 0, form, sub("CSGD", floats({0.5f, 0.5f, 0.5f, melee, 1.f, ranged, 1.f, 1.f})));
}
static Bytes fighter_class(u32 form, u8 one, u8 two, u8 bow) {
    Bytes d(36, 0);
    d[6] = one, d[7] = two, d[8] = bow;
    return record("CLAS", 0, form, sub("DATA", d));
}
static const std::pair<u32, u32> kCarries[] = {  // who, the weapon
    {LVL_ARCHER, W_BOW}, {SOLDIER, WEAP}, {GUARD, W_AXE}, {UNLUCKY, W_AXE}, {UNARMED, 0}, {DRAUGR, W_BOW}, {MAGE, W_DAGGER},
    {PRIEST, W_STAFF}};

static Bytes make_plugin() {
    Bytes race = record("RACE", 0, RACE, cat({sub("EDID", zs("TestRace")), sub("DATA", Bytes(128, 0)), sub("MNAM", {}),
                                              sub("ANAM", zs("Actors\\Character\\Character Assets\\skeleton.nif")), sub("NAM0", {})}));
    Bytes acbs(24, 0);
    Bytes npc = record("NPC_", 0, NPC,
                       cat({sub("EDID", zs("TestSmith")), sub("ACBS", acbs), sub("RNAM", pod(RACE)), sub("PKID", pod(P_QUEST)),
                            sub("PKID", pod(P_CARRY)), sub("PKID", pod(P_SLEEP)), sub("PKID", pod(P_WORK)), sub("PKID", pod(P_HOME)),
                            sub("CNTO", cat({pod(WEAP), pod((s32)1)}))}));
    Bytes weap = record("WEAP", 0, WEAP, cat({sub("MODL", zs("Weapons\\Iron\\LongSword.nif")),
                                         sub("DATA", cat({pod((u32)1), floats({1}), pod((u16)7)})), sub("DNAM", Bytes(100, 1))}));
    weap = cat({weap, weapon(W_DAGGER, 2, 4), weapon(W_BOW, 7, 6), weapon(W_BIGBOW, 7, 19), weapon(W_AXE, 3, 9), staff(W_STAFF, true), staff(W_BLANK, false)});
    npc = cat({npc, fighter(ARCHER, 0, {W_DAGGER, L_ARCHER}, CS_ARCHER, 0), fighter(LVL_ARCHER, ARCHERS, {}, 0, 0),
               fighter(SOLDIER, 0, {W_DAGGER, L_SOLDIER}, CS_ANY, CL_SOLDIER), fighter(GUARD, 0, {L_GUARD}, 0, 0),
               fighter(UNLUCKY, 0, {L_LAMP}, 0, 0), fighter(UNARMED, 0, {L_NEVER, SHIELD}, 0, 0),
               fighter(DRAUGR, 0, {W_AXE, L_ARCHER}, CS_ANY, CL_ARCHER), fighter(MAGE, 0, {W_BLANK, W_STAFF, W_DAGGER}, 0, 0),
               double_of(PRIEST, UNARMED, {W_STAFF})});
    Bytes lists = cat({
        group(label_tag("ARMO"), 0, cat({shield(SHIELD, AA_SHIELD, 20), shield(TARGE, AA_TARGE, 16)})),
        group(label_tag("ARMA"), 0, cat({shield_addon(AA_SHIELD, "Armor\\Shield.nif"), shield_addon(AA_TARGE, "Armor\\Targe.nif")})),
        group(label_tag("AMMO"), 0, cat({arrow(ARROW, 8), arrow(GOOD_ARROW, 10)})),
        group(label_tag("LIGH"), 0, record("LIGH", 0, LAMP, sub("DATA", Bytes(48, 0)))),  // a room's: nobody carries it
        group(label_tag("LVLN"), 0, lvl("LVLN", ARCHERS, 0, 1, {{1, ARCHER}, {5, ARCHER}})),
        group(label_tag("LVLI"), 0, cat({lvl("LVLI", L_BOWS, 0, 1, {{1, W_BOW}, {20, W_BIGBOW}}),            // not at level 1
                                         lvl("LVLI", L_ARCHER, 0, 4, {{1, SHIELD}, {1, ARROW}, {1, L_BOWS}, {1, GOOD_ARROW}}),  // all of it
                                         lvl("LVLI", L_SOLDIER, 0, 4, {{1, W_BOW}, {1, WEAP}}),
                                         lvl("LVLI", L_GUARD, 0, 4, {{1, TARGE}, {1, W_AXE}, {1, SHIELD}}),
                                         lvl("LVLI", L_LAMP, 0, 3, {{1, LAMP}, {1, LAMP}, {1, LAMP}, {1, W_AXE}}),
                                         lvl("LVLI", L_NEVER, 100, 3, {{1, W_AXE}})})),
        group(label_tag("CSTY"), 0, cat({combat_style(CS_ARCHER, 0.83f, 3.2f), combat_style(CS_ANY, 1.f, 1.f)})),
        group(label_tag("CLAS"), 0, cat({fighter_class(CL_SOLDIER, 2, 2, 2), fighter_class(CL_ARCHER, 3, 2, 3)}))});
    Bytes placed;
    for (size_t i = 0; i < sizeof kCarries / sizeof *kCarries; i++)
        placed = cat({placed, record("ACHR", 0, 0xE10 + (u32)i, cat({sub("NAME", pod(kCarries[i].first)), sub("DATA", floats({0, 0, 0, 0, 0, 0}))}))});
    Bytes packs = cat({
        // template: Sandbox procedure with a default location (near self)
        record("PACK", 0, T_SANDBOX, cat({sub("EDID", zs("Sandbox")), sub("PKDT", pkdt(19, 0)), sub("PSDT", psdt(-1, 0)),
                                          sub("PKCU", pkcu(0)), sub("ANAM", zs("Location")), sub("PLDT", pldt(12, 0, 0)), tree("Sandbox")})),
        // sleep 22:00 for 8 h in the home cell
        record("PACK", 0, P_SLEEP, cat({sub("EDID", zs("SmithSleep22x8")), sub("PKDT", pkdt(18, 0)), sub("PSDT", psdt(22, 480)),
                                        sub("PKCU", pkcu(0)), sub("ANAM", zs("Location")), sub("PLDT", pldt(1, HOME, 0)), tree("Sleep")})),
        // work 8:00 for 12 h near the exterior marker (procedure from the template)
        record("PACK", 0, P_WORK, cat({sub("EDID", zs("SmithWork8x12")), sub("PKDT", pkdt(18, 1)), sub("PSDT", psdt(8, 720)),
                                       sub("PKCU", pkcu(T_SANDBOX)), sub("ANAM", zs("Location")), sub("PLDT", pldt(0, MARKER, 600))})),
        // quest-stage package: always, highest priority, but GetStage (58) is false at game start
        record("PACK", 0, P_QUEST, cat({sub("EDID", zs("SmithQuest")), sub("PKDT", pkdt(18, 0)), sub("PSDT", psdt(-1, 0)),
                                        sub("CTDA", ctda(58)), sub("PKCU", pkcu(T_SANDBOX)), sub("ANAM", zs("Location")),
                                        sub("PLDT", pldt(0, MARKER, 100))})),
        // carry firewood 7:00-9:00: travel without a location input -> not runnable (destination lives in the procedure)
        record("PACK", 0, P_CARRY, cat({sub("EDID", zs("SmithCarry7x2")), sub("PKDT", pkdt(18, 0)), sub("PSDT", psdt(7, 120)),
                                        sub("PKCU", pkcu(0)), tree("Travel")})),
        // fallback: sandbox at the editor location, always
        record("PACK", 0, P_HOME, cat({sub("EDID", zs("SmithHome")), sub("PKDT", pkdt(18, 0)), sub("PSDT", psdt(-1, 0)),
                                       sub("PKCU", pkcu(T_SANDBOX)), sub("ANAM", zs("Location")), sub("PLDT", pldt(3, 0, 1500))})),
    });
    // Tamriel exterior cell (0,0): work marker + the house door (XTEL -> interior door, marker inside at (10,20,0)).
    Bytes ecell = record("CELL", 0, EXT_CELL, cat({sub("DATA", pod((u16)0)), sub("XCLC", cat({pod((s32)0), pod((s32)0), pod((u32)0)}))}));
    Bytes echildren = group(EXT_CELL, esm::GRP_CELL_CHILDREN,
                            group(EXT_CELL, esm::GRP_CELL_TEMPORARY,
                                  cat({refr(MARKER, 0, 0x30, {500, 500, 0, 0, 0, 0}),
                                       record("REFR", 0, DOOR_EXT, cat({sub("NAME", pod((u32)0x31)), sub("DATA", floats({400, 380, 0, 0, 0, 0})),
                                                                        sub("XTEL", xtel(DOOR_INT, 10, 20, 0))}))})));
    Bytes block = group(grid_label(0, 0), esm::GRP_EXTERIOR_BLOCK, group(grid_label(0, 0), esm::GRP_EXTERIOR_SUBBLOCK, cat({ecell, echildren})));
    Bytes wrld = record("WRLD", 0, 0x3C, sub("EDID", zs("Tamriel")));
    Bytes wgroup = group(label_tag("WRLD"), 0, cat({wrld, group(0x3C, esm::GRP_WORLD_CHILDREN, block)}));
    // Interior home: the smith (ACHR) + the door back out (marker outside at (400,400,0)).
    Bytes icell = record("CELL", 0, HOME, cat({sub("EDID", zs("SmithHouse")), sub("DATA", pod((u16)0x1))}));
    Bytes ichildren = group(HOME, esm::GRP_CELL_CHILDREN,
                            group(HOME, esm::GRP_CELL_TEMPORARY,
                                  cat({placed, record("ACHR", 0, ACTOR, cat({sub("NAME", pod(NPC)), sub("DATA", floats({-50, 60, 5, 0, 0, 0}))})),
                                       record("REFR", 0, DOOR_INT, cat({sub("NAME", pod((u32)0x31)), sub("DATA", floats({0, 0, 0, 0, 0, 0})),
                                                                        sub("XTEL", xtel(DOOR_EXT, 400, 400, 0))}))})));
    Bytes cells = group(label_tag("CELL"), 0, group(0, esm::GRP_INTERIOR_BLOCK, group(0, esm::GRP_INTERIOR_SUBBLOCK, cat({icell, ichildren}))));
    return cat({tes4(esm::REC_MASTER, {}), group(label_tag("RACE"), 0, race), group(label_tag("NPC_"), 0, npc),
                group(label_tag("WEAP"), 0, weap), group(label_tag("PACK"), 0, packs), lists, wgroup, cells});
}

static const world::Payload *find(const std::vector<world::Payload> &v, u64 key) {
    for (const auto &p : v) if (p.key == key) return &p;
    return nullptr;
}
static u64 rtab(u32 f) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, f, 0); }

static int g_visible = 0;
static int vis(void *, const f32 *) { return g_visible; }

int main() {
    esm::LoadOrder lo;
    lo.add_bytes("Base.esm", make_plugin());
    std::string err;
    CHECK(lo.build(&err));
    actors::Result res;
    CHECK(actors::convert_actors(lo, nullptr, {}, res));
    std::vector<std::string> statics;
    packages::Stats ps;
    CHECK(packages::convert_packages(lo, res, statics, &ps));
    const world::Payload *pack = find(res.payloads, rtab(OSK_FOURCC('P', 'A', 'C', 'K')));
    const world::Payload *asch = find(res.payloads, rtab(OSK_FOURCC('A', 'S', 'C', 'H')));
    const world::Payload *ador = find(res.payloads, rtab(OSK_FOURCC('A', 'D', 'O', 'R')));
    const world::Payload *atta = find(res.payloads, rtab(OSK_FOURCC('A', 'T', 'T', 'A')));
    CHECK(pack && asch && ador && atta);
    if (!pack || !asch || !ador || !atta) return 1;

    // ---- PACK: schedule, procedure class (own tree / template), conditions ----
    const OskRecPackage *sleep = (const OskRecPackage *)osk_rec_find(pack->bytes.data(), P_SLEEP);
    const OskRecPackage *work = (const OskRecPackage *)osk_rec_find(pack->bytes.data(), P_WORK);
    const OskRecPackage *quest = (const OskRecPackage *)osk_rec_find(pack->bytes.data(), P_QUEST);
    CHECK(sleep && work && quest);
    if (sleep) CHECK(sleep->proc == OSK_PROC_SLEEP && sleep->hour == 22 && sleep->duration == 480 && sleep->loc_type == OSK_PLOC_IN_CELL &&
                     sleep->loc_form == HOME);
    if (work) CHECK(work->proc == OSK_PROC_SANDBOX && (work->flags & OSK_PACKF_TEMPLATE) && work->template_form == T_SANDBOX &&
                    work->speed == 1 && work->loc_form == MARKER && work->loc_radius == 600);
    if (quest) CHECK((quest->flags & OSK_PACKF_CONDITIONS) && (quest->flags & OSK_PACKF_COND_STATIC_FALSE) && quest->conditions.count == 1);

    // ---- ASCH: per-actor resolved locations ----
    const OskRecActorSched *row = (const OskRecActorSched *)osk_rec_find(asch->bytes.data(), ACTOR);
    CHECK(row && row->npc == NPC && (row->flags & OSK_ASCH_F_MOVES) && row->entries.count == 5);
    if (!row) return 1;
    const OskRecSchedEntry *e = (const OskRecSchedEntry *)osk_rec_list(asch->bytes.data(), row->entries, 8);
    CHECK(e[0].package == P_QUEST && e[0].world == 0x3C && e[0].pos[0] == 500.f);
    CHECK(e[1].package == P_CARRY && (e[1].flags & OSK_SCHED_F_STAY));
    CHECK(e[2].package == P_SLEEP && e[2].cell == HOME && e[2].world == 0 && e[2].pos[0] == -50.f);  // own cell: placement
    CHECK(e[3].package == P_WORK && e[3].world == 0x3C && e[3].cell == 0 && e[3].pos[0] == 500.f && e[3].pos[1] == 500.f &&
          e[3].radius == 600.f && (e[3].flags & OSK_SCHED_F_EXTERIOR));
    CHECK(e[4].package == P_HOME && e[4].cell == HOME && e[4].radius == 1500.f);

    // ---- ADOR: both directions ----
    const OskDoorLink *dx = (const OskDoorLink *)osk_rec_find(ador->bytes.data(), DOOR_EXT);
    const OskDoorLink *di = (const OskDoorLink *)osk_rec_find(ador->bytes.data(), DOOR_INT);
    CHECK(dx && di);
    if (dx) CHECK(dx->dest_door_form_id == DOOR_INT && dx->dest_cell_form_id == HOME && (dx->flags & OSK_DOORLINK_DEST_INTERIOR) &&
                  dx->dest_pos[0] == 10.f && dx->ref_index == 0xFFFF);
    if (di) CHECK(di->dest_world_form_id == 0x3C && di->dest_cell_form_id == EXT_CELL && di->dest_pos[0] == 400.f);

    // ---- ATTA: sheathed sword on WeaponSword; mesh in the static list ----
    const OskRecList *al = (const OskRecList *)osk_rec_find(atta->bytes.data(), NPC);
    CHECK(al && al->count == 1);
    if (al) {
        const u32 *a = osk_rec_list(atta->bytes.data(), *al, 4);
        CHECK(((u64)a[0] | ((u64)a[1] << 32)) == osk_path_key("meshes/weapons/iron/longsword.nif"));
        CHECK(a[2] == osk_anim_name_hash("WeaponSword") && a[3] == WEAP);
    }
    // an archer behind a levelled list has the bow of a level 1 one, not the dagger it also has; a soldier who could use
    // either has the sword, a draugr of an archer's class the bow; lists that give all they hold give the weapon too
    for (auto &c : kCarries) {
        const OskRecList *l = (const OskRecList *)osk_rec_find(atta->bytes.data(), c.first);
        const u32 got = l && l->count ? osk_rec_list(atta->bytes.data(), *l, 4)[3] : 0;
        if (got != c.second) std::printf("%X carries %X, not %X\n", (unsigned)c.first, (unsigned)got, (unsigned)c.second);
        CHECK(got == c.second);
    }
    // with a one-handed weapon the best shield it has, with a bow its best arrows and no shield
    auto also = [&](u32 npc, u32 k) -> const u32 * {
        const OskRecList *l = (const OskRecList *)osk_rec_find(atta->bytes.data(), npc);
        return l && l->count > k ? osk_rec_list(atta->bytes.data(), *l, 4) + 4 * k : nullptr;
    };
    const u32 *guards = also(GUARD, 1), *arrows = also(LVL_ARCHER, 1);
    CHECK(guards && guards[3] == SHIELD && guards[2] == osk_anim_name_hash("SHIELD") &&
          ((u64)guards[0] | (u64)guards[1] << 32) == osk_path_key("meshes/armor/shield.nif") && !also(GUARD, 2));
    CHECK(arrows && arrows[3] == GOOD_ARROW && !arrows[0] && !arrows[1] && !arrows[2] && !also(LVL_ARCHER, 2));
    CHECK(!also(SOLDIER, 1) && !also(UNARMED, 0));
    // a staff that has a spell is held besides the weapon, from no bone; who looks like an unarmed one has its own staff
    const u32 *mage = also(MAGE, 1), *priest = also(PRIEST, 0);
    CHECK(mage && mage[3] == W_STAFF && !mage[2] && ((u64)mage[0] | (u64)mage[1] << 32) == osk_path_key("meshes/weapons/staff.nif") && !also(MAGE, 2));
    CHECK(priest && !priest[2] && ((u64)priest[0] | (u64)priest[1] << 32) == osk_path_key("meshes/weapons/staff.nif") && !also(PRIEST, 1));
    const world::Payload *npca = find(res.payloads, rtab(OSK_FOURCC('N', 'P', 'C', 'A')));
    const OskRecNpcLook *look = npca ? (const OskRecNpcLook *)osk_rec_find(npca->bytes.data(), LVL_ARCHER) : nullptr;
    CHECK(look && look->inventory_npc == ARCHER);
    // the models of all of them, and of what a body may have at another level (the player can take it)
    CHECK(statics.size() == 8 && std::count(statics.begin(), statics.end(), "meshes/weapons/staff.nif") == 1 && std::count(statics.begin(), statics.end(), "meshes/armor/shield.nif") == 1 && std::count(statics.begin(), statics.end(), "meshes/weapons/iron/longsword.nif") == 1 &&
          std::count(statics.begin(), statics.end(), "meshes/weapons/a62.nif") == 1);

    // ---- runtime (engine/actor/schedule.c) over the converted tables ----
    OskSchedTables t = {pack->bytes.data(), asch->bytes.data(), ador->bytes.data()};
    CHECK(osk_sched_window_active(sleep, 23.f, -1) && osk_sched_window_active(sleep, 5.9f, -1) && !osk_sched_window_active(sleep, 6.f, -1));
    CHECK(osk_sched_pick(&t, row, 12.f, 0, 0) == 3);  // quest skipped (static false) -> work
    CHECK(osk_sched_pick(&t, row, 23.f, 0, 0) == 2);  // sleep
    CHECK(osk_sched_pick(&t, row, 7.5f, 0, 0) == 4);  // carry (no location) is skipped -> home sandbox
    OskRecPackage dow = *work;
    dow.day_of_week = 7;  // weekdays
    CHECK(osk_sched_window_active(&dow, 9.f, 1) && !osk_sched_window_active(&dow, 9.f, 0));

    OskSchedLoc ext = {0x3C, 0}, home = {0, HOME};
    f32 ap[3], ex[3], h;
    OskSchedLoc nx;
    CHECK(osk_sched_route(&t, home, e[2].pos, ext, ap, &nx, ex, &h) == DOOR_INT);
    CHECK(osk_sched_loc_eq(nx, ext) && ex[0] == 400.f && ap[0] == 10.f);  // walk to the inside marker, appear outside
    CHECK(osk_sched_route(&t, ext, e[3].pos, home, ap, &nx, ex, &h) == DOOR_EXT);
    CHECK(osk_sched_loc_eq(nx, home) && ex[0] == 10.f && ap[0] == 400.f);
    CHECK(osk_sched_route(&t, ext, e[3].pos, ext, ap, &nx, ex, &h) == 0);

    // low simulation: at home at 12:00 with the player outside
    OskSimActor s{};
    s.ref = ACTOR;
    s.row = row;
    s.loc = home;
    std::memcpy(s.pos, e[2].pos, 12);
    s.entry = -1;
    g_visible = 0;  // work spot out of view: appear there directly
    CHECK(osk_sched_sim_step(&t, &s, 12.f, 0, 0, ext, vis, nullptr) == 1);
    CHECK(osk_sched_loc_eq(s.loc, ext) && s.pos[0] == 500.f && s.entry == 3);
    s.loc = home;
    std::memcpy(s.pos, e[2].pos, 12);
    g_visible = 1;  // work spot in view: come out of the house door instead
    CHECK(osk_sched_sim_step(&t, &s, 12.f, 0, 0, ext, vis, nullptr) == 1);
    CHECK(osk_sched_loc_eq(s.loc, ext) && s.pos[0] == 400.f && s.pos[1] == 400.f);
    // night: back inside (the player is outside, an interior arrival is never "in view")
    CHECK(osk_sched_sim_step(&t, &s, 23.f, 0, 0, ext, vis, nullptr) == 1);
    CHECK(osk_sched_loc_eq(s.loc, home) && s.pos[0] == -50.f);
    // no door table + visible destination in the player's location: deferred
    OskSchedTables nodoor = {t.pack, t.asch, nullptr};
    CHECK(osk_sched_sim_step(&nodoor, &s, 12.f, 0, 0, ext, vis, nullptr) == 0 && (s.flags & OSK_SIM_F_DEFERRED) &&
          osk_sched_loc_eq(s.loc, home));
    g_visible = 0;
    CHECK(osk_sched_sim_step(&nodoor, &s, 12.f, 0, 0, ext, vis, nullptr) == 1 && osk_sched_loc_eq(s.loc, ext));
    // a loaded actor is owned by the pool
    s.slot = 1;
    CHECK(osk_sched_sim_step(&t, &s, 23.f, 0, 0, ext, vis, nullptr) == 0 && osk_sched_loc_eq(s.loc, ext));

    // ---- HOST cost of the schedule logic (synthetic, 1 actor x 5 entries) ----
    {
        auto t0 = std::chrono::steady_clock::now();
        volatile int acc = 0;
        const int N = 200000;
        for (int i = 0; i < N; i++) acc += osk_sched_pick(&t, row, (f32)(i % 24), i % 7, 0);
        double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / N;
        std::printf("HOST osk_sched_pick (5 entries): %.1f ns/call\n", ns);
        (void)acc;
    }
    std::printf("oskc_package_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
