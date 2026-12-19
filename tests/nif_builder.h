// Little-endian writer and a NIF 20.2.0.7 (user 12, stream 83) writer for the converter tests (no Bethesda bytes).
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

struct W {
    std::vector<u8> b;
    template <class T> void put(T v) { const u8 *p = (const u8 *)&v; b.insert(b.end(), p, p + sizeof v); }
    void u8_(u8 v) { put(v); }
    void u16_(u16 v) { put(v); }
    void u32_(u32 v) { put(v); }
    void s32_(s32 v) { put(v); }
    void u64_(u64 v) { put(v); }
    void f(f32 v) { put(v); }
    void raw(const void *p, size_t n) { b.insert(b.end(), (const u8 *)p, (const u8 *)p + n); }
    void str(const std::string &s) { raw(s.data(), s.size()); }
    void sized(const std::string &s) { u32_((u32)s.size()); str(s); }
    size_t size() const { return b.size(); }
};

struct NifBuilder {
    std::vector<std::string> types, strings;
    struct Block { u16 type; std::vector<u8> data; };
    std::vector<Block> blocks;
    u16 type_index(const std::string &t) {
        for (size_t i = 0; i < types.size(); i++) if (types[i] == t) return (u16)i;
        types.push_back(t);
        return (u16)(types.size() - 1);
    }
    u32 sidx(const std::string &s) {
        for (size_t i = 0; i < strings.size(); i++) if (strings[i] == s) return (u32)i;
        strings.push_back(s);
        return (u32)(strings.size() - 1);
    }
    s32 add(const std::string &t, const W &w) { blocks.push_back({type_index(t), w.b}); return (s32)blocks.size() - 1; }
    void net(W &w, const std::string &name, std::vector<s32> extra = {}) {
        w.u32_(sidx(name));
        w.u32_((u32)extra.size());
        for (s32 e : extra) w.s32_(e);
        w.s32_(-1);
    }
    void av(W &w, const std::string &name, const f32 t[3], f32 scale, u32 flags = 0x0E, std::vector<s32> extra = {},
            s32 coll = -1, bool rot = false) {
        net(w, name, extra);
        w.u32_(flags);
        for (int i = 0; i < 3; i++) w.f(t[i]);
        // rotation 90 deg about Z (row-major, column vectors): x' = -y, y' = x
        const f32 R[9] = {0, -1, 0, 1, 0, 0, 0, 0, 1}, I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        for (int i = 0; i < 9; i++) w.f(rot ? R[i] : I[i]);
        w.f(scale);
        w.s32_(coll);
    }
    std::vector<u8> finish(s32 root) {
        W w;
        w.str("Gamebryo File Format, Version 20.2.0.7\n");
        w.u32_(0x14020007);
        w.u8_(1);
        w.u32_(12);
        w.u32_((u32)blocks.size());
        w.u32_(83);
        for (int i = 0; i < 3; i++) { w.u8_(1); w.u8_(0); }
        w.u16_((u16)types.size());
        for (auto &t : types) w.sized(t);
        for (auto &b : blocks) w.u16_(b.type);
        for (auto &b : blocks) w.u32_((u32)b.data.size());
        w.u32_((u32)strings.size());
        w.u32_(64);
        for (auto &s : strings) w.sized(s);
        w.u32_(0);
        for (auto &b : blocks) w.raw(b.data.data(), b.data.size());
        w.u32_(1);
        w.s32_(root);
        return w.b;
    }
};
