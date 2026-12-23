// Damaged files: saves, settings, .osk paks and what is in them, spoiled the way a bad card or an interrupted copy does
// (damage.h). The files are built here. Each must be refused or read without a fault: a crash, a read outside the buffer
// (host-asan) or an endless loop (the test's time limit) fails. More rounds: OSK_FUZZ_TIMES=50 build/host-asan/tests/test_damaged_files.
// Scripts have the same test in script_vm_test.cpp.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "asset_mock_gpu.h"
#include "damage.h"

extern "C" {
#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"
#include "game/collision.h"
#include "game/settings.h"
#include "save/save.h"
}
#include "game/rec_check.h"
#include <osk/records_quest.h>

typedef std::vector<u8> Bytes;

static void write_file(const std::string &path, const Bytes &b) {
    FILE *f = std::fopen(path.c_str(), "wb");
    CHECK(f && std::fwrite(b.data(), 1, b.size(), f) == b.size());
    if (f) std::fclose(f);
}
static Bytes tight(const Bytes &b) { return Bytes(b.begin(), b.end()); } // no room behind it: reads past the end are seen

// ---- saves: every change is found by the checksums
static Bytes make_save() {
    Bytes buf(16384);
    OskSaveWriter w;
    osk_save_writer_init(&w, buf.data(), (u32)buf.size());
    for (u32 i = 0; i < 6; i++) {
        Bytes p(37 + 700 * i);
        for (u32 k = 0; k < p.size(); k++) p[k] = (u8)(k * 31 + i);
        osk_save_put(&w, OSK_FOURCC('C', 'H', 'K', '0' + i), 1 + i, p.data(), (u32)p.size());
    }
    OskSaveMeta m{};
    m.label = "Whiterun";
    m.name = "Somebody";
    m.save_index = 3;
    const u32 n = osk_save_finish(&w, &m);
    CHECK(n > 0);
    buf.resize(n);
    return buf;
}
static void test_saves(const std::string &dir) {
    const Bytes good = make_save();
    const std::string path = dir + "/slot1.oss";
    Bytes read(1 << 16);
    u32 same = 0;
    const u32 rounds = fuzz_rounds(20000);
    for (u32 seed = 1; seed <= rounds; seed++) {
        Bytes b = good;
        Damage(seed).apply(b);
        if (b == good) { same++; continue; }
        const Bytes t = tight(b);
        OskSaveImage img;
        CHECK(osk_save_parse(t.data(), (u32)t.size(), &img) != OSK_OK);
        if (seed % 40) continue; // the file functions too, now and then
        write_file(path, b);
        OskSaveHeader h;
        CHECK(osk_save_read_file(path.c_str(), read.data(), (u32)read.size()) < 0);
        osk_save_read_header(path.c_str(), &h); // (says no more than that the header is good)
        write_file(path + ".bak", good); // the whole one beside it is read instead
        CHECK_EQ(osk_save_read_file(path.c_str(), read.data(), (u32)read.size()), (s64)good.size());
        std::remove((path + ".bak").c_str());
    }
    CHECK(same < rounds / 2);
    std::remove(path.c_str());
}

// ---- Skyrim.ini / SkyrimPrefs.ini
static void test_settings(const std::string &dir) {
    const std::string text = "[Display]\r\nfDefaultFOV=75.0000\r\nfGamma=1.0\r\n; a remark\r\n[General]\r\nsLanguage=ENGLISH\r\n"
                             "uGridsToLoad=5\r\n[Controls]\r\nfMouseHeadingSensitivity=0.0125\r\nbInvertYValues=0\r\n[Audio]\r\n"
                             "fVal0=1.0\r\nuID0=466532\r\n[Interface]\r\nbDialogueSubtitles=1\r\nbGeneralSubtitles=1\r\n[SaveGame]\r\nfAutosaveEveryXMins=15.0\r\n";
    const Bytes good(text.begin(), text.end());
    const std::string path = dir + "/Skyrim.ini";
    for (u32 seed = 1, n = fuzz_rounds(20000); seed <= n; seed++) {
        Bytes b = good;
        Damage d(seed);
        d.apply(b);
        if (seed % 3 == 0) { // a line without an end, a key without a value
            const u32 at = d.below((u32)b.size() + 1);
            b.insert(b.begin() + at, 1 + d.below(3000), (u8)"=[];\n9-e."[d.below(9)]);
        }
        const Bytes t = tight(b);
        OskGameSettings gs;
        std::memset(&gs, 0, sizeof gs);
        OskIniOverrides ini;
        osk_ini_defaults(&ini);
        osk_settings_parse_ini_buffer(&gs, &ini, (const char *)t.data(), t.size());
        if (seed % 40 == 0) {
            write_file(path, b);
            osk_settings_load_ini(&gs, &ini, path.c_str());
        }
    }
    std::remove(path.c_str());
}

