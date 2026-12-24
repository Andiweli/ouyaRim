// The game data of app_interact_test.cpp: a plugin and scripts made here (no Bethesda data), run through the converters the
// shipped paks come from. A dungeon room with a scripted pillar and lever that work gates, an urn that breaks, a pressure
// plate (trigger box), a movable static with a script; a shop with its owner's door, locked on the inside as in the game.
#include "oskc_world_builders.h"
#include "script_pex_builder.h"

#include "app_interact.h"

#include "oskc/ai_records.h"
#include "oskc/pex.h"
#include "oskc/prop_clips.h"
#include "oskc/records_convert.h"
#include "oskc/script_compile.h"
#include "oskc/script_vmad.h"
#include "oskc/ui_records.h"

#include <common/pak_writer.h>
#include <osk/records_ext.h>
#include <osk/records_magic.h>
#include <osk/script.h>

#include <memory>

using namespace osk;
namespace esm = osk::esm;
using pexb::Fn;
using pexb::I;
using pexb::Obj;
using pexb::State;
using pexb::call;
using pexb::op;
using Params = std::vector<std::pair<std::string, std::string>>;

static Fn native_fn(const char *name, const char *ret, Params params) {
    Fn f;
    f.name = name, f.ret = ret, f.flags = 2, f.params = std::move(params);
    return f;
}
static Fn event_fn(const char *name, Params params, std::vector<pexb::Ins> code) {
    Fn f;
    f.name = name, f.params = std::move(params), f.locals = {{"None", "::NoneVar"}, {"Bool", "::b"}};
    code.push_back(op(pex::OP_RETURN, {pexb::None()}));
    f.code = std::move(code);
    return f;
}
static pexb::Ins count(const char *var) { return op(pex::OP_IADD, {I(var), I(var), pexb::N(1)}); }
static Obj class_of(const char *name, const char *parent, std::vector<const char *> ints, std::vector<Fn> fns) {
    Obj o;
    o.name = name, o.parent = parent;
    for (const char *v : ints) o.vars.push_back({"Int", v, pexb::N(0)});
    State s;
    s.fns = std::move(fns);
    o.states.push_back(s);
    return o;
}
static std::vector<Obj> scripts() {
    const Params who = {{"ObjectReference", "akActionRef"}};
    const Params anim = {{"ObjectReference", "akSource"}, {"String", "asEventName"}};
    const Params hit = {{"ObjectReference", "akAggressor"}, {"Form", "akSource"}, {"Projectile", "akProjectile"}, {"Bool", "p"}, {"Bool", "s"}, {"Bool", "b"}, {"Bool", "k"}};
    const Params trap = {{"ObjectReference", "akTarget"}, {"Float", "vx"}, {"Float", "vy"}, {"Float", "vz"}, {"Float", "px"}, {"Float", "py"}, {"Float", "pz"}, {"Int", "m"}, {"Bool", "first"}, {"Int", "motion"}};
    auto plays = [](const char *a, const char *ev) {
        return call(pex::OP_CALLMETHOD, {I("PlayAnimationAndWait"), I("self"), I("::b")}, {pexb::S(a), pexb::S(ev)});
    };
    std::vector<Obj> v;
    v.push_back(class_of("Form", "", {}, {native_fn("RegisterForAnimationEvent", "Bool", anim)}));
    v.push_back(class_of("Projectile", "Form", {}, {}));
    v.push_back(class_of("Quest", "Form", {}, {}));
    v.push_back(class_of("ObjectReference", "Form", {},
                       {native_fn("Activate", "Bool", {{"ObjectReference", "akActivator"}, {"Bool", "abDefaultProcessingOnly"}}),
                        native_fn("ProcessTrapHit", "None", {{"ObjectReference", "akTrap"}, {"Float", "afDamage"}, {"Float", "afPushback"}, {"Float", "afXVel"}, {"Float", "afYVel"},
                                                            {"Float", "afZVel"}, {"Float", "afXPos"}, {"Float", "afYPos"}, {"Float", "afZPos"}, {"Int", "aeMaterial"}, {"Float", "afStagger"}}),
                        native_fn("StopTranslation", "None", {}),
                        native_fn("TranslateTo", "None", {{"Float", "afX"}, {"Float", "afY"}, {"Float", "afZ"}, {"Float", "afXAngle"}, {"Float", "afYAngle"}, {"Float", "afZAngle"},
                                                         {"Float", "afSpeed"}, {"Float", "afMaxRotationSpeed"}}),
                        native_fn("PlayAnimationAndWait", "Bool", {{"String", "asAnimation"}, {"String", "asEventName"}})}));
    v.push_back(class_of("Actor", "ObjectReference", {}, {native_fn("Resurrect", "None", {})}));
    /* turns, says so, and only then works what hangs on it once more, without hearing its own OnActivate again */
    v.push_back(class_of("TstPillar", "ObjectReference", {"used", "turned", "heard"},
                       {event_fn("OnActivate", who,
                                 {count("used"),
                                  call(pex::OP_CALLMETHOD, {I("RegisterForAnimationEvent"), I("self"), I("::b")}, {I("self"), pexb::S("Turned")}),
                                  plays("Trigger01", "Turned"),
                                  call(pex::OP_CALLMETHOD, {I("Activate"), I("self"), I("::b")}, {I("akActionRef"), pexb::B(true)}), count("turned")}),
                        event_fn("OnAnimationEvent", anim, {count("heard")})}));
    v.push_back(class_of("TstLever", "ObjectReference", {"used", "pulled"}, {event_fn("OnActivate", who, {count("used"), plays("Pull", "Pulled"), count("pulled")})}));
    v.push_back(class_of("TstGate", "ObjectReference", {"opened", "struck", "held", "let"},
                       {event_fn("OnActivate", who, {count("opened")}), event_fn("OnTrapHit", trap, {count("held")}),
                        event_fn("OnTrapHitStop", {{"ObjectReference", "akTarget"}}, {count("let")}),
                        event_fn("OnTrapHitStart", trap,
                                 {count("struck"), call(pex::OP_CALLMETHOD, {I("ProcessTrapHit"), I("akTarget"), I("::NoneVar")},
                                                        {I("self"), pexb::F(20.f), pexb::F(0.f), I("vx"), I("vy"), I("vz"), I("px"), I("py"), I("pz"), I("m"), pexb::F(0.f)})})}));
    v.push_back(class_of("TstBlade", "ObjectReference", {"used", "swung", "struck", "let"},
                       {event_fn("OnActivate", who, {count("used"), plays("Swing", "Swung"), count("swung")}),
                        event_fn("OnTrapHitStop", {{"ObjectReference", "akTarget"}}, {count("let")}),
                        event_fn("OnTrapHitStart", trap,
                                 {count("struck"), call(pex::OP_CALLMETHOD, {I("ProcessTrapHit"), I("akTarget"), I("::NoneVar")},
                                                        {I("self"), pexb::F(20.f), pexb::F(0.f), I("vx"), I("vy"), I("vz"), I("px"), I("py"), I("pz"), I("m"), pexb::F(0.f)})})}));
    auto glides = [](const f32 p[3], f32 dy, f32 speed, f32 turn) {
        return call(pex::OP_CALLMETHOD, {I("TranslateTo"), I("self"), I("::NoneVar")},
                    {pexb::F(p[0]), pexb::F(p[1] + dy), pexb::F(p[2]), pexb::F(0.f), pexb::F(0.f), pexb::F(90.f), pexb::F(speed), pexb::F(turn)});
    };
    v.push_back(class_of("TstLift", "ObjectReference", {"used", "there"},
                       {event_fn("OnActivate", who, {count("used"), glides(LIFT_POS, LIFT_WAY, LIFT_SPEED, 0.f)}), event_fn("OnTranslationComplete", {}, {count("there")})}));
    v.push_back(class_of("TstDial", "ObjectReference", {"used", "there"}, /* turns where it stands, 90 degrees a second */
                       {event_fn("OnActivate", who, {count("used"), glides(DIAL_POS, 0.f, 100.f, 90.f)}), event_fn("OnTranslationComplete", {}, {count("there")})}));
    v.push_back(class_of("TstTarget", "ObjectReference", {"hits", "stages"},
                       {event_fn("OnHit", hit, {count("hits")}), event_fn("OnDestructionStageChanged", {{"Int", "aiOldStage"}, {"Int", "aiCurrentStage"}}, {count("stages")})}));
    v.push_back(class_of("TstUrn", "ObjectReference", {"hits"}, {event_fn("OnHit", hit, {count("hits")})}));
    v.push_back(class_of("TstPlate", "ObjectReference", {"on", "off"}, {event_fn("OnTriggerEnter", who, {count("on")}), event_fn("OnTriggerLeave", who, {count("off")})}));
    return v;
}

