// Skyrim Special Edition's files, made up here (no Bethesda bytes): archives of version 105, LZ4, BC7, pictures, models and
// 64-bit Havok files come out as the 2011 game's.
#include "nif_builder.h"  // first: its W
#include "hkx_pack_builder.h"

#include "oskc/bc_codec.h"
#include "oskc/bsa.h"
#include "oskc/dds.h"
#include "oskc/dds_se.h"
#include "oskc/esm_reader.h"
#include "oskc/hkx.h"
#include "oskc/lz4_frame.h"
#include "oskc/nif.h"
#include "oskc/nif_se.h"
#include "oskc/util.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace oska;

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

typedef std::vector<u8> Bytes;

static Bytes frame(const Bytes &block, bool stored) {  // one block; no checksums, no size
    W w;
    w.u32_(0x184D2204);
    w.u8_(0x60), w.u8_(0x70), w.u8_(0);
    w.u32_((u32)block.size() | (stored ? 0x80000000u : 0));
    w.raw(block.data(), block.size());
    w.u32_(0);
    return w.b;
}

static void lz4() {
    // 3 letters, then 20 from 3 back (overlapping), then "end"
    const Bytes block = {0x3F, 'a', 'b', 'c', 3, 0, 1, 0x30, 'e', 'n', 'd'};
    const std::string want = "abcabcabcabcabcabcabcabend";
    Bytes out;
    std::string err;
    CHECK(want.size() == 26);
    CHECK(!lz4_frame(block.data(), block.size(), 26, out, &err));  // no frame
    const Bytes f = frame(block, false);
    CHECK(lz4_frame(f.data(), f.size(), 26, out, &err) && std::string(out.begin(), out.end()) == want);
    CHECK(!lz4_frame(f.data(), f.size(), 25, out, &err) && !lz4_frame(f.data(), f.size(), 27, out, &err));
    for (size_t n = 0; n < f.size() - 4; n++) CHECK(!lz4_frame(f.data(), n, 26, out, &err));  // cut short
    Bytes back = block;
    back[4] = 4;  // reaches back before the beginning
    const Bytes g = frame(back, false);
    CHECK(!lz4_frame(g.data(), g.size(), 26, out, &err));
    const Bytes text(want.begin(), want.end()), s = frame(text, true);
    CHECK(lz4_frame(s.data(), s.size(), 26, out, &err) && out == text);
}

static void bc7() {
    // mode 6: one colour, 129 64+1.. : 7 bits an end and channel, then a bit for each end, then the indices
    Bytes b(16, 0);
    size_t at = 0;
    auto put = [&](u32 v, u32 n) { for (u32 i = 0; i < n; i++, at++) b[at / 8] = (u8)(b[at / 8] | ((v >> i) & 1) << (at % 8)); };
    put(1 << 6, 7);
    for (u32 v : {64u, 64u, 10u, 20u, 0u, 127u, 127u, 127u}) put(v, 7);
    put(1, 1), put(1, 1);
    put(0, 3), put(15, 4);  // the first pixel's index has a bit less
    u8 p[16][4];
    bc7_decode_block(b.data(), p);
    CHECK(p[0][0] == 129 && p[0][1] == 21 && p[0][2] == 1 && p[0][3] == 255);
    CHECK(p[1][0] == 129 && p[1][1] == 41 && p[1][2] == 255 && p[1][3] == 255);
    CHECK(!std::memcmp(p[2], p[0], 4));
    // every mode: 65536 blocks of noise, checked once against another decoder (Pillow's)
    u64 h = 0xCBF29CE484222325ull, r = 0x9E3779B97F4A7C15ull;
    for (u32 i = 0; i < 65536; i++) {
        for (u8 &x : b) r ^= r << 13, r ^= r >> 7, r ^= r << 17, x = (u8)(r >> 32);
        b[0] = (u8)((b[0] | 1) << (i & 7));
        bc7_decode_block(b.data(), p);
        for (const u8 *q = p[0]; q < p[0] + 64; q++) h = (h ^ *q) * 0x100000001B3ull;
    }
    CHECK(h == 0x60C824477C7DAD5Bull);
}

