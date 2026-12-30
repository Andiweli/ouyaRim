// Issue #16, the Helgen keep's way out, on a synthetic plugin:
//  - the companion (Hadvar or Ralof) leaves an old scene that never ends for the one that begins, and a scene's skipped
//    phase for the next: he gets to the bear, sneaks past it, has his line and stands up again;
//  - the cave's bridge is up until its lever lowers it: the reference takes its base's script away, and the model rests
//    lowered ('DRAN' OSK_DOORF_REVERSED);
//  - the hallway comes down with its script's "PlayAnim02" (OSK_DOORF_PIECES), and stays down.
#include "oskc_world_builders.h"
#include "script_pex_builder.h"

#include "oskc/ai_records.h"
#include "oskc/pex.h"
#include "oskc/records_convert.h"
#include "oskc/script_compile.h"
#include "oskc/script_vmad.h"

#include <osk/records_ai.h>
#include <osk/records_dialogue.h>
#include <osk/records_door.h>
#include <osk/records_quest.h>

#include "quest/quest.h"
#include "script/script_vm.h"
extern "C" {
#include "quest/quest_internal.h"
}

#include <map>
#include <memory>

using namespace osk;
using pexb::Fn;
using pexb::I;
using pexb::Obj;
using pexb::Prop;
using pexb::State;

