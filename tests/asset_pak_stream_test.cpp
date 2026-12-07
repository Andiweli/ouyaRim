// Host tests: pak mount/lookup/override and IO-thread streaming (priority, cancel, budget, stats).
#include "asset_test_util.h"

#include <common/pak_writer.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"

static std::vector<u8> pattern(u64 key, u32 size) {
    std::vector<u8> v(size);
    for (u32 i = 0; i < size; i++) v[i] = (u8)(key * 31 + i * 7);
    return v;
}

static void test_pak() {
    std::string a = test_tmp_path("base.osk"), b = test_tmp_path("patch.osk");
    {
        osk::PakWriter w;
        CHECK(w.open(a, 7));
        for (u32 i = 0; i < 2000; i++) {
            u64 key = osk_path_key(("meshes/test/m" + std::to_string(i) + ".nif").c_str());
            auto d = pattern(key, 100 + i % 50);
            CHECK(w.add(key, OSK_ASSET_MESH, d.data(), d.size(), "m"));
        }
        auto s = pattern(1, 10);
        CHECK(w.add(osk_path_key("shared.dds"), OSK_ASSET_TEXTURE, s.data(), s.size()));
        CHECK(w.finish());
    }
    {
        osk::PakWriter w;
        CHECK(w.open(b, 8));
        auto s = pattern(2, 20);
        CHECK(w.add(osk_path_key("shared.dds"), OSK_ASSET_TEXTURE, s.data(), s.size()));
        CHECK(w.add(osk_path_key("patch_only.dds"), OSK_ASSET_TEXTURE, s.data(), s.size()));
        CHECK(w.finish());
    }
    CHECK(osk_pak_mount("/nonexistent/x.osk") == nullptr);
    OskPak *pa = osk_pak_mount(a.c_str());
    CHECK(pa != nullptr);
    CHECK_EQ(osk_pak_entry_count(pa), 2001);
    CHECK_EQ(osk_pak_build_id(pa), 7);
    for (u32 i = 0; i < 2000; i += 37) {
        u64 key = osk_path_key(("meshes/test/m" + std::to_string(i) + ".nif").c_str());
        const OskPakEntry *e = osk_pak_find(pa, key);
        CHECK(e && e->key == key && e->size == 100 + i % 50 && e->type == OSK_ASSET_MESH);
        CHECK(e && (e->offset % OSK_PAK_DATA_ALIGN) == 0);
        if (e) {
            std::vector<u8> got(e->size);
            CHECK_EQ(osk_pak_read_sync(pa, e, 0, got.data(), e->size), e->size);
            CHECK(got == pattern(key, e->size));
        }
    }
    CHECK(osk_pak_find(pa, 12345) == nullptr);
    // path normalisation: same key regardless of case/slashes/data prefix
    CHECK(osk_path_key("Data\\Meshes\\Test\\M5.NIF") == osk_path_key("meshes/test/m5.nif"));
    CHECK(osk_pak_find(pa, osk_path_key("Data\\Meshes\\Test\\M5.NIF")) != nullptr);

    OskPak *owner = nullptr;
    const OskPakEntry *e = osk_assets_find(osk_path_key("shared.dds"), &owner);
    CHECK(e && owner == pa && e->size == 10);
    OskPak *pb = osk_pak_mount(b.c_str());
    CHECK(pb != nullptr);
    CHECK_EQ(osk_pak_mount_count(), 2);
    e = osk_assets_find(osk_path_key("shared.dds"), &owner);
    CHECK(e && owner == pb && e->size == 20);  // later mount overrides
    e = osk_assets_find(osk_path_key("meshes/test/m3.nif"), &owner);
    CHECK(e && owner == pa);                   // falls through to base
    CHECK(osk_assets_find(osk_path_key("nothing.dds"), &owner) == nullptr && owner == nullptr);
    osk_pak_unmount(pb);
    e = osk_assets_find(osk_path_key("shared.dds"), &owner);
    CHECK(e && owner == pa && e->size == 10);
    osk_pak_unmount_all();
    CHECK_EQ(osk_pak_mount_count(), 0);
    std::remove(a.c_str());
    std::remove(b.c_str());
}

struct CbLog {
    std::vector<int> order;
    std::vector<OskResult> results;
};
struct CbCtx { CbLog *log; int tag; };
static void on_done(void *user, OskStreamId, OskResult r, void *, u32) {
    CbCtx *c = (CbCtx *)user;
    c->log->order.push_back(c->tag);
    c->log->results.push_back(r);
}

static void drain(int max_iters = 5000) {
    for (int i = 0; i < max_iters && !osk_stream_idle(); i++) { osk_stream_pump(1000); oskshim_sleep_us(200); }
    osk_stream_pump(100000);
}

