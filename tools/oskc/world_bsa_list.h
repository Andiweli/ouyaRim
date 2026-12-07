// Minimal BSA v103/v104/v105 directory lister (file names only, no extraction). Owner: B2.
// Used to enumerate distant-LOD meshes (meshes/terrain/<world>/...) without depending on B1's reader.
#pragma once

#include <string>
#include <vector>

namespace osk {
namespace world {

// Appends normalised paths ("meshes/terrain/tamriel/tamriel.4.0.0.btr") of every file in the archive.
bool bsa_list_files(const std::string &path, std::vector<std::string> &out, std::string *err = nullptr);
// Same, from memory (tests).
bool bsa_list_files_mem(const unsigned char *data, size_t size, std::vector<std::string> &out, std::string *err = nullptr);

}  // namespace world
}  // namespace osk