namespace {

enum : u32 {
    QUEST = 0x1100, HADVAR = 0x1110, RALOF, REF_HADVAR = 0x1120, REF_RALOF, STAT_M = 0x1130, MARK_OLD, MARK_LEAD, MARK_BEAR,
    PK_OLD = 0x1140, PK_LEAD, PK_SNEAK, PK_UP, SC_OLD = 0x1150, SC_BEAR, SC_NEXT, SC_IDLE, SC_HOLD, D_BEAR = 0x1160, I_BEAR,
    LEVER = 0x1170, BRIDGE, HALL, REF_LEVER = 0x1180, REF_BRIDGE, REF_OTHER_BRIDGE, REF_HALL, KEEP = 0x800
};

// ---------------------------------------------------------------- scripts
Fn native(const char *name, std::vector<std::pair<std::string, std::string>> params) {
    Fn f;
    f.name = name, f.ret = "Bool", f.flags = 2, f.params = std::move(params);
    return f;
}
Obj object(const char *name, const char *parent, std::vector<Fn> fns) {
    Obj o;
    o.name = name, o.parent = parent;
    State s;
    s.fns = std::move(fns);
    o.states.push_back(s);
    return o;
}
Fn event(const char *name, const pexb::Ins &does) {
    Fn f;
    f.name = name;
    if (!std::strcmp(name, "OnActivate")) f.params = {{"ObjectReference", "akActionRef"}};
    f.locals = {{"Bool", "::b"}};
    f.code = {does};
    return f;
}
pexb::Ins plays(const char *anim) { return pexb::call(0x17, {I("PlayAnimation"), I("self"), I("::b")}, {pexb::S(anim)}); }
std::vector<Obj> scripts() {
    std::vector<Obj> v;
    v.push_back(object("Form", "", {}));
    v.push_back(object("Quest", "Form", {}));
    v.push_back(object("ObjectReference", "Form",
                       {native("PlayAnimation", {{"String", "asAnimation"}}), native("Activate", {{"ObjectReference", "akActivator"}, {"Bool", "abDefaultProcessingOnly"}})}));
    v.push_back(object("Actor", "ObjectReference", {}));
    v.push_back(object("TwoState", "ObjectReference", {event("OnActivate", plays("Raise"))}));
    v.push_back(object("CaveBridge", "ObjectReference", {event("OnLoad", plays("Raise")), event("OnActivate", plays("Lower"))}));
    v.push_back(object("Hallway", "ObjectReference", {event("OnLoad", plays("PlayAnim01")), event("OnActivate", plays("PlayAnim02"))}));
    Obj lever = object("CaveLever", "ObjectReference", {event("OnActivate", pexb::call(0x17, {I("Activate"), I("::Bridge_var"), I("::b")}, {I("self"), pexb::B(false)}))});
    lever.vars = {{"ObjectReference", "::Bridge_var", pexb::None()}};
    Prop p;
    p.name = "Bridge", p.type = "ObjectReference", p.flags = 7, p.autovar = "::Bridge_var";
    lever.props.push_back(p);
    v.push_back(lever);
    return v;
}

// ---------------------------------------------------------------- plugin
Bytes wstr(const std::string &s) { return cat({pod((u16)s.size()), Bytes(s.begin(), s.end())}); }
Bytes vmad(std::vector<std::pair<const char *, u8>> list) { // script, status (3: the base's, removed)
    Bytes b = cat({pod((s16)5), pod((s16)2), pod((u16)list.size())});
    for (auto &s : list) b = cat({b, wstr(s.first), pod(s.second), pod((u16)0)});
    return sub("VMAD", b);
}
Bytes ctda(u8 op, u16 stage) {
    return sub("CTDA", cat({pod((u8)(op << 5)), Bytes(3, 0), pod(1.f), pod((u16)OSK_CF_GET_STAGE_DONE), pod((u16)0), pod((u32)QUEST), pod((u32)stage),
                            pod((u32)0), pod((u32)0), pod((s32)-1)}));
}
Bytes travel(u32 id, const char *edid, u32 flags, u32 to) {
    Bytes psdt(12, 0);
    for (int i = 0; i < 4; i++) psdt[i] = 0xFF;
    return record("PACK", 0, id, cat({sub("EDID", zs(edid)), sub("PKDT", cat({pod(flags), pod((u8)18), pod((u8)0), pod((u8)0), Bytes(5, 0)})), sub("PSDT", psdt),
                                      sub("PKCU", cat({pod((u32)1), pod((u32)0), pod((u32)0)})), sub("ANAM", zs("Location")),
                                      sub("PLDT", cat({pod((s32)0), pod(to), pod((s32)60)})), sub("XNAM", {}), sub("ANAM", zs("Procedure")),
                                      sub("PNAM", zs("Travel")), sub("PKC2", pod((u8)0))}));
}
Bytes phase(const char *name, const Bytes &start, const Bytes &done) {
    return cat({sub("HNAM", {}), sub("NAM0", zs(name)), start, sub("NEXT", {}), done, sub("NEXT", {}), sub("HNAM", {})});
}
Bytes act(u16 type, s32 alias, u32 idx, u32 from, u32 to, const Bytes &what) {
    return cat({sub("ANAM", pod(type)), sub("ALID", pod(alias)), sub("INAM", pod(idx)), sub("FNAM", pod((u32)0)), sub("SNAM", pod(from)),
                sub("ENAM", pod(to)), what, sub("ANAM", {})});
}
Bytes plugin() {
    Bytes stages;
    for (u16 s : {10, 20, 30, 40, 50, 900}) stages = cat({stages, sub("INDX", cat({pod(s), pod((u8)(s == 10 ? OSK_QSTAGE_F_START_UP : 0)), pod((u8)0)})), sub("QSDT", pod((u8)0))});
    auto alias = [](u32 id, const char *n, u32 ref) { return cat({sub("ALST", pod(id)), sub("ALID", zs(n)), sub("FNAM", pod((u32)0)), sub("ALFR", pod(ref)), sub("ALED", {})}); };
    const Bytes quest = record("QUST", 0, QUEST, cat({sub("EDID", zs("HelgenTest")),
                                                      sub("DNAM", cat({pod((u16)OSK_QUST_F_START_GAME_ENABLED), pod((u8)80), pod((u8)0), pod((u32)0), pod((u32)6)})), stages,
                                                      sub("ANAM", pod((u32)2)), alias(0, "Hadvar", REF_HADVAR), alias(1, "Ralof", REF_RALOF)}));
    auto both = [](u32 idx, u32 from, u32 to, u32 pkg) {
        return cat({act(OSK_SCEN_ACT_PACKAGE, 0, idx, from, to, sub("PNAM", pod(pkg))), act(OSK_SCEN_ACT_PACKAGE, 1, idx + 1, from, to, sub("PNAM", pod(pkg)))});
    };
    auto cast_as = [](u32 flags, u32 upset = 0) {
        return cat({sub("ALID", pod((u32)0)), sub("LNAM", pod(flags)), sub("DNAM", pod(upset)), sub("ALID", pod((u32)1)), sub("LNAM", pod(flags)), sub("DNAM", pod(upset))});
    };
    const Bytes cast = cast_as(0), either = cast_as(2); // 2: it can do without them
    // waits for a stage that was passed by
    const Bytes old = record("SCEN", 0, SC_OLD, cat({sub("EDID", zs("OldScene")), sub("FNAM", pod((u32)0)), phase("P0", {}, ctda(OSK_COND_EQ, 900)), cast,
                                                     both(1, 0, 0, PK_OLD), sub("PNAM", pod((u32)QUEST))}));
    // the same two: a scene that wants them, and one that lets them go
    const Bytes next = record("SCEN", 0, SC_NEXT, cat({sub("EDID", zs("NextScene")), sub("FNAM", pod((u32)0)), phase("P0", {}, ctda(OSK_COND_EQ, 900)), cast,
                                                       both(1, 0, 0, PK_LEAD), sub("PNAM", pod((u32)QUEST))}));
    const Bytes idle = record("SCEN", 0, SC_IDLE, cat({sub("EDID", zs("IdleScene")), sub("FNAM", pod((u32)0x10)), phase("P0", {}, ctda(OSK_COND_EQ, 900)), cast_as(0, 26), // ends with a death or a fight, waits for a talk
                                                       
                                                       both(1, 0, 0, PK_UP), sub("PNAM", pod((u32)QUEST))}));
    // nothing in it: it only holds them until stage 900
    const Bytes hold = record("SCEN", 0, SC_HOLD, cat({sub("EDID", zs("HoldScene")), sub("FNAM", pod((u32)0x8)), phase("P0", {}, {}), cast, sub("PNAM", pod((u32)QUEST)),
                                                       ctda(OSK_COND_NE, 900)}));
    // phase 1 is skipped once the player went ahead (stage 30); the walk of 0..1 is over then
    const Bytes bear = record("SCEN", 0, SC_BEAR, cat({sub("EDID", zs("BearScene")), sub("FNAM", pod((u32)0)), phase("P0", {}, ctda(OSK_COND_EQ, 20)),
                                                       phase("P1", ctda(OSK_COND_NE, 30), ctda(OSK_COND_EQ, 30)), phase("P2", {}, ctda(OSK_COND_EQ, 40)),
                                                       phase("P3", {}, ctda(OSK_COND_EQ, 50)), either, both(1, 0, 1, PK_LEAD), both(3, 2, 2, PK_SNEAK), both(5, 3, 3, PK_UP),
                                                       act(OSK_SCEN_ACT_DIALOGUE, 0, 7, 2, 2, cat({sub("DATA", pod((u32)D_BEAR)), sub("DMIN", pod(1.f)), sub("DMAX", pod(2.f))})),
                                                       act(OSK_SCEN_ACT_DIALOGUE, 1, 8, 2, 2, cat({sub("DATA", pod((u32)D_BEAR)), sub("DMIN", pod(1.f)), sub("DMAX", pod(2.f))})),
                                                       sub("PNAM", pod((u32)QUEST))}));
    const Bytes dial = cat({record("DIAL", 0, D_BEAR, cat({sub("EDID", zs("BearLine")), sub("PNAM", pod(50.f)), sub("QNAM", pod((u32)QUEST)),
                                                           sub("DATA", cat({pod((u8)0), pod((u8)OSK_DIAL_CAT_SCENE), pod((u16)0)})), sub("SNAM", Bytes{'S', 'C', 'E', 'N'})})),
                            group(D_BEAR, esm::GRP_TOPIC_CHILDREN,
                                  record("INFO", 0, I_BEAR, cat({sub("ENAM", pod((u32)0)), sub("TRDT", cat({pod((u32)0), pod((u32)50), pod((u32)0), pod((u8)1), Bytes(11, 0)})),
                                                                 sub("NAM1", zs("Hold up. There's a bear just ahead."))})))});
    auto ref = [](const char *type, u32 id, u32 base, f32 x, f32 y, const Bytes &scr = {}) {
        return record(type, esm::REC_PERSISTENT, id, cat({scr, sub("NAME", pod(base)), sub("DATA", floats({x, y, 0, 0, 0, 0}))}));
    };
    const Bytes lever_vmad = sub("VMAD", cat({pod((s16)5), pod((s16)2), pod((u16)1), wstr("CaveLever"), pod((u8)0), pod((u16)1), wstr("Bridge"), pod((u8)1), pod((u8)1),
                                              pod((u16)0), pod((s16)-1), pod((u32)REF_BRIDGE)}));
    const Bytes refs = cat({ref("ACHR", REF_HADVAR, HADVAR, 100, 0), ref("ACHR", REF_RALOF, RALOF, 100, 200), ref("REFR", MARK_OLD, STAT_M, 100, 50),
                            ref("REFR", MARK_LEAD, STAT_M, 400, 0), ref("REFR", MARK_BEAR, STAT_M, 900, 0), ref("REFR", REF_LEVER, LEVER, 300, 300, lever_vmad),
                            ref("REFR", REF_BRIDGE, BRIDGE, 300, 500, vmad({{"CaveBridge", 0}, {"TwoState", 3}})), ref("REFR", REF_OTHER_BRIDGE, BRIDGE, 300, 800),
                            ref("REFR", REF_HALL, HALL, 600, 300)});
    const Bytes keep = cat({record("CELL", 0, KEEP, cat({sub("EDID", zs("Keep")), sub("DATA", pod((u16)1))})),
                            group(KEEP, esm::GRP_CELL_CHILDREN, group(KEEP, esm::GRP_CELL_PERSISTENT, refs))});
    auto npc = [](u32 id, const char *n) { return record("NPC_", 0, id, cat({sub("EDID", zs(n)), sub("FULL", zs(n))})); };
    return cat({tes4(esm::REC_MASTER, {}), group(label_tag("STAT"), 0, record("STAT", 0, STAT_M, sub("EDID", zs("XMarker")))),
                group(label_tag("ACTI"), 0, cat({record("ACTI", 0, LEVER, sub("EDID", zs("Lever"))), record("ACTI", 0, BRIDGE, cat({sub("EDID", zs("Bridge")), vmad({{"TwoState", 0}})})),
                                                 record("ACTI", 0, HALL, cat({sub("EDID", zs("Hall")), vmad({{"Hallway", 0}})}))})),
                group(label_tag("NPC_"), 0, cat({npc(HADVAR, "Hadvar"), npc(RALOF, "Ralof")})), group(label_tag("QUST"), 0, quest),
                group(label_tag("PACK"), 0, cat({travel(PK_OLD, "Old", 0, MARK_OLD), travel(PK_LEAD, "Lead", 0, MARK_LEAD), travel(PK_SNEAK, "Sneak", 0x20000u, MARK_BEAR),
                                                 travel(PK_UP, "Up", 0, MARK_LEAD)})),
                group(label_tag("DIAL"), 0, dial), group(label_tag("SCEN"), 0, cat({old, bear, next, idle, hold})),
                group(label_tag("CELL"), 0, group(0, esm::GRP_INTERIOR_BLOCK, group(0, esm::GRP_INTERIOR_SUBBLOCK, keep)))});
}

// ---------------------------------------------------------------- the running game
struct Game {
    rec::Result rec;
    ai::Result ai;
    std::vector<u8> bind, index, vm_mem, qs_mem;
    script::Compiler comp;
    std::map<u32, const script::ClassInfo *> by_id;
    struct { OskRecTableHeader h; u32 key[4]; OskRecDoorAnim row[2]; } dran{};
    OskQuestVmUser user{};
    OskScriptVM *vm = nullptr;
    OskQuestSys *qs = nullptr;
    std::vector<std::pair<u32, u32>> lines; // speaker, line