// ---- paks
struct PakItem { u64 key; u16 type; Bytes data; };
static Bytes make_pak(std::vector<PakItem> v) {
    std::sort(v.begin(), v.end(), [](const PakItem &a, const PakItem &b) { return a.key < b.key; });
    Bytes b(sizeof(OskPakHeader));
    std::vector<OskPakEntry> toc;
    for (const PakItem &i : v) {
        while (b.size() % OSK_PAK_DATA_ALIGN) b.push_back(0);
        OskPakEntry e{};
        e.key = i.key, e.offset = b.size(), e.size = e.raw_size = (u32)i.data.size(), e.type = i.type, e.name_offset = 0xFFFFFFFFu;
        b.insert(b.end(), i.data.begin(), i.data.end());
        toc.push_back(e);
    }
    while (b.size() % OSK_PAK_DATA_ALIGN) b.push_back(0);
    OskPakHeader h{};
    h.magic = OSK_PAK_MAGIC, h.version = OSK_PAK_VERSION, h.header_size = sizeof h, h.entry_count = (u32)toc.size(), h.toc_offset = b.size();
    std::memcpy(b.data(), &h, sizeof h);
    b.insert(b.end(), (const u8 *)toc.data(), (const u8 *)(toc.data() + toc.size()));
    return b;
}
static void test_pak_file(const std::string &dir) {
    std::vector<PakItem> items;
    for (u32 i = 0; i < 40; i++) items.push_back({0x1000ull + i * 977, OSK_ASSET_RAW, Bytes(1 + i * 13, (u8)i)});
    const Bytes good = make_pak(items);
    const std::string path = dir + "/test.osk";
    write_file(path, good);
    OskPak *p = osk_pak_mount(path.c_str());
    CHECK(p && osk_pak_entry_count(p) == 40);
    osk_pak_unmount(p);
    u32 refused = 0;
    const u32 rounds = fuzz_rounds(3000);
    for (u32 seed = 1; seed <= rounds; seed++) {
        Bytes b = good;
        Damage d(seed);
        if (seed % 2) d.apply(b);
        else { // the table of contents and the header: numbers that wrap around on the way to an address
            static const u64 odd[] = {~0ull, ~0ull - 1279, 1ull << 63, 1ull << 32, 0x08000000ull, 0xFFFFFFFFull, 0x80000000ull, 1};
            OskPakHeader h;
            std::memcpy(&h, b.data(), sizeof h);
            const u64 v = odd[d.below(8)] - (d.below(2) ? 0 : d.below(4096));
            u8 *toc = b.data() + h.toc_offset + d.below(40) * sizeof(OskPakEntry);
            if (d.below(3) == 0) h.toc_offset = v;
            else if (d.below(2)) h.entry_count = (u32)v;
            else std::memcpy(toc + (d.below(2) ? offsetof(OskPakEntry, offset) : offsetof(OskPakEntry, key)), &v, 8);
            if (d.below(3) == 0) h.toc_offset = v, h.entry_count = (u32)odd[4 + d.below(4)];
            std::memcpy(b.data(), &h, sizeof h);
        }
        write_file(path, b);
        p = osk_pak_mount(path.c_str());
        if (!p) { refused++; continue; }
        for (u32 i = 0; i < osk_pak_entry_count(p); i++) {
            const OskPakEntry *e = &osk_pak_entries(p)[i];
            CHECK(e->offset + e->size <= b.size());
            CHECK(osk_pak_find(p, e->key) == e);
            Bytes x(e->size);
            osk_pak_read_sync(p, e, 0, x.data(), e->size);
        }
        osk_pak_unmount(p);
    }
    CHECK(refused > rounds / 10);
    std::remove(path.c_str());
}