static Bytes str16(const std::string &s) { Bytes b = pod((u16)s.size()); b.insert(b.end(), s.begin(), s.end()); return b; }
static Bytes vmad(const char *scr) { return sub("VMAD", cat({pod((u16)5), pod((u16)2), pod((u16)1), str16(scr), pod((u8)0), pod((u16)0)})); }
static Bytes obnd(s16 x0, s16 y0, s16 z0, s16 x1, s16 y1, s16 z1) { return sub("OBND", cat({pod(x0), pod(y0), pod(z0), pod(x1), pod(y1), pod(z1)})); }
static Bytes acti(u32 id, const char *edid, const char *scr, const char *name, const Bytes &bounds, const Bytes &more = {}) {
    return record("ACTI", 0, id, cat({sub("EDID", zs(edid)), vmad(scr), bounds, name ? sub("FULL", zs(name)) : Bytes(), more}));
}
static Bytes placed(u32 id, u32 base, const f32 p[3], const Bytes &more = {}) {
    return record("REFR", 0, id, cat({sub("NAME", pod(base)), more, sub("DATA", floats({p[0], p[1], p[2], 0, 0, 0}))}));
}
static Bytes xtel(u32 door, f32 x, f32 y, f32 z) { return sub("XTEL", cat({pod(door), floats({x, y, z, 0, 0, 0}), pod((u32)0)})); }
static Bytes cell(u32 id, const char *edid, const Bytes &more, const Bytes &refs) {
    return cat({record("CELL", 0, id, cat({sub("EDID", zs(edid)), sub("DATA", pod((u16)1)), more})),
                group(id, esm::GRP_CELL_CHILDREN, group(id, esm::GRP_CELL_TEMPORARY, refs))});
}

