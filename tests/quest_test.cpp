// Quest runtime tests (owner Q1): synthetic ESM (QUST/GLOB/LCTN/NPC_/ACHR/REFR + VMAD) -> records tables + bindings,
// synthetic PEX scripts -> VM; then quests, aliases, stage fragments, natives, objectives, HUD text, save/load.
// No Bethesda data.
#include "oskc_world_builders.h"
#include "script_pex_builder.h"

#include "oskc/pex.h"
#include "oskc/records_convert.h"
#include "oskc/script_compile.h"
#include "oskc/script_vmad.h"

#include <osk/records_quest.h>

#include "quest/quest.h"
#include "script/script_vm.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>

using namespace osk;
namespace esm = osk::esm;
using pexb::Fn;
using pexb::Obj;
using pexb::State;
using pexb::Prop;
using pexb::I;
using pexb::N;
using pexb::F;
using pexb::B;
using pexb::op;
using pexb::call;


enum : u8 { CALLMETHOD = 0x17, RET = 0x1A };

// ---------------------------------------------------------------- form ids
enum : u32 {
    QUEST = 0xA00, GLOBV = 0xA10, GLOBC = 0xA11, NPC = 0xA20, KW = 0xA30, LCRT = 0xA31, LOC = 0xA40, FACTN = 0xA50,
    WCELL = 0xA60, ACHR_BOSS = 0xA61, REF_CHEST = 0xA62, REF_MARKER = 0xA63, REF_CHILD = 0xA64, STAT = 0xA70
};

// ---------------------------------------------------------------- scripts
static Fn native_fn(const std::string &name, const std::string &ret, std::vector<std::pair<std::string, std::string>> params,
                    bool global = false) {
    Fn f;
    f.name = name;
    f.ret = ret;
    f.flags = (u8)(2 | (global ? 1 : 0));
    f.params = std::move(params);
    return f;
}
static Obj base(const std::string &name, const std::string &parent, std::vector<Fn> fns) {
    Obj o;
    o.name = name;
    o.parent = parent;
    State s;
    s.fns = std::move(fns);
    o.states.push_back(s);
    return o;
}

