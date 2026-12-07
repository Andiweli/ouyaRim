// Shared synthetic ESM builders for the B2/B3 converter tests (no Bethesda bytes). Owner: B3.
#pragma once

#include "esm_reader.h"

#include <zlib.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using osk::esm::tag;
using Bytes = std::vector<u8>;

static int g_fail = 0, g_checks = 0;
#define CHECK(c)                                                                 \
    do {                                                                         \
        g_checks++;                                                              \
        if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } \
    } while (0)
#define CHECK_NEAR(a, b, eps) CHECK(std::fabs((double)(a) - (double)(b)) <= (eps))

// ---------------- builders ----------------
template <typename T> static inline void put(Bytes &b, const T &v) {
    const u8 *p = (const u8 *)&v;
    b.insert(b.end(), p, p + sizeof(T));
}
static inline void put_tag(Bytes &b, const char *t) { b.insert(b.end(), t, t + 4); }
static inline Bytes cat(std::initializer_list<Bytes> parts) {
    Bytes o;
    for (const auto &p : parts) o.insert(o.end(), p.begin(), p.end());
    return o;
}
static inline Bytes sub(const char *t, const Bytes &data) {
    Bytes b;
    put_tag(b, t);
    put(b, (u16)data.size());
    b.insert(b.end(), data.begin(), data.end());
    return b;
}
static inline Bytes zs(const std::string &s) { Bytes b(s.begin(), s.end()); b.push_back(0); return b; }
template <typename T> static inline Bytes pod(const T &v) { Bytes b; put(b, v); return b; }
static inline Bytes floats(std::initializer_list<f32> f) { Bytes b; for (f32 v : f) put(b, v); return b; }

static inline Bytes record(const char *t, u32 flags, u32 fid, const Bytes &body, bool compress = false) {
    Bytes data = body;
    if (compress) {
        flags |= osk::esm::REC_COMPRESSED;
        uLongf cl = compressBound(body.size());
        Bytes z(cl);
        compress2(z.data(), &cl, body.data(), body.size(), 9);
        z.resize(cl);
        data.clear();
        put(data, (u32)body.size());
        data.insert(data.end(), z.begin(), z.end());
    }
    Bytes b;
    put_tag(b, t);
    put(b, (u32)data.size());
    put(b, flags);
    put(b, fid);
    put(b, (u32)0);
    put(b, (u16)40);
    put(b, (u16)0);
    b.insert(b.end(), data.begin(), data.end());
    return b;
}
static inline Bytes group(u32 label, s32 type, const Bytes &contents) {
    Bytes b;
    put_tag(b, "GRUP");
    put(b, (u32)(24 + contents.size()));
    put(b, label);
    put(b, type);
    put(b, (u32)0);
    put(b, (u32)0);
    b.insert(b.end(), contents.begin(), contents.end());
    return b;
}
static inline u32 label_tag(const char *t) { return tag(*(const char(*)[5])t); }
static inline u32 grid_label(s16 x, s16 y) { return (u32)(u16)y | ((u32)(u16)x << 16); }
static inline Bytes tes4(u32 flags, std::initializer_list<std::string> masters) {
    Bytes body = sub("HEDR", floats({1.7f}));
    body.resize(body.size() + 8, 0);  // num records + next id
    body[4] = 12;                      // fix HEDR size: f32 + u32 + u32
    for (const auto &m : masters) body = cat({body, sub("MAST", zs(m)), sub("DATA", Bytes(8, 0))});
    return record("TES4", flags, 0, body);
}
static inline Bytes refr(u32 fid, u32 flags, u32 base, std::initializer_list<f32> pos_rot, f32 scale = 1.f, bool marker = false) {
    Bytes body = cat({sub("NAME", pod(base)), sub("DATA", floats(pos_rot))});
    if (scale != 1.f) body = cat({body, sub("XSCL", pod(scale))});
    if (marker) body = cat({body, sub("XMRK", {}), sub("FULL", zs("Testville"))});
    return record("REFR", flags, fid, body);
}

