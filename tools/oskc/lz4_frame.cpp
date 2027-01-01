#include "lz4_frame.h"

#include <cstring>

namespace oska {

static bool bad(std::string *err, const char *what) {
    if (err) *err = std::string("lz4: ") + what;
    return false;
}

bool lz4_block(const u8 *src, size_t n, u8 *out, size_t &at, size_t size, std::string *err) {
    const u8 *p = src, *const end = src + n;
    u8 *d = out + at, *const stop = out + size;
    // a length's further bytes: each adds up to 255, the first below 255 is the last
    auto more = [&](size_t &len) {
        while (p < end) {
            const u8 b = *p++;
            len += b;
            if (b != 255) return true;
        }
        return false;
    };
    while (p < end) {
        const u8 token = *p++;
        size_t len = token >> 4;
        if (len == 15 && !more(len)) return bad(err, "length past the end");
        if (len <= 16 && end - p >= 16 && stop - d >= 16) {
            std::memcpy(d, p, 16);  // (more than asked for: what follows is written over it)
        } else {
            if (len > (size_t)(end - p)) return bad(err, "literals past the end");
            if (len > (size_t)(stop - d)) return bad(err, "more data than announced");
            if (len) std::memcpy(d, p, len);
        }
        p += len, d += len;
        if (p == end) { at = (size_t)(d - out); return true; }  // the last sequence has literals only
        if (end - p < 2) return bad(err, "offset past the end");
        const size_t back = p[0] | (size_t)p[1] << 8;
        p += 2;
        len = token & 15;
        if (len == 15 && !more(len)) return bad(err, "length past the end");
        len += 4;
        if (!back || back > (size_t)(d - out)) return bad(err, "match before the beginning");
        if (len > (size_t)(stop - d)) return bad(err, "more data than announced");
        const u8 *s = d - back;
        if (back >= 16 && (size_t)(stop - d) >= len + 16) {
            for (size_t i = 0; i < len; i += 16) std::memcpy(d + i, s + i, 16);
        } else if (back >= len) {
            std::memcpy(d, s, len);
        } else {
            for (size_t i = 0; i < len; i++) d[i] = s[i];
        }
        d += len;
    }
    return bad(err, "block without an end");
}

bool lz4_frame(const u8 *src, size_t n, size_t size, std::vector<u8> &out, std::string *err) {
    auto rd32 = [&](size_t at) { return (u32)src[at] | (u32)src[at + 1] << 8 | (u32)src[at + 2] << 16 | (u32)src[at + 3] << 24; };
    if (n < 7 || rd32(0) != 0x184D2204u) return bad(err, "not a frame");
    const u8 flg = src[4];
    if (flg >> 6 != 1) return bad(err, "unknown frame version");
    const bool block_sums = flg & 0x10, has_size = flg & 0x08, dict = flg & 0x01;
    const size_t p0 = 4 + 2 + (has_size ? 8 : 0) + (dict ? 4 : 0) + 1;
    if (p0 > n) return bad(err, "short header");
    if (size / 255 > n) return bad(err, "impossible size");  // a match's length bytes stand for 255 at most
    out.resize(size);
    size_t at = 0;
    for (size_t p = p0;;) {
        if (n - p < 4) return bad(err, "short block header");
        const u32 h = rd32(p);
        p += 4;
        if (!h) break;
        const size_t len = h & 0x7FFFFFFFu;
        if (len > n - p) return bad(err, "block past the end");
        if (h >> 31) {
            if (len > size - at) return bad(err, "more data than announced");
            if (len) std::memcpy(out.data() + at, src + p, len);
            at += len;
        } else if (!lz4_block(src + p, len, out.data(), at, size, err)) {
            return false;
        }
        p += len;
        if (block_sums) {
            if (n - p < 4) return bad(err, "short checksum");
            p += 4;
        }
    }
    return at == size || bad(err, "less data than announced");
}

}  // namespace oska