static std::vector<Obj> make_scripts() {
    std::vector<Obj> v;
    v.push_back(base("Form", "", {native_fn("HasKeyword", "Bool", {{"Keyword", "akKeyword"}})}));
    v.push_back(base("Keyword", "Form", {}));
    v.push_back(base("ObjectReference", "Form",
                     {native_fn("Disable", "None", {{"Bool", "abFadeOut"}}), native_fn("IsDisabled", "Bool", {}),
                      native_fn("GetLinkedRef", "ObjectReference", {{"Keyword", "apKeyword"}}),
                      native_fn("Is3DLoaded", "Bool", {})}));
    v.push_back(base("Actor", "ObjectReference",
                     {native_fn("SetFactionRank", "None", {{"Faction", "akFaction"}, {"Int", "aiRank"}}),
                      native_fn("IsInFaction", "Bool", {{"Faction", "akFaction"}}),
                      native_fn("SetActorValue", "None", {{"String", "asValueName"}, {"Float", "afValue"}}),
                      native_fn("GetActorValue", "Float", {{"String", "asValueName"}})}));
    v.push_back(base("Faction", "Form", {}));
    v.push_back(base("Quest", "Form",
                     {native_fn("SetCurrentStageID", "Bool", {{"Int", "aiStageID"}}),
                      native_fn("GetCurrentStageID", "Int", {}),
                      native_fn("SetObjectiveDisplayed", "None", {{"Int", "aiObjective"}, {"Bool", "abDisplayed"}, {"Bool", "abForce"}}),
                      native_fn("SetObjectiveCompleted", "None", {{"Int", "aiObjective"}, {"Bool", "abCompleted"}})}));
    v.push_back(base("Alias", "", {native_fn("GetOwningQuest", "Quest", {})}));
    v.push_back(base("ReferenceAlias", "Alias", {native_fn("GetReference", "ObjectReference", {})}));
    v.push_back(base("GlobalVariable", "Form", {native_fn("GetValue", "Float", {}), native_fn("SetValue", "None", {{"Float", "afValue"}})}));
    {
        Obj o;
        o.name = "QF_Test";
        o.parent = "Quest";
        o.vars = {{"ReferenceAlias", "::Alias_Boss_var", pexb::None()}, {"GlobalVariable", "::MyGlobal_var", pexb::None()},
                  {"Keyword", "::LinkKW_var", pexb::None()}, {"Faction", "::Fac_var", pexb::None()}};
        for (auto &p : std::vector<std::pair<std::string, std::string>>{{"Alias_Boss", "ReferenceAlias"}, {"MyGlobal", "GlobalVariable"},
                                                                        {"LinkKW", "Keyword"}, {"Fac", "Faction"}}) {
            Prop pr;
            pr.name = p.first;
            pr.type = p.second;
            pr.flags = 7;
            pr.autovar = "::" + p.first + "_var";
            o.props.push_back(pr);
        }
        State s;
        Fn f0;  // stage 0: show objective 10
        f0.name = "Fragment_0";
        f0.locals = {{"None", "::NoneVar"}};
        f0.code = {call(CALLMETHOD, {I("SetObjectiveDisplayed"), I("self"), I("::NoneVar")}, {N(10), B(true), B(false)})};
        s.fns.push_back(f0);
        Fn f1;  // stage 10: boss.Disable(); boss faction rank; global = 7; linked ref check; SetStage(20)
        f1.name = "Fragment_10";
        f1.locals = {{"None", "::NoneVar"}, {"ObjectReference", "::ref"}, {"Actor", "::act"}, {"Bool", "::b"},
                     {"ObjectReference", "::lk"}};
        f1.code = {call(CALLMETHOD, {I("GetReference"), I("::Alias_Boss_var"), I("::ref")}, {}),
                   call(CALLMETHOD, {I("Disable"), I("::ref"), I("::NoneVar")}, {B(false)}),
                   op(0x0E, {I("::act"), I("::ref")}),
                   call(CALLMETHOD, {I("SetFactionRank"), I("::act"), I("::NoneVar")}, {I("::Fac_var"), N(3)}),
                   call(CALLMETHOD, {I("SetActorValue"), I("::act"), I("::NoneVar")}, {pexb::S("Aggression"), F(2.f)}),
                   call(CALLMETHOD, {I("SetValue"), I("::MyGlobal_var"), I("::NoneVar")}, {F(7.f)}),
                   call(CALLMETHOD, {I("GetLinkedRef"), I("::ref"), I("::lk")}, {I("::LinkKW_var")}),
                   call(CALLMETHOD, {I("Disable"), I("::lk"), I("::NoneVar")}, {B(false)}),
                   call(CALLMETHOD, {I("SetCurrentStageID"), I("self"), I("::b")}, {N(20)})};
        s.fns.push_back(f1);
        Fn f2;  // stage 20: complete objective 10
        f2.name = "Fragment_20";
        f2.locals = {{"None", "::NoneVar"}};
        f2.code = {call(CALLMETHOD, {I("SetObjectiveCompleted"), I("self"), I("::NoneVar")}, {N(10), B(true)})};
        s.fns.push_back(f2);
        o.states.push_back(s);
        v.push_back(o);
    }
    return v;
}