static Bytes dds(u32 w, u32 h, u32 mips, const char *fourcc, u32 dxgi, const Bytes &data) {
    Bytes d(128, 0);
    auto put = [&](size_t at, u32 v) { std::memcpy(&d[at], &v, 4); };
    std::memcpy(&d[0], "DDS ", 4);
    put(4, 124), put(8, 0xA1007), put(12, h), put(16, w), put(20, (w + 3) / 4 * ((h + 3) / 4) * 16), put(28, mips);
    put(76, 32), put(80, 4), std::memcpy(&d[84], fourcc, 4), put(108, 0x1000);
    if (dxgi) for (u32 v : {dxgi, 3u, 0u, 1u, 0u}) d.insert(d.end(), (u8 *)&v, (u8 *)&v + 4);
    d.insert(d.end(), data.begin(), data.end());
    return d;
}

static void pictures() {
    Bytes out;
    std::string err;
    DdsImage im;
    // DXT5 without a see-through pixel: the same picture as DXT1, also where the first colour is the smaller one
    const u16 c0 = 0x1234, c1 = 0xF81F;
    const u32 idx = 0xE4E4E4E4u;
    Bytes block = {255, 255, 0, 0, 0, 0, 0, 0};
    block.insert(block.end(), (u8 *)&c0, (u8 *)&c0 + 2), block.insert(block.end(), (u8 *)&c1, (u8 *)&c1 + 2), block.insert(block.end(), (u8 *)&idx, (u8 *)&idx + 4);
    Bytes in = dds(4, 4, 1, "DXT5", 0, block);
    CHECK(!dds_is_se(in.data(), in.size(), false) && dds_is_se(in.data(), in.size(), true));
    CHECK(dds_from_se("textures/a.dds", in, out, err) && dds_parse(out.data(), out.size(), im, err));
    CHECK(im.format == DdsFormat::BC1 && out.size() == 128 + 8);
    u8 p[16][4], q[16][4];
    bc_decode_block(3, block.data(), p), bc_decode_block(1, out.data() + 128, q);
    CHECK(!std::memcmp(p, q, 64));
    block[1] = 0, block[2] = 1;  // one pixel is
    in = dds(4, 4, 1, "DXT5", 0, block);
    CHECK(dds_from_se("textures/a.dds", in, out, err) && out == in);
    // BC7: DXT1 for an opaque one, and a face's tint goes down to 256
    Bytes white(16, 0xFF);
    white[0] = 0x40 | 0x80;
    size_t n = 0;
    for (u32 s = 512; s; s /= 2) n += (size_t)std::max(1u, (s + 3) / 4) * std::max(1u, (s + 3) / 4);
    Bytes data;
    for (size_t i = 0; i < n; i++) data.insert(data.end(), white.begin(), white.end());
    in = dds(512, 512, 10, "DX10", 98, data);
    CHECK(dds_is_se(in.data(), in.size(), false));
    CHECK(dds_from_se("textures/x.dds", in, out, err) && dds_parse(out.data(), out.size(), im, err));
    CHECK(im.format == DdsFormat::BC1 && im.width == 512 && im.mip_count == 10 && out.size() == 128 + n * 8);
    CHECK(dds_from_se("textures/actors/character/facegendata/facetint/skyrim.esm/0001.dds", in, out, err) && dds_parse(out.data(), out.size(), im, err));
    CHECK(im.width == 256 && im.mip_count == 9);
    in.resize(in.size() - 1);
    CHECK(!dds_from_se("textures/x.dds", in, out, err));
}

static u16 half(f32 v) {  // of plain numbers
    u32 u;
    std::memcpy(&u, &v, 4);
    return v == 0 ? 0 : (u16)((u >> 16 & 0x8000) | (((u >> 23 & 255) - 112) << 10) | (u >> 13 & 1023));
}

