// Skyrim localized string tables (Strings/<Plugin>_<Lang>.STRINGS / .DLSTRINGS / .ILSTRINGS). Owner: B2.
// Layout: u32 count, u32 data_size, count x {u32 id, u32 offset}, data. STRINGS entries are NUL-terminated;
// DL/ILSTRINGS entries are u32 length (incl. NUL) + bytes. Offsets are relative to the data block.
#pragma once

#include <osk/types.h>

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace osk {
namespace esm {

class StringTables {
public:
    // Parse one table from memory. `kind` 0 = STRINGS (zstring), 1 = DL/ILSTRINGS (length-prefixed).
    bool add_table(const std::string &plugin_name, const u8 *data, size_t size, int kind);
    // Load <data_dir>/Strings/<stem>_<lang>.{STRINGS,DLSTRINGS,ILSTRINGS} for a plugin ("Skyrim.esm" -> stem
    // "Skyrim"), whatever case the folder and the names are written in (a Windows copy on a case-sensitive host).
    // Returns the number of tables loaded. The texts come out as UTF-8, whatever code page the language has.
    int load_for_plugin(const std::string &data_dir, const std::string &plugin_name, const std::string &lang);
    std::string lookup(const std::string &plugin_name, u32 id) const;
    // Like lookup() but distinguishes a missing id from an empty string (B3 validation).
    bool find(const std::string &plugin_name, u32 id, std::string &out) const;
    size_t size() const;
    // Every text of every table.
    template <class F> void each(F f) const {
        for (auto &t : tables_)
            for (auto &s : t.second) f(s.second);
    }

private:
    // key: lowercase plugin name
    std::unordered_map<std::string, std::unordered_map<u32, std::string>> tables_;
};

// Interface/Translate_<LANG>.txt (UTF-16, "$KEY<tab>text" lines) -> UTF-8.
void read_words(const std::vector<u8> &file, std::map<std::string, std::string> &out);

}  // namespace esm
}  // namespace osk
