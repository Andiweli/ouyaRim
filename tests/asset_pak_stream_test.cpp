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
    cfg.coalesce_gap = 0; // strict one-read-per-request order here; coalescing: test_coalesce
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

    // cancel_queued: a queued request is removed (no callback); a finished one is NOT flagged and reports its result.
    osk_stream_pause(1);
    log = CbLog{};
    ctx[0] = {&log, 0};
    ctx[1] = {&log, 1};
    OskStreamId q0 = osk_stream_request(1, bufs[0].data(), 0, 1, on_done, &ctx[0]);
    CHECK_EQ(osk_stream_cancel_queued(q0), 1);
    CHECK_EQ(osk_stream_cancel_queued(q0), -1); // stale
    OskStreamId q1 = osk_stream_request(2, bufs[1].data(), 0, 1, on_done, &ctx[1]);
    osk_stream_pause(0);
    for (int i = 0; i < 2000 && osk_stream_stats()->completed_pending == 0; i++) oskshim_sleep_us(100);
    CHECK_EQ(osk_stream_cancel_queued(q1), 0);
    osk_stream_pump(1000);
    CHECK(log.results.size() == 1 && log.results[0] == OSK_OK && log.order.size() == 1 && log.order[0] == 1);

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

// T-R2 read coalescing: adjacent / near requests of one pak merge into one read and split back exactly; the cost rule
// keeps far or large-gap neighbours separate; the highest-priority request leads; cancellation of a member works.
static void test_coalesce() {
    std::string a = test_tmp_path("coalesce.osk");
    // keys 1..12: 3000 B each, adjacent (64 B alignment); key 13: 200 KiB filler; key 14: 3000 B after the filler;
    // key 15: 100 KiB, key 16: 20 KiB filler, key 17: 100 KiB (gap 20 KiB to 15: too costly for a 100 KiB read)
    const u32 sizes[18] = {0, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 200 << 10, 3000,
                           100 << 10, 20 << 10, 100 << 10};
    {
        osk::PakWriter w;
        CHECK(w.open(a));
        for (u64 k = 1; k <= 17; k++) {
            auto d = pattern(k, sizes[k]);
            CHECK(w.add(k, OSK_ASSET_RAW, d.data(), d.size()));
        }
        CHECK(w.finish());
    }
    CHECK(osk_pak_mount(a.c_str()) != nullptr);
    OskStreamConfig cfg;
    osk_stream_default_config(&cfg);
    cfg.max_requests = 64;
    cfg.coalesce_gap = 32u << 10;
    cfg.coalesce_max = 256u << 10;
    CHECK_EQ(osk_stream_init(&cfg), OSK_OK);

    // 1) keys 1..12 + 14 queued while paused, mixed priorities: 1..12 merge (36 KiB), 14 is 200 KiB away (> gap)
    osk_stream_pause(1);
    CbLog log;
    std::vector<CbCtx> ctx(18);
    std::vector<std::vector<u8>> bufs(18);
    const u32 prio[15] = {0, 3, 1, 4, 1, 5, 9, 2, 6, 5, 3, 5, 8, 0, 7};
    for (u64 k = 1; k <= 14; k++) {
        if (k == 13) continue;
        ctx[k] = {&log, (int)k};
        bufs[k].assign(sizes[k], 0);
        CHECK(osk_stream_request(k, bufs[k].data(), 0, prio[k], on_done, &ctx[k]) != 0);
    }
    u64 reads0 = osk_stream_stats()->reads_total;
    osk_stream_pause(0);
    drain();
    const OskStreamStats *st = osk_stream_stats();
    CHECK_EQ(log.order.size(), 13);
    for (u64 k = 1; k <= 14; k++)
        if (k != 13) CHECK(bufs[k] == pattern(k, sizes[k]));
    for (OskResult r : log.results) CHECK_EQ(r, OSK_OK);
    CHECK_EQ(st->reads_total - reads0, 2);   // one merged read (1..12) + key 14
    CHECK_EQ(log.order.size() ? log.order[0] : -1, 6); // the highest priority leads
    for (size_t i = 1; i < 12 && i < log.order.size(); i++) // members pump in priority order
        CHECK(prio[log.order[i - 1]] >= prio[log.order[i]]);
    CHECK_EQ(st->coalesced_reads, 1);
    CHECK_EQ(st->coalesced_members, 12);

    // 2) overlapping ranges of one payload + its neighbour: merged, each range exact
    osk_stream_pause(1);
    log = CbLog{};
    std::vector<u8> r1(500), r2(2000), r3(3000);
    CbCtx c1{&log, 1}, c2{&log, 2}, c3{&log, 3};
    CHECK(osk_stream_request_range(3, 100, r1.data(), 500, 5, on_done, &c1) != 0);
    CHECK(osk_stream_request_range(3, 400, r2.data(), 2000, 4, on_done, &c2) != 0);
    CHECK(osk_stream_request(4, r3.data(), 0, 3, on_done, &c3) != 0);
    reads0 = osk_stream_stats()->reads_total;
    osk_stream_pause(0);
    drain();
    auto p3 = pattern(3, 3000);
    CHECK(std::equal(r1.begin(), r1.end(), p3.begin() + 100));
    CHECK(std::equal(r2.begin(), r2.end(), p3.begin() + 400));
    CHECK(r3 == pattern(4, 3000));
    CHECK_EQ(osk_stream_stats()->reads_total - reads0, 1);

    // 2b) the same bytes for two that change them on their way (osk_stream_request_entry_hook): each gets its own change, once
    {
        const auto add = [](void *by, void *data, u32 size) {
            for (u32 i = 0; i < size; i++) ((u8 *)data)[i] = (u8)(((u8 *)data)[i] + *(const u8 *)by);
        };
        OskPak *pak = nullptr;
        const OskPakEntry *e = osk_assets_find(5, &pak);
        CHECK(e != nullptr);
        const u8 by[2] = {1, 2};
        std::vector<u8> two[2] = {std::vector<u8>(3000), std::vector<u8>(3000)}, plain(3000);
        osk_stream_pause(1);
        log = CbLog{};
        CbCtx c[3] = {{&log, 1}, {&log, 2}, {&log, 3}};
        for (int i = 0; e && i < 2; i++)
            CHECK(osk_stream_request_entry_hook(pak, e, 0, two[i].data(), 3000, 5u - (u32)i, on_done, &c[i], add, (void *)&by[i]) != 0);
        CHECK(osk_stream_request(5, plain.data(), 0, 1, on_done, &c[2]) != 0);
        osk_stream_pause(0);
        drain();
        const auto p5 = pattern(5, 3000);
        CHECK(plain == p5);
        for (int i = 0; i < 2; i++) {
            u32 wrong = 0;
            for (u32 k = 0; k < 3000; k++) wrong += two[i][k] != (u8)(p5[k] + by[i]);
            CHECK_EQ(wrong, 0u);
        }
    }

    // 3) cost rule: 15 and 17 are 100 KiB reads 20 KiB apart (gap < coalesce_gap, span < coalesce_max, but reading
    //    the gap inline costs more than the ~0.9 ms a separate large read pays): two reads
    osk_stream_pause(1);
    log = CbLog{};
    bufs[15].assign(sizes[15], 0);
    bufs[17].assign(sizes[17], 0);
    ctx[15] = {&log, 15};
    ctx[17] = {&log, 17};
    CHECK(osk_stream_request(15, bufs[15].data(), 0, 2, on_done, &ctx[15]) != 0);
    CHECK(osk_stream_request(17, bufs[17].data(), 0, 1, on_done, &ctx[17]) != 0);
    reads0 = osk_stream_stats()->reads_total;
    osk_stream_pause(0);
    drain();
    CHECK_EQ(osk_stream_stats()->reads_total - reads0, 2);
    CHECK(bufs[15] == pattern(15, sizes[15]) && bufs[17] == pattern(17, sizes[17]));

    // 4) cancel a member while its merged read is in flight: CANCELLED callback, the others complete
    osk_stream_shutdown();
    cfg.debug_read_delay_us = 50000;
    CHECK_EQ(osk_stream_init(&cfg), OSK_OK);
    osk_stream_pause(1);
    log = CbLog{};
    OskStreamId ids[4] = {};
    for (u64 k = 1; k <= 3; k++) {
        ctx[k] = {&log, (int)k};
        bufs[k].assign(sizes[k], 0);
        ids[k] = osk_stream_request(k, bufs[k].data(), 0, 10 - (u32)k, on_done, &ctx[k]);
    }
    osk_stream_pause(0);
    for (int i = 0; i < 2000 && osk_stream_stats()->in_flight < 3; i++) oskshim_sleep_us(100);
    CHECK_EQ(osk_stream_stats()->in_flight, 3);
    CHECK_EQ(osk_stream_cancel(ids[2]), 0);
    drain();
    CHECK_EQ(log.order.size(), 3);
    for (size_t i = 0; i < log.order.size(); i++)
        CHECK_EQ(log.results[i], log.order[i] == 2 ? OSK_STREAM_CANCELLED : OSK_OK);
    CHECK(bufs[1] == pattern(1, sizes[1]) && bufs[3] == pattern(3, sizes[3]));
    CHECK_EQ(osk_stream_stats()->free_requests, 64);
    osk_stream_shutdown();

    // 5) span cap: 1..12 (36 KiB) with a 16 KiB cap -> more than one read; then coalescing off (gap 0): one read each
    cfg.debug_read_delay_us = 0;
    cfg.coalesce_max = 16u << 10;
    CHECK_EQ(osk_stream_init(&cfg), OSK_OK);
    osk_stream_pause(1);
    log = CbLog{};
    for (u64 k = 1; k <= 12; k++) {
        ctx[k] = {&log, (int)k};
        bufs[k].assign(sizes[k], 0);
        osk_stream_request(k, bufs[k].data(), 0, 1, on_done, &ctx[k]);
    }
    osk_stream_pause(0);
    drain();
    CHECK(osk_stream_stats()->reads_total >= 3 && osk_stream_stats()->reads_total < 12);
    for (u64 k = 1; k <= 12; k++) CHECK(bufs[k] == pattern(k, sizes[k]));
    /* Cancel one member of an in-flight coalesced batch (exercises atomic StreamReq.cancelled) */
    osk_stream_pause(1);
    log = CbLog{};
    OskStreamId cids[4];
    for (u64 k = 1; k <= 4; k++) {
        std::fill(bufs[k].begin(), bufs[k].end(), 0);
        ctx[k] = {&log, (int)k};
        cids[k - 1] = osk_stream_request(k, bufs[k].data(), 0, 1, on_done, &ctx[k]);
    }
    osk_stream_pause(0);
    oskshim_sleep_us(200);
    osk_stream_cancel(cids[1]);
    drain();
    CHECK(bufs[1] == pattern(1, sizes[1]) && bufs[3] == pattern(3, sizes[3]) && bufs[4] == pattern(4, sizes[4]));
    osk_stream_shutdown();
    cfg.debug_read_delay_us = 0;
    cfg.coalesce_gap = 0;
    CHECK_EQ(osk_stream_init(&cfg), OSK_OK);
    osk_stream_pause(1);
    log = CbLog{};
    for (u64 k = 1; k <= 4; k++) {
        ctx[k] = {&log, (int)k};
        osk_stream_request(k, bufs[k].data(), 0, 1, on_done, &ctx[k]);
    }
    osk_stream_pause(0);
    drain();
    CHECK_EQ(osk_stream_stats()->reads_total, 4);
    CHECK_EQ(osk_stream_stats()->coalesced_reads, 0);
    osk_stream_shutdown();
    osk_pak_unmount_all();
    std::remove(a.c_str());
}

int main() {
    test_pak();
    test_stream();
    test_coalesce();
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("asset_pak_stream_test OK\n");
    return 0;
}