/* a standing fire: 8 points of health every 0.3 s to who is in it (no resistance to it, so that the numbers are plain) */
static Bytes burning() {
    Bytes m(152, 0), spit(36, 0), efit(12, 0);
    auto set = [](Bytes &b, size_t at, auto v) { std::memcpy(&b[at], &v, sizeof v); };
    set(m, 0, (u32)(OSK_MGEF_F_HOSTILE | OSK_MGEF_F_DETRIMENTAL | OSK_MGEF_F_NO_DURATION)), set(m, 12, (s32)-1), set(m, 16, (s32)-1);
    set(m, 64, (u32)OSK_MGEF_ARCH_VALUE_MOD), set(m, 68, (s32)24), set(m, 80, (u32)1), set(m, 84, (u32)1), set(m, 88, (s32)-1);
    set(spit, 16, (u32)1), set(spit, 20, (u32)1), set(efit, 0, 8.f);
    const Bytes hazd = cat({pod((u32)0), floats({3.f, 0.f, 0.f, 0.3f}), pod((u32)4), pod((u32)S_BURN), Bytes(12, 0)});
    return cat({group(label_tag("MGEF"), 0, record("MGEF", 0, M_BURN, cat({sub("EDID", zs("TstBurn")), sub("DATA", m)}))),
                group(label_tag("SPEL"), 0, record("SPEL", 0, S_BURN, cat({sub("EDID", zs("TstBurnSpell")), sub("SPIT", spit), sub("EFID", pod((u32)M_BURN)), sub("EFIT", efit)}))),
                group(label_tag("HAZD"), 0, record("HAZD", 0, B_FIRE, cat({sub("EDID", zs("TstFire")), sub("DATA", hazd)})))});
}
static Bytes fire(u32 id, const f32 p[3], const Bytes &more = {}) {
    return record("PHZD", 0, id, cat({sub("NAME", pod((u32)B_FIRE)), more, sub("DATA", floats({p[0], p[1], p[2], 0, 0, 0}))}));
}