// ---------------------------------------------------------------- ESM
static Bytes wstr(const std::string &s) { Bytes b = pod((u16)s.size()); b.insert(b.end(), s.begin(), s.end()); return b; }
static Bytes vobj(u32 form, s16 alias) { return cat({pod((u16)0), pod(alias), pod(form)}); }  // obj format 2
static Bytes vmad_quest() {
    Bytes b = cat({pod((s16)5), pod((s16)2), pod((u16)1)});
    // script QF_Test with 4 object properties
    b = cat({b, wstr("QF_Test"), pod((u8)0), pod((u16)4)});
    auto oprop = [&](const char *n, u32 form, s16 alias) { b = cat({b, wstr(n), pod((u8)1), pod((u8)1), vobj(form, alias)}); };
    oprop("Alias_Boss", QUEST, 0);
    oprop("MyGlobal", GLOBV, -1);
    oprop("LinkKW", KW, -1);
    oprop("Fac", FACTN, -1);
    // fragments
    b = cat({b, pod((u8)2), pod((u16)3), wstr("QF_Test")});
    for (u16 st : {0, 10, 20}) {
        char fn[32];
        std::snprintf(fn, sizeof fn, "Fragment_%u", st);
        b = cat({b, pod(st), pod((u16)0), pod((s32)0), pod((u8)1), wstr("QF_Test"), wstr(fn)});
    }
    b = cat({b, pod((u16)0)});  // no alias scripts
    return b;
}

