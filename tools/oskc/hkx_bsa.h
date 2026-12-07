// Tiny private BSA v103/v104 reader for the animation compiler (osk-anim). Independent of B1's full
// reader (tools/oskc/bsa.*) so the animation branch does not depend on an unmerged branch; once B1's
// reader is on main this file can be replaced by it.
#pragma once

#include <osk/types.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace oskanim {

struct HkxBsaFile {
    std::string path;  // lowercase, '/'
    u64 offset = 0;
    u32 size = 0;
    bool compressed = false;
};

class HkxBsa {
public:
    bool open(const std::string &path, std::string *err);
    const std::vector<HkxBsaFile> &files() const { return files_; }
    const HkxBsaFile *find(const std::string &path) const;  // any case / slash spelling
    bool extract(const HkxBsaFile &f, std::vector<u8> &out, std::string *err) const;

private:
    std::vector<u8> blob_;  // whole archive (Animations.bsa is ~42 MB; fine for a desktop tool)
    u32 flags_ = 0;
    std::vector<HkxBsaFile> files_;
    std::unordered_map<std::string, size_t> index_;
};

std::string hkx_norm_path(const std::string &p);

}  // namespace oskanim
