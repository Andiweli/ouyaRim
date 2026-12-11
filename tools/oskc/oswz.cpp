#include "oswz.h"

#include <algorithm>

#include <osk/oswz.h>

// Greedy, with the longest match found along a chain of earlier places that begin with the same four bytes.
std::vector<u8> lz4_pack(const u8 *in, size_t size) {
    constexpr int kTries = 64;
    constexpr size_t kBack = 65535, kTail = 5, kLastStart = 12;  // the format's: the last 5 bytes are literals
    std::vector<u8> out;
    std::vector<s64> head(1u << 16, -1), prev(size, -1);
    auto word = [&](size_t i) { u32 v; memcpy(&v, in + i, 4); return v; };
    auto slot = [&](size_t i) { return (word(i) * 2654435761u) >> 16; };
    auto note = [&](size_t i) { if (i + 4 <= size) { u32 h = slot(i); prev[i] = head[h]; head[h] = (s64)i; } };
    auto rest = [&](size_t n) { for (; n >= 255; n -= 255) out.push_back(255); out.push_back((u8)n); };
    auto run = [&](size_t lit, size_t n, size_t match) {
        out.push_back((u8)(std::min<size_t>(n, 15) << 4 | (match ? std::min<size_t>(match - 4, 15) : 0)));
        if (n >= 15) rest(n - 15);
        out.insert(out.end(), in + lit, in + lit + n);
    };
    size_t i = 0, lit = 0;
    while (size > kLastStart && i + kLastStart <= size) {
        size_t best = 0, from = 0;
        s64 c = head[slot(i)];
        for (int t = 0; c >= 0 && i - (size_t)c <= kBack && t < kTries; t++, c = prev[(size_t)c]) {
            if (word((size_t)c) != word(i)) continue;
            size_t n = 4;
            while (i + n < size - kTail && in[(size_t)c + n] == in[i + n]) n++;
            if (n > best) best = n, from = (size_t)c;
        }
        if (best < 4 || i + best > size - kTail) { note(i++); continue; }
        run(lit, i - lit, best);
        out.push_back((u8)(i - from)), out.push_back((u8)((i - from) >> 8));
        if (best - 4 >= 15) rest(best - 4 - 15);
        for (size_t e = i + best; i < e; i++) note(i);
        lit = i;
    }
    run(lit, size - lit, 0);
    return out;
}

std::vector<u8> oswz_pack(const std::vector<u8> &oswf) {
    std::vector<u8> block = lz4_pack(oswf.data(), oswf.size());
    OskOswzHeader h = {OSK_OSWZ_MAGIC, (u32)oswf.size(), (u32)block.size(), 0};
    std::vector<u8> out((const u8 *)&h, (const u8 *)&h + sizeof h);
    out.insert(out.end(), block.begin(), block.end());
    return out;
}