// ---- record tables: every list of every row can be walked
static void test_records() {
    const u32 rows = 24, nlist = 4096;
    OskRecTableHeader h{};
    h.magic = OSK_RECORDS_MAGIC, h.version = OSK_RECORDS_VERSION, h.rec_type = OSK_FOURCC('Q', 'U', 'S', 'T'), h.count = rows;
    h.row_size = sizeof(OskRecQust), h.keys_offset = sizeof h, h.rows_offset = h.keys_offset + rows * 4;
    h.lists_offset = h.rows_offset + rows * h.row_size, h.lists_count = nlist;
    Bytes good(h.lists_offset + nlist * 4);
    std::memcpy(good.data(), &h, sizeof h);
    static const u32 words[6] = {4, 4, 8, 2, 16, 1};
    Damage fill(99);
    for (u32 r = 0; r < rows; r++) {
        OskRecQust q{};
        OskRecList *l = &q.stages;
        for (u32 k = 0; k < 6; k++) {
            l[k].count = fill.below(9);
            l[k].first = fill.below(nlist / words[k] - 8);
        }
        const u32 key = 100 + r;
        std::memcpy(&good[h.keys_offset + r * 4], &key, 4);
        std::memcpy(&good[h.rows_offset + r * h.row_size], &q, sizeof q);
    }
    Bytes same = good;
    CHECK(osk_rec_table_check(same.data(), (u32)same.size()) && same == good); // a sound one is left as it is
    u32 refused = 0, walked = 0;
    volatile u32 sum = 0;
    const u32 rounds = fuzz_rounds(20000);
    for (u32 seed = 1; seed <= rounds; seed++) {
        Bytes b = good;
        Damage(seed).apply(b);
        Bytes t = tight(b);
        if (!osk_rec_table_check(t.data(), (u32)t.size())) { refused++; continue; }
        const OskRecTableHeader *th = (const OskRecTableHeader *)t.data();
        if (th->rec_type != h.rec_type || th->row_size != sizeof(OskRecQust)) continue; // (its readers ask for both)
        for (u32 r = 0; r < rows; r++) {
            const OskRecQust *q = (const OskRecQust *)osk_rec_find(t.data(), 100 + r);
            if (!q) continue;
            const OskRecList *l = &q->stages;
            for (u32 k = 0; k < 6; k++) {
                const u32 *e = osk_rec_list(t.data(), l[k], words[k]);
                for (u32 i = 0; i < l[k].count * words[k]; i++) sum = sum + e[i];
            }
            walked++;
        }
    }
    CHECK(refused && walked > rounds);
    // texts: the last one must end
    OskRecTableHeader p{};
    p.magic = OSK_RECORDS_MAGIC, p.version = OSK_RECORDS_VERSION, p.rec_type = OSK_FOURCC('S', 'T', 'R', 'P'), p.count = 12, p.row_size = 1, p.rows_offset = sizeof p;
    Bytes pool(sizeof p + 12);
    std::memcpy(pool.data(), &p, sizeof p), std::memcpy(&pool[sizeof p], "\0Whiterun\0ab", 12);
    CHECK(!osk_rec_table_check(pool.data(), (u32)pool.size()));
    pool[sizeof p + 11] = 0;
    CHECK(osk_rec_table_check(pool.data(), (u32)pool.size()));
}

