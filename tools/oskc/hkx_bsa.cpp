// BSA v103/v104 (Oblivion/Skyrim LE) reader: header, folder records, file records, names, zlib.
#include "hkx_bsa.h"

#include <zlib.h>

#include <cstdio>
#include <cstring>

namespace oskanim {

std::string hkx_norm_path(const std::string &p) {
    std::string s;
    s.reserve(p.size());
    for (char c : p) {
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        s.push_back(c);
    }
    if (s.compare(0, 5, "data/") == 0) s.erase(0, 5);
    while (!s.empty() && s[0] == '/') s.erase(0, 1);
    // collapse "dir/../" (behaviour graphs reference "..\\sharedkillmoves\\...")
    size_t k;
    while ((k = s.find("/../")) != std::string::npos) {
        size_t prev = k == 0 ? std::string::npos : s.rfind('/', k - 1);
        size_t start = prev == std::string::npos ? 0 : prev + 1;
        s.erase(start, k + 4 - start);
    }
    return s;
}

static u32 rd32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }

bool HkxBsa::open(const std::string &path, std::string *err) {
    auto fail = [&](const char *m) { if (err) *err = path + ": " + m; return false; };
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return fail("cannot open");
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    blob_.resize((size_t)n);
    size_t got = n > 0 ? std::fread(blob_.data(), 1, (size_t)n, f) : 0;
    std::fclose(f);
    if (got != (size_t)n || n < 36) return fail("short read");
    const u8 *b = blob_.data();
    if (std::memcmp(b, "BSA\0", 4) != 0) return fail("not a BSA");
    u32 version = rd32(b + 4), hdr = rd32(b + 8);
    flags_ = rd32(b + 12);
    u32 nfolders = rd32(b + 16), nfiles = rd32(b + 20), folder_names_len = rd32(b + 24), file_names_len = rd32(b + 28);
    if (version != 103 && version != 104) return fail("unsupported BSA version (want 103/104)");
    if (!(flags_ & 1) || !(flags_ & 2)) return fail("BSA without folder/file names unsupported");
    size_t folder_rec = hdr;
    size_t file_block = folder_rec + (size_t)nfolders * 16;
    size_t names = file_block + folder_names_len + nfolders /* bzstring length bytes */ + (size_t)nfiles * 16;
    if (names + file_names_len > blob_.size()) return fail("truncated directory");
    const char *np = (const char *)b + names, *nend = np + file_names_len;
    size_t p = file_block;
    files_.reserve(nfiles);
    for (u32 i = 0; i < nfolders; i++) {
        u32 count = rd32(b + folder_rec + i * 16 + 8);
        if (p >= blob_.size()) return fail("bad folder record");
        u8 len = b[p];
        if (p + 1 + len > blob_.size()) return fail("bad folder name");
        std::string folder((const char *)b + p + 1, len ? len - 1 : 0);
        p += 1 + len;
        for (u32 j = 0; j < count; j++) {
            if (p + 16 > blob_.size()) return fail("bad file record");
            u32 size = rd32(b + p + 8), off = rd32(b + p + 12);
            p += 16;
            size_t nl = strnlen(np, (size_t)(nend - np));
            if (np + nl >= nend) return fail("bad name table");
            HkxBsaFile e;
            e.path = hkx_norm_path(folder + "/" + std::string(np, nl));
            np += nl + 1;
            e.compressed = ((flags_ & 4) != 0) != ((size & 0x40000000u) != 0);
            e.size = size & 0x3FFFFFFFu;
            e.offset = off;
            if (e.offset + e.size > blob_.size()) return fail("file data out of range");
            index_[e.path] = files_.size();
            files_.push_back(std::move(e));
        }
    }
    return true;
}

const HkxBsaFile *HkxBsa::find(const std::string &path) const {
    auto it = index_.find(hkx_norm_path(path));
    return it == index_.end() ? nullptr : &files_[it->second];
}

bool HkxBsa::extract(const HkxBsaFile &f, std::vector<u8> &out, std::string *err) const {
    const u8 *p = blob_.data() + f.offset;
    u32 n = f.size;
    if (flags_ & 0x100) {  // v104 embedded file name (bstring, no NUL)
        u32 l = p[0];
        if (l + 1 > n) { if (err) *err = "bad embedded name"; return false; }
        p += 1 + l;
        n -= 1 + l;
    }
    if (!f.compressed) {
        out.assign(p, p + n);
        return true;
    }
    if (n < 4) { if (err) *err = "bad compressed record"; return false; }
    u32 raw = rd32(p);
    out.resize(raw);
    uLongf dl = raw;
    if (uncompress(out.data(), &dl, p + 4, n - 4) != Z_OK || dl != raw) {
        if (err) *err = "zlib failure: " + f.path;
        return false;
    }
    return true;
}

}  // namespace oskanim
