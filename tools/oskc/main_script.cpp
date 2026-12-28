// osk-script: Papyrus tooling. Owner: S.
//   osk-script parse  --data <Skyrim/Data>                 parse every scripts/*.pex (Misc.bsa + Update.bsa)
//   osk-script dump   --data <dir> <ScriptName>            disassemble one script
//   osk-script dumpall --data <dir> <outdir>               disassemble every script into <outdir>/<name>.txt
//   osk-script convert --data <dir> [--out scripts.osk] [--also FILE.pex]...  compile all scripts (+ ESM VMAD bindings) into a
//                                                           pak, write scripts_report.txt next to it
#include "plugin_list.h"
#include "bsa.h"
#include "pex.h"
#include "script_compile.h"
#include "script_vmad.h"
#include "esm_reader.h"
#include "util.h"

#include "common/pak_writer.h"

#include <algorithm>
#include <memory>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

static std::string g_data = std::string(std::getenv("HOME") ? std::getenv("HOME") : "") +
                            "/Library/Application Support/Steam/steamapps/common/Skyrim/Data";

static bool open_scripts(oska::BsaSet &set) {
    std::string err;
    if (!set.open_data_dir(g_data, {"Misc"}, &err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return false;
    }
    return true;
}

static std::string vstr(const pex::File &f, const pex::Value &v) {
    switch (v.type) {
    case pex::V_NONE: return "none";
    case pex::V_IDENT: return f.str(v.str);
    case pex::V_STRING: return "\"" + f.str(v.str) + "\"";
    case pex::V_INT: return std::to_string(v.i);
    case pex::V_FLOAT: return oska::fmt("%gf", v.f);
    case pex::V_BOOL: return v.i ? "true" : "false";
    }
    return "?";
}

static void dump_fn(const pex::File &f, const char *name, const pex::Function &fn) {
    std::printf("  function %s(", name);
    for (auto &p : fn.params) std::printf("%s %s, ", f.str(p.type).c_str(), f.str(p.name).c_str());
    std::printf(") -> %s flags=%u\n", f.str(fn.return_type).c_str(), fn.flags);
    for (auto &l : fn.locals) std::printf("    local %s %s\n", f.str(l.type).c_str(), f.str(l.name).c_str());
    for (size_t i = 0; i < fn.code.size(); i++) {
        auto &in = fn.code[i];
        std::printf("    %3zu %-12s", i, pex::op_name(in.op));
        for (auto &a : in.args) std::printf(" %s", vstr(f, a).c_str());
        if (pex::op_has_varargs(in.op)) {
            std::printf(" (");
            for (auto &a : in.varargs) std::printf(" %s", vstr(f, a).c_str());
            std::printf(" )");
        }
        std::printf("\n");
    }
}

static int cmd_dump(const std::string &name) {
    oska::BsaSet set;
    if (!open_scripts(set)) return 1;
    std::vector<u8> bytes;
    std::string err;
    if (!set.extract("scripts/" + pex::lower(name) + ".pex", bytes, &err)) {
        std::fprintf(stderr, "extract: %s\n", err.c_str());
        return 1;
    }
    pex::File f;
    if (!pex::parse(bytes.data(), bytes.size(), f, &err)) { std::fprintf(stderr, "parse: %s\n", err.c_str()); return 1; }
    std::printf("source %s  v%u.%u  strings %zu  debug %d\n", f.source.c_str(), f.major, f.minor, f.strings.size(),
                f.has_debug);
    for (auto &o : f.objects) {
        std::printf("object %s extends %s auto_state=%s\n", f.str(o.name).c_str(), f.str(o.parent).c_str(),
                    f.str(o.auto_state).c_str());
        for (auto &v : o.vars)
            std::printf("  var %s %s = %s\n", f.str(v.type).c_str(), f.str(v.name).c_str(), vstr(f, v.init).c_str());
        for (auto &p : o.props) {
            std::printf("  property %s %s flags=%u auto_var=%s\n", f.str(p.type).c_str(), f.str(p.name).c_str(), p.flags,
                        p.is_auto() ? f.str(p.auto_var).c_str() : "-");
            if (p.has_get) dump_fn(f, "<get>", p.get);
            if (p.has_set) dump_fn(f, "<set>", p.set);
        }
        for (auto &s : o.states) {
            std::printf(" state \"%s\"\n", f.str(s.name).c_str());
            for (auto &nf : s.functions) dump_fn(f, f.str(nf.name).c_str(), nf.fn);
        }
    }
    return 0;
}

/* T-QUEST4: disassemble every script into <outdir>/<name>.txt (text for grep: "who sets MGR11 Intro"). The output is
 * derived from the game's scripts: keep it out of the repo. */
static int cmd_dumpall(const std::string &outdir) {
    oska::BsaSet set;
    if (!open_scripts(set)) return 1;
    size_t n = 0;
    for (auto &p : set.list("scripts/")) {
        if (!oska::ends_with(p, ".pex")) continue;
        std::string name = p.substr(8, p.size() - 12);
        std::fflush(stdout);
        if (!std::freopen((outdir + "/" + name + ".txt").c_str(), "w", stdout)) return 1;
        cmd_dump(name);
        n++;
    }
    std::fflush(stdout);
    std::fprintf(stderr, "dumped %zu scripts to %s\n", n, outdir.c_str());
    return 0;
}

static int cmd_parse() {
    oska::BsaSet set;
    if (!open_scripts(set)) return 1;
    oska::Timer t;
    auto paths = set.list("scripts/");
    size_t n = 0, ok = 0, objs = 0, fns = 0, natives = 0, instrs = 0, strings = 0, debug = 0;
    u64 bytes_total = 0;
    std::map<std::string, size_t> failures;
    std::map<int, size_t> versions;
    for (auto &p : paths) {
        if (!oska::ends_with(p, ".pex")) continue;
        n++;
        std::vector<u8> b;
        std::string err;
        if (!set.extract(p, b, &err)) { failures[p] = 0; std::printf("FAIL extract %s: %s\n", p.c_str(), err.c_str()); continue; }
        bytes_total += b.size();
        pex::File f;
        if (!pex::parse(b.data(), b.size(), f, &err)) {
            failures[p] = 1;
            std::printf("FAIL %s: %s\n", p.c_str(), err.c_str());
            continue;
        }
        ok++;
        versions[f.major * 100 + f.minor]++;
        strings += f.strings.size();
        debug += f.has_debug;
        for (auto &o : f.objects) {
            objs++;
            auto count = [&](const pex::Function &fn) {
                fns++;
                natives += fn.is_native();
                instrs += fn.code.size();
            };
            for (auto &pr : o.props) {
                if (pr.has_get) count(pr.get);
                if (pr.has_set) count(pr.set);
            }
            for (auto &s : o.states)
                for (auto &nf : s.functions) count(nf.fn);
        }
    }
    std::printf("pex files %zu parsed %zu failed %zu (%.1f MB) in %.2f s\n", n, ok, failures.size(),
                bytes_total / 1048576.0, t.sec());
    for (auto &v : versions) std::printf("  version %d.%d: %zu\n", v.first / 100, v.first % 100, v.second);
    std::printf("objects %zu functions %zu (native %zu) instructions %zu strings %zu with-debug %zu\n", objs, fns,
                natives, instrs, strings, debug);
    return failures.empty() ? 0 : 1;
}

static std::string g_out = OSK_DEFAULT_DATA "/scripts.osk";
static std::vector<std::string> g_also;  // --also FILE.pex: scripts that are in no archive (scripts/side_by_side.py's probe)

static bool load_all(oska::BsaSet &set, script::Compiler &c, size_t *count) {
    *count = 0;
    for (auto &p : set.list("scripts/")) {
        if (!oska::ends_with(p, ".pex")) continue;
        std::vector<u8> b;
        std::string err;
        auto f = std::make_unique<pex::File>();
        if (!set.extract(p, b, &err) || !pex::parse(b.data(), b.size(), *f, &err)) {
            std::fprintf(stderr, "skip %s: %s\n", p.c_str(), err.c_str());
            continue;
        }
        c.add(std::move(f));
        (*count)++;
    }
    for (const std::string &p : g_also) {
        std::vector<u8> b;
        std::string err;
        auto f = std::make_unique<pex::File>();
        if (FILE *in = std::fopen(p.c_str(), "rb")) {
            u8 buf[4096];
            for (size_t n; (n = std::fread(buf, 1, sizeof buf, in)) > 0;) b.insert(b.end(), buf, buf + n);
            std::fclose(in);
        }
        if (!pex::parse(b.data(), b.size(), *f, &err)) {
            std::fprintf(stderr, "error: %s: %s\n", p.c_str(), err.c_str());
            return false;
        }
        c.add(std::move(f));
        (*count)++;
    }
    return true;
}

int write_census(const script::Compiler &c, std::string &out);

static int cmd_convert() {
    oska::BsaSet set;
    if (!open_scripts(set)) return 1;
    oska::Timer t;
    script::Compiler c;
    size_t n = 0;
    if (!load_all(set, c, &n)) return 1;
    double t_load = t.sec();
    std::string err;
    c.compile(&err);
    double t_comp = t.sec() - t_load;
    for (auto *cl : c.classes())
        if (cl->failed) std::printf("FAIL %s: %s\n", cl->name.c_str(), cl->error.c_str());
    osk::PakWriter w;
    if (!w.open(g_out)) { std::fprintf(stderr, "cannot write %s\n", g_out.c_str()); return 1; }
    u64 class_bytes = 0;
    for (auto *cl : c.classes()) {
        if (cl->failed) continue;
        w.add(osk_scr_class_key(cl->name_id), OSK_ASSET_RAW, cl->payload.data(), cl->payload.size(),
              "scripts/" + cl->lname + ".pex");
        class_bytes += cl->payload.size();
    }
    // ESM VMAD bindings (interns names, so it must run before the index is built)
    osk::esm::LoadOrder lo;
    script::VmadStats vs;
    std::vector<u8> bind;
    double t_bind0 = t.sec();
    {
        std::string e2;
        bool ok = true;
        for (const std::string &pl : osk::esm::default_plugins(g_data))  // OSKC_PLUGINS or Skyrim + Update
            if (!lo.add_file(g_data + "/" + pl, &e2)) { std::fprintf(stderr, "esm: %s\n", e2.c_str()); ok = false; }
        if (ok && lo.build(&e2)) {
            bind = script::build_bindings(lo, c, vs);
            w.add(osk_scr_bindings_key(), OSK_ASSET_RAW, bind.data(), bind.size(), "<script bindings>");
        } else std::fprintf(stderr, "esm load failed: %s\n", e2.c_str());
    }
    double t_bind = t.sec() - t_bind0;
    auto idx = c.index_payload();
    w.add(osk_scr_index_key(), OSK_ASSET_RAW, idx.data(), idx.size(), "<script index>");
    if (!w.finish()) { std::fprintf(stderr, "write failed\n"); return 1; }
    const auto &s = c.stats();
    std::string rep = oska::fmt(
        "osk-script convert: %zu pex loaded, %zu classes, %zu failed, %.2f s load + %.2f s compile\n"
        "index payload %.1f KB (%zu names, %zu natives); class payloads %.1f MB total\n",
        n, s.classes, s.failed, t_load, t_comp, idx.size() / 1024.0, c.names().names.size(), c.natives().size(),
        class_bytes / 1048576.0);
    {
        size_t nforms = bind.size() >= sizeof(OskScrBindHeader) ? ((const OskScrBindHeader *)bind.data())->form_count : 0;
        rep += oska::fmt("bindings (Skyrim.esm + Update.esm VMAD): %.1f KB, %zu forms, %zu script attachments (%zu on quest "
                         "aliases), %zu property values, %zu fragments, %.2f s\n",
                         bind.size() / 1024.0, nforms, vs.scripts_attached, vs.alias_scripts, vs.properties, vs.fragments, t_bind);
        rep += "  records with VMAD by type:";
        for (auto &kv : vs.records_with_vmad) rep += oska::fmt(" %s=%zu", kv.first.c_str(), kv.second);
        rep += "\n  parse failures:";
        for (auto &kv : vs.parse_failures) rep += oska::fmt(" %s=%zu", kv.first.c_str(), kv.second);
        rep += vs.parse_failures.empty() ? " none\n" : ("  (first: " + vs.first_error + ")\n");
        rep += "  trailing bytes after parse:";
        for (auto &kv : vs.trailing_bytes) rep += oska::fmt(" %s=%zu", kv.first.c_str(), kv.second);
        rep += vs.trailing_bytes.empty() ? " none\n" : "\n";
        rep += oska::fmt("  VMAD script names without a compiled class: %zu distinct, %zu refs:", vs.missing_classes.size(),
                         vs.missing_class_refs);
        size_t k = 0;
        for (auto &kv : vs.missing_classes) { if (k++ < 12) rep += " " + kv.first; }
        rep += "\n";
    }
    write_census(c, rep);
    std::fputs(rep.c_str(), stdout);
    std::string rp = g_out.substr(0, g_out.find_last_of('/') + 1) + "scripts_report.txt";
    oska::write_text(rp, rep);
    std::printf("wrote %s (%zu entries) and %s\n", g_out.c_str(), w.entry_count(), rp.c_str());
    return s.failed ? 1 : 0;
}

int write_census(const script::Compiler &c, std::string &rep) {
    const auto &s = c.stats();
    rep += oska::fmt("script functions %zu (+%zu native decls), instructions %zu, code words %zu (%.1f KB)\n",
                     s.functions, s.native_decls, s.instructions, s.code_words, s.code_words * 4 / 1024.0);
    rep += oska::fmt("calls: native(static-resolved) %zu, dynamic method %zu, script static %zu, parent %zu; "
                     "unknown receiver type %zu, unresolved dynamic name %zu; missing parent classes %zu\n",
                     s.calls_native, s.calls_dynamic, s.calls_static_script, s.calls_parent, s.unknown_receiver_type,
                     s.unresolved_dynamic, s.missing_parent);
    rep += oska::fmt("propget %zu propset %zu\nopcode histogram:\n", s.propget, s.propset);
    for (auto &o : s.opcode_counts)
        rep += oska::fmt("  %-20s %zu\n", o.first == OSK_SCR_OP_CALLNATIVE ? "callnative" : pex::op_name(o.first), o.second);
    std::vector<const script::NativeInfo *> nat;
    size_t used = 0;
    for (auto &n : c.natives()) { nat.push_back(&n); used += n.refs > 0; }
    std::sort(nat.begin(), nat.end(), [](auto *a, auto *b) { return a->refs > b->refs; });
    rep += oska::fmt("natives declared %zu, referenced by at least one call site %zu\ntop natives by static call sites:\n",
                     nat.size(), used);
    for (size_t i = 0; i < nat.size() && i < 150; i++)
        rep += oska::fmt("  %4zu %6u  %s%s\n", i + 1, nat[i]->refs, nat[i]->label.c_str(),
                         (nat[i]->flags & OSK_SCR_FF_GLOBAL) ? " [global]" : "");
    std::vector<std::pair<std::string, size_t>> dyn(s.dynamic_names.begin(), s.dynamic_names.end());
    std::sort(dyn.begin(), dyn.end(), [](auto &a, auto &b) { return a.second > b.second; });
    rep += "top dynamic (script-defined) method names:\n";
    for (size_t i = 0; i < dyn.size() && i < 40; i++) rep += oska::fmt("  %6zu  %s\n", dyn[i].second, dyn[i].first.c_str());
    return 0;
}


#if OSK_SCRIPT_HAVE_VM
// ---------------------------------------------------------------------------------------------------------
// Host runner: loads scripts.osk, runs real scripts with stub natives (no engine).
#include "script/script_vm.h"
extern "C" {
#include "core/log.h"
}
#include <chrono>

struct PakMem {
    std::vector<u8> bytes;
    const OskPakEntry *toc = nullptr;
    u32 n = 0;
    const u8 *find(u64 key, u32 *size) const {
        u32 lo = 0, hi = n;
        while (lo < hi) { u32 m = (lo + hi) / 2; if (toc[m].key < key) lo = m + 1; else hi = m; }
        if (lo >= n || toc[lo].key != key) return nullptr;
        *size = toc[lo].size;
        return bytes.data() + toc[lo].offset;
    }
};

static PakMem g_pak;  // loaded once per process
struct Runner {
    PakMem &pak = g_pak;
    std::vector<u8> mem;
    OskScriptVM *vm = nullptr;
    const u8 *bind = nullptr;
    bool trace = false;
    std::map<u32, std::vector<int>> stages;  // quest -> stages set
    std::map<u32, int> cur_stage;
    std::map<std::string, size_t> fn_entered;
    u32 fake_ref = 0xFE000000u;
    std::set<u32> tried;
};

static const void *rn_loader(void *u, u32, u64 key, u32 *size) { return ((Runner *)u)->pak.find(key, size); }
static void rn_trace(void *u, u32 cls, u32 fn, u32 depth) {
    Runner *r = (Runner *)u;
    std::string k = std::string(osk_script_name_str(r->vm, cls)) + "." + osk_script_name_str(r->vm, fn);
    r->fn_entered[k]++;
    if (r->trace) std::printf("%*s-> %s\n", (int)depth * 2, "", k.c_str());
}
// Default stub: object-returning natives hand back a fake reference so scripts keep going.
static int rn_default(OskScriptCall *c, void *u) {
    Runner *r = (Runner *)u;
    if (r->trace) {
        char b[96];
        std::printf("      native %s(%u args)\n", osk_script_native_label(c->vm, c->native_id, b, sizeof b), c->argc);
    }
    if (c->ret.type == OSK_SCR_T_OBJECT) c->ret = osk_script_obj(r->fake_ref++, 0);
    return OSK_SCRIPT_DONE;
}
static int rn_none(OskScriptCall *c, void *) { c->ret = osk_script_obj(0, 0); return OSK_SCRIPT_DONE; }
static int rn_player(OskScriptCall *c, void *) { c->ret = osk_script_obj(0x14, 0); return OSK_SCRIPT_DONE; }
static int rn_owning_quest(OskScriptCall *c, void *) { c->ret = osk_script_obj(c->self.v.u, 0); return OSK_SCRIPT_DONE; }
static int rn_set_stage(OskScriptCall *c, void *u) {
    Runner *r = (Runner *)u;
    u32 q = c->self.v.u;
    int st = c->argc ? c->args[0].v.i : 0;
    r->stages[q].push_back(st);
    r->cur_stage[q] = st;
    if (r->trace) std::printf("      [quest %08X] SetStage(%d)\n", q, st);
    u32 sid = osk_script_run_fragment(c->vm, r->bind, q, OSK_SCR_FK_STAGE, (u16)st);
    (void)sid;
    c->ret = osk_script_bool(1);
    return OSK_SCRIPT_DONE;
}
static int rn_get_stage(OskScriptCall *c, void *u) {
    Runner *r = (Runner *)u;
    c->ret = osk_script_int(r->cur_stage[c->self.v.u]);
    return OSK_SCRIPT_DONE;
}
static int rn_stage_done(OskScriptCall *c, void *u) {
    Runner *r = (Runner *)u;
    auto &v = r->stages[c->self.v.u];
    int st = c->argc ? c->args[0].v.i : -1;
    c->ret = osk_script_bool(std::find(v.begin(), v.end(), st) != v.end());
    return OSK_SCRIPT_DONE;
}
static int rn_get_ref(OskScriptCall *c, void *u) {
    // alias object (quest, alias+1) -> a stable fake reference per alias
    c->ret = osk_script_obj(0xFD000000u | ((c->self.v.u & 0xFFFF) << 8) | (c->self.aux & 0xFF), 0);
    return OSK_SCRIPT_DONE;
}

static int rn_attach(void *u, OskScriptVM *vm, u32 form, u16 alias) {
    Runner *r = (Runner *)u;
    if (alias || !r->bind) return 0;
    if (!r->tried.insert(form).second) return 0;
    return osk_script_attach_bound(vm, r->bind, form) > 0;
}

static bool runner_open(Runner &r, size_t vm_mem) {
    if (r.pak.bytes.empty() && !oska::read_file(g_out, r.pak.bytes)) {
        std::fprintf(stderr, "cannot read %s (run convert first)\n", g_out.c_str());
        return false;
    }
    const OskPakHeader *h = (const OskPakHeader *)r.pak.bytes.data();
    if (h->magic != OSK_PAK_MAGIC) return false;
    r.pak.toc = (const OskPakEntry *)(r.pak.bytes.data() + h->toc_offset);
    r.pak.n = h->entry_count;
    u32 isz = 0, bsz = 0;
    const u8 *ix = r.pak.find(osk_scr_index_key(), &isz);
    r.bind = r.pak.find(osk_scr_bindings_key(), &bsz);
    if (!ix) return false;
    r.mem.resize(vm_mem);
    OskScriptConfig cfg{};
    cfg.mem = r.mem.data();
    cfg.mem_size = r.mem.size();
    cfg.load_class = rn_loader;
    cfg.loader_user = &r;
    cfg.attach_on_demand = rn_attach;
    cfg.host_user = &r;
    r.vm = osk_script_vm_create(&cfg, ix, isz);
    if (!r.vm) return false;
    osk_script_bind_default(r.vm, rn_default, &r);
    osk_script_set_trace(r.vm, rn_trace, &r);
    osk_script_bind_native(r.vm, "Game", "GetPlayer", rn_player, &r);
    for (const char *cl : {"Alias", "TopicInfo", "Scene", "Package"})
        osk_script_bind_native(r.vm, cl, "GetOwningQuest", rn_owning_quest, &r);
    osk_script_bind_native(r.vm, "Quest", "SetCurrentStageID", rn_set_stage, &r);
    osk_script_bind_native(r.vm, "Quest", "GetCurrentStageID", rn_get_stage, &r);
    osk_script_bind_native(r.vm, "Quest", "IsStageDone", rn_stage_done, &r);
    osk_script_bind_native(r.vm, "ReferenceAlias", "GetReference", rn_get_ref, &r);
    osk_script_bind_native(r.vm, "ObjectReference", "GetLinkedRef", rn_none, &r);
    return true;
}

static void runner_drain(Runner &r, int max_steps, f32 dt) {
    for (int i = 0; i < max_steps; i++) {
        osk_script_run(r.vm, i ? dt : 0.0f, 0, 1000000);
        OskScriptStats st;
        osk_script_stats(r.vm, &st);
        if (!st.stacks_live) break;
    }
}

static void runner_report(Runner &r, u64 instr0, double sec) {
    OskScriptStats st;
    osk_script_stats(r.vm, &st);
    std::printf("executed %llu instructions, %llu script calls, %llu native calls (%u unbound), %u runtime errors, "
                "%u classes loaded, %u instances, fixed tables %zu KB, heap %zu B, stacks live %u (waiting %u), %.3f ms host\n",
                (unsigned long long)(st.instructions - instr0), (unsigned long long)st.script_calls,
                (unsigned long long)st.native_calls, st.unbound_native_calls, st.errors, st.classes_loaded, st.instances,
                st.fixed_bytes / 1024, st.heap_used, st.stacks_live, st.stacks_waiting, sec * 1000);
    std::vector<std::pair<u32, u32>> calls;
    for (u32 i = 0; i < osk_script_native_count(r.vm); i++)
        if (osk_script_native_calls(r.vm, i)) calls.push_back({osk_script_native_calls(r.vm, i), i});
    std::sort(calls.rbegin(), calls.rend());
    std::printf("natives called:");
    char b[96];
    for (auto &c : calls) std::printf(" %s x%u%s,", osk_script_native_label(r.vm, c.second, b, sizeof b), c.first,
                                      osk_script_native_bound(r.vm, c.second) ? "" : "(stub)");
    std::printf("\n");
}

static u32 parse_u32(const std::string &s) { return (u32)std::strtoul(s.c_str(), nullptr, 0); }

// osk-script run --form 0x... [--event OnActivate] [--quest 0x... --stage N] [--trace]
static int cmd_run(const std::vector<std::string> &a) {
    Runner r;
    u32 form = 0, quest = 0;
    int stage = -1;
    std::string event = "OnInit", find;
    for (size_t i = 1; i < a.size(); i++) {
        if (a[i] == "--form" && i + 1 < a.size()) form = parse_u32(a[++i]);
        else if (a[i] == "--quest" && i + 1 < a.size()) quest = parse_u32(a[++i]);
        else if (a[i] == "--stage" && i + 1 < a.size()) stage = std::atoi(a[++i].c_str());
        else if (a[i] == "--all-stages") stage = -2;
        else if (a[i] == "--event" && i + 1 < a.size()) event = a[++i];
        else if (a[i] == "--trace") r.trace = true;
        else if (a[i] == "--find" && i + 1 < a.size()) find = a[++i];
    }
    if (!runner_open(r, 16u << 20)) return 1;
    if (!find.empty()) {  // list forms whose VMAD attaches class `find`
        u32 cid = osk_script_name(r.vm, find.c_str());
        const OskScrBindHeader *bh = (const OskScrBindHeader *)r.bind;
        const OskScrBindForm *fs = (const OskScrBindForm *)(r.bind + bh->form_off);
        int shown = 0;
        for (u32 i = 0; i < bh->form_count && shown < 20; i++) {
            const OskScrBindAttach *at = (const OskScrBindAttach *)(r.bind + fs[i].attach_off);
            for (u32 k = 0; k < fs[i].attach_count; k++)
                if (at[k].class_name == cid) { std::printf("%08X kind %u props %u alias %u\n", fs[i].form_id, fs[i].kind, at[k].prop_count, at[k].alias); shown++; }
        }
        return 0;
    }
    auto t0 = std::chrono::steady_clock::now();
    if (form) {
        u32 n = osk_script_attach_bound(r.vm, r.bind, form);
        std::printf("form %08X: %u script instance(s) attached from VMAD\n", form, n);
        u32 ev = osk_script_name(r.vm, event.c_str());
        OskScriptValue player = osk_script_obj(0x14, 0);
        if (ev == OSK_SCR_NONE) { std::printf("unknown event name %s\n", event.c_str()); return 1; }
        osk_script_send_event(r.vm, osk_script_obj(form, 0), ev, &player, pex::lower(event) == "oninit" ? 0 : 1);
    }
    if (quest) {
        u32 n = osk_script_attach_bound(r.vm, r.bind, quest);
        std::printf("quest %08X: %u script instance(s) attached (quest + aliases)\n", quest, n);
        if (stage == -2) {  // every stage fragment in ascending order, draining (with waits) between stages
            const OskScrBindForm *bf = osk_script_bindings_find(r.bind, quest);
            std::vector<u16> st;
            const OskScrBindFrag *fr = bf ? (const OskScrBindFrag *)(r.bind + bf->frag_off) : nullptr;
            for (u32 k = 0; bf && k < bf->frag_count; k++)
                if (fr[k].kind == OSK_SCR_FK_STAGE) st.push_back(fr[k].index);
            std::sort(st.begin(), st.end());
            u32 e0 = 0;
            for (u16 sg : st) {
                r.stages[quest].push_back(sg);
                r.cur_stage[quest] = sg;
                u32 sid = osk_script_run_fragment(r.vm, r.bind, quest, OSK_SCR_FK_STAGE, sg);
                runner_drain(r, 400, 0.25f);
                OskScriptStats ss;
                osk_script_stats(r.vm, &ss);
                std::printf("  stage %4u: %s, errors so far %u\n", sg, sid ? (osk_script_stack_alive(r.vm, sid) ? "still waiting" : "ran") : "no fragment", ss.errors);
                e0 = ss.errors;
            }
            (void)e0;
        }
        if (stage >= 0) {
            u32 sid = osk_script_run_fragment(r.vm, r.bind, quest, OSK_SCR_FK_STAGE, (u16)stage);
            std::printf("stage %d fragment %s\n", stage, sid ? "started" : "not found");
            r.stages[quest].push_back(stage);
            r.cur_stage[quest] = stage;
        }
    }
    runner_drain(r, 600, 0.1f);
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    runner_report(r, 0, sec);
    std::printf("script functions entered:");
    for (auto &kv : r.fn_entered) std::printf(" %s x%zu,", kv.first.c_str(), kv.second);
    std::printf("\n");
    return 0;
}

// Runs every quest stage fragment of every quest once (fresh VM per quest, stub natives) and reports how many
// complete without a VM runtime error; measures host interpreter throughput.
static int cmd_census_run() {
    Runner probe;
    if (!runner_open(probe, 4u << 20)) return 1;
    const OskScrBindHeader *bh = (const OskScrBindHeader *)probe.bind;
    const OskScrBindForm *forms = (const OskScrBindForm *)(probe.bind + bh->form_off);
    size_t quests = 0, frags = 0, ok = 0, err = 0, stuck = 0, runaway = 0;
    u64 instr = 0;
    double busy = 0;
    std::map<std::string, size_t> err_quests, err_kinds;
    for (u32 i = 0; i < bh->form_count; i++) {
        if (forms[i].kind != OSK_SCR_BK_QUST || !forms[i].frag_count) continue;
        quests++;
        Runner r;
        if (!runner_open(r, 2u << 20)) return 1;
        osk_log_set_level(OSK_LOG_FATAL);
        osk_script_attach_bound(r.vm, r.bind, forms[i].form_id);
        const OskScrBindFrag *fr = (const OskScrBindFrag *)(r.bind + forms[i].frag_off);
        for (u32 k = 0; k < forms[i].frag_count; k++) {
            if (fr[k].kind != OSK_SCR_FK_STAGE) continue;
            frags++;
            OskScriptStats s0, s1;
            osk_script_stats(r.vm, &s0);
            auto t0 = std::chrono::steady_clock::now();
            u32 sid = osk_script_run_fragment(r.vm, r.bind, forms[i].form_id, OSK_SCR_FK_STAGE, fr[k].index);
            u64 cap = 0;
            for (int step = 0; step < 400 && sid && osk_script_stack_alive(r.vm, sid) && cap < 2000000; step++)
                cap += osk_script_run(r.vm, step ? 0.25f : 0.0f, 0, 200000);
            osk_script_run(r.vm, 0, 0, 200000);
            if (cap >= 2000000) runaway++;
            busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            osk_script_stats(r.vm, &s1);
            instr += s1.instructions - s0.instructions;
            if (sid && osk_script_stack_alive(r.vm, sid)) stuck++;
            else if (!sid) err_kinds["fragment not started (no instance/function)"]++;
            else if (s1.errors == s0.errors && sid) ok++;
            else {
                err++;
                if (std::getenv("OSK_CENSUS_VERBOSE") && err <= 8)
                    std::printf("  error: quest %08X stage %u\n", forms[i].form_id, fr[k].index);
            }
        }
        const char *w[16];
        u32 cnt[16];
        u32 nk = osk_script_error_kinds(r.vm, w, cnt, 16);
        for (u32 k = 0; k < nk; k++) err_kinds[w[k]] += cnt[k];
    }
    std::printf("HOST census-run: %zu quests, %zu stage fragments: %zu completed cleanly, %zu with VM runtime errors "
                "(None receivers etc. under stub natives), %zu still waiting after 100 s; %llu instructions in %.3f s "
                "busy => %.1f M instr/s (HOST, incl. stub native calls); %zu hit the 2M-instruction cap (loops on stubbed state)\n",
                quests, frags, ok, err, stuck, (unsigned long long)instr, busy, instr / busy / 1e6, runaway);
    std::printf("runtime error kinds (all fragments):\n");
    for (auto &kv : err_kinds) std::printf("  %6zu  %s\n", kv.second, kv.first.c_str());
    return 0;
}
#endif

int main(int argc, char **argv) {
    std::vector<std::string> pos;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) g_data = argv[++i];
        else if (a == "--out" && i + 1 < argc) g_out = argv[++i];
        else if (a == "--also" && i + 1 < argc) g_also.push_back(argv[++i]);
        else pos.push_back(a);
    }
    if (pos.empty()) {
        std::fprintf(stderr, "usage: osk-script parse|dump <name> [--data dir]\n");
        return 2;
    }
    if (pos[0] == "parse") return cmd_parse();
    if (pos[0] == "convert") return cmd_convert();
#if OSK_SCRIPT_HAVE_VM
    if (pos[0] == "run") return cmd_run(pos);
    if (pos[0] == "census-run") return cmd_census_run();
#endif
    if (pos[0] == "dump" && pos.size() > 1) return cmd_dump(pos[1]);
    if (pos[0] == "dumpall" && pos.size() > 1) return cmd_dumpall(pos[1]);
    std::fprintf(stderr, "unknown command\n");
    return 2;
}