// ---- collision shapes: rays through what the check lets through
static void test_collision() {
    std::vector<f32> v;
    std::vector<u16> ix;
    for (u32 y = 0; y < 9; y++)
        for (u32 x = 0; x < 9; x++) v.insert(v.end(), {(f32)x * 40.f, (f32)y * 40.f, (f32)((x * 7 + y * 5) % 11) * 6.f});
    for (u16 y = 0; y < 8; y++)
        for (u16 x = 0; x < 8; x++) {
            const u16 a = (u16)(y * 9 + x);
            for (u16 i : {a, (u16)(a + 1), (u16)(a + 9), (u16)(a + 1), (u16)(a + 10), (u16)(a + 9)}) ix.push_back(i);
        }
    const u32 nv = (u32)v.size() / 3, nt = (u32)ix.size() / 3;
    Bytes mem(osk_colshape_size(nv, nt)), scratch(osk_colshape_scratch_size(nt));
    const OskColShape *s = osk_colshape_build(mem.data(), mem.size(), v.data(), nv, ix.data(), nt, scratch.data(), scratch.size());
    CHECK(s);
    if (!s) return;
    const Bytes good(mem.begin(), mem.begin() + s->index_offset + nt * 6);
    CHECK(osk_colshape_ok((const OskColShape *)good.data(), (u32)good.size()));
    OskCollisionConfig cfg = {4, 16, 64};
    Bytes wm(osk_collision_world_size(&cfg));
    u32 refused = 0, hits = 0;
    const u32 rounds = fuzz_rounds(10000);
    for (u32 seed = 1; seed <= rounds; seed++) {
        Bytes b = good;
        Damage d(seed);
        d.apply(b);
        const Bytes t = tight(b);
        const OskColShape *c = (const OskColShape *)t.data();
        if (!osk_colshape_ok(c, (u32)t.size())) { refused++; continue; }
        OskCollisionWorld *w = osk_collision_world_init(wm.data(), wm.size(), &cfg);
        const f32 at[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        if (!osk_collision_add_instance(w, c, at, 1, 7)) continue;
        for (u32 r = 0; r < 8; r++) {
            const f32 o[3] = {(f32)d.below(320), (f32)d.below(320), 500.f}, down[3] = {0, 0, -1};
            OskRayHit hit;
            hits += osk_collision_raycast(w, o, down, 1000.f, &hit) != 0;
        }
    }
    CHECK(refused > rounds / 10 && hits > rounds);
    // somebody whose place came out of a damaged file: the search ends
    OskCollisionWorld *w = osk_collision_world_init(wm.data(), wm.size(), &cfg);
    const f32 at[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    CHECK(osk_collision_add_instance(w, (const OskColShape *)good.data(), at, 1, 7));
    for (f32 far : {3.7e20f, -3.7e20f, 1e12f, NAN, INFINITY}) {
        const f32 o[3] = {far, 100.f, 500.f}, p[3] = {100.f, far, far}, down[3] = {0, 0, -1};
        OskRayHit hit;
        osk_collision_raycast(w, o, down, 1000.f, &hit);
        osk_collision_raycast(w, p, down, 1000.f, &hit);
    }
}

// ---- meshes, textures and terrain through the resource manager and its IO thread
static void test_resources(const std::string &dir) {
    std::vector<PakItem> items;
    const u32 n = 24;
    const u64 layers[4][5] = {};
    for (u32 i = 0; i < n; i++) {
        items.push_back({osk_path_key(("textures/" + std::to_string(i) + ".dds").c_str()), OSK_ASSET_TEXTURE, make_texture(32, 32)});
        items.push_back({osk_path_key(("meshes/" + std::to_string(i) + ".nif").c_str()), OSK_ASSET_MESH,
                         make_mesh({{osk_path_key(("textures/" + std::to_string(i) + ".dds").c_str())}, {}, {}}, 600, 300.f)});
        items.push_back({osk_synth_key(OSK_ASSET_TERRAIN, 0x3C, i, 0), OSK_ASSET_TERRAIN, make_terrain(0x3C, (s32)i, 0, layers)});
    }
    const std::string path = dir + "/res.osk";
    u32 ready = 0, failed = 0;
    for (u32 seed = 1, rounds = fuzz_rounds(60); seed <= rounds; seed++) {
        std::vector<PakItem> v = items;
        for (u32 i = 0; i < v.size(); i++) {
            Damage d(seed * 1000 + i);
            const size_t size = v[i].data.size();
            if (i % 4) d.apply(v[i].data);
            v[i].data.resize(size); // (cut off: zeros)
        }
        write_file(path, make_pak(v));
        OskPak *pak = osk_pak_mount(path.c_str());
        CHECK(pak);
        if (!pak) return;
        OskStreamConfig sc;
        osk_stream_default_config(&sc);
        CHECK_EQ(osk_stream_init(&sc), OSK_OK);
        MockGpu gpu;
        OskResConfig rc;
        osk_res_default_config(&rc);
        rc.gpu = &gpu.api;
        rc.ext = gpu.ext();
        CHECK_EQ(osk_res_init(&rc), OSK_OK);
        std::vector<OskResHandle> h;
        for (u32 i = 0; i < n; i++) {
            h.push_back(osk_res_mesh_acquire(osk_path_key(("meshes/" + std::to_string(i) + ".nif").c_str()), 1000));
            h.push_back(osk_res_terrain_acquire(osk_synth_key(OSK_ASSET_TERRAIN, 0x3C, i, 0), 1000));
        }
        auto done = [&] {
            for (OskResHandle x : h)
                if (osk_res_state(x) != OSK_RES_RESIDENT && osk_res_state(x) != OSK_RES_FAILED) return false;
            return true;
        };
        for (u32 f = 0; f < 4000 && !done(); f++) {
            osk_stream_pump(1000);
            osk_res_update();
            oskshim_sleep_us(50);
        }
        for (OskResHandle x : h) {
            const OskResState st = osk_res_state(x);
            ready += st == OSK_RES_RESIDENT, failed += st == OSK_RES_FAILED;
            osk_res_release(x);
        }
        osk_res_shutdown();
        osk_stream_shutdown();
        osk_pak_unmount(pak);
    }
    std::printf("resources: %u ready, %u refused\n", ready, failed);
    CHECK(ready && failed);
    std::remove(path.c_str());
}

int main() {
    const std::string dir = test_tmp_path("damaged");
    test_mkdirs(dir);
    test_saves(dir);
    test_settings(dir);
    test_pak_file(dir);
    test_records();
    test_collision();
    test_resources(dir);
    test_rmtree(dir);
    std::printf("damaged files: %d failures\n", g_failures);
    return g_failures != 0;
}