static void test_stream() {
    std::string a = test_tmp_path("stream.osk");
    const int N = 64;
    {
        osk::PakWriter w;
        CHECK(w.open(a));
        for (int i = 0; i < N; i++) {
            auto d = pattern((u64)i + 1, 1000 + i * 100);
            CHECK(w.add((u64)i + 1, OSK_ASSET_RAW, d.data(), d.size()));
        }
        CHECK(w.finish());
    }
    CHECK(osk_pak_mount(a.c_str()) != nullptr);
    OskStreamConfig cfg;
    osk_stream_default_config(&cfg);
    cfg.max_requests = 32;
    CHECK_EQ(osk_stream_init(&cfg), OSK_OK);

    // Priority ordering: enqueue while paused, expect strictly priority-ordered completion, FIFO ties.
    osk_stream_pause(1);
    CbLog log;
    std::vector<CbCtx> ctx(16);
    std::vector<std::vector<u8>> bufs(16);
    const u32 prios[16] = {5, 1, 9, 3, 9, 7, 0, 2, 8, 6, 4, 9, 1, 5, 3, 7};
    for (int i = 0; i < 16; i++) {
        ctx[i] = {&log, i};
        bufs[i].assign(1000 + i * 100, 0);
        CHECK(osk_stream_request((u64)i + 1, bufs[i].data(), 0, prios[i], on_done, &ctx[i]) != 0);
    }
    CHECK_EQ(osk_stream_stats()->queued, 16);
    osk_stream_pause(0);
    drain();
    CHECK_EQ(log.order.size(), 16);
    for (size_t i = 1; i < log.order.size(); i++) {
        int p = log.order[i - 1], c = log.order[i];
        CHECK(prios[p] > prios[c] || (prios[p] == prios[c] && p < c));
    }
    for (int i = 0; i < 16; i++) CHECK(bufs[i] == pattern((u64)i + 1, 1000 + i * 100));
    for (OskResult r : log.results) CHECK_EQ(r, OSK_OK);

    // Range read.
    std::vector<u8> part(100);
    log = CbLog{};
    CbCtx rc{&log, 99};
    CHECK(osk_stream_request_range(5, 200, part.data(), 100, 1, on_done, &rc) != 0);
    CHECK(osk_stream_request_range(5, 1400, part.data(), 100, 1, on_done, &rc) == 0); // out of range
    CHECK(osk_stream_request(999, part.data(), 0, 1, on_done, &rc) == 0);             // missing key
    drain();
    auto full = pattern(5, 1400);
    CHECK(std::equal(part.begin(), part.end(), full.begin() + 200));

    // Cancellation of queued requests: no callback, buffer untouched.
    osk_stream_pause(1);
    log = CbLog{};
    std::vector<OskStreamId> ids;
    for (int i = 0; i < 8; i++) {
        ctx[i] = {&log, i};
        std::fill(bufs[i].begin(), bufs[i].end(), 0xEE);
        ids.push_back(osk_stream_request((u64)i + 1, bufs[i].data(), 0, (u32)i, on_done, &ctx[i]));
    }
    CHECK_EQ(osk_stream_cancel(ids[3]), 1);
    CHECK_EQ(osk_stream_cancel(ids[7]), 1);
    CHECK_EQ(osk_stream_cancel(ids[7]), -1); // stale
    osk_stream_set_priority(ids[0], 100);    // 0 jumps to the front
    osk_stream_pause(0);
    drain();
    CHECK_EQ(log.order.size(), 6);
    if (log.order.size() == 6) {
        CHECK_EQ(log.order[0], 0);
        CHECK_EQ(log.order[1], 6);
        CHECK_EQ(log.order[5], 1);
    }
    for (int t : log.order) CHECK(t != 3 && t != 7);
    CHECK(std::all_of(bufs[3].begin(), bufs[3].end(), [](u8 v) { return v == 0xEE; }));

    // Cancel after the read finished but before pump: callback runs with OSK_STREAM_CANCELLED.
    log = CbLog{};
    ctx[0] = {&log, 0};
    OskStreamId id = osk_stream_request(1, bufs[0].data(), 0, 1, on_done, &ctx[0]);
    for (int i = 0; i < 2000 && osk_stream_stats()->completed_pending == 0; i++) oskshim_sleep_us(100);
    CHECK_EQ(osk_stream_cancel(id), 0);
    osk_stream_pump(1000);
    CHECK(log.results.size() == 1 && log.results[0] == OSK_STREAM_CANCELLED);

    // Pool exhaustion is reported, not fatal.
    osk_stream_pause(1);
    int accepted = 0;
    std::vector<u8> big(2000);
    for (int i = 0; i < 40; i++) accepted += osk_stream_request(1, big.data(), 0, 1, nullptr, nullptr) != 0;
    CHECK_EQ(accepted, 32);
    osk_stream_pause(0);
    drain();

    // Pump budget: 0 budget still runs exactly one callback per call.
    osk_stream_pause(1);
    log = CbLog{};
    for (int i = 0; i < 4; i++) { ctx[i] = {&log, i}; osk_stream_request((u64)i + 1, bufs[i].data(), 0, 1, on_done, &ctx[i]); }
    osk_stream_pause(0);
    for (int i = 0; i < 2000 && osk_stream_stats()->completed_pending < 4; i++) oskshim_sleep_us(100);
    CHECK_EQ(osk_stream_pump(0), 1);
    CHECK_EQ(log.order.size(), 1);
    drain();
    CHECK_EQ(log.order.size(), 4);

    const OskStreamStats *st = osk_stream_stats();
    u32 hist = 0;
    for (u32 i = 0; i < OSK_STREAM_LAT_BUCKETS; i++) hist += st->latency_hist[i];
    CHECK(hist > 0 && st->bytes_total > 0 && st->free_requests == 32);
    std::printf("stream stats (HOST, tmpfs/page cache - not representative of Vita ux0): requests=%llu bytes=%llu "
                "busy_bytes_per_sec=%.0f max_queue=%u\n",
                (unsigned long long)st->requests_total, (unsigned long long)st->bytes_total, st->busy_bytes_per_sec,
                st->max_queue_depth);
    osk_stream_shutdown();
    osk_pak_unmount_all();
    std::remove(a.c_str());
}

int main() {
    test_pak();
    test_stream();
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("asset_pak_stream_test OK\n");
    return 0;
}