static Bytes make_plugin() {
    Bytes glob = group(label_tag("GLOB"), 0,
                       cat({record("GLOB", 0, GLOBV, cat({sub("EDID", zs("MyGlobal")), sub("FNAM", Bytes{'s'}), sub("FLTV", pod(5.f))})),
                            record("GLOB", 0x40, GLOBC, cat({sub("EDID", zs("ConstGlobal")), sub("FNAM", Bytes{'f'}), sub("FLTV", pod(1.5f))}))}));
    Bytes kywd = group(label_tag("KYWD"), 0, record("KYWD", 0, KW, sub("EDID", zs("LinkKW"))));
    Bytes fact = group(label_tag("FACT"), 0, record("FACT", 0, FACTN, cat({sub("EDID", zs("BanditFaction")), sub("DATA", pod((u32)0))})));
    Bytes npc = group(label_tag("NPC_"), 0,
                      record("NPC_", 0, NPC, cat({sub("EDID", zs("BanditChief")), sub("FULL", zs("Bandit Chief")),
                                                  sub("KWDA", pod((u32)KW)), sub("KSIZ", pod((u32)1))})));
    Bytes lcsr = cat({pod((u32)LCRT), pod((u32)REF_MARKER), pod((u32)0x3C), pod((s16)0), pod((s16)0)});
    Bytes lctn = group(label_tag("LCTN"), 0,
                       record("LCTN", 0, LOC, cat({sub("EDID", zs("TestDungeon")), sub("FULL", zs("Test Dungeon")), sub("LCSR", lcsr)})));
    // quest: start-game enabled, stages 0 (start-up) / 10 / 20 (complete), objective 10, 4 aliases
    Bytes q;
    q = cat({sub("EDID", zs("TestQuest")), sub("VMAD", vmad_quest()), sub("FULL", zs("The Test")),
             sub("DNAM", cat({pod((u16)OSK_QUST_F_START_GAME_ENABLED), pod((u8)50), pod((u8)0), pod((u32)0), pod((u32)6)})),
             sub("INDX", cat({pod((u16)0), pod((u8)OSK_QSTAGE_F_START_UP), pod((u8)0)})), sub("QSDT", pod((u8)0)),
             sub("INDX", cat({pod((u16)10), pod((u8)0), pod((u8)0)})), sub("QSDT", pod((u8)0)), sub("CNAM", zs("Journal ten")),
             sub("INDX", cat({pod((u16)20), pod((u8)0), pod((u8)0)})), sub("QSDT", pod((u8)OSK_QLOG_F_COMPLETE_QUEST)),
             sub("QOBJ", pod((u16)10)), sub("FNAM", pod((u32)0)), sub("NNAM", zs("Defeat <Alias=Boss> in <Alias=Loc>")),
             sub("QSTA", cat({pod((s32)0), pod((u32)0)})), sub("ANAM", pod((u32)4)),
             sub("ALST", pod((u32)0)), sub("ALID", zs("Boss")), sub("FNAM", pod((u32)0)), sub("ALUA", pod((u32)NPC)), sub("ALED", {}),
             sub("ALST", pod((u32)1)), sub("ALID", zs("Chest")), sub("FNAM", pod((u32)0)), sub("ALFR", pod((u32)REF_CHEST)), sub("ALED", {}),
             sub("ALLS", pod((u32)2)), sub("ALID", zs("Loc")), sub("FNAM", pod((u32)0)), sub("ALFL", pod((u32)LOC)), sub("ALED", {}),
             sub("ALST", pod((u32)3)), sub("ALID", zs("Marker")), sub("FNAM", pod((u32)0)), sub("ALFA", pod((u32)2)),
             sub("ALRT", pod((u32)LCRT)), sub("ALED", {})});
    Bytes qust = group(label_tag("QUST"), 0, record("QUST", 0, QUEST, q));
    // world: persistent cell with the boss (ACHR, linked to the marker), the chest, the marker, and an enable child
    Bytes pcell = record("CELL", esm::REC_PERSISTENT, WCELL, cat({sub("DATA", pod((u16)0))}));
    Bytes boss = record("ACHR", esm::REC_PERSISTENT, ACHR_BOSS,
                        cat({sub("NAME", pod((u32)NPC)), sub("XLKR", cat({pod((u32)KW), pod((u32)REF_MARKER)})),
                             sub("DATA", floats({100, 200, 0, 0, 0, 0}))}));
    Bytes chest = record("REFR", esm::REC_PERSISTENT, REF_CHEST, cat({sub("NAME", pod((u32)STAT)), sub("DATA", floats({4096.f * 5, 0, 0, 0, 0, 0}))}));
    Bytes marker = record("REFR", esm::REC_PERSISTENT, REF_MARKER, cat({sub("NAME", pod((u32)STAT)), sub("DATA", floats({300, 200, 0, 0, 0, 0}))}));
    Bytes child = record("REFR", esm::REC_PERSISTENT, REF_CHILD,
                         cat({sub("NAME", pod((u32)STAT)), sub("XESP", cat({pod((u32)REF_MARKER), pod((u8)1), Bytes(3, 0)})),
                              sub("DATA", floats({310, 200, 0, 0, 0, 0}))}));
    Bytes pchildren = group(WCELL, esm::GRP_CELL_CHILDREN, group(WCELL, esm::GRP_CELL_PERSISTENT, cat({boss, chest, marker, child})));
    Bytes wrld = record("WRLD", 0, 0x3C, cat({sub("EDID", zs("Tamriel"))}));
    Bytes wgroup = group(label_tag("WRLD"), 0, cat({wrld, group(0x3C, esm::GRP_WORLD_CHILDREN, cat({pcell, pchildren}))}));
    Bytes stat = group(label_tag("STAT"), 0, record("STAT", 0, STAT, sub("EDID", zs("Marker"))));
    return cat({tes4(esm::REC_MASTER, {}), glob, kywd, fact, stat, npc, lctn, qust, wgroup});
}

// ---------------------------------------------------------------- fixture
struct Env {
    esm::LoadOrder lo;
    rec::Result rec;
    script::Compiler comp;
    std::vector<u8> index, bind;
    std::map<u32, const script::ClassInfo *> by_id;
    std::vector<u8> vm_mem, qs_mem;
    OskScriptVM *vm = nullptr;
    OskQuestSys *qs = nullptr;
    OskQuestVmUser vmu{};
    std::vector<std::string> objectives;
};
static const void *loader(void *user, u32 name, u64, u32 *size) {
    Env *e = (Env *)user;
    auto it = e->by_id.find(name);
    if (it == e->by_id.end()) return nullptr;
    *size = (u32)it->second->payload.size();
    return it->second->payload.data();
}
static const void *table(Env &e, const char *t) {
    u64 key = rec::table_key(tag(*(const char(*)[5])t));
    for (auto &p : e.rec.payloads) if (p.key == key) return p.bytes.data();
    return nullptr;
}
static void on_objective(void *user, u32, u32 obj, int state, const char *text) {
    char b[160];
    std::snprintf(b, sizeof b, "%u:%d:%s", obj, state, text);
    ((Env *)user)->objectives.push_back(b);
}

