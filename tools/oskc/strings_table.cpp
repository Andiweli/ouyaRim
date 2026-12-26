#include "strings_table.h"

#include <osk/utf8.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>

namespace osk {
namespace esm {

static std::string lower(std::string s) {
    for (auto &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

#include "code_pages.inc"

// Russian, Polish and Czech tables are in their own code pages, Chinese and Japanese ones in UTF-8, the others in Windows-1252; a table that already is
// UTF-8 throughout (Skyrim Special Edition's, a translation's) stays so.
static bool all_utf8(const std::unordered_map<u32, std::string> &t) {
    for (auto &e : t)
        for (const char *s = e.second.c_str(); *s;) {
            const char *at = s;
            const u32 c = osk_utf8_next(&s);
            if (c == 0xFFFD || (c >= 0x80 && s - at == 1)) return false;
        }
    return true;
}
// Is the text UTF-8 with letters beyond ASCII (1), plain ASCII (0) or neither (-1)?
static int utf8_text(const char *s) {
    int more = 0;
    while (*s) {
        const char *at = s;
        const u32 c = osk_utf8_next(&s);
        if (c == 0xFFFD || (c >= 0x80 && s - at == 1)) return -1;
        more |= c >= 0x80;
    }
    return more;
}
static void to_utf8(std::unordered_map<u32, std::string> &t, const std::string &lang) {
    if (all_utf8(t)) return;
    // A table in UTF-8 with a few broken texts (a translation's): only those are read as the code page.
    size_t good = 0, bad = 0;
    for (auto &e : t) {
        const int k = utf8_text(e.second.c_str());
        good += k > 0, bad += k < 0;
    }
    const bool mostly = good > bad * 4;
    const std::string l = lower(lang);
    const u16 *page = l == "russian" ? k_cp1251 : l == "polish" || l == "czech" ? k_cp1250 : k_cp1252;
    for (auto &e : t) {
        if (mostly && utf8_text(e.second.c_str()) >= 0) continue;
        std::string o;
        for (unsigned char c : e.second) {
            char b[4];
            if (c < 0x80) o += (char)c;
            else if (page[c - 0x80]) o.append(b, osk_utf8_put(b, page[c - 0x80]));
        }
        e.second = std::move(o);
    }
}

void read_words(const std::vector<u8> &f, std::map<std::string, std::string> &out) {
    std::string line;
    for (size_t i = f.size() >= 2 && f[0] == 0xFF && f[1] == 0xFE ? 2 : 0; i <= f.size(); i += 2) {
        const u32 c = i + 1 < f.size() ? f[i] | (u32)f[i + 1] << 8 : (u32)'\n';
        if (c != '\n' && c != '\r') {
            char b[4];
            line.append(b, osk_utf8_put(b, c));
            continue;
        }
        const size_t tab = line.find('\t');
        if (tab != std::string::npos && line[0] == '$') out[line.substr(0, tab)] = line.substr(tab + 1);
        line.clear();
    }
}

bool StringTables::add_table(const std::string &plugin_name, const u8 *data, size_t size, int kind) {
    if (size < 8) return false;
    u32 count, dsize;
    std::memcpy(&count, data, 4);
    std::memcpy(&dsize, data + 4, 4);
    size_t dir = 8 + (size_t)count * 8;
    if (dir > size || dir + dsize > size) return false;
    const u8 *blk = data + dir;
    auto &t = tables_[lower(plugin_name)];
    for (u32 i = 0; i < count; i++) {
        u32 id, off;
        std::memcpy(&id, data + 8 + i * 8, 4);
        std::memcpy(&off, data + 12 + i * 8, 4);
        if (off >= dsize) continue;
        if (kind == 0) {
            const char *s = (const char *)blk + off;
            t[id] = std::string(s, strnlen(s, dsize - off));
        } else {
            if (off + 4 > dsize) continue;
            u32 len;
            std::memcpy(&len, blk + off, 4);
            if (off + 4 + (size_t)len > dsize) continue;
            const char *s = (const char *)blk + off + 4;
            t[id] = std::string(s, strnlen(s, len));
        }
    }
    return true;
}

int StringTables::load_for_plugin(const std::string &dir, const std::string &plugin_name, const std::string &lang) {
    std::string stem = plugin_name;
    size_t dot = stem.find_last_of('.');
    if (dot != std::string::npos) stem = stem.substr(0, dot);
    static const char *ext[3] = {"STRINGS", "DLSTRINGS", "ILSTRINGS"};
    int n = 0;
    for (int k = 0; k < 3; k++) {
        std::string path = dir + "/" + stem + "_" + lang + "." + ext[k];
        FILE *f = std::fopen(path.c_str(), "rb");
        // Windows installations can use different filename casing on a case-sensitive host.
        if (!f) {
            DIR *d = opendir(dir.c_str());
            if (d) {
                const std::string wanted = lower(stem + "_" + lang + "." + ext[k]);
                while (dirent *entry = readdir(d)) {
                    if (lower(entry->d_name) == wanted) {
                        f = std::fopen((dir + "/" + entry->d_name).c_str(), "rb");
                        break;
                    }
                }
                closedir(d);
            }
        }
        if (!f) continue;
        std::fseek(f, 0, SEEK_END);
        long sz = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        std::vector<u8> buf(sz > 0 ? (size_t)sz : 0);
        size_t got = buf.empty() ? 0 : std::fread(buf.data(), 1, buf.size(), f);
        std::fclose(f);
        if (got == buf.size() && add_table(plugin_name, buf.data(), buf.size(), k == 0 ? 0 : 1)) n++;
    }
    if (n) to_utf8(tables_[lower(plugin_name)], lang);
    return n;
}

std::string StringTables::lookup(const std::string &plugin_name, u32 id) const {
    auto it = tables_.find(lower(plugin_name));
    if (it == tables_.end()) return {};
    auto j = it->second.find(id);
    return j == it->second.end() ? std::string() : j->second;
}

bool StringTables::find(const std::string &plugin_name, u32 id, std::string &out) const {
    auto it = tables_.find(lower(plugin_name));
    if (it == tables_.end()) return false;
    auto j = it->second.find(id);
    if (j == it->second.end()) return false;
    out = j->second;
    return true;
}

size_t StringTables::size() const {
    size_t n = 0;
    for (const auto &t : tables_) n += t.second.size();
    return n;
}

}  // namespace esm
}  // namespace osk
