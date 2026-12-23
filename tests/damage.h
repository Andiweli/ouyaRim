// Damages a file image the way a bad card or an interrupted copy does, the same way for the same seed (tests of what reads files).
#pragma once

#include <cstdlib>
#include <cstring>
#include <vector>

#include <osk/types.h>

struct Damage {
    u32 s;
    explicit Damage(u32 seed) : s(seed * 2654435761u | 1u) {}
    u32 next() {
        s ^= s << 13, s ^= s >> 17, s ^= s << 5;
        return s;
    }
    u32 below(u32 n) { return n ? next() % n : 0; }
    // One to four spots: a bit, a byte, a word (small, huge or any), a run of zeros or of noise, words swapped, or the end cut off.
    // Half of them in the first 256 bytes, where the headers are.
    void apply(std::vector<u8> &b) {
        for (u32 n = 1 + below(4); n && !b.empty(); n--) {
            const u32 size = (u32)b.size(), at = below(next() & 1 || size < 256 ? size : 256), w = at & ~3u;
            static const u32 odd[] = {0, 1, 0xFF, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF};
            switch (below(8)) {
            case 0: b[at] ^= (u8)(1u << below(8)); break;
            case 1: b[at] = (u8)next(); break;
            case 2: case 3: {
                const u32 v = next() & 1 ? odd[below(8)] : below(2) ? below(size * 2) : next();
                if (w + 4 <= size) std::memcpy(&b[w], &v, 4);
                break;
            }
            case 4: case 5: {
                const bool noise = next() & 1;
                for (u32 i = at, e = at + 1 + below(512); i < e && i < size; i++) b[i] = noise ? (u8)next() : 0;
                break;
            }
            case 6: {
                const u32 o = below(size) & ~3u;
                for (u32 i = 0; i < 4 && o + 4 <= size && w + 4 <= size; i++) std::swap(b[w + i], b[o + i]);
                break;
            }
            default: b.resize(at); break;
            }
        }
    }
};

// Rounds per format: enough for every test run, OSK_FUZZ_TIMES=N for N times as many (best with the sanitizers: host-asan).
static inline u32 fuzz_rounds(u32 normal) {
    const char *e = std::getenv("OSK_FUZZ_TIMES");
    return e ? normal * (u32)std::strtoul(e, nullptr, 10) : normal;
}
