// Read-only OSKP access for host tools (mmap based). Owner: lead.
#pragma once

#include <osk/pak.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

namespace osk {

class PakView {
public:
    ~PakView() {
        if (base_) munmap((void *)base_, size_);
    }
    bool open(const std::string &path) {
        int fd = ::open(path.c_str(), O_RDONLY);
        if (fd < 0) return false;
        struct stat st;
        fstat(fd, &st);
        size_ = (size_t)st.st_size;
        base_ = (const u8 *)mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd, 0);
        ::close(fd);
        if (base_ == MAP_FAILED) { base_ = nullptr; return false; }
        hdr_ = (const OskPakHeader *)base_;
        if (hdr_->magic != OSK_PAK_MAGIC || hdr_->version != OSK_PAK_VERSION) return false;
        toc_ = (const OskPakEntry *)(base_ + hdr_->toc_offset);
        path_ = path;
        return true;
    }
    const OskPakEntry *find(u64 key) const {
        const OskPakEntry *b = toc_, *e = toc_ + hdr_->entry_count;
        const OskPakEntry *it = std::lower_bound(b, e, key, [](const OskPakEntry &x, u64 k) { return x.key < k; });
        return (it != e && it->key == key) ? it : nullptr;
    }
    const u8 *data(const OskPakEntry *e) const { return base_ + e->offset; }
    const u8 *get(u64 key, u32 *size = nullptr) const {
        const OskPakEntry *e = find(key);
        if (!e) return nullptr;
        if (size) *size = e->size;
        return data(e);
    }
    const char *name(const OskPakEntry *e) const {
        if (!hdr_->names_offset || e->name_offset == 0xFFFFFFFFu) return "";
        return (const char *)(base_ + hdr_->names_offset + e->name_offset);
    }
    u32 count() const { return hdr_ ? hdr_->entry_count : 0; }
    const OskPakEntry *entry(u32 i) const { return toc_ + i; }

private:
    const u8 *base_ = nullptr;
    size_t size_ = 0;
    const OskPakHeader *hdr_ = nullptr;
    const OskPakEntry *toc_ = nullptr;
    std::string path_;
};

// Looks a key up across several paks (later ones override earlier).
struct PakSet {
    std::vector<PakView *> paks;
    const u8 *get(u64 key, u32 *size = nullptr) const {
        for (auto it = paks.rbegin(); it != paks.rend(); ++it)
            if (const u8 *p = (*it)->get(key, size)) return p;
        return nullptr;
    }
};

}  // namespace osk