// A square of 4 vertices and 2 triangles under a node, with a road's shader.
static Bytes model(bool alpha, u32 particles) {
    NifBuilder nb;
    const f32 zero[3] = {0, 0, 0};
    W node, s, sh, set, al;
    nb.av(node, "Root", zero, 1.f);
    node.u32_(1), node.s32_(1), node.u32_(0);
    nb.add("BSFadeNode", node);
    nb.av(s, "Obj-LargeRef", zero, 1.f);
    for (f32 v : {5.f, 5.f, 0.f, 8.f}) s.f(v);
    s.s32_(-1), s.s32_(2), s.s32_(alpha ? 4 : -1);
    const u32 size = 28;  // place, uv, normal, tangent, colour... 16 + 4 + 4 + 4
    s.u64_((u64)(size / 4) | (u64)(1 | 2 | 8 | 16) << 44);
    s.u16_(2), s.u16_(4), s.u32_(4 * size + 12);
    for (int i = 0; i < 4; i++) {
        s.f((f32)(i & 1) * 10), s.f((f32)(i >> 1) * 10), s.f(0), s.f(0);
        s.u16_(half((f32)(i & 1))), s.u16_(half((f32)(i >> 1) * 0.5f));
        for (int k : {127, 127, 255, 255}) s.u8_((u8)k);  // normal up, bitangent y 1
        for (int k : {255, 127, 127, 127}) s.u8_((u8)k);
    }
    for (int k : {0, 1, 2, 1, 3, 2}) s.u16_((u16)k);
    s.u32_(particles ? 4 * 6 + 2 * 3 : 0);  // counted in 2 bytes
    if (particles) for (int i = 0; i < 4 * 12 + 2 * 6; i++) s.u8_(9);
    s.b.resize(s.b.size());
    nb.add("BSTriShape", s);
    sh.u32_(0);
    nb.net(sh, "");
    sh.u32_(0x8E400301), sh.u32_(0x8020);  // a decal without depth
    for (f32 v : {0.f, 0.f, 1.f, 1.f}) sh.f(v);
    sh.s32_(3);
    for (f32 v : {0.f, 0.f, 0.f, 1.f}) sh.f(v);
    sh.u32_(3);
    for (f32 v : {1.f, 0.f, 30.f, 1.f, 1.f, 1.f, 1.f, 0.3f, 2.f}) sh.f(v);
    nb.add("BSLightingShaderProperty", sh);
    set.u32_(9);
    set.sized("Data\\Textures\\Landscape\\Dirt02.dds");
    for (int i = 0; i < 8; i++) set.sized("");
    nb.add("BSShaderTextureSet", set);
    if (alpha) nb.net(al, ""), al.u16_(0x12ED), al.u8_(0), nb.add("NiAlphaProperty", al);
    Bytes f = nb.finish(0);
    f[38 + 1 + 13] = 100;
    return f;
}

static void models() {
    for (int k = 0; k < 4; k++) {
        const Bytes in = model(k & 1, k & 2);
        Bytes out;
        std::string err;
        CHECK(nif_is_se(in.data(), in.size()));
        if (!nif_from_se(in, out, err)) std::fprintf(stderr, "%s\n", err.c_str());
        CHECK(!out.empty() && !nif_is_se(out.data(), out.size()));
        NifFile n;
        CHECK(nif_parse(out.data(), out.size(), NifParseOptions(), n, err) && n.geoms.size() == 1);
        CHECK(n.stats.size_mismatch_types.empty());
        const NifGeom &g = n.geoms[0];
        CHECK(g.name == "Obj" && g.block_type == "NiTriShape" && g.pos.size() == 12 && g.tris.size() == 6);
        CHECK(g.pos[9] == 10 && g.pos[10] == 10 && g.uv[6] == 1 && g.uv[7] == 0.5f);
        CHECK(g.nrm[2] > 0.99f && std::fabs(g.nrm[0]) < 0.01f && g.tan[0] > 0.99f && g.bitan[1] > 0.99f);
        // the shine of 2011: none on this ground; a decal writes depth unless it blends
        CHECK(!(g.mat.flags1 & SLSF1_SPECULAR) && (g.mat.flags2 & SLSF2_ZBUFFER_WRITE) == (k & 1 ? 0u : 1u));
        for (size_t cut = 0; cut < in.size(); cut += 7) {  // cut short: an error or a model, no crash
            const Bytes part(in.begin(), in.begin() + (long)cut);
            Bytes o2;
            const bool ok = nif_is_se(part.data(), part.size()) && nif_from_se(part, o2, err);
            CHECK(ok == !o2.empty() && (!ok || cut + 8 >= in.size()));  // (the list of roots behind the blocks isn't looked at)
        }
    }
}

