// T-SKILLS: the app glue (engine/app/app_skills.c) behind the quest module. A synthetic ESM quest whose start-up
// stage fragment calls Game.IncrementSkill / IncrementSkillBy / AdvanceSkill, Actor.SetActorValue / ModActorValue /
// GetActorValue / GetBaseActorValue / GetLevel on the player (converted + compiled like the real data, run by the VM);
// then the GetActorValue / GetBaseActorValue / GetLevel conditions on the player and on an NPC; the SKIL save chunk
// round trip and a save without it. With converted data (records.osk in $OSK_SKILLS_DATA or ~/OpenSK-Vita-data-skills)
// also the real RACE boosts and AVIF curves; skipped without it. No Bethesda data in the test itself.
#include "oskc_world_builders.h"
#include "script_pex_builder.h"

#include "oskc/pex.h"
#include "oskc/records_convert.h"
#include "oskc/script_compile.h"
#include "oskc/script_vmad.h"

#include <osk/records_dialogue.h>
#include <osk/records_quest.h>

#include "asset/pak.h"
#include "quest/quest.h"
#include "save/save.h"
#include "script/script_vm.h"
extern "C" {
#include "game/rec_lookup.h"
#include "app/app_skills.h"
#include "quest/quest_internal.h" // osk_quest_cond_eval_list
}

#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>

using namespace osk;
namespace esm = osk::esm;
using pexb::B;
using pexb::F;
using pexb::Fn;
using pexb::I;
using pexb::N;
using pexb::Obj;
using pexb::Prop;
using pexb::S;
using pexb::State;
using pexb::call;
using pexb::op;

enum : u8 { CAST = 0x0E, CALLMETHOD = 0x17, CALLSTATIC = 0x19 };
enum : u32 { QUEST = 0xB00, G1 = 0xB10, G2, G3, G4, G5, G6, NPC = 0xB20, WCELL = 0xB60, ACHR_NPC = 0xB61 };
static const u32 PLAYER = 0x14;
static const f32 BLOCK_USE = 100.f; // AdvanceSkill("Block", 100): 100 x use mult 8.1 skill XP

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
    v.push_back(base("Form", "", {}));
    v.push_back(base("ObjectReference", "Form", {}));
    v.push_back(base("Actor", "ObjectReference",
                     {native_fn("GetActorValue", "Float", {{"String", "asValueName"}}),
                      native_fn("GetBaseActorValue", "Float", {{"String", "asValueName"}}),
                      native_fn("SetActorValue", "None", {{"String", "asValueName"}, {"Float", "afValue"}}),
                      native_fn("ModActorValue", "None", {{"String", "asValueName"}, {"Float", "afAmount"}}),
                      native_fn("GetLevel", "Int", {})}));
    v.push_back(base("Quest", "Form", {native_fn("GetCurrentStageID", "Int", {})}));
    v.push_back(base("GlobalVariable", "Form", {native_fn("GetValue", "Float", {}), native_fn("SetValue", "None", {{"Float", "afValue"}})}));
    v.push_back(base("Game", "",
                     {native_fn("GetPlayer", "Actor", {}, true), native_fn("IncrementSkill", "None", {{"String", "asSkillName"}}, true),
                      native_fn("IncrementSkillBy", "None", {{"String", "asSkillName"}, {"Int", "aiCount"}}, true),
                      native_fn("AdvanceSkill", "None", {{"String", "asSkillName"}, {"Float", "afMagnitude"}}, true)}));
    Obj o;
    o.name = "QF_Skills";
    o.parent = "Quest";
    const char *props[6] = {"G1", "G2", "G3", "G4", "G5", "G6"};
    for (const char *p : props) {
        o.vars.push_back({"GlobalVariable", std::string("::") + p + "_var", pexb::None()});
        Prop pr;
        pr.name = p;
        pr.type = "GlobalVariable";
        pr.flags = 7;
        pr.autovar = std::string("::") + p + "_var";
        o.props.push_back(pr);
    }
    State s;
    Fn f;
    f.name = "Fragment_0";
    f.locals = {{"None", "::NoneVar"}, {"Actor", "::p"}, {"Float", "::f"}, {"Int", "::i"}};
    auto out = [&](const char *g) { return call(CALLMETHOD, {I("SetValue"), I(std::string("::") + g + "_var"), I("::NoneVar")}, {I("::f")}); };
    f.code = {call(CALLSTATIC, {I("Game"), I("GetPlayer"), I("::p")}, {}),
              call(CALLSTATIC, {I("Game"), I("IncrementSkill"), I("::NoneVar")}, {S("OneHanded")}),
              call(CALLSTATIC, {I("Game"), I("IncrementSkillBy"), I("::NoneVar")}, {S("Marksman"), N(5)}),
              call(CALLSTATIC, {I("Game"), I("AdvanceSkill"), I("::NoneVar")}, {S("Block"), F(BLOCK_USE)}),
              call(CALLMETHOD, {I("SetActorValue"), I("::p"), I("::NoneVar")}, {S("Sneak"), F(40.f)}),
              call(CALLMETHOD, {I("ModActorValue"), I("::p"), I("::NoneVar")}, {S("Destruction"), F(5.f)}),
              call(CALLMETHOD, {I("GetActorValue"), I("::p"), I("::f")}, {S("OneHanded")}), out("G1"),
              call(CALLMETHOD, {I("GetBaseActorValue"), I("::p"), I("::f")}, {S("Destruction")}), out("G2"),
              call(CALLMETHOD, {I("GetActorValue"), I("::p"), I("::f")}, {S("Destruction")}), out("G3"),
              call(CALLMETHOD, {I("GetActorValue"), I("::p"), I("::f")}, {S("Archery")}), out("G4"),
              call(CALLMETHOD, {I("GetLevel"), I("::p"), I("::i")}, {}), op(CAST, {I("::f"), I("::i")}), out("G5"),
              call(CALLMETHOD, {I("GetActorValue"), I("::p"), I("::f")}, {S("Block")}), out("G6")};
    s.fns.push_back(f);
    o.states.push_back(s);
    v.push_back(o);
    return v;
}

