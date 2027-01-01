// Tiny private BSA v103/v104 reader for the animation compiler (osk-anim). Independent of B1's full
// reader (tools/oskc/bsa.*) so the animation branch does not depend on an unmerged branch; once B1's
// reader is on main this file can be replaced by it.
#pragma once

#include "bsa.h"

#include <osk/types.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace oskanim {

struct HkxBsaFile {
    std::string path;  // lowercase, '/'
    u64 offset = 0;
    u32 size = 0;
    bool compressed = false;
    int over = -1;  // from the overlaid archives (HkxBsa::open)
};

class HkxBsa {
public:
    // The archive, and over it the .hkx and .txt files of the plugins' archives beside it (oska::plugin_archives); with any of those
    // also Update.bsa's tables of the clips' own movement, which know the DLCs' projects.
    // patched: all of Update.bsa over the first archive too, as the game has it (its behaviour graphs know the finishing moves of
    // the 1.5 patch and of the DLCs).
    // In a Special Edition's folder all of these are in the first archive ("Update.bsa" stands for it as well).
    bool open(const std::string &path, std::string *err, bool patched = false);
    const std::string &source() const { return source_; }  // the path it was opened by
    const std::vector<HkxBsaFile> &files() const { return files_; }
    const HkxBsaFile *find(const std::string &path) const;  // any case / slash spelling
    bool extract(const HkxBsaFile &f, std::vector<u8> &out, std::string *err) const;

private:
    bool open_se(const std::string &dir, const std::string &path, std::string *err);
    std::string source_;
    std::vector<u8> blob_;  // whole archive (Animations.bsa is ~42 MB; fine for a desktop tool)
    u32 flags_ = 0;
    std::vector<std::shared_ptr<oska::BsaArchive>> over_;
    std::vector<HkxBsaFile> files_;
    std::unordered_map<std::string, size_t> index_;
};

std::string hkx_norm_path(const std::string &p);

}  // namespace oskanim