static Bytes plugin() {
    auto dstd = [](u8 pct, u8 index, u8 flags) { return sub("DSTD", cat({pod(pct), pod(index), pod((u8)0), pod(flags), Bytes(16, 0)})); };
    const Bytes breaks = cat({sub("DEST", cat({pod((s32)1000), pod((u8)1), pod((u8)0), pod((u16)0)})), dstd(50, 0, 0)});
    Bytes actis = cat({acti(B_PILLAR, "TstPillarBase", "TstPillar", "Stone Pillar", obnd(-32, -32, 0, 32, 32, 160), sub("RNAM", zs("Turn"))),
                       acti(B_LEVER, "TstLeverBase", "TstLever", "Lever", obnd(-14, -10, -24, 14, 10, 24)),
                       acti(B_GATE, "TstGateBase", "TstGate", "Gate", obnd(-64, -8, 0, 64, 8, 200)),
                       acti(B_URN, "TstUrnBase", "TstUrn", nullptr, obnd(-20, -20, 0, 20, 20, 160), breaks),
                       acti(B_BLADE, "TstBladeBase", "TstBlade", nullptr, obnd(-64, -8, 0, 64, 8, 200)),
                       acti(B_LIFT, "TstLiftBase", "TstLift", nullptr, obnd(-30, -30, 0, 30, 30, 160)),
                       acti(B_DIAL, "TstDialBase", "TstDial", nullptr, obnd(-30, -30, 0, 30, 30, 160)),
                       acti(B_TARGET, "TstTargetBase", "TstTarget", nullptr, obnd(-14, -10, -24, 14, 10, 24),
                            cat({sub("DEST", cat({pod((s32)1), pod((u8)1), pod((u8)0), pod((u16)0)})), dstd(50, 0, 0)})),
                       acti(B_LINK, "TstLinkBase", "TstLever", "Trap Linker", obnd(-12, -30, 0, 33, 43, 13), sub("MODL", zs("Markers\\Marker_LinkMarker.nif"))),
                       acti(B_PLATE, "TstPlateBase", "TstPlate", nullptr, {})});
    Bytes rock = record("MSTT", 0, B_ROCK, cat({sub("EDID", zs("TstRock")), obnd(-30, -30, 0, 30, 30, 160), sub("DATA", pod((u8)0))}));
    Bytes door = record("DOOR", 0, B_DOOR, cat({sub("EDID", zs("TstDoor")), sub("FULL", zs("Door")), obnd(-60, -8, -100, 60, 8, 100)}));
    Bytes keeper = record("NPC_", 0, B_KEEPER, cat({sub("EDID", zs("TstKeeper")), sub("FULL", zs("Keeper"))}));
    Bytes quest = record("QUST", 0, Q_ANY, cat({sub("EDID", zs("TstQuest")), sub("DNAM", cat({pod((u16)0), pod((u8)0), pod((u8)0), pod((u32)0), pod((u32)0)})),
                                                sub("ANAM", pod((u32)0))}));
    const Bytes by_parent = sub("XAPD", pod((u8)1));
    auto child_of = [](u32 parent, f32 delay) { return sub("XAPR", cat({pod(parent), pod(delay)})); };
    Bytes box = floats({100, 100, 80, 0, 0, 0, 0.5f});
    put(box, (u32)1);
    Bytes room = cell(DUNGEON, "TstDungeon", {},
                      cat({placed(R_PILLAR, B_PILLAR, PILLAR_POS), placed(R_LEVER, B_LEVER, LEVER_POS),
                           placed(R_GATE, B_GATE, GATE_POS, cat({by_parent, child_of(R_LEVER, GATE_DELAY)})),
                           placed(R_GRILLE, B_GATE, GRILLE_POS, cat({by_parent, child_of(R_PILLAR, 0.f)})), placed(R_URN, B_URN, URN_POS), placed(R_LINK, B_LINK, LINK_POS),
                           placed(R_SWITCH_BLADE, B_LEVER, SWITCH_BLADE_POS), placed(R_SWITCH_LIFT, B_LEVER, SWITCH_LIFT_POS),
                           placed(R_SWITCH_DIAL, B_LEVER, SWITCH_DIAL_POS), placed(R_BLADE, B_BLADE, BLADE_POS, cat({by_parent, child_of(R_SWITCH_BLADE, 0.f)})),
                           placed(R_LIFT, B_LIFT, LIFT_POS, cat({by_parent, child_of(R_SWITCH_LIFT, 0.f)})),
                           placed(R_DIAL, B_DIAL, DIAL_POS, cat({by_parent, child_of(R_SWITCH_DIAL, 0.f)})), placed(R_TARGET, B_TARGET, TARGET_POS),
                           placed(R_PLATE, B_PLATE, PLATE_POS, sub("XPRM", box)), fire(R_FIRE, FIRE_POS),
                           fire(R_FIRE_OFF, FIRE_OFF_POS, sub("XESP", cat({pod((u32)R_ROCK), pod((u32)1)}))), /* burns only while the rock is gone */ placed(R_ROCK, B_ROCK, ROCK_POS, cat({vmad("TstLever"), child_of(R_GATE, 0.f)}))}));
    /* as most shops: the owner has the cell, and the lock is on the inner side of the door only */
    Bytes shop = cell(SHOP, "TstShop", sub("XOWN", pod((u32)B_KEEPER)),
                      placed(R_DOOR_IN, B_DOOR, DOOR_IN_POS, cat({xtel(R_DOOR_OUT, 5900, 6144, 0), sub("XLOC", cat({pod((u8)1), Bytes(19, 0)}))})));
    Bytes pcell = record("CELL", esm::REC_PERSISTENT, TAMRIEL_CELL, sub("DATA", pod((u16)0)));
    Bytes out = record("REFR", esm::REC_PERSISTENT, R_DOOR_OUT,
                       cat({sub("NAME", pod((u32)B_DOOR)), xtel(R_DOOR_IN, 0, 0, 10), sub("DATA", floats({DOOR_OUT_POS[0], DOOR_OUT_POS[1], DOOR_OUT_POS[2], 0, 0, 0}))}));
    Bytes world = cat({record("WRLD", 0, 0x3C, sub("EDID", zs("Tamriel"))),
                       group(0x3C, esm::GRP_WORLD_CHILDREN, cat({pcell, group(TAMRIEL_CELL, esm::GRP_CELL_CHILDREN, group(TAMRIEL_CELL, esm::GRP_CELL_PERSISTENT, out))}))});
    auto top = [](const char *t, const Bytes &b) { return group(label_tag(t), 0, b); };
    return cat({tes4(esm::REC_MASTER, {}), top("ACTI", actis), top("MSTT", rock), top("DOOR", door), top("NPC_", keeper), top("QUST", quest), burning(),
                top("FACT", record("FACT", 0, F_WHITERUN, cat({sub("EDID", zs("CrimeFactionWhiterun")), sub("DATA", pod((u32)0x40)), sub("JAIL", pod((u32)R_ROCK))}))),
                top("CELL", group(0, esm::GRP_INTERIOR_BLOCK, group(0, esm::GRP_INTERIOR_SUBBLOCK, cat({shop, room})))), top("WRLD", world)});
}