// ---------------------------------------------------------------- ESM
static Bytes wstr(const std::string &s) { Bytes b = pod((u16)s.size()); b.insert(b.end(), s.begin(), s.end()); return b; }
static Bytes vobj(u32 form, s16 alias) { return cat({pod((u16)0), pod(alias), pod(form)}); }
static Bytes vmad_quest() {
    Bytes b = cat({pod((s16)5), pod((s16)2), pod((u16)1)});
    b = cat({b, wstr("QF_Skills"), pod((u8)0), pod((u16)6)});
    const char *props[6] = {"G1", "G2", "G3", "G4", "G5", "G6"};
    for (int i = 0; i < 6; i++) b = cat({b, wstr(props[i]), pod((u8)1), pod((u8)1), vobj(G1 + (u32)i, -1)});
    b = cat({b, pod((u8)2), pod((u16)1), wstr("QF_Skills")});
    b = cat({b, pod((u16)0), pod((u16)0), pod((s32)0), pod((u8)1), wstr("QF_Skills"), wstr("Fragment_0")});
    b = cat({b, pod((u16)0)});
    return b;
}
static Bytes make_plugin() {
    Bytes globs;
    const char *names[6] = {"OutG1", "OutG2", "OutG3", "OutG4", "OutG5", "OutG6"};
    for (int i = 0; i < 6; i++)
        globs = cat({globs, record("GLOB", 0, G1 + (u32)i, cat({sub("EDID", zs(names[i])), sub("FNAM", Bytes{'f'}), sub("FLTV", pod(-1.f))}))});
    Bytes glob = group(label_tag("GLOB"), 0, globs);
    Bytes dnam(52, 0); // NPC_ DNAM: 18 skill values, 18 offsets, health / magicka / stamina ...
    for (int i = 0; i < 18; i++) dnam[i] = (u8)(30 + i);
    Bytes npc = group(label_tag("NPC_"), 0, record("NPC_", 0, NPC, cat({sub("EDID", zs("Trainer")), sub("FULL", zs("Trainer")), sub("DNAM", dnam)})));
    Bytes q = cat({sub("EDID", zs("SkillsQuest")), sub("VMAD", vmad_quest()), sub("FULL", zs("Skills")),
                   sub("DNAM", cat({pod((u16)OSK_QUST_F_START_GAME_ENABLED), pod((u8)50), pod((u8)0), pod((u32)0), pod((u32)6)})),
                   sub("INDX", cat({pod((u16)0), pod((u8)OSK_QSTAGE_F_START_UP), pod((u8)0)})), sub("QSDT", pod((u8)0)),
                   sub("ANAM", pod((u32)0))});
    Bytes qust = group(label_tag("QUST"), 0, record("QUST", 0, QUEST, q));
    Bytes pcell = record("CELL", esm::REC_PERSISTENT, WCELL, cat({sub("DATA", pod((u16)0))}));
    Bytes achr = record("ACHR", esm::REC_PERSISTENT, ACHR_NPC, cat({sub("NAME", pod((u32)NPC)), sub("DATA", floats({100, 200, 0, 0, 0, 0}))}));
    Bytes pchildren = group(WCELL, esm::GRP_CELL_CHILDREN, group(WCELL, esm::GRP_CELL_PERSISTENT, achr));
    Bytes wrld = record("WRLD", 0, 0x3C, cat({sub("EDID", zs("Tamriel"))}));
    Bytes wgroup = group(label_tag("WRLD"), 0, cat({wrld, group(0x3C, esm::GRP_WORLD_CHILDREN, cat({pcell, pchildren}))}));
    return cat({tes4(esm::REC_MASTER, {}), glob, npc, qust, wgroup});
}