static bool setup(Env &e) {
    std::string err;
    if (!e.lo.add_bytes("Q.esm", make_plugin(), &err) || !e.lo.build(&err)) { std::printf("esm: %s\n", err.c_str()); return false; }
    rec::Options opt;
    if (!rec::convert_records(e.lo, nullptr, opt, e.rec, &err)) { std::printf("records: %s\n", err.c_str()); return false; }
    for (auto &o : make_scripts()) {
        pexb::Writer w;
        auto bytes = w.build(o);
        auto f = std::make_unique<pex::File>();
        if (!pex::parse(bytes.data(), bytes.size(), *f, &err)) { std::printf("pex %s: %s\n", o.name.c_str(), err.c_str()); return false; }
        e.comp.add(std::move(f));
    }
    if (!e.comp.compile(&err)) { std::printf("compile: %s\n", err.c_str()); return false; }
    script::VmadStats vs;
    e.bind = script::build_bindings(e.lo, e.comp, vs);
    for (auto *c : e.comp.classes()) e.by_id[c->name_id] = c;
    e.index = e.comp.index_payload();  // after VMAD interning
    e.vm_mem.resize(2u << 20);
    OskScriptConfig sc{};
    sc.mem = e.vm_mem.data();
    sc.mem_size = e.vm_mem.size();
    sc.max_instances = 64;
    sc.max_stacks = 8;
    sc.max_strings = 256;
    sc.max_arrays = 16;
    sc.load_class = loader;
    sc.loader_user = &e;
    sc.form_is_a = osk_quest_vm_form_is_a;
    sc.attach_on_demand = osk_quest_vm_attach_on_demand;
    sc.host_user = &e.vmu;
    e.vm = osk_script_vm_create(&sc, e.index.data(), (u32)e.index.size());
    if (!e.vm) return false;
    OskQuestConfig qc;
    osk_quest_default_config(&qc);
    qc.vm = e.vm;
    qc.bindings = e.bind.data();
    qc.tables.qust = table(e, "QUST");
    qc.tables.glob = table(e, "GLOB");
    qc.tables.refl = table(e, "REFL");
    qc.tables.lctn = table(e, "LCTN");
    qc.tables.fdir = table(e, "FDIR");
    qc.tables.npc = table(e, "NPC_");
    qc.tables.fact = table(e, "FACT");
    qc.tables.strp = table(e, "STRP");
    qc.max_refs = 64;
    qc.max_values = 64;
    qc.hooks.objective = on_objective;
    qc.hooks.user = &e;
    e.qs_mem.resize(osk_quest_sys_mem_size(&qc));
    qc.mem = e.qs_mem.data();
    qc.mem_size = e.qs_mem.size();
    e.qs = osk_quest_sys_create(&qc);
    e.vmu.sys = e.qs;
    return e.qs != nullptr;
}

static void run(Env &e, int frames = 4) { for (int i = 0; i < frames; i++) osk_quest_sys_update(e.qs, 1.f / 60.f, 0); }