    const void *table(const std::vector<world::Payload> &v, const char *t) const {
        for (const auto &p : v)
            if (p.key == rec::table_key(OSK_FOURCC(t[0], t[1], t[2], t[3]))) return p.bytes.data();
        return nullptr;
    }
    bool start() {
        esm::LoadOrder lo;
        std::string err;
        if (!lo.add_bytes("helgen.esm", plugin(), &err) || !lo.build(&err)) return false;
        rec::Options ro;
        if (!rec::convert_records(lo, nullptr, ro, rec, &err) || !ai::convert_ai(lo, ai, &err)) return false;
        for (auto &o : scripts()) {
            pexb::Writer w;
            const auto b = w.build(o);
            auto f = std::make_unique<pex::File>();
            if (!pex::parse(b.data(), b.size(), *f, &err)) return false;
            comp.add(std::move(f));
        }
        if (!comp.compile(&err)) return false;
        script::VmadStats vs;
        bind = script::build_bindings(lo, comp, vs);
        CHECK(vs.scripts_removed == 1);
        for (auto *c : comp.classes()) by_id[c->name_id] = c;
        index = comp.index_payload();

        // doors.osk: the bridge rests lowered, the hallway comes down in pieces
        dran.h.magic = OSK_RECORDS_MAGIC, dran.h.version = OSK_RECORDS_VERSION;
        dran.h.count = 2, dran.h.row_size = sizeof(OskRecDoorAnim);
        dran.h.keys_offset = (u32)((u8 *)dran.key - (u8 *)&dran), dran.h.rows_offset = (u32)((u8 *)dran.row - (u8 *)&dran);
        dran.key[0] = BRIDGE, dran.key[1] = HALL;
        dran.row[0].flags = OSK_DOORF_SCRIPTED | OSK_DOORF_REVERSED, dran.row[1].flags = OSK_DOORF_SCRIPTED | OSK_DOORF_PIECES;

        vm_mem.resize(2u << 20);
        OskScriptConfig vc{};
        vc.mem = vm_mem.data(), vc.mem_size = vm_mem.size();
        vc.max_instances = 64, vc.max_stacks = 16, vc.max_strings = 256, vc.max_arrays = 16;
        vc.load_class = [](void *u, u32 name, u64, u32 *sz) -> const void * {
            auto *m = (std::map<u32, const script::ClassInfo *> *)u;
            auto it = m->find(name);
            if (it == m->end()) return nullptr;
            *sz = (u32)it->second->payload.size();
            return it->second->payload.data();
        };
        vc.loader_user = &by_id;
        vc.form_is_a = osk_quest_vm_form_is_a, vc.attach_on_demand = osk_quest_vm_attach_on_demand, vc.host_user = &user;
        vm = osk_script_vm_create(&vc, index.data(), (u32)index.size());
        OskQuestConfig qc;
        osk_quest_default_config(&qc);
        qc.vm = vm, qc.bindings = bind.data();
        auto &T = qc.tables;
        T.qust = table(rec.payloads, "QUST"), T.strp = table(rec.payloads, "STRP"), T.strd = table(rec.payloads, "STRD"), T.refl = table(rec.payloads, "REFL");
        T.fdir = table(rec.payloads, "FDIR"), T.npc = table(rec.payloads, "NPC_"), T.cndp = table(rec.payloads, "CNDP"), T.qcnd = table(rec.payloads, "QCND");
        T.dial = table(rec.payloads, "DIAL"), T.info = table(rec.payloads, "INFO"), T.scen = table(rec.payloads, "SCEN"), T.scax = table(rec.payloads, "SCAX");
        T.pkai = table(ai.payloads, "PKAI"), T.aicn = table(ai.payloads, "AICN"), T.scap = table(ai.payloads, "SCAP"), T.trig = table(ai.payloads, "TRIG");
        T.aref = table(ai.payloads, "AREF"), T.dran = &dran;
        qc.max_refs = 64, qc.max_values = 64;
        qc.scene_phase_timeout = 0.f;
        qc.hooks.user = this;
        qc.hooks.scene_line = [](void *u, u32 speaker, u32 topic, u32) -> f32 { return ((Game *)u)->lines.push_back({speaker, topic}), 1.5f; };
        qs_mem.resize(osk_quest_sys_mem_size(&qc));
        qc.mem = qs_mem.data(), qc.mem_size = qs_mem.size();
        qs = osk_quest_sys_create(&qc);
        user.sys = qs;
        return vm && qs;
    }
    void run(int frames) { for (int i = 0; i < frames; i++) osk_quest_sys_update(qs, 1.f / 60.f, 0); }
    u32 said(u32 who) const { u32 n = 0; for (auto &l : lines) n += l.first == who && l.second == D_BEAR; return n; }
    bool sneaks(u32 ref) const { // the condition and the directive agree
        OskRecCond c{};
        c.op = OSK_COND_EQ, c.func = OSK_CF_IS_SNEAKING, c.value.f = 1.f;
        const OskCondCtx ctx{QUEST, ref, OSK_PLAYER_REF, nullptr, 0, 0, 0};
        OskQuestAiDirective d{};
        const bool is = osk_quest_cond_eval_list(qs, &c, 1, &ctx) == 1;
        CHECK(osk_quest_ai_directive(qs, ref, &d) && (d.sneaks != 0) == is);
        return is;
    }
};

void test_bear(Game &g) {
    const u32 who[2] = {REF_HADVAR, REF_RALOF};
    auto all = [&](u32 pkg) { return osk_quest_ai_current_package(g.qs, who[0]) == pkg && osk_quest_ai_current_package(g.qs, who[1]) == pkg; };
    CHECK(osk_quest_scene_start(g.qs, SC_OLD) == 1);
    g.run(30);
    CHECK(all(PK_OLD));
    // the old scene waits for ever; the new one (it could do without them) has them all the same
    CHECK(osk_quest_scene_start(g.qs, SC_BEAR) == 1);
    g.run(30);
    CHECK(osk_quest_scene_playing(g.qs, SC_OLD) && all(PK_LEAD));
    for (u32 r : who) CHECK(!g.sneaks(r) && !g.said(r));
    // the player went ahead (30) before phase 0 is over: phase 1 is skipped, and with it ends the walk
    osk_quest_set_stage(g.qs, QUEST, 30);
    osk_quest_set_stage(g.qs, QUEST, 20);
    g.run(30);
    CHECK(all(PK_SNEAK));
    g.run(240);
    for (u32 r : who) CHECK(g.sneaks(r) && g.said(r) == 1);
    // past the bear: up again
    osk_quest_set_stage(g.qs, QUEST, 40);
    g.run(30);
    CHECK(all(PK_UP));
    for (u32 r : who) CHECK(!g.sneaks(r));
    // over: whoever still wants them
    osk_quest_set_stage(g.qs, QUEST, 50);
    g.run(30);
    CHECK(!osk_quest_scene_playing(g.qs, SC_BEAR) && all(PK_OLD));
    osk_quest_scene_stop(g.qs, SC_OLD);
}

// nobody is taken out of a running scene by another one's Start
void test_taken(Game &g) {
    const u32 who = REF_HADVAR;
    auto pkg = [&] { return osk_quest_ai_current_package(g.qs, who); };
    CHECK(osk_quest_scene_start(g.qs, SC_OLD) == 1);
    g.run(30);
    for (int i = 0; i < 3; i++) { // (a trigger's script that starts it again and again)
        CHECK(osk_quest_scene_start(g.qs, SC_NEXT) == 1);
        g.run(30);
        CHECK(osk_quest_scene_playing(g.qs, SC_NEXT) && osk_quest_scene_playing(g.qs, SC_OLD) && pkg() == PK_OLD);
    }
    osk_quest_scene_stop(g.qs, SC_OLD); // they are free: it begins by itself
    g.run(30);
    CHECK(!osk_quest_scene_playing(g.qs, SC_OLD) && osk_quest_scene_playing(g.qs, SC_NEXT) && pkg() == PK_LEAD);
    // started and stopped again before its turn
    CHECK(osk_quest_scene_start(g.qs, SC_OLD) == 1);
    osk_quest_scene_stop(g.qs, SC_OLD);
    CHECK(!osk_quest_scene_playing(g.qs, SC_OLD) && osk_quest_scene_playing(g.qs, SC_NEXT));
    // Scene.ForceStart ends what they are in, also for one that waited already
    CHECK(osk_quest_scene_start(g.qs, SC_OLD) == 1 && osk_quest_scene_force_start(g.qs, SC_OLD) == 1);
    g.run(30);
    CHECK(!osk_quest_scene_playing(g.qs, SC_NEXT) && osk_quest_scene_playing(g.qs, SC_OLD) && pkg() == PK_OLD);
    osk_quest_scene_stop(g.qs, SC_OLD);
    // an "Interruptible" one ends for the next
    CHECK(osk_quest_scene_start(g.qs, SC_IDLE) == 1);
    g.run(30);
    CHECK(pkg() == PK_UP && osk_quest_scene_start(g.qs, SC_NEXT) == 1);
    g.run(30);
    CHECK(!osk_quest_scene_playing(g.qs, SC_IDLE) && pkg() == PK_LEAD);
    osk_quest_scene_stop(g.qs, SC_NEXT);
    // what its actors are up to: a fight ends this one, a talk with the player holds it, a death ends it
    CHECK(osk_quest_scene_start(g.qs, SC_IDLE) == 1);
    osk_quest_actor_combat_state(g.qs, who, REF_RALOF, 1);
    g.run(2);
    CHECK(!osk_quest_scene_playing(g.qs, SC_IDLE));
    osk_quest_actor_combat_state(g.qs, who, 0, 0);
    { // its end starts it again (WIDragonKilledScene): not every frame, and at once when they have peace
        const auto begun = [&] { OskQuestQ2Stats st; osk_quest_q2_stats(g.qs, &st); return st.scenes_started; };
        osk_quest_actor_combat_state(g.qs, who, REF_RALOF, 1);
        const u32 n = begun();
        for (int k = 0; k < 300; k++) {
            if (!osk_quest_scene_playing(g.qs, SC_IDLE)) osk_quest_scene_start(g.qs, SC_IDLE);
            g.run(1);
        }
        CHECK(begun() - n <= 8);
        osk_quest_actor_combat_state(g.qs, who, 0, 0);
        osk_quest_scene_start(g.qs, SC_IDLE);
        g.run(30);
        CHECK(osk_quest_scene_playing(g.qs, SC_IDLE) && pkg() == PK_UP);
        osk_quest_scene_stop(g.qs, SC_IDLE);
        // an empty one that repeats stays on: it does not end and begin
        const u32 m = begun();
        CHECK(osk_quest_scene_start(g.qs, SC_HOLD) == 1);
        g.run(60);
        CHECK(begun() - m == 1 && osk_quest_scene_playing(g.qs, SC_HOLD));
        osk_quest_scene_stop(g.qs, SC_HOLD);
    }
    CHECK(osk_quest_scene_start(g.qs, SC_NEXT) == 1); // (this one does not mind)
    osk_quest_actor_combat_state(g.qs, who, REF_RALOF, 1);
    g.run(2);
    CHECK(osk_quest_scene_playing(g.qs, SC_NEXT));
    osk_quest_actor_combat_state(g.qs, who, 0, 0);
    osk_quest_scene_stop(g.qs, SC_NEXT);
    // a scene is over with its quest, the waiting one too
    CHECK(osk_quest_scene_start(g.qs, SC_NEXT) == 1);
    CHECK(osk_quest_scene_start(g.qs, SC_OLD) == 1);
    osk_quest_stop(g.qs, QUEST);
    g.run(2);
    CHECK(!osk_quest_scene_playing(g.qs, SC_OLD) && !osk_quest_scene_playing(g.qs, SC_NEXT));
    CHECK(osk_quest_start(g.qs, QUEST));
    g.run(2);
    CHECK(osk_quest_scene_start(g.qs, SC_IDLE) == 1);
    osk_quest_set_talking(g.qs, who);
    osk_quest_set_stage(g.qs, QUEST, 900);
    g.run(30);
    CHECK(osk_quest_scene_playing(g.qs, SC_IDLE));
    osk_quest_set_talking(g.qs, 0);
    g.run(2);
    CHECK(!osk_quest_scene_playing(g.qs, SC_IDLE));
}

void test_lever(Game &g) {
    const u32 two_state = osk_script_name(g.vm, "TwoState"), own = osk_script_name(g.vm, "CaveBridge");
    CHECK(osk_script_instance_find(g.vm, REF_BRIDGE, 0, own) != 0);
    CHECK(osk_script_instance_find(g.vm, REF_BRIDGE, 0, two_state) == 0); // taken away by the reference
    // raised as it loads: t = 1 of a model that rests lowered. The other one, nobody's, lies as its model does
    CHECK(osk_quest_door_open(g.qs, REF_BRIDGE) == 1);
    CHECK(osk_quest_door_open(g.qs, REF_OTHER_BRIDGE) == 0);
    g.run(120);
    CHECK(osk_quest_door_open(g.qs, REF_BRIDGE) == 1); // up until the lever
    osk_quest_activate(g.qs, REF_LEVER, OSK_PLAYER_REF);
    g.run(10);
    CHECK(osk_quest_door_open(g.qs, REF_BRIDGE) == 0);
    g.run(120);
    CHECK(osk_quest_door_open(g.qs, REF_BRIDGE) == 0); // and down it stays
    osk_quest_activate(g.qs, REF_OTHER_BRIDGE, OSK_PLAYER_REF); // one that keeps its base's script
    g.run(10);
    CHECK(osk_script_instance_find(g.vm, REF_OTHER_BRIDGE, 0, two_state) != 0 && osk_quest_door_open(g.qs, REF_OTHER_BRIDGE) == 1);
}

void test_hallway(Game &g) {
    CHECK(osk_quest_door_open(g.qs, REF_HALL) == 0); // "PlayAnim01": standing
    osk_quest_activate(g.qs, REF_HALL, OSK_PLAYER_REF);
    g.run(10);
    CHECK(osk_quest_door_open(g.qs, REF_HALL) == 1);
    std::vector<u8> save(256 << 10);
    const u32 n = osk_quest_save(g.qs, save.data(), (u32)save.size());
    CHECK(n > 0);
    osk_quest_door_set_open(g.qs, REF_HALL, 0);
    CHECK(osk_quest_load(g.qs, save.data(), n) == OSK_OK && osk_quest_door_open(g.qs, REF_HALL) == 1 && osk_quest_door_open(g.qs, REF_BRIDGE) == 0);
}

} // namespace

int main() {
    auto g = std::make_unique<Game>();
    if (!g->start()) { std::printf("setup failed\n"); return 1; }
    const f32 at[3] = {300.f, 300.f, 0.f};
    osk_quest_sys_set_player(g->qs, at, 0, KEEP);
    CHECK(osk_quest_start(g->qs, QUEST));
    g->run(60);
    test_bear(*g);
    test_lever(*g);
    test_hallway(*g);
    test_taken(*g);
    OskScriptStats st;
    osk_script_stats(g->vm, &st);
    CHECK(st.errors == 0);
    osk_quest_sys_destroy(g->qs);
    osk_script_vm_destroy(g->vm);
    std::printf("quest_helgen_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