static void archives() {
    const std::string text = "hello hello hello";
    struct F { std::string dir, name; Bytes data; bool packed; };
    Bytes block = {255, 255, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
    std::vector<F> files = {{"scripts", "a.txt", Bytes(text.begin(), text.end()), true}, {"textures", "b.dds", dds(4, 4, 1, "DXT5", 0, block), true},
                            {"meshes", "c.nif", model(false, 0), false}};
    W w;
    size_t names = 0, dirs = 0;
    for (const F &f : files) names += f.name.size() + 1, dirs += f.dir.size() + 1;
    w.u32_(OSK_FOURCC('B', 'S', 'A', 0)), w.u32_(105), w.u32_(36), w.u32_(1 | 2 | 4 | 0x100), w.u32_(3), w.u32_(3), w.u32_((u32)dirs), w.u32_((u32)names), w.u32_(0);
    const size_t recs = 36 + 3 * 24;
    size_t at = recs, data = recs + dirs + 3 + 3 * 16 + names;
    for (const F &f : files) {
        w.u64_(0), w.u32_(1), w.u32_(0), w.u64_(at + names);
        at += 1 + f.dir.size() + 1 + 16;
    }
    W body;
    for (const F &f : files) {
        const std::string whole = f.dir + "\\" + f.name;
        const size_t from = body.size();
        body.u8_((u8)whole.size()), body.str(whole);
        if (f.packed) body.u32_((u32)f.data.size());
        const Bytes x = f.packed ? frame(f.data, true) : f.data;
        body.raw(x.data(), x.size());
        w.u8_((u8)(f.dir.size() + 1)), w.str(f.dir), w.u8_(0);
        w.u64_(0), w.u32_((u32)(body.size() - from) | (f.packed ? 0 : 0x40000000u)), w.u32_((u32)(data + from));
    }
    for (const F &f : files) w.str(f.name), w.u8_(0);
    CHECK(w.size() == data);
    w.raw(body.b.data(), body.size());
    BsaArchive a;
    if (!a.open_memory(w.b)) std::fprintf(stderr, "%s\n", a.error().c_str());
    CHECK(a.files().size() == 3 && a.version() == 105);
    for (const F &f : files) {
        const BsaFile *e = a.find(f.dir + "/" + f.name);
        Bytes out;
        std::string err;
        CHECK(e && a.extract(*e, out, &err, true) && out == f.data);
        CHECK(a.extract(*e, out, &err));
        if (f.name == "a.txt") CHECK(out == f.data);
        if (f.name == "b.dds") CHECK(out.size() == 128 + 8);
        if (f.name == "c.nif") CHECK(!nif_is_se(out.data(), out.size()));
    }
    Bytes cut = w.b;
    cut.resize(recs + 5);
    BsaArchive b;
    CHECK(!b.open_memory(cut));
}

static void havok() {
    PackBuilder P;
    const u32 cls = P.class_name("hkaSkeleton");
    const u32 o = P.object(16 + 8 + 5 * 16, cls), parents = P.alloc(4), bones = P.alloc(32), pose = P.alloc(96);
    auto array = [&](u32 field, u32 dst, u32 n) { P.ptr_local(field, dst), P.w32(field + 8, n), P.w32(field + 12, n | 0x80000000u); };
    P.str_field(o + 16, "Skel");
    P.w16(parents, 0xFFFF), P.w16(parents + 2, 0);
    P.str_field(bones, "Root"), P.str_field(bones + 16, "Tail");
    P.wf(pose + 48, 3.f), P.wf(pose + 48 + 28, 1.f);
    array(o + 24, parents, 2), array(o + 40, bones, 2), array(o + 56, pose, 2);
    Bytes f = P.finish(o);
    f[16] = 8;
    oskanim::HkxPack pk;
    std::string err;
    CHECK(pk.parse(f, &err) && pk.ptr_size() == 8 && pk.refobj_size() == 16);
    std::vector<oskanim::HkxSkeleton> sk;
    CHECK(oskanim::hkx_read_skeletons(pk, sk, &err) && sk.size() == 1);
    CHECK(sk[0].name == "Skel" && sk[0].bones == (std::vector<std::string>{"Root", "Tail"}) && sk[0].parents[0] == -1 && sk[0].ref_pose[1].t[0] == 3.f);
}

static Bytes record(const char *type, u32 flags, u32 id, const Bytes &body, u16 form_version) {
    W w;
    w.raw(type, 4), w.u32_((u32)body.size()), w.u32_(flags), w.u32_(id), w.u32_(0);
    w.u8_((u8)form_version), w.u8_(0), w.u8_(0), w.u8_(0);
    w.raw(body.data(), body.size());
    return w.b;
}
static Bytes sub(const char *type, const Bytes &d) {
    W w;
    w.raw(type, 4), w.u8_((u8)d.size()), w.u8_((u8)(d.size() >> 8));
    w.raw(d.data(), d.size());
    return w.b;
}
static Bytes group(u32 label, u32 kind, const Bytes &in) {
    W w;
    w.raw("GRUP", 4), w.u32_(24 + (u32)in.size()), w.u32_(label), w.u32_(kind), w.u32_(0), w.u32_(0);
    w.raw(in.data(), in.size());
    return w.b;
}
static Bytes operator+(Bytes a, const Bytes &b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// The Special Edition's own plugins: what they add is passed over, by its numbers; nothing in a plugin of 2011 is.
// Grass as dense as in 2011, and only in the edition that changed it.
static void grass() {
    using namespace osk::esm;
    Bytes data(32, 0);
    data[0] = 64;
    data[2] = 90;
    const Bytes gnam = sub("GNAM", Bytes{0x49, 0x87, 4, 0});
    for (const u16 v : {(u16)43, (u16)44}) {
        const Bytes sky = record("TES4", 1, 0, Bytes(), v) + record("GRAS", 0, 0x0135be, sub("DATA", data), v) +
                          record("LTEX", 0, 0x004bce, gnam, v);
        const std::string master = "Skyrim.esm", update = "Update.esm";
        const Bytes masters = sub("MAST", Bytes(master.c_str(), master.c_str() + master.size() + 1)) + sub("MAST", Bytes(update.c_str(), update.c_str() + update.size() + 1));
        const Bytes dawn = record("TES4", 1, 0, masters, v) + record("LTEX", 0, 2u << 24 | 0x004bce, gnam, v);
        LoadOrder lo;
        std::string err;
        CHECK(lo.add_bytes(master, sky, &err) && lo.add_bytes(update, record("TES4", 1, 0, Bytes(), v), &err) && lo.add_bytes("Dawnguard.esm", dawn, &err) && lo.build(&err));
        RecordData d;
        CHECK(lo.read(*lo.winner(0x0135be), d) && d.find(tag("DATA"))->data[0] == (v == 44 ? 29 : 64) && d.find(tag("DATA"))->data[2] == 90);
        CHECK(lo.read(*lo.winner(0x004bce), d) && d.find(tag("GNAM")));
        CHECK(lo.read(*lo.winner(2u << 24 | 0x004bce), d) && !d.find(tag("GNAM")) == (v == 44));
    }
}

// The sky and the light of 2011 where this edition has its own; a weather it left alone, or one of 2011, stays as it is.
static void weather() {
    using namespace osk::esm;
    const std::string master = "Skyrim.esm";
    for (const u16 v : {(u16)43, (u16)44}) {
        const Bytes colours = sub("NAM0", Bytes(272, 7)) + sub("FNAM", Bytes(32, 0)), light = sub("HNAM", Bytes(36, 0)) + sub("CNAM", Bytes(12, 0));
        LoadOrder lo;
        std::string err;
        CHECK(lo.add_bytes(master, record("TES4", 1, 0, Bytes(), v) + record("WTHR", 0, 0x00081a, colours, v) + record("WTHR", 0, 0xfffff0, colours, v) + record("IMGS", 0, 0x012f84, light, v), &err) && lo.build(&err));
        RecordData d;
        float fog[4];
        CHECK(lo.read(*lo.winner(0x00081a), d));
        std::memcpy(fog, d.find(tag("FNAM"))->data, sizeof fog);
        CHECK(fog[0] == (v == 44 ? 1200.0f : 0.0f) && fog[1] == 0.0f && fog[2] == fog[0]);
        CHECK(lo.read(*lo.winner(0xfffff0), d) && Bytes(d.find(tag("NAM0"))->data, d.find(tag("NAM0"))->data + 272) == Bytes(272, 7));
        float set[3];
        CHECK(lo.read(*lo.winner(0x012f84), d));
        std::memcpy(set, d.find(tag("CNAM"))->data, sizeof set);
        CHECK(v == 44 ? set[0] == 1.65f && set[1] == 1.12f && set[2] == 1.37f : !set[0] && !set[2]);
    }
}

static void plugins() {
    using namespace osk::esm;
    const std::string sky = "Skyrim.esm";
    const Bytes master = sub("MAST", Bytes(sky.c_str(), sky.c_str() + sky.size() + 1)), none;
    const u32 own = 1u << 24, cell = 0x3C, room = own | 0x2fd0, new_plant = own | 0x1500;
    for (const u16 v : {(u16)43, (u16)44})
        for (const char *name : {"Update.esm", "Other.esm"}) {
            const Bytes skyrim = record("TES4", 1, 0, none, 40) + record("CELL", 0, cell, none, 40) + record("WATR", 0, 0x18, none, 40) +
                                 record("TXST", 0, 0x891, none, 40) + record("STAT", 0, 0x2ca0, none, 40);
            const Bytes in_old = record("REFR", 0, new_plant, none, v) + record("REFR", 0, own | 0x327f, none, v) + record("NAVM", 0, own | 0x2f6e, none, v) +
                                 record("REFR", 0, 0x1500, none, v) + record("REFR", 0, own | 0x9de, none, v);
            const Bytes in_new = record("NAVM", 0, own | 0x2fe0, none, v);
            const Bytes update = record("TES4", 1, 0, master, v) + record("CELL", 0, cell, none, v) + group(cell, 6, in_old) + record("CELL", 0, room, none, v) +
                                 group(room, 6, in_new) + record("WATR", 0, own | 0x1234, none, v) + record("TXST", 0, own | 0x2ca0, none, v) +
                                 record("TXST", 0, own | 0x2e33, none, v) + record("KYWD", 0, own | 0x2ed9, none, v) + record("QUST", 0, own | 0x2f1c, none, v);
            LoadOrder lo;
            std::string err;
            CHECK(lo.add_bytes(sky, skyrim, &err) && lo.add_bytes(name, update, &err) && lo.build(&err));
            const bool se = v == 44 && !std::strcmp(name, "Update.esm");
            CHECK(lo.plugins()[1]->special_edition == se && !lo.plugins()[0]->special_edition);
            for (const u32 gone : {new_plant, room, own | 0x2fe0, own | 0x1234, own | 0x2ca0, own | 0x2f1c}) CHECK((lo.winner(gone) != nullptr) == !se);
            for (const u32 stays : {own | 0x327f, own | 0x2f6e, own | 0x9de, own | 0x2e33, own | 0x2ed9, 0x1500u, 0x2ca0u, 0x891u, cell}) CHECK(lo.winner(stays));
            CHECK(lo.resolve(1, own | 0x2ca0) == (se ? 0x891 : own | 0x2ca0) && lo.resolve(1, own | 0x1234) == (se ? 0x18 : own | 0x1234));
            CHECK(lo.resolve(1, 0x2ca0) == 0x2ca0 && lo.resolve(0, 0x2ca0) == 0x2ca0 && lo.winner(0x891)->plugin == 0);
        }
}

int main() {
    plugins();
    grass();
    weather();
    lz4();
    bc7();
    pictures();
    models();
    archives();
    havok();
    std::puts("oskc_se_test: ok");
    return 0;
}