// ---------------------------------------------------------------- fixture (as tests/quest_test.cpp)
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
static bool setup(Env &e) {
    std::string err;
    if (!e.lo.add_bytes("S.esm", make_plugin(), &err) || !e.lo.build(&err)) { std::printf("esm: %s\n", err.c_str()); return false; }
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
    e.index = e.comp.index_payload();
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
    qc.tables.fdir = table(e, "FDIR");
    qc.tables.npc = table(e, "NPC_");
    qc.tables.strp = table(e, "STRP");
    qc.max_refs = 64;
    qc.max_values = 64;
    e.qs_mem.resize(osk_quest_sys_mem_size(&qc));
    qc.mem = e.qs_mem.data();
    qc.mem_size = e.qs_mem.size();
    e.qs = osk_quest_sys_create(&qc);
    e.vmu.sys = e.qs;
    return e.qs != nullptr;
}

// ---------------------------------------------------------------- helpers
static std::vector<std::string> g_notes;
static int g_level_ups;
static void notify(const char *text, const OskSkillEvent *e) {
    g_notes.push_back(text);
    g_level_ups += e->leveled;
}
static int cond(OskQuestSys *qs, u32 subject, u16 func, u32 p1, u8 op_, f32 value) {
    OskRecCond c{};
    c.op = op_;
    c.func = func;
    c.param1 = p1;
    c.value.f = value;
    c.run_on = OSK_COND_RUN_SUBJECT;
    c.param3 = -1;
    OskCondCtx ctx{};
    ctx.subject = subject;
    return osk_quest_cond_eval_list(qs, &c, 1, &ctx);
}
/* skill base after `use` base XP from 15 (no race), with the default curve */
static f32 level_after_use(int skill, f32 use) {
    OskPlayerSkills s;
    osk_skills_init(&s);
    osk_skills_use(&s, skill, use);
    return s.base[skill];
}