static bool write_pak(const std::string &path, const std::vector<world::Payload> &pl) {
    PakWriter w;
    if (!w.open(path)) return false;
    for (const auto &p : pl) w.add(p.key, p.type, p.bytes.data(), p.bytes.size(), p.name);
    return w.finish();
}
bool interact_write_doors(const std::string &dir) {
    oska::PropModel blade, pillar;
    oska::PropClip c;
    oska::PropClip::Node n;
    n.name = "Blade", n.flags = OSK_PROPN_WHOLE;
    for (u32 k = 0; k < OSK_PROP_KEYS; k++) n.key[k] = {BLADE_WAY * (f32)k / (OSK_PROP_KEYS - 1), 0, 0, 0, 0, 0, 1};
    c.name = "Swing", c.seconds = 1.f, c.nodes.push_back(n);
    c.texts = {{0.f, "start"}, {0.5f, "Swung"}, {1.f, "end"}};
    blade.clips.push_back(c);
    pillar.behavior = "meshes/t/tstpuzzlepillar.hkx";
    oska::PropClipTables t;
    t.add(B_BLADE, "meshes/t/wall.nif", blade);
    t.add(B_PILLAR, "meshes/t/pillar.nif", pillar);
    const auto a = t.clips(), b = t.strings();
    PakWriter w;
    if (!w.open(dir + "doors.osk")) return false;
    w.add(rec::table_key(OSK_FOURCC('P', 'C', 'L', 'P')), OSK_ASSET_RECORDS, a.data(), a.size());
    w.add(rec::table_key(OSK_FOURCC('P', 'C', 'L', 'S')), OSK_ASSET_RECORDS, b.data(), b.size());
    return w.finish();
}
bool interact_write_records(const std::string &dir) {
    esm::LoadOrder lo;
    std::string err;
    CHECK(lo.add_bytes("interact.esm", plugin(), &err) && lo.build(&err));
    rec::Result rr;
    CHECK(rec::convert_records(lo, nullptr, rec::Options(), rr, &err));
    std::vector<world::Payload> game; /* without the actors' tables: nobody is placed here, and there is no skeleton */
    for (auto &p : rr.payloads) if (!rr.actors.payload_keys.count(p.key)) game.push_back(std::move(p));
    CHECK(write_pak(dir + "records.osk", game));
    ai::Result ar;
    CHECK(ai::convert_ai(lo, ar, &err));
    CHECK(write_pak(dir + "quest_ai.osk", ar.payloads));

    oska::BsaSet none;
    uirec::Result ui;
    uirec::build(lo, nullptr, none, ui);
    PakWriter u;
    CHECK(u.open(dir + "ui_records.osk"));
    for (const auto &t : ui.tables) u.add(rec::table_key(t.type), OSK_ASSET_RECORDS, t.bytes.data(), t.bytes.size());
    CHECK(u.finish());

    script::Compiler comp;
    for (const Obj &o : scripts()) {
        pexb::Writer pw;
        const auto bytes = pw.build(o);
        auto f = std::make_unique<pex::File>();
        CHECK(pex::parse(bytes.data(), bytes.size(), *f, &err));
        comp.add(std::move(f));
    }
    CHECK(comp.compile(&err));
    PakWriter s;
    CHECK(s.open(dir + "scripts.osk"));
    for (auto *c : comp.classes()) {
        if (c->failed) std::printf("script %s: %s\n", c->name.c_str(), c->error.c_str());
        CHECK(!c->failed);
        s.add(osk_scr_class_key(c->name_id), OSK_ASSET_RAW, c->payload.data(), c->payload.size());
    }
    script::VmadStats vs;
    const std::vector<u8> bind = script::build_bindings(lo, comp, vs), index = comp.index_payload();
    s.add(osk_scr_bindings_key(), OSK_ASSET_RAW, bind.data(), bind.size());
    s.add(osk_scr_index_key(), OSK_ASSET_RAW, index.data(), index.size());
    CHECK(s.finish());
    if (!err.empty()) std::printf("%s\n", err.c_str());
    return g_fail == 0;
}
