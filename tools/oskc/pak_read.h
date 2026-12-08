// Minimal OSKP reader for converter passes that consume other converters' paks (e.g. osk-skin reading the OSKS
// skeletons in anims.osk, tests). Uncompressed entries only.
#pragma once

#include <osk/pak.h>

#include <string>
#include <vector>

namespace oska {

class PakReader {
public:
    ~PakReader();
    bool open(const std::string &path, std::string *err = nullptr);
    const OskPakEntry *find(u64 key) const;
    bool read(u64 key, std::vector<u8> &out, std::string *err = nullptr) const;
    const std::vector<OskPakEntry> &entries() const { return toc_; }

private:
    void *f_ = nullptr;
    std::vector<OskPakEntry> toc_;  // sorted by key
};

}  // namespace oska