// ---------------------------------------------------------------- tests
static void test_tables(Env &e) {
    const void *qt = table(e, "QUST");
    CHECK(qt != nullptr);
    const OskRecQust *q = (const OskRecQust *)osk_rec_find(qt, QUEST);
    CHECK(q && q->stages.count == 3 && q->objectives.count == 1 && q->aliases.count == 4 && q->targets.count == 1);
    CHECK(q && (q->flags & OSK_QUST_F_START_GAME_ENABLED) && q->priority == 50 && q->type == 6);
    if (!q) return;
    const OskRecQuestStage *sg = (const OskRecQuestStage *)osk_rec_list(qt, q->stages, 4);
    CHECK(sg[0].index == 0 && (sg[0].flags & OSK_QSTAGE_F_START_UP) && sg[1].index == 10 && sg[2].index == 20);
    const OskRecQuestLog *lg = (const OskRecQuestLog *)osk_rec_list(qt, q->logs, 4);
    CHECK(q->logs.count == 3 && lg[2].flags == OSK_QLOG_F_COMPLETE_QUEST && lg[1].text != 0);
    const OskRecQuestAlias *a = (const OskRecQuestAlias *)osk_rec_list(qt, q->aliases, 16);
    CHECK(a[0].fill == OSK_QFILL_UNIQUE_ACTOR && a[0].resolved == ACHR_BOSS);
    CHECK(a[1].fill == OSK_QFILL_FORCED_REF && a[1].resolved == REF_CHEST);
    CHECK(a[2].kind == OSK_QALIAS_LOC && a[2].fill == OSK_QFILL_SPECIFIC_LOC && a[2].resolved == LOC);
    CHECK(a[3].fill == OSK_QFILL_LOC_ALIAS_REF && a[3].resolved == REF_MARKER);
    const OskRecGlob *g = (const OskRecGlob *)osk_rec_find(table(e, "GLOB"), GLOBV);
    CHECK(g && g->type == 's' && g->value == 5.f && !(g->flags & OSK_GLOB_F_CONSTANT));
    const OskRecGlob *gc = (const OskRecGlob *)osk_rec_find(table(e, "GLOB"), GLOBC);
    CHECK(gc && (gc->flags & OSK_GLOB_F_CONSTANT));
    const OskRecRefLoc *boss = (const OskRecRefLoc *)osk_rec_find(table(e, "REFL"), ACHR_BOSS);
    CHECK(boss && boss->base == NPC && (boss->flags & OSK_REFL_ACTOR) && boss->world == 0x3C && boss->linked.count == 1);
    const OskRecRefLoc *child = (const OskRecRefLoc *)osk_rec_find(table(e, "REFL"), REF_CHILD);
    CHECK(child && child->enable_parent == REF_MARKER && child->enable_flags == 1);
}

