// Tiny 32-bit Havok 2010 packfile writer for the HKX tests (no Bethesda bytes).
#pragma once

#include <osk/types.h>

#include <cstring>
#include <vector>

struct PackBuilder {
    std::vector<u8> cls;  // __classnames__ contents
    std::vector<u8> data; // __data__ object area
    struct L { u32 src, dst; };
    struct G { u32 src, dst; };
    struct V { u32 obj, name; };
    std::vector<L> locals;
    std::vector<G> globals;
    std::vector<V> virts;

    u32 class_name(const char *n) {
        u32 sig = 0x12345678;
        cls.insert(cls.end(), (u8 *)&sig, (u8 *)&sig + 4);
        cls.push_back(9);
        u32 off = (u32)cls.size();
        cls.insert(cls.end(), n, n + std::strlen(n) + 1);
        return off;
    }
    u32 alloc(u32 size, u32 align = 16) {
        while (data.size() % align) data.push_back(0);
        u32 o = (u32)data.size();
        data.resize(data.size() + size, 0);
        return o;
    }
    void w32(u32 off, u32 v) { std::memcpy(&data[off], &v, 4); }
    void wf(u32 off, float v) { std::memcpy(&data[off], &v, 4); }
    void w16(u32 off, u16 v) { std::memcpy(&data[off], &v, 2); }
    u32 str(const char *s) {
        u32 o = alloc((u32)std::strlen(s) + 1, 2);
        std::memcpy(&data[o], s, std::strlen(s) + 1);
        return o;
    }
    void ptr_local(u32 field, u32 dst) { locals.push_back({field, dst}); }
    void ptr_global(u32 field, u32 dst) { globals.push_back({field, dst}); }
    void str_field(u32 field, const char *s) { ptr_local(field, str(s)); }
    void array(u32 field, u32 dst, u32 count) {
        if (count) ptr_local(field, dst);
        w32(field + 4, count);
        w32(field + 8, count | 0x80000000u);
    }
    u32 object(u32 size, u32 class_off) {
        u32 o = alloc(size, 16);
        virts.push_back({o, class_off});
        return o;
    }

    std::vector<u8> finish(u32 root) {
        auto pad16 = [](std::vector<u8> &v, u8 fill) { while (v.size() % 16) v.push_back(fill); };
        std::vector<u8> sec = data;
        pad16(sec, 0);
        u32 local_off = (u32)sec.size();
        for (auto &l : locals) { sec.insert(sec.end(), (u8 *)&l.src, (u8 *)&l.src + 4); sec.insert(sec.end(), (u8 *)&l.dst, (u8 *)&l.dst + 4); }
        pad16(sec, 0xFF);
        u32 global_off = (u32)sec.size();
        u32 zero = 0;
        for (auto &g : globals) {
            sec.insert(sec.end(), (u8 *)&g.src, (u8 *)&g.src + 4);
            u32 two = 2;
            sec.insert(sec.end(), (u8 *)&two, (u8 *)&two + 4);
            sec.insert(sec.end(), (u8 *)&g.dst, (u8 *)&g.dst + 4);
        }
        pad16(sec, 0xFF);
        u32 virt_off = (u32)sec.size();
        for (auto &v : virts) {
            sec.insert(sec.end(), (u8 *)&v.obj, (u8 *)&v.obj + 4);
            sec.insert(sec.end(), (u8 *)&zero, (u8 *)&zero + 4);
            sec.insert(sec.end(), (u8 *)&v.name, (u8 *)&v.name + 4);
        }
        pad16(sec, 0xFF);
        u32 end_off = (u32)sec.size();
        pad16(cls, 0xFF);

        std::vector<u8> f(64 + 3 * 48, 0);
        u32 m0 = 0x57E0E057, m1 = 0x10C0C010, ver = 8, nsec = 3, csec = 2, coff = root;
        std::memcpy(&f[0], &m0, 4);
        std::memcpy(&f[4], &m1, 4);
        std::memcpy(&f[12], &ver, 4);
        f[16] = 4; f[17] = 1; f[18] = 0; f[19] = 1;
        std::memcpy(&f[20], &nsec, 4);
        std::memcpy(&f[24], &csec, 4);
        std::memcpy(&f[28], &coff, 4);
        std::memcpy(&f[40], "hk_2010.2.0-r1", 14);
        u32 cls_start = (u32)f.size();
        u32 data_start = cls_start + (u32)cls.size();
        auto sh = [&](int i, const char *tag, u32 start, u32 l, u32 g, u32 v, u32 e) {
            u8 *h = &f[64 + i * 48];
            std::memcpy(h, tag, std::strlen(tag));
            u32 vals[7] = {start, l, g, v, e, e, e};
            std::memcpy(h + 20, vals, sizeof vals);
        };
        u32 cl = (u32)cls.size();
        sh(0, "__classnames__", cls_start, cl, cl, cl, cl);
        sh(1, "__types__", data_start, 0, 0, 0, 0);
        sh(2, "__data__", data_start, local_off, global_off, virt_off, end_off);
        f.insert(f.end(), cls.begin(), cls.end());
        f.insert(f.end(), sec.begin(), sec.end());
        return f;
    }
};