static void test_scripts_and_conditions(Env &e) {
    app_skills_init(0x13746, notify); // no records mounted: built-in curves, no race boosts (all 15)
    app_skills_quest_hook(e.qs);
    const OskPlayerSkills *s = app_skills();
    CHECK(s && s->level == 1 && s->base[0] == 15.f);
    CHECK(cond(e.qs, PLAYER, OSK_CF_GET_ACTOR_VALUE, OSK_AV_ONE_HANDED, OSK_COND_EQ, 15.f));
    CHECK(cond(e.qs, PLAYER, OSK_CF_GET_LEVEL, 0, OSK_COND_EQ, 1.f));

    CHECK(osk_quest_sys_start_game(e.qs, 0) == 1);
    for (int i = 0; i < 4; i++) osk_quest_sys_update(e.qs, 1.f / 60.f, 0);
    OskScriptStats st;
    osk_script_stats(e.vm, &st);
    CHECK(st.errors == 0 && st.unbound_native_calls == 0);
    // module state written by the natives
    f32 block = level_after_use(OSK_AV_BLOCK - OSK_AV_FIRST_SKILL, BLOCK_USE);
    CHECK(block >= 16.f);
    CHECK(s->base[OSK_AV_ONE_HANDED - 6] == 16.f && s->base[OSK_AV_MARKSMAN - 6] == 20.f);
    CHECK(s->base[OSK_AV_BLOCK - 6] == block);
    CHECK(s->base[OSK_AV_SNEAK - 6] == 40.f);
    CHECK(s->base[OSK_AV_DESTRUCTION - 6] == 15.f && s->mod[OSK_AV_DESTRUCTION - 6] == 5.f);
    // character XP: 16 (One-Handed) + 16..20 (Archery) + 16.. (Block) >= 100 -> level 2
    f32 xp = 16.f + 16.f + 17.f + 18.f + 19.f + 20.f;
    for (f32 l = 16.f; l <= block; l += 1.f) xp += l;
    CHECK(s->level == 1 && g_level_ups == 1 && osk_skills_level_waiting(s));
    CHECK_NEAR(s->level_xp, xp, 1e-3);
    // values the script read back (Papyrus GetActorValue / GetBaseActorValue / GetLevel through the hook)
    CHECK(osk_quest_global(e.qs, G1) == 16.f);
    CHECK(osk_quest_global(e.qs, G2) == 15.f);
    CHECK(osk_quest_global(e.qs, G3) == 20.f);
    CHECK(osk_quest_global(e.qs, G4) == 20.f); // "Archery" = Marksman
    CHECK(osk_quest_global(e.qs, G5) == 1.f);
    CHECK(osk_quest_global(e.qs, G6) == block);
    // HUD notifications (sSkillIncreased without records: "%s Increased to %i")
    CHECK(!g_notes.empty() && g_notes[0] == "One-Handed Increased to 16");
    CHECK(g_notes.size() == (size_t)(1 + 5 + (int)(block - 15.f)));

    // conditions on the player read the module
    CHECK(cond(e.qs, PLAYER, OSK_CF_GET_ACTOR_VALUE, OSK_AV_ONE_HANDED, OSK_COND_GE, 16.f));
    CHECK(!cond(e.qs, PLAYER, OSK_CF_GET_ACTOR_VALUE, OSK_AV_ONE_HANDED, OSK_COND_GE, 17.f));
    CHECK(cond(e.qs, PLAYER, OSK_CF_GET_ACTOR_VALUE, OSK_AV_DESTRUCTION, OSK_COND_EQ, 20.f));
    CHECK(cond(e.qs, PLAYER, OSK_CF_GET_BASE_ACTOR_VALUE, OSK_AV_DESTRUCTION, OSK_COND_EQ, 15.f));
    CHECK(cond(e.qs, PLAYER, OSK_CF_GET_ACTOR_VALUE, OSK_AV_SPEECHCRAFT, OSK_COND_LT, 25.f)); // a Speech 25 persuade check fails
    CHECK(cond(e.qs, PLAYER, OSK_CF_GET_LEVEL, 0, OSK_COND_EQ, 1.f));
    CHECK(osk_skills_level_up(app_skills(), 0) && cond(e.qs, PLAYER, OSK_CF_GET_LEVEL, 0, OSK_COND_EQ, 2.f));
    // NPC subject: NPC_ DNAM skill values; named values nobody set are 0 (they used to be "unknown" = pass)
    CHECK(cond(e.qs, ACHR_NPC, OSK_CF_GET_ACTOR_VALUE, OSK_AV_ONE_HANDED, OSK_COND_EQ, 30.f));
    CHECK(cond(e.qs, ACHR_NPC, OSK_CF_GET_ACTOR_VALUE, OSK_AV_ENCHANTING, OSK_COND_EQ, 47.f));
    CHECK(!cond(e.qs, ACHR_NPC, OSK_CF_GET_ACTOR_VALUE, 68 /* Variable01 */, OSK_COND_EQ, 1.f));
    f32 v = 0.f;
    CHECK(osk_quest_actor_value(e.qs, PLAYER, OSK_AV_SNEAK, 0, &v) && v == 40.f);
    CHECK(osk_quest_actor_value(e.qs, ACHR_NPC, OSK_AV_BLOCK, 1, &v) && v == 33.f);
}

