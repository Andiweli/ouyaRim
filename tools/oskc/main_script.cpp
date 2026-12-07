// osk-script: Papyrus tooling. Owner: S.
//   osk-script parse  --data <Skyrim/Data>                 parse every scripts/*.pex (Misc.bsa + Update.bsa)
//   osk-script dump   --data <dir> <ScriptName>            disassemble one script
//   osk-script convert --data <dir> [--out scripts.osk]       compile all scripts (+ ESM VMAD bindings) into a pak,
//                                                           write scripts_report.txt next to it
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

static std::string g_out = "/Users/jwalr/OpenSK-Vita-data/scripts.osk";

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
    return true;
}

int write_census(const script::Compiler &c, std::string &out);

static int cmd_convert() {
    oska::BsaSet set;
    if (!open_scripts(set)) return 1;
    oska::Timer t;
    script::Compiler c;
    size_t n = 0;
    load_all(set, c, &n);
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
        for (const char *pl : {"Skyrim.esm", "Update.esm"})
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

int main(int argc, char **argv) {
    std::vector<std::string> pos;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) g_data = argv[++i];
        else if (a == "--out" && i + 1 < argc) g_out = argv[++i];
        else pos.push_back(a);
    }
    if (pos.empty()) {
        std::fprintf(stderr, "usage: osk-script parse|dump <name> [--data dir]\n");
        return 2;
    }
    if (pos[0] == "parse") return cmd_parse();
    if (pos[0] == "convert") return cmd_convert();
    if (pos[0] == "dump" && pos.size() > 1) return cmd_dump(pos[1]);
    std::fprintf(stderr, "unknown command\n");
    return 2;
}
