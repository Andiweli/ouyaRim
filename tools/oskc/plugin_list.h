// --plugins argument handling shared by the osk-* tools (DLC / mod load orders).
//
// A --plugins value is a comma-separated list of tokens, expanded in order:
//   Name.esm / Name.esp          one plugin in the data dir (as before: "Skyrim.esm,Update.esm" is the default)
//   auto | official              the official masters present in the data dir, in the game's order:
//                                Skyrim.esm, Update.esm, Dawnguard.esm, HearthFires.esm, Dragonborn.esm
//   @path | path/plugins.txt     a load-order file: one plugin per line, '#' comments, a leading '*' (enabled marker
//                                of newer launchers) stripped; relative paths are looked up in the data dir first
// Duplicates (case-insensitive) keep their first position. Then every plugin's MAST list (read from its TES4 header)
// is checked: a master that exists in the data dir but is not listed is added, and the list is reordered stably so
// masters load before the plugins that need them and master files (.esm / ESM flag) before the rest. A master that
// cannot be found is an error (esm::LoadOrder::build would refuse it anyway, with a less useful message).
#pragma once

#include "esm_reader.h"

#include <string>
#include <vector>

namespace osk {
namespace esm {

constexpr const char *kDefaultPlugins = "Skyrim.esm,Update.esm";

struct PluginListResult {
    std::vector<std::string> plugins;  // file names in load order
    std::vector<std::string> notes;    // what was added / moved (for the tool's log)
};

// `header_reader` (tests): returns the TES4 header bytes of a plugin name, or false when it does not exist. Default
// (null) reads <data_dir>/<name> from disk.
using HeaderReader = bool (*)(void *user, const std::string &name, std::vector<u8> &tes4_record);

bool expand_plugin_list(const std::string &data_dir, const std::string &arg, PluginListResult &out, std::string *err,
                        HeaderReader header_reader = nullptr, void *user = nullptr);

// TES4 header bytes -> MAST names and the ESM flag. False when the bytes are not a TES4 record.
bool read_plugin_masters(const std::vector<u8> &tes4_record, std::vector<std::string> &masters, bool *is_master);

// expand_plugin_list + LoadOrder::add_file for each (no build()). Prints nothing; notes go to `notes` if given.
bool add_plugins(LoadOrder &lo, const std::string &data_dir, const std::string &arg, std::vector<std::string> *names,
                 std::string *err, std::vector<std::string> *notes = nullptr);

}  // namespace esm
}  // namespace osk

namespace osk {
namespace esm {
// CLI helper: expand_plugin_list joined with ',' (each tool's existing comma loop consumes it); notes go to stderr. On
// error prints "error: ..." and exits with status 2. When `arg` is the default list (kDefaultPlugins) and the
// environment variable OSKC_PLUGINS is set, OSKC_PLUGINS is expanded instead (one knob for a whole pak build, e.g.
// OSKC_PLUGINS=auto for the official DLCs, OSKC_PLUGINS=@plugins.txt for a mod list).
std::string resolve_plugins_or_die(const std::string &data_dir, const std::string &arg);

// Load order of the tools without a --plugins option (audio, combat sounds, soundscape, scripts, skin, chargen,
// physics): OSKC_PLUGINS when set (expanded as above, exits on error), else Skyrim.esm plus Update.esm when present.
std::vector<std::string> default_plugins(const std::string &data_dir);
}  // namespace esm
}  // namespace osk
