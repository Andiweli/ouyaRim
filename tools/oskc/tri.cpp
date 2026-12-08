#include "tri.h"

#include <cstring>

namespace oska {

namespace {
struct Rd {
    const u8 *p, *e;
    bool ok = true;
    bool need(size_t n) {
        if ((size_t)(e - p) < n) ok = false;
        return ok;
    }
    s32 i32() {
        if (!need(4)) return 0;
        s32 v;
        std::memcpy(&v, p, 4);
        p += 4;
        return v;
    }
    float f32() {
        if (!need(4)) return 0;
        float v;
        std::memcpy(&v, p, 4);
        p += 4;
        return v;
    }
};
}  // namespace

bool tri_parse(const u8 *data, size_t size, TriFile &out, std::string &err) {
    out = TriFile();
    if (size < 64 || std::memcmp(data, "FRTRI003", 8) != 0) {
        err = "not a FRTRI003 file";
        return false;
    }
    Rd r{data + 8, data + size};
    s32 h[14];
    for (int i = 0; i < 14; i++) h[i] = r.i32();
    s32 nv = h[0], nt = h[1], nq = h[2], nlv = h[3], nls = h[4], nuv = h[5], flags = h[6], nm = h[7], nmod = h[8],
        nmv = h[9];
    if (nv < 0 || nt < 0 || nq < 0 || nuv < 0 || nm < 0 || nmod < 0 || nmv < 0 || nv > 1000000 || nt > 4000000) {
        err = "bad header";
        return false;
    }
    if (nlv || nls) {
        err = "labelled points not supported";
        return false;
    }
    out.vertex_count = (u32)nv;
    out.triangle_count = (u32)nt;
    std::vector<float> all((size_t)(nv + nmv) * 3);
    for (auto &v : all) v = r.f32();
    out.pos.assign(all.begin(), all.begin() + (size_t)nv * 3);
    out.tris.resize((size_t)nt * 3);
    for (auto &t : out.tris) t = (u32)r.i32();
    for (s32 i = 0; i < nq * 4; i++) r.i32();
    if (flags & 1) {
        out.uv.resize((size_t)nuv * 2);
        for (auto &v : out.uv) v = r.f32();
        out.uv_tris.resize((size_t)nt * 3);
        for (auto &t : out.uv_tris) t = (u32)r.i32();
        for (s32 i = 0; i < nq * 4; i++) r.i32();
    }
    for (s32 m = 0; m < nm && r.ok; m++) {
        TriMorph tm;
        s32 len = r.i32();
        if (len < 0 || !r.need((size_t)len)) break;
        tm.name.assign((const char *)r.p, strnlen((const char *)r.p, (size_t)len));
        r.p += len;
        tm.scale = r.f32();
        if (!r.need((size_t)nv * 6)) break;
        tm.delta.resize((size_t)nv * 3);
        std::memcpy(tm.delta.data(), r.p, (size_t)nv * 6);
        r.p += (size_t)nv * 6;
        out.morphs.push_back(std::move(tm));
    }
    size_t mv = 0;
    for (s32 m = 0; m < nmod && r.ok; m++) {
        TriModifier md;
        s32 len = r.i32();
        if (len < 0 || !r.need((size_t)len)) break;
        md.name.assign((const char *)r.p, strnlen((const char *)r.p, (size_t)len));
        r.p += len;
        s32 c = r.i32();
        if (c < 0 || !r.need((size_t)c * 4)) break;
        for (s32 k = 0; k < c; k++) {
            md.index.push_back((u32)r.i32());
            for (int a = 0; a < 3; a++)
                md.pos.push_back(mv * 3 + a < (size_t)nmv * 3 ? all[(size_t)nv * 3 + mv * 3 + a] : 0.f);
            mv++;
        }
        out.modifiers.push_back(std::move(md));
    }
    if (!r.ok) {
        err = "truncated";
        return false;
    }
    return true;
}

}  // namespace oska
