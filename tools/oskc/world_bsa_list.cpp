// BSA header (v103/104/105):
//   char magic[4] "BSA\0"; u32 version; u32 folder_offset (36); u32 archive_flags; u32 folder_count;
//   u32 file_count; u32 total_folder_name_len (@24); u32 total_file_name_len (@28); u32 file_flags (@32)
// Folder records: v103/104 {u64 hash; u32 count; u32 offset} (16 B); v105 {u64 hash; u32 count; u32 pad; u64 offset} (24 B)
// File record blocks (per folder): [bzstring folder name if flags&1] + count x {u64 hash; u32 size; u32 offset}
// File name block (if flags&2): file_count NUL-terminated names in file-record order.
#include "world_bsa_list.h"

#include <cctype>
#include <cstdio>
#include <cstring>

namespace osk {
namespace world {

namespace {
unsigned rd32(const unsigned char *p) { unsigned v; std::memcpy(&v, p, 4); return v; }
std::string norm(const std::string &s) {
    std::string o;
    for (char c : s) o.push_back(c == '\\' ? '/' : (char)std::tolower((unsigned char)c));
    return o;
}
}  // namespace

bool bsa_list_files_mem(const unsigned char *d, size_t n, std::vector<std::string> &out, std::string *err) {
    auto fail = [&](const char *m) { if (err) *err = m; return false; };
    if (n < 36 || std::memcmp(d, "BSA\0", 4) != 0) return fail("not a BSA");
    unsigned ver = rd32(d + 4), foff = rd32(d + 8), aflags = rd32(d + 12), nfold = rd32(d + 16), nfile = rd32(d + 20);
    unsigned fnlen = rd32(d + 28);
    if (ver != 103 && ver != 104 && ver != 105) return fail("unsupported BSA version");
    if (!(aflags & 1) || !(aflags & 2)) return fail("BSA without directory/file names");
    size_t frec = ver == 105 ? 24 : 16;
    size_t p = foff + (size_t)nfold * frec;
    std::vector<std::string> dirs;
    std::vector<unsigned> counts;
    for (unsigned i = 0; i < nfold; i++) {
        size_t fr = foff + i * frec;
        if (fr + frec > n) return fail("truncated folder records");
        counts.push_back(rd32(d + fr + 8));
    }
    std::vector<std::string> file_dirs;
    file_dirs.reserve(nfile);
    for (unsigned i = 0; i < nfold; i++) {
        if (p >= n) return fail("truncated file record blocks");
        unsigned len = d[p++];
        if (p + len > n) return fail("truncated folder name");
        std::string name((const char *)d + p, len ? len - 1 : 0);
        p += len;
        p += (size_t)counts[i] * 16;
        if (p > n) return fail("truncated file records");
        for (unsigned j = 0; j < counts[i]; j++) file_dirs.push_back(name);
    }
    if (p + fnlen > n) return fail("truncated file names");
    const char *names = (const char *)d + p;
    size_t q = 0;
    for (unsigned i = 0; i < file_dirs.size(); i++) {
        if (q >= fnlen) return fail("file name block too short");
        size_t l = strnlen(names + q, fnlen - q);
        std::string f(names + q, l);
        q += l + 1;
        out.push_back(norm(file_dirs[i].empty() ? f : file_dirs[i] + "/" + f));
    }
    return true;
}

bool bsa_list_files(const std::string &path, std::vector<std::string> &out, std::string *err) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) { if (err) *err = "cannot open " + path; return false; }
    // Read only the directory part: header + folder records + file record blocks + names. The total size of
    // that part is not stored directly, so read the header first and then a generous prefix.
    unsigned char hdr[36];
    if (std::fread(hdr, 1, 36, f) != 36) { std::fclose(f); if (err) *err = "short read"; return false; }
    unsigned ver = rd32(hdr + 4), nfold = rd32(hdr + 16), nfile = rd32(hdr + 20), dnlen = rd32(hdr + 24),
             fnlen = rd32(hdr + 28);
    size_t frec = ver == 105 ? 24 : 16;
    size_t need = 36 + (size_t)nfold * frec + (size_t)nfold + dnlen + (size_t)nfile * 16 + fnlen;
    std::vector<unsigned char> buf(need);
    std::memcpy(buf.data(), hdr, 36);
    size_t got = std::fread(buf.data() + 36, 1, need - 36, f);
    std::fclose(f);
    buf.resize(36 + got);
    return bsa_list_files_mem(buf.data(), buf.size(), out, err);
}

}  // namespace world
}  // namespace osk