static void test_app_save() {
    OskPlayerSkills *s = app_skills();
    std::vector<u8> buf(1 << 16);
    OskSaveWriter w;
    osk_save_writer_init(&w, buf.data(), (u32)buf.size());
    app_skills_save(&w);
    OskSaveMeta m{};
    m.label = "skills";
    u32 n = osk_save_finish(&w, &m);
    CHECK(n > 0);
    OskPlayerSkills before = *s;
    for (int i = 0; i < 40; i++) app_skills_use(OSK_AV_DESTRUCTION, 50.f);
    app_skills_use(OSK_AV_SNEAK, 5.f);
    CHECK(s->base[OSK_AV_DESTRUCTION - 6] > before.base[OSK_AV_DESTRUCTION - 6]);
    OskSaveImage img;
    CHECK(osk_save_parse(buf.data(), n, &img) == OSK_OK);
    app_skills_load(&img);
    CHECK(std::memcmp(s->base, before.base, sizeof s->base) == 0 && std::memcmp(s->xp, before.xp, sizeof s->xp) == 0);
    CHECK(std::memcmp(s->mod, before.mod, sizeof s->mod) == 0);
    CHECK(s->level == before.level && s->level_xp == before.level_xp);
    // a save from before T-SKILLS (no SKIL chunk): starting skills, level 1
    osk_save_writer_init(&w, buf.data(), (u32)buf.size());
    u32 dummy[2] = {1, 2};
    osk_save_put(&w, OSK_SAVE_CHUNK_PLAYER, 1, dummy, sizeof dummy);
    n = osk_save_finish(&w, &m);
    CHECK(osk_save_parse(buf.data(), n, &img) == OSK_OK);
    app_skills_load(&img);
    CHECK(s->level == 1 && s->level_xp == 0.f);
    for (int k = 0; k < OSK_SKILL_COUNT; k++) CHECK(s->base[k] == 15.f && s->mod[k] == 0.f && s->xp[k] == 0.f);
}

