// F4: AI package / schedule / door / attachment tables (tools/oskc/package_records.cpp, osk/packages.h) converted from
// a synthetic plugin, then run through the runtime schedule logic (engine/actor/schedule.c) end to end.
// Synthetic records only (tests/oskc_world_builders.h); never Bethesda data.
#include "oskc_world_builders.h"

#include "actor_records.h"
#include "package_records.h"

#include <osk/anim.h>
#include <osk/hash.h>
#include <osk/pak.h>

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
    ACTOR = 0xE02
};

static Bytes make_plugin() {
    Bytes race = record("RACE", 0, RACE, cat({sub("EDID", zs("TestRace")), sub("DATA", Bytes(128, 0)), sub("MNAM", {}),
                                              sub("ANAM", zs("Actors\\Character\\Character Assets\\skeleton.nif")), sub("NAM0", {})}));
    Bytes acbs(24, 0);
    Bytes npc = record("NPC_", 0, NPC,
                       cat({sub("EDID", zs("TestSmith")), sub("ACBS", acbs), sub("RNAM", pod(RACE)), sub("PKID", pod(P_QUEST)),
                            sub("PKID", pod(P_CARRY)), sub("PKID", pod(P_SLEEP)), sub("PKID", pod(P_WORK)), sub("PKID", pod(P_HOME)),
                            sub("CNTO", cat({pod(WEAP), pod((s32)1)}))}));
    Bytes weap = record("WEAP", 0, WEAP, cat({sub("MODL", zs("Weapons\\Iron\\LongSword.nif")), sub("DNAM", Bytes(100, 1))}));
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
                                  cat({record("ACHR", 0, ACTOR, cat({sub("NAME", pod(NPC)), sub("DATA", floats({-50, 60, 5, 0, 0, 0}))})),
                                       record("REFR", 0, DOOR_INT, cat({sub("NAME", pod((u32)0x31)), sub("DATA", floats({0, 0, 0, 0, 0, 0})),
                                                                        sub("XTEL", xtel(DOOR_EXT, 400, 400, 0))}))})));
    Bytes cells = group(label_tag("CELL"), 0, group(0, esm::GRP_INTERIOR_BLOCK, group(0, esm::GRP_INTERIOR_SUBBLOCK, cat({icell, ichildren}))));
    return cat({tes4(esm::REC_MASTER, {}), group(label_tag("RACE"), 0, race), group(label_tag("NPC_"), 0, npc),
                group(label_tag("WEAP"), 0, weap), group(label_tag("PACK"), 0, packs), wgroup, cells});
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
    CHECK(statics.size() == 1 && statics[0] == "meshes/weapons/iron/longsword.nif");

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