static void test_runtime(Env &e) {
    OskQuestSys *qs = e.qs;
    CHECK(!osk_quest_is_running(qs, QUEST));
    CHECK(osk_quest_sys_start_game(qs, 0) == 1);
    CHECK(osk_quest_is_running(qs, QUEST));
    CHECK(osk_quest_alias_ref(qs, QUEST, 0) == ACHR_BOSS && osk_quest_alias_ref(qs, QUEST, 3) == REF_MARKER);
    CHECK(osk_quest_alias_ref(qs, QUEST, 2) == LOC);
    CHECK(osk_quest_stage_done(qs, QUEST, 0) && osk_quest_get_stage(qs, QUEST) == 0);
    run(e);
    CHECK(osk_quest_objective_state(qs, QUEST, 10) == OSK_QOBJ_DISPLAYED);
    char hud[128];
    u32 hq = 0;
    CHECK(osk_quest_active_objective(qs, hud, sizeof hud, &hq) && hq == QUEST);
    CHECK(std::strcmp(hud, "Defeat Bandit Chief in Test Dungeon") == 0);
    if (std::strcmp(hud, "Defeat Bandit Chief in Test Dungeon")) std::printf("  hud = '%s'\n", hud);
    // enable parent: child is the opposite of the marker (marker enabled -> child disabled)
    CHECK(!osk_quest_ref_disabled(qs, REF_MARKER) && osk_quest_ref_disabled(qs, REF_CHILD));
    CHECK(osk_quest_global(qs, GLOBV) == 5.f);
    // stage 10 fragment: natives on aliases, globals, factions, actor values, linked refs; cascades to stage 20
    CHECK(osk_quest_set_stage(qs, QUEST, 10));
    run(e);
    CHECK(osk_quest_ref_disabled(qs, ACHR_BOSS));
    CHECK(osk_quest_ref_disabled(qs, REF_MARKER) && !osk_quest_ref_disabled(qs, REF_CHILD)); /* linked ref disabled */
    CHECK(osk_quest_global(qs, GLOBV) == 7.f);
    CHECK(osk_quest_stage_done(qs, QUEST, 20) && osk_quest_get_stage(qs, QUEST) == 20);
    CHECK(osk_quest_objective_state(qs, QUEST, 10) == (OSK_QOBJ_DISPLAYED | OSK_QOBJ_COMPLETED));
    CHECK(osk_quest_is_completed(qs, QUEST));
    CHECK(!osk_quest_active_objective(qs, hud, sizeof hud, &hq));
    CHECK(e.objectives.size() == 2 && e.objectives[0].rfind("10:1:", 0) == 0 && e.objectives[1].rfind("10:2:", 0) == 0);
    // repeated stage refused (no ALLOW_REPEATED_STAGES), unknown stage refused
    CHECK(!osk_quest_set_stage(qs, QUEST, 10));
    CHECK(!osk_quest_set_stage(qs, QUEST, 15));
    // constant globals are read-only
    osk_quest_set_global(qs, GLOBC, 9.f);
    CHECK(osk_quest_global(qs, GLOBC) == 1.5f);
    OskScriptStats st;
    osk_script_stats(e.vm, &st);
    CHECK(st.errors == 0);
    CHECK(st.unbound_native_calls == 0);

    // save -> mutate -> load restores
    std::vector<u8> buf(1 << 20);
    u32 n = osk_quest_save(qs, buf.data(), (u32)buf.size());
    CHECK(n > 0);
    osk_quest_set_global(qs, GLOBV, 99.f);
    osk_quest_stop(qs, QUEST);
    osk_quest_alias_force(qs, QUEST, 1, 0);
    CHECK(!osk_quest_is_running(qs, QUEST) && osk_quest_global(qs, GLOBV) == 99.f);
    CHECK(osk_quest_load(qs, buf.data(), n) == OSK_OK);
    CHECK(osk_quest_is_running(qs, QUEST) && osk_quest_global(qs, GLOBV) == 7.f);
    CHECK(osk_quest_get_stage(qs, QUEST) == 20 && osk_quest_stage_done(qs, QUEST, 10));
    CHECK(osk_quest_alias_ref(qs, QUEST, 1) == REF_CHEST);
    CHECK(osk_quest_ref_disabled(qs, ACHR_BOSS));
    CHECK(osk_quest_objective_state(qs, QUEST, 10) == (OSK_QOBJ_DISPLAYED | OSK_QOBJ_COMPLETED));
    CHECK(osk_quest_load(qs, buf.data(), 12) != OSK_OK);

    // Is3DLoaded semantics: loaded when within the detail radius of the player in the same world
    osk_quest_sys_set_player(qs, (const f32[3]){0, 0, 0}, 0x3C, 0);
    f32 p[3];
    u32 w = 0, c = 0;
    CHECK(osk_quest_ref_position(qs, REF_CHEST, p, &w, &c) && w == 0x3C && p[0] == 4096.f * 5);
    // Stop clears aliases
    osk_quest_stop(qs, QUEST);
    CHECK(osk_quest_alias_ref(qs, QUEST, 0) == 0);
}

int main() {
    Env e;
    if (!setup(e)) { std::printf("setup failed\n"); return 1; }
    test_tables(e);
    test_runtime(e);
    if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
    std::printf("quest tests ok\n");
    return 0;
}