// Real converted data: RACE boosts + AVIF curves from records.osk.
static void test_real_data() {
    const char *env = std::getenv("OSK_SKILLS_DATA");
    std::string dir = env ? env : std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/OpenSK-Vita-data-skills";
    OskPak *pak = osk_pak_mount((dir + "/records.osk").c_str());
    if (!pak) { std::printf("skills_app_test: %s/records.osk not present, real-data part skipped\n", dir.c_str()); return; }
    OskRecLookup race, avif;
    if (!osk_rec_lookup_open(&race, OSK_FOURCC('R', 'A', 'C', 'E'))) { CHECK(false); osk_pak_unmount(pak); return; }
    int have_avif = osk_rec_lookup_open(&avif, OSK_FOURCC('A', 'V', 'I', 'F'));
    app_skills_shutdown();
    app_skills_init(0x00013746u, notify); // NordRace
    const OskPlayerSkills *s = app_skills();
    struct { u32 form; const char *name; } races[] = {{0x00013746u, "Nord"}, {0x00013741u, "Breton"}, {0x00013743u, "High Elf"},
                                                       {0x00013740u, "Argonian"}, {0x00013745u, "Khajiit"}};
    for (auto &r : races) {
        OskRecRace row;
        if (!osk_rec_lookup_row(&race, r.form, &row, sizeof row)) { std::printf("  race %s missing\n", r.name); CHECK(false); continue; }
        app_skills_set_race(r.form); // first: the default race already applied (no-op)
        u8 b[OSK_SKILL_COUNT];
        osk_skills_race_boosts(row.skill_boosts, b);
        int ok = 1, boosted = 0;
        for (int k = 0; k < OSK_SKILL_COUNT; k++) {
            ok &= s->base[k] == 15.f + (f32)b[k];
            boosted += b[k] > 0;
        }
        CHECK(ok && s->race == r.form);
        CHECK(boosted == 6); // every playable race boosts six skills (one +10, five +5)
        std::printf("  %-9s:", r.name);
        for (int k = 0; k < OSK_SKILL_COUNT; k++) if (b[k]) std::printf(" %s %.0f", app_skills_name(k), (double)s->base[k]);
        std::printf("\n");
    }
    // Nord (UESP Skyrim:Nord): Two-Handed 25; One-Handed, Block, Light Armor, Smithing, Speech 20
    app_skills_set_race(0x00013746u);
    CHECK(s->base[OSK_AV_TWO_HANDED - 6] == 25.f && s->base[OSK_AV_ONE_HANDED - 6] == 20.f && s->base[OSK_AV_SPEECHCRAFT - 6] == 20.f);
    CHECK(app_skill_value(OSK_AV_BLOCK) == 20.f && app_skill_value(OSK_AV_DESTRUCTION) == 15.f);
    if (have_avif) {
        for (int k = 0; k < OSK_SKILL_COUNT; k++) {
            OskRecAvif a;
            CHECK(osk_rec_lookup_row(&avif, (u32)(OSK_AV_FIRST_SKILL + k), &a, sizeof a));
            CHECK(s->curve[k].use_mult == a.use_mult && s->curve[k].improve_offset == a.improve_offset);
            // the built-in fallback equals the converted Skyrim.esm values
            OskSkillCurve def[OSK_SKILL_COUNT];
            osk_skills_defaults(def, nullptr);
            CHECK(def[k].use_mult == a.use_mult && def[k].use_offset == a.use_offset && def[k].improve_mult == a.improve_mult &&
                  def[k].improve_offset == a.improve_offset);
        }
        osk_rec_lookup_close(&avif);
    } else {
        std::printf("  records.osk has no AVIF table (pre-T-SKILLS pak): built-in curves\n");
    }
    CHECK_NEAR(s->g.use_curve, 1.95, 1e-6);
    CHECK(s->g.level_up_base == 75.f && s->g.level_up_mult == 25.f);
    osk_rec_lookup_close(&race);
    app_skills_shutdown();
    osk_pak_unmount(pak);
}

int main() {
    Env e;
    if (!setup(e)) { std::printf("setup failed\n"); return 1; }
    test_scripts_and_conditions(e);
    test_app_save();
    test_real_data();
    if (g_fail) { std::printf("%d failure(s) of %d checks\n", g_fail, g_checks); return 1; }
    std::printf("skills app tests ok (%d checks)\n", g_checks);
    return 0;
}
