// See plugin_list.h.
#include "plugin_list.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sys/stat.h>

namespace osk {
namespace esm {

namespace {

std::string lower(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}
bool exists(const std::string &p) {
    struct stat sb;
    return stat(p.c_str(), &sb) == 0 && S_ISREG(sb.st_mode);
}
bool ends_with_ci(const std::string &s, const char *suf) {
    size_t n = std::strlen(suf);
    return s.size() >= n && lower(s.substr(s.size() - n)) == suf;
}

bool disk_header(void *user, const std::string &name, std::vector<u8> &out) {
    const std::string &dir = *(const std::string *)user;
    FILE *f = std::fopen((dir + "/" + name).c_str(), "rb");
    if (!f) return false;
    u8 h[24];
    bool ok = std::fread(h, 1, 24, f) == 24;
    u32 size = 0;
    if (ok) std::memcpy(&size, h + 4, 4);
    ok = ok && std::memcmp(h, "TES4", 4) == 0 && size < (16u << 20);
    if (ok) {
        out.assign(h, h + 24);
        out.resize(24 + size);
        ok = std::fread(out.data() + 24, 1, size, f) == size;
    }
    std::fclose(f);
    return ok;
}

}  // namespace

bool read_plugin_masters(const std::vector<u8> &rec, std::vector<std::string> &masters, bool *is_master) {
    masters.clear();
    if (rec.size() < 24 || std::memcmp(rec.data(), "TES4", 4) != 0) return false;
    u32 size, flags;
    std::memcpy(&size, rec.data() + 4, 4);
    std::memcpy(&flags, rec.data() + 8, 4);
    if (is_master) *is_master = (flags & REC_MASTER) != 0;
    size_t end = std::min<size_t>(rec.size(), 24 + (size_t)size);
    for (size_t p = 24; p + 6 <= end;) {
        u16 sz;
        std::memcpy(&sz, rec.data() + p + 4, 2);
        if (p + 6 + sz > end) break;
        if (std::memcmp(rec.data() + p, "MAST", 4) == 0)
            masters.emplace_back((const char *)rec.data() + p + 6, strnlen((const char *)rec.data() + p + 6, sz));
        p += 6 + sz;
    }
    return true;
}

bool expand_plugin_list(const std::string &data_dir, const std::string &arg, PluginListResult &out, std::string *err,
                        HeaderReader header_reader, void *user) {
    out = PluginListResult();
    std::string dir_copy = data_dir;
    if (!header_reader) { header_reader = disk_header; user = &dir_copy; }
    auto have = [&](const std::string &name) {
        std::vector<u8> h;
        return header_reader(user, name, h);
    };
    std::vector<std::string> names;
    std::set<std::string> seen;
    auto push = [&](const std::string &n) {
        std::string t = trim(n);
        if (!t.empty() && t[0] == '*') t = trim(t.substr(1));
        if (t.empty() || t[0] == '#') return;
        if (seen.insert(lower(t)).second) names.push_back(t);
    };
    size_t p = 0;
    while (p <= arg.size()) {
        size_t c = arg.find(',', p);
        if (c == std::string::npos) c = arg.size();
        std::string tok = trim(arg.substr(p, c - p));
        p = c + 1;
        if (tok.empty()) continue;
        const std::string lt = lower(tok);
        if (lt == "auto" || lt == "official") {
            for (const char *o : {"Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"})
                if (have(o)) push(o);
                else if (!std::strcmp(o, "Skyrim.esm")) { if (err) *err = "auto: Skyrim.esm not found in " + data_dir; return false; }
            continue;
        }
        if (tok[0] == '@' || ends_with_ci(tok, ".txt")) {
            std::string path = tok[0] == '@' ? tok.substr(1) : tok;
            if (path.empty() || path[0] != '/') {
                if (exists(data_dir + "/" + path)) path = data_dir + "/" + path;
            }
            std::ifstream f(path);
            if (!f) { if (err) *err = "cannot read load order file " + path; return false; }
            std::string line;
            while (std::getline(f, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                push(line);
            }
            continue;
        }
        push(tok);
    }
    if (names.empty()) { if (err) *err = "empty plugin list"; return false; }

    // masters: read every header; pull in unlisted masters found in the data dir
    std::map<std::string, std::vector<std::string>> mast;  // lower name -> masters
    std::map<std::string, bool> is_esm;
    for (size_t i = 0; i < names.size(); i++) {
        std::vector<u8> h;
        if (!header_reader(user, names[i], h)) { if (err) *err = "plugin not found: " + names[i]; return false; }
        std::vector<std::string> m;
        bool esm_flag = false;
        if (!read_plugin_masters(h, m, &esm_flag)) { if (err) *err = names[i] + ": not a TES4 plugin"; return false; }
        mast[lower(names[i])] = m;
        is_esm[lower(names[i])] = esm_flag || ends_with_ci(names[i], ".esm");
        for (const auto &x : m)
            if (!seen.count(lower(x))) {
                if (!have(x)) { if (err) *err = names[i] + ": master not found: " + x; return false; }
                seen.insert(lower(x));
                names.push_back(x);  // read in a later iteration
                out.notes.push_back("added master " + x + " (needed by " + names[i] + ")");
            }
    }
    // stable order: masters first (ESM flag / .esm), then depth-first so each plugin's masters precede it
    std::vector<std::string> ordered;
    std::set<std::string> placed, visiting;
    std::map<std::string, std::string> spelled;
    for (const auto &n : names) spelled[lower(n)] = n;
    bool cycle = false;
    std::function<void(const std::string &)> place = [&](const std::string &ln) {
        if (placed.count(ln)) return;
        if (!visiting.insert(ln).second) { cycle = true; return; }
        for (const auto &m : mast[ln]) place(lower(m));
        visiting.erase(ln);
        placed.insert(ln);
        ordered.push_back(spelled[ln]);
    };
    for (int pass = 0; pass < 2; pass++)
        for (const auto &n : names)
            if (is_esm[lower(n)] == (pass == 0)) place(lower(n));
    if (cycle) { if (err) *err = "plugin masters form a cycle"; return false; }
    for (size_t i = 0; i < ordered.size() && i < names.size(); i++)
        if (lower(ordered[i]) != lower(names[i])) {
            out.notes.push_back("load order adjusted so masters come first");
            break;
        }
    out.plugins = std::move(ordered);
    return true;
}

bool add_plugins(LoadOrder &lo, const std::string &data_dir, const std::string &arg, std::vector<std::string> *names,
                 std::string *err, std::vector<std::string> *notes) {
    PluginListResult r;
    if (!expand_plugin_list(data_dir, arg, r, err)) return false;
    for (const auto &n : r.plugins)
        if (!lo.add_file(data_dir + "/" + n, err)) return false;
    if (names) *names = r.plugins;
    if (notes) *notes = r.notes;
    return true;
}

}  // namespace esm
}  // namespace osk

namespace osk {
namespace esm {
std::string resolve_plugins_or_die(const std::string &data_dir, const std::string &arg_in) {
    PluginListResult r;
    std::string err, arg = arg_in;
    const char *env = std::getenv("OSKC_PLUGINS");
    if (env && *env && arg == kDefaultPlugins) arg = env;
    if (!expand_plugin_list(data_dir, arg, r, &err)) {
        std::fprintf(stderr, "error: --plugins %s: %s\n", arg.c_str(), err.c_str());
        std::exit(2);
    }
    for (const auto &n : r.notes) std::fprintf(stderr, "plugins: %s\n", n.c_str());
    std::string out;
    for (const auto &n : r.plugins) out += (out.empty() ? "" : ",") + n;
    return out;
}
}  // namespace esm
}  // namespace osk

namespace osk {
namespace esm {
std::vector<std::string> default_plugins(const std::string &data_dir) {
    const char *env = std::getenv("OSKC_PLUGINS");
    std::vector<std::string> out;
    if (env && *env) {
        std::string list = resolve_plugins_or_die(data_dir, env);
        for (size_t p = 0; p <= list.size();) {
            size_t c = list.find(',', p);
            if (c == std::string::npos) c = list.size();
            if (c > p) out.push_back(list.substr(p, c - p));
            p = c + 1;
        }
        return out;
    }
    out.push_back("Skyrim.esm");
    if (exists(data_dir + "/Update.esm")) out.push_back("Update.esm");
    return out;
}
}  // namespace esm
}  // namespace osk
