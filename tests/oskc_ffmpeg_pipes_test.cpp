// osk-audio's ffmpeg runs: many at once, each with more input, output and messages than a pipe holds, must all end and give
// back every byte. The test is its own ffmpeg (started with "-v" first, as osk-audio starts it): on Windows too, where the
// script of oskc_audio_fuz_test cannot stand in for it.
#include "audio_encode.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using Bytes = std::vector<u8>;

static void put16(Bytes &b, u32 v) { b.push_back((u8)v); b.push_back((u8)(v >> 8)); }
static void put32(Bytes &b, u32 v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }
static void put_id(Bytes &b, const char *s) { b.insert(b.end(), s, s + 4); }

static constexpr u32 kBlock = 1280, kFramesPerPacket = 16384;

// An xWMA file of 32 kHz mono with `packets` packets; `seed` goes into its payload.
static Bytes make_xwm(u32 packets, u32 seed) {
    Bytes b;
    const u32 data = packets * kBlock;
    put_id(b, "RIFF");
    put32(b, 4 + 8 + 18 + 8 + packets * 4 + 8 + data);
    put_id(b, "XWMA");
    put_id(b, "fmt ");
    put32(b, 18);
    put16(b, 0x161);
    put16(b, 1);
    put32(b, 32000);
    put32(b, 2500);
    put16(b, kBlock);
    put16(b, 16);
    put16(b, 0);
    put_id(b, "dpds");
    put32(b, packets * 4);
    for (u32 i = 1; i <= packets; i++) put32(b, i * kFramesPerPacket * 2);
    put_id(b, "data");
    put32(b, data);
    for (u32 i = 0; i < data; i++) b.push_back((u8)(i * 7 + seed + (i >> 8)));
    return b;
}

// Packets that WMAv2 decodes without a complaint: a number, a count of frames, and nothing in them.
static Bytes quiet(Bytes x, u32 packets) {
    for (u32 i = 0; i < packets; i++) {
        u8 *p = x.data() + x.size() - (size_t)(packets - i) * kBlock;
        std::memset(p, 0, kBlock);
        p[0] = (u8)((i % 16) << 4 | 8);
    }
    return x;
}

// With the real ffmpeg, as osk-audio runs it: groups of files in one run, `threads` at once. The last group of each has
// made-up packets that nothing decodes: a lot of messages, and every file alone again.
static int real_ffmpeg(const std::string &ffmpeg, int threads, int groups, std::atomic<int> &done) {
    std::atomic<int> ok{0}, want{0}, started{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; t++)
        pool.emplace_back([&, t] {
            for (int g = 0; g < groups; g++) {
                const bool bad = g == groups - 1;
                std::vector<Bytes> files;
                for (int f = 0; f < (bad ? 2 : 40); f++) {
                    const u32 packets = g % 4 == 3 ? 150 : 4 + (u32)(f % 7);
                    files.push_back(make_xwm(packets, (u32)(t * 1000 + g * 50 + f)));
                    if (!bad) files.back() = quiet(files.back(), packets);
                }
                std::vector<oskaud::XwmJob> jobs;
                for (auto &f : files) jobs.push_back({f.data(), f.size(), {}, {}, false});
                oskaud::ffmpeg_decode_xwms(ffmpeg, jobs);
                for (auto &j : jobs) {
                    started += j.error.find("cannot run") == std::string::npos;
                    if (bad) continue;
                    want++;
                    if (j.ok) ok++;
                    else if (want - ok < 4) std::fprintf(stderr, "%s\n", j.error.c_str());
                }
                done++;
            }
        });
    for (auto &t : pool) t.join();
    std::printf("real ffmpeg: %d of %d files decoded, %d groups ended\n", (int)ok, (int)want, (int)done);
    return started && ok == want ? 0 : 1;
}

static u32 sum_of(const u8 *p, size_t n) {
    u32 h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

// The stand-in: reads everything, then gives PCM that follows from what it read: 4 bytes, over and over.
static int stand_in() {
#ifdef _WIN32
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
#endif
    Bytes in;
    u8 buf[32768];
    for (size_t r; (r = std::fread(buf, 1, sizeof buf, stdin)) > 0;) in.insert(in.end(), buf, buf + r);
    u32 packets = 0;
    for (size_t i = 0; i + 8 <= in.size() && !packets; i++)
        if (!std::memcmp(&in[i], "dpds", 4)) std::memcpy(&packets, &in[i + 4], 4), packets /= 4;
    if (!packets) { // (many tracks in one: this one knows only single files)
        for (int i = 0; i < 400; i++) std::fprintf(stderr, "stand-in: not a file of its own, line %d of more than a pipe holds\n", i);
        return 69;
    }
    const u32 h = sum_of(in.data(), in.size());
    Bytes o((size_t)packets * kFramesPerPacket * 2);
    for (size_t i = 0; i + 4 <= o.size(); i += 4) std::memcpy(&o[i], &h, 4);
    std::fwrite(o.data(), 1, o.size(), stdout);
    std::fflush(stdout);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && !std::strcmp(argv[1], "-v")) return stand_in();
    const std::string self = std::filesystem::absolute(argv[0]).string();
    const int kThreads = 8, kFiles = argc > 1 ? std::atoi(argv[1]) : 40;
    std::atomic<int> bad{0}, done{0};
    std::atomic<bool> over{false};
    std::thread watch([&] { // a run that never ends is what this is about: say so instead of waiting for ctest's limit
        int last = 0;
        for (int still = 0; !over; still++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (done != last) last = done, still = 0;
            if (still > 600) {
                std::fprintf(stderr, "FAIL: no run ended for 60 s, after %d\n", last);
                std::_Exit(1);
            }
        }
    });
    if (argc > 2) { // FILES FFMPEG: groups with the real one
        bad = real_ffmpeg(argv[2], kThreads, kFiles, done);
        over = true;
        watch.join();
        return bad ? 1 : 0;
    }
    std::vector<std::thread> pool;
    for (int t = 0; t < kThreads; t++)
        pool.emplace_back([&, t] {
            for (int f = 0; f < kFiles; f++) {
                const u32 packets = f % 8 == 7 ? 200 : 1 + (u32)(f % 5) * 6;
                const Bytes x = make_xwm(packets, (u32)(t * 1000 + f));
                oskaud::Pcm p;
                std::string err;
                u32 want = sum_of(x.data(), x.size());
                bool ok = oskaud::ffmpeg_decode_xwm(self, x.data(), x.size(), p, &err) && p.frames() == packets * kFramesPerPacket;
                for (size_t i = 0; ok && i + 2 <= p.samples.size(); i += 2) ok = !std::memcmp(&p.samples[i], &want, 4);
                if (!ok && bad++ < 5) std::fprintf(stderr, "FAIL: thread %d file %d: %u frames, %s\n", t, f, (unsigned)p.frames(), err.c_str());
                done++;
            }
        });
    for (auto &t : pool) t.join();
    // several files in one run: the stand-in fails that one with a lot to say, then each is decoded alone
    const std::vector<Bytes> files = {make_xwm(3, 1), make_xwm(90, 2), make_xwm(4, 3)};
    std::vector<oskaud::XwmJob> jobs;
    for (auto &f : files) jobs.push_back({f.data(), f.size(), {}, {}, false});
    oskaud::ffmpeg_decode_xwms(self, jobs);
    for (auto &j : jobs)
        if (!j.ok) { bad++; std::fprintf(stderr, "FAIL: of several: %s\n", j.error.c_str()); }
    over = true;
    watch.join();
    if (bad) return 1;
    std::printf("oskc ffmpeg pipes: %d runs ok\n", (int)done);
    return 0;
}
