// asset/pak_ahead.c: a start with the thread that reads ahead ends as one without it, whoever is quicker.
#include "asset_test_util.h"

#include <common/pak_writer.h>

#include <thread>

#include "asset/pak.h"

static std::vector<u8> pattern(int pak, int i, size_t size) {
    std::vector<u8> v(size);
    for (size_t k = 0; k < size; k++) v[k] = (u8)(k * 7 + (size_t)i * 31 + (size_t)pak * 101 + (k >> 9));
    return v;
}
static u64 key(int i) { return osk_synth_key(OSK_ASSET_RECORDS, 7, (u32)i, 0); }
static size_t size_of(int i) { return i == 0 ? 700000 : i == 1 ? 262144 : i == 2 ? 1 : 100 + (size_t)i * 333; }
static const int PAKS = 12, ENTRIES = 40;
static std::string name(int p) { return "p" + std::to_string(p) + ".osk"; }

// what a start does: mounts in order, whole entries, small reads. `slow`: other work in between
static void start(const std::string &dir, int slow) {
    for (int p = 0; p < PAKS; p++) {
        if (slow > 1) std::this_thread::sleep_for(std::chrono::milliseconds(slow));
        OskPak *k = osk_pak_mount((dir + name(p)).c_str());
        CHECK(k != nullptr);
        if (!k) continue;
        CHECK(osk_pak_mounted((u32)p) == k);
        CHECK(osk_pak_mount((dir + name(p)).c_str()) == k); /* once more: the same */
        osk_pak_unmount(k);
        CHECK_EQ(osk_pak_entry_count(k), ENTRIES);
    }
    CHECK_EQ(osk_pak_mount_count(), PAKS);
    CHECK(osk_pak_mount((dir + "none.osk").c_str()) == nullptr);
    CHECK_EQ(osk_pak_mount_count(), PAKS);
    for (int p = 0; p < PAKS; p++) {
        OskPak *k = osk_pak_mounted((u32)p);
        for (int again = 0; again < 2; again++)
            for (int i = 0; i < ENTRIES; i++) {
                const OskPakEntry *e = osk_pak_find(k, key(i));
                CHECK(e != nullptr);
                if (!e) continue;
                const std::vector<u8> want = pattern(p, i, size_of(i));
                u8 *m = (u8 *)osk_pak_read_new(k, e);
                CHECK(m && e->size == want.size() && !memcmp(m, want.data(), want.size()));
                std::free(m);
                std::vector<u8> part(e->size / 2 + 1);
                const u32 off = e->size - (u32)part.size();
                CHECK_EQ(osk_pak_read_sync(k, e, off, part.data(), (u32)part.size()), part.size());
                CHECK(!memcmp(part.data(), want.data() + off, part.size()));
                CHECK(osk_pak_read_sync(k, e, off + 1, part.data(), (u32)part.size()) < 0);
            }
        OskPak *owner = nullptr; /* the last mount wins, whatever was read first */
        const OskPakEntry *e = osk_assets_find(key(3), &owner);
        CHECK(e && owner == osk_pak_mounted(PAKS - 1));
    }
}

int main() {
    std::string dir = test_tmp_path("pak_ahead/");
    test_mkdirs(dir);
    for (int p = 0; p < PAKS; p++) {
        osk::PakWriter w;
        CHECK(w.open(dir + name(p), 11));
        for (int i = 0; i < ENTRIES; i++) {
            const std::vector<u8> v = pattern(p, i, size_of(i));
            CHECK(w.add(key(i), OSK_ASSET_RECORDS, v.data(), v.size()));
        }
        CHECK(w.finish());
    }
    { // not a pak
        FILE *f = std::fopen((dir + "bad.osk").c_str(), "wb");
        if (f) std::fputs("this is no pak, but it is longer than its header would be, by some characters", f), std::fclose(f);
    }
    std::vector<std::string> names;
    for (int p = 0; p < PAKS; p++) names.push_back(name(p));

    start(dir, 0); // without
    osk_pak_unmount_all();
    osk_pak_ahead_end(); // never begun

    // in the order of the mounts, against it (the thread is late with everything), a list of its own
    for (int round = 0; round < 60; round++) {
        std::vector<OskPakAhead> l;
        for (int q = 0; q < PAKS; q++) {
            const char *n = names[(size_t)(round % 3 == 1 ? PAKS - 1 - q : q)].c_str();
            l.push_back({n, OSK_PAK_AHEAD_OPEN});
            if (round % 3 == 2) l.push_back({n, key(q)}), l.push_back({n, key(0)}), l.push_back({n, key(0)});
        }
        l.push_back({"none.osk", OSK_PAK_AHEAD_OPEN}), l.push_back({"none.osk", key(1)}), l.push_back({"none.osk", OSK_PAK_AHEAD_ALL});
        l.push_back({"bad.osk", OSK_PAK_AHEAD_OPEN}), l.push_back({"never_opened.osk", key(1)});
        for (int q = 0; q < PAKS; q++) l.push_back({names[(size_t)q].c_str(), key(1)}), l.push_back({names[(size_t)q].c_str(), key(999)});
        l.push_back({names[4].c_str(), OSK_PAK_AHEAD_ALL}), l.push_back({names[5].c_str(), OSK_PAK_AHEAD_ALL});
        osk_pak_ahead_start(dir.c_str(), l.data(), (u32)l.size());
        if (round % 5 == 4) std::this_thread::sleep_for(std::chrono::milliseconds(15)); // all is ready
        start(dir, round % 4);
        if (round % 2) osk_pak_ahead_end();
        else { // reads from other threads while the memory goes
            std::vector<std::thread> t;
            for (int k = 0; k < 3; k++)
                t.emplace_back([&] {
                    OskPak *pk = osk_pak_mounted(4);
                    for (int i = 3; i < ENTRIES; i++) {
                        const OskPakEntry *e = osk_pak_find(pk, key(i));
                        const std::vector<u8> want = pattern(4, i, size_of(i));
                        std::vector<u8> got(want.size());
                        if (osk_pak_read_sync(pk, e, 0, got.data(), (u32)got.size()) != (s64)got.size() || got != want) std::abort();
                    }
                });
            osk_pak_ahead_end();
            for (auto &x : t) x.join();
        }
        start(dir, 0) , osk_pak_unmount_all();
        CHECK_EQ(osk_pak_mount_count(), 0);
    }
    // ended at once, and a start that mounts nothing
    for (int round = 0; round < 40; round++) {
        std::vector<OskPakAhead> l;
        for (int q = 0; q < PAKS; q++) l.push_back({names[(size_t)q].c_str(), OSK_PAK_AHEAD_OPEN}), l.push_back({names[(size_t)q].c_str(), key(0)});
        l.push_back({names[0].c_str(), OSK_PAK_AHEAD_ALL});
        osk_pak_ahead_start(dir.c_str(), l.data(), (u32)l.size());
        if (round & 1) std::this_thread::sleep_for(std::chrono::microseconds(round * 60));
        osk_pak_ahead_end();
        CHECK_EQ(osk_pak_mount_count(), 0);
    }
    test_rmtree(dir);
    std::printf(g_failures ? "%d failures\n" : "ok\n", g_failures);
    return g_failures != 0;
}
