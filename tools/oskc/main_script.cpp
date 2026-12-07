// osk-script: Papyrus tooling. Owner: S.
//   osk-script parse  --data <Skyrim/Data>                 parse every scripts/*.pex (Misc.bsa + Update.bsa)
//   osk-script dump   --data <dir> <ScriptName>            disassemble one script
#include "bsa.h"
#include "pex.h"
#include "util.h"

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

int main(int argc, char **argv) {
    std::vector<std::string> pos;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) g_data = argv[++i];
        else pos.push_back(a);
    }
    if (pos.empty()) {
        std::fprintf(stderr, "usage: osk-script parse|dump <name> [--data dir]\n");
        return 2;
    }
    if (pos[0] == "parse") return cmd_parse();
    if (pos[0] == "dump" && pos.size() > 1) return cmd_dump(pos[1]);
    std::fprintf(stderr, "unknown command\n");
    return 2;
}
