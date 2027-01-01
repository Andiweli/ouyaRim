// xWMA decode through an external ffmpeg process (never linked).
#include "audio_encode.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <windows.h>

#include <thread>
#else
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#endif

namespace oskaud {

using Args = std::vector<const char *>;
static const Args kFfmpegArgs = {"-v", "error", "-nostdin", "-f", "xwma", "-i", "pipe:0", "-f", "s16le", "-acodec", "pcm_s16le", "pipe:1"};
// Many files at once: the tracks of one Matroska stream, each with a decoder of its own (ffmpeg_decode_xwms).
static const Args kFfmpegManyArgs = {"-v", "error", "-nostdin", "-threads", "1", "-f", "matroska", "-i", "pipe:0", "-map", "0",
                                     "-c:a", "pcm_s16le", "-threads", "1", "-f", "matroska", "pipe:1"};

static constexpr size_t kMaxLog = 16384;  // ffmpeg's messages kept per run; the rest is read and dropped

// Runs ffmpeg on `data`. `bytes` is its output, `log` what it wrote to stderr: with "-v error" a clean decode writes
// nothing, so the caller can tell a good decode from one that only went on after errors. `err` is set when ffmpeg
// could not be started.
#ifdef _WIN32
// Windows: ffmpeg with three pipes; threads feed its input and read its messages while this one reads its output (one
// thread doing it all would deadlock once a pipe is full). Raw handles: nothing translates line ends.
static std::string quote_arg(const std::string &a) {
    if (!a.empty() && a.find_first_of(" \t\"") == std::string::npos) return a;
    std::string q = "\"";
    size_t bs = 0;
    for (char c : a) {
        if (c == '\\') { bs++; continue; }
        if (c == '"') q.append(bs * 2 + 1, '\\');
        else q.append(bs, '\\');
        bs = 0;
        q.push_back(c);
    }
    q.append(bs * 2, '\\');
    q.push_back('"');
    return q;
}

static bool run_ffmpeg(const std::string &ffmpeg, const Args &args, const u8 *data, size_t size, std::vector<u8> &bytes, std::string &log,
                       std::string *err) {
    HANDLE in_r = nullptr, in_w = nullptr, out_r = nullptr, out_w = nullptr, log_r = nullptr, log_w = nullptr;
    PROCESS_INFORMATION pi = {};
    {
        // Pipe creation and spawn are serialised so no child inherits another child's pipe ends.
        static std::mutex spawn_mutex;
        std::lock_guard<std::mutex> lock(spawn_mutex);
        SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
        if (!CreatePipe(&in_r, &in_w, &sa, 1 << 16)) return false;
        if (!CreatePipe(&out_r, &out_w, &sa, 1 << 16)) {
            CloseHandle(in_r);
            CloseHandle(in_w);
            return false;
        }
        if (!CreatePipe(&log_r, &log_w, &sa, 1 << 12)) {
            for (HANDLE h : {in_r, in_w, out_r, out_w}) CloseHandle(h);
            return false;
        }
        SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(log_r, HANDLE_FLAG_INHERIT, 0);
        std::string cmd = quote_arg(ffmpeg);
        for (const char *a : args) cmd += std::string(" ") + a;
        STARTUPINFOA si = {};
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = in_r;
        si.hStdOutput = out_w;
        si.hStdError = log_w;
        std::vector<char> line(cmd.begin(), cmd.end());
        line.push_back(0);
        BOOL ok = CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        DWORD e = GetLastError();
        CloseHandle(in_r);
        CloseHandle(out_w);
        CloseHandle(log_w);
        if (!ok) {
            CloseHandle(in_w);
            CloseHandle(out_r);
            CloseHandle(log_r);
            if (err) *err = "cannot run " + ffmpeg + " (Windows error " + std::to_string((unsigned)e) + ")";
            return false;
        }
    }
    std::thread feeder([&] {
        size_t sent = 0;
        while (sent < size) {
            DWORD n = (DWORD)std::min<size_t>(size - sent, 1 << 20), w = 0;
            if (!WriteFile(in_w, data + sent, n, &w, nullptr) || w == 0) break;  // ffmpeg stopped reading
            sent += w;
        }
        CloseHandle(in_w);
    });
    std::thread logger([&] {
        char text[4096];
        for (DWORD r = 0; ReadFile(log_r, text, sizeof text, &r, nullptr) && r; )
            if (log.size() < kMaxLog) log.append(text, r);
        CloseHandle(log_r);
    });
    u8 buf[65536];
    for (;;) {
        DWORD r = 0;
        if (!ReadFile(out_r, buf, sizeof buf, &r, nullptr) || r == 0) break;
        bytes.insert(bytes.end(), buf, buf + r);
    }
    CloseHandle(out_r);
    feeder.join();
    logger.join();
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code == 0;
}
#else
static bool run_ffmpeg(const std::string &ffmpeg, const Args &args, const u8 *data, size_t size, std::vector<u8> &bytes, std::string &log,
                       std::string *err) {
    static std::once_flag once;
    std::call_once(once, [] { std::signal(SIGPIPE, SIG_IGN); });

    int in[2], po[2], lo[2];
    pid_t pid = 0;
    {
        // Pipe creation and spawn are serialised so no child inherits another child's pipe ends.
        static std::mutex spawn_mutex;
        std::lock_guard<std::mutex> lock(spawn_mutex);
        if (pipe(in)) return false;
        if (pipe(po)) {
            close(in[0]);
            close(in[1]);
            return false;
        }
        if (pipe(lo)) {
            for (int fd : {in[0], in[1], po[0], po[1]}) close(fd);
            return false;
        }
        for (int fd : {in[0], in[1], po[0], po[1], lo[0], lo[1]}) fcntl(fd, F_SETFD, FD_CLOEXEC);
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, in[0], 0);
        posix_spawn_file_actions_adddup2(&fa, po[1], 1);
        posix_spawn_file_actions_adddup2(&fa, lo[1], 2);
        std::vector<const char *> argv{ffmpeg.c_str()};
        argv.insert(argv.end(), args.begin(), args.end());
        argv.push_back(nullptr);
        // -nostdin only disables interactive key handling; the input pipe is still read.
        int rc = posix_spawnp(&pid, ffmpeg.c_str(), &fa, nullptr, const_cast<char **>(argv.data()), environ);
        posix_spawn_file_actions_destroy(&fa);
        close(in[0]);
        close(po[1]);
        close(lo[1]);
        if (rc) {
            close(in[1]);
            close(po[0]);
            close(lo[0]);
            if (err) *err = std::string("cannot run ") + ffmpeg + ": " + std::strerror(rc);
            return false;
        }
    }
    fcntl(in[1], F_SETFL, O_NONBLOCK);
    size_t sent = 0;
    u8 buf[65536];
    bool writing = true, reading = true, logging = true;
    while (reading || logging) {
        pollfd fds[3] = {{reading ? po[0] : -1, POLLIN, 0}, {writing ? in[1] : -1, POLLOUT, 0}, {logging ? lo[0] : -1, POLLIN, 0}};
        if (poll(fds, 3, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (writing && (fds[1].revents & (POLLOUT | POLLERR | POLLHUP))) {
            ssize_t w = write(in[1], data + sent, size - sent);
            if (w > 0) sent += (size_t)w;
            if ((w < 0 && errno != EAGAIN && errno != EINTR) || sent == size) {
                close(in[1]);
                writing = false;
            }
        }
        if (fds[0].revents & (POLLIN | POLLERR | POLLHUP)) {
            ssize_t r = read(po[0], buf, sizeof buf);
            if (r > 0) bytes.insert(bytes.end(), buf, buf + r);
            else if (r == 0 || (errno != EAGAIN && errno != EINTR)) reading = false;
        }
        if (fds[2].revents & (POLLIN | POLLERR | POLLHUP)) {
            ssize_t r = read(lo[0], buf, sizeof buf);
            if (r > 0) { if (log.size() < kMaxLog) log.append((const char *)buf, (size_t)r); }
            else if (r == 0 || (errno != EAGAIN && errno != EINTR)) logging = false;
        }
    }
    if (writing) close(in[1]);
    close(po[0]);
    close(lo[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#endif

namespace {

struct Attempt {
    std::vector<u8> bytes;
    std::string log, spawn_err;
    bool ran = false;
    size_t messages() const { return (size_t)std::count(log.begin(), log.end(), '\n'); }
    // ffmpeg's exit code alone is not enough: a short line whose every packet failed still ends with code 0 and leaves
    // digital silence.
    bool clean(const XwmInfo &i) const { return ran && log.empty() && bytes.size() >= 2 * i.channels; }
    // Decoded after some complaint, but nothing is missing.
    bool whole(const XwmInfo &i) const {
        const size_t frames = bytes.size() / (2 * i.channels);
        return ran && frames && frames >= i.frames / 10 * 9;
    }
};

// A header to try: bit rate (0: the file as it is) and WMAv2 flags (0: ffmpeg's own).
using Header = std::pair<u32, u16>;

// Header -> the one that decoded such files. An archive's voices share one header, so only the first files search.
std::mutex g_rate_mutex;
std::map<std::tuple<u32, u32, u32, u32>, Header> g_rate;

using RateKey = std::tuple<u32, u32, u32, u32>;
RateKey rate_key(const XwmInfo &info) { return std::make_tuple(info.rate, info.channels, info.block_align, info.avg_bytes); }
Header known_header(const XwmInfo &info) {
    std::lock_guard<std::mutex> lock(g_rate_mutex);
    auto it = g_rate.find(rate_key(info));
    return it == g_rate.end() ? Header{0, 0} : it->second;
}

// ---- Matroska, as little of it as a stream of WMA tracks needs
void put_be(std::vector<u8> &v, u64 x, int n) {
    while (n--) v.push_back((u8)(x >> (8 * n)));
}
void put_id(std::vector<u8> &v, u32 id) { put_be(v, id, id > 0xFFFFFF ? 4 : id > 0xFFFF ? 3 : id > 0xFF ? 2 : 1); }
void put_size(std::vector<u8> &v, u64 n) { put_be(v, n | ((u64)1 << 56), 8); }
void put_data(std::vector<u8> &v, u32 id, const void *d, size_t n) {
    put_id(v, id);
    put_size(v, n);
    v.insert(v.end(), (const u8 *)d, (const u8 *)d + n);
}
void put_node(std::vector<u8> &v, u32 id, const std::vector<u8> &d) { put_data(v, id, d.data(), d.size()); }
void put_uint(std::vector<u8> &v, u32 id, u64 x) {
    put_id(v, id);
    put_size(v, 8);
    put_be(v, x, 8);
}

struct Track {
    XwmInfo info;
    Header header;
};

// The format ffmpeg's xWMA reader would hand to its decoder for this file under this header.
std::vector<u8> track_format(const Track &t) {
    const XwmInfo &i = t.info;
    u32 avg = i.avg_bytes;
    u16 flags2 = 31;
    if (t.header.first) {
        avg = t.header.first / 8;
        if (t.header.second) flags2 = t.header.second;
    } else {  // the rates it knows to be false
        const u32 bps = avg * 8;
        const bool wrong = bps == 48000 || bps == 192000;
        if (i.channels == 1 && (i.rate == 22050 || i.rate == 32000) && wrong) avg = 20000 / 8;
        else if (i.channels == 1 && i.rate == 44100 && (bps == 96000 || bps == 192000)) avg = 48000 / 8;
        else if (i.channels == 2 && i.rate == 22050 && wrong) avg = 32000 / 8;
        else if (i.channels == 2 && i.rate == 32000 && bps == 192000) avg = 48000 / 8;
    }
    std::vector<u8> v;
    auto p16 = [&](u32 x) { v.push_back((u8)x); v.push_back((u8)(x >> 8)); };
    auto p32 = [&](u32 x) { p16(x & 0xFFFF); p16(x >> 16); };
    p16(i.format_tag);
    p16(i.channels);
    p32(i.rate);
    p32(avg);
    p16(i.block_align);
    p16(16);
    p16(6);
    p32(0);
    p16(flags2);
    return v;
}

std::vector<u8> make_matroska(const std::vector<Track> &tracks) {
    std::vector<u8> out, head, seg, info, list;
    put_uint(head, 0x4286, 1);
    put_uint(head, 0x42F7, 1);
    put_uint(head, 0x42F2, 4);
    put_uint(head, 0x42F3, 8);
    put_data(head, 0x4282, "matroska", 8);
    put_uint(head, 0x4287, 4);
    put_uint(head, 0x4285, 2);
    put_node(out, 0x1A45DFA3, head);
    put_uint(info, 0x2AD7B1, 1000000);  // times in ms
    put_data(info, 0x4D80, "osk", 3);
    put_data(info, 0x5741, "osk", 3);
    put_node(seg, 0x1549A966, info);
    struct Packet { u32 ms, track, at, size; };
    std::vector<Packet> packets;
    for (u32 t = 0; t < tracks.size(); t++) {
        const XwmInfo &i = tracks[t].info;
        std::vector<u8> entry, audio;
        put_uint(entry, 0xD7, t + 1);
        put_uint(entry, 0x73C5, t + 1);
        put_uint(entry, 0x83, 2);
        put_uint(entry, 0x9C, 0);
        put_data(entry, 0x86, "A_MS/ACM", 8);
        put_node(entry, 0x63A2, track_format(tracks[t]));
        const double rate = i.rate;
        u64 bits;
        std::memcpy(&bits, &rate, 8);
        put_id(audio, 0xB5);
        put_size(audio, 8);
        put_be(audio, bits, 8);
        put_uint(audio, 0x9F, i.channels);
        put_uint(audio, 0x6264, 16);
        put_node(entry, 0xE1, audio);
        put_node(list, 0xAE, entry);
        const u64 count = (i.payload_size + i.block_align - 1) / i.block_align;
        const double ms = i.frames ? i.frames * 1000.0 / i.rate / (double)count : 100.0;
        for (u32 k = 0; k < count; k++) {
            const u32 at = k * i.block_align;
            packets.push_back({(u32)(k * ms), t, at, (u32)std::min<size_t>(i.block_align, i.payload_size - at)});
        }
    }
    put_node(seg, 0x1654AE6B, list);
    // by time, as in any film: nothing has to wait in ffmpeg's queues
    std::stable_sort(packets.begin(), packets.end(), [](const Packet &a, const Packet &b) { return a.ms < b.ms; });
    std::vector<u8> cluster;
    for (size_t p = 0; p < packets.size();) {
        const u32 start = packets[p].ms;
        cluster.clear();
        put_uint(cluster, 0xE7, start);
        for (; p < packets.size() && packets[p].ms - start < 10000 && cluster.size() < (1u << 20); p++) {
            const Packet &k = packets[p];
            put_id(cluster, 0xA3);
            put_size(cluster, 4 + k.size);
            cluster.push_back((u8)(0x80 | (k.track + 1)));
            put_be(cluster, k.ms - start, 2);
            cluster.push_back(0x80);
            const u8 *d = tracks[k.track].info.payload + k.at;
            cluster.insert(cluster.end(), d, d + k.size);
        }
        put_node(seg, 0x1F43B675, cluster);
    }
    out.reserve(out.size() + seg.size() + 16);
    put_node(out, 0x18538067, seg);
    return out;
}

// The sample bytes of every track; false when the stream is not what it should be.
bool read_matroska(const std::vector<u8> &b, std::vector<std::vector<u8>> &out) {
    size_t p = 0;
    auto number = [&](bool id, u64 &v) {
        if (p >= b.size() || !b[p]) return false;
        int n = 1;
        while (!(b[p] & (0x80 >> (n - 1)))) n++;
        if (b.size() - p < (size_t)n) return false;
        v = id ? b[p] : b[p] & (0x7F >> (n - 1));
        for (int i = 1; i < n; i++) v = (v << 8) | b[p + i];
        p += (size_t)n;
        return true;
    };
    while (p < b.size()) {
        u64 id, size;
        if (!number(true, id) || !number(false, size)) return false;
        if (id == 0x18538067 || id == 0x1F43B675 || id == 0xA0) continue;  // segment, cluster, block group: go in
        if (size > b.size() - p) return false;
        const size_t end = p + (size_t)size;
        if (id == 0xA3 || id == 0xA1) {
            u64 track;
            if (!number(false, track) || !track || track > out.size() || end - p < 3 || (b[p + 2] & 0x06)) return false;
            out[(size_t)track - 1].insert(out[(size_t)track - 1].end(), b.begin() + (std::ptrdiff_t)(p + 3), b.begin() + (std::ptrdiff_t)end);
        }
        p = end;
    }
    return true;
}

std::atomic<bool> g_many_works{true};  // until an ffmpeg turns up that cannot do it

void to_pcm(const XwmInfo &info, const std::vector<u8> &bytes, Pcm &out) {
    out = Pcm();
    out.rate = info.rate;
    out.channels = info.channels;
    size_t frames = bytes.size() / (2 * info.channels);
    if (info.frames && info.frames < frames) frames = info.frames;  // drop decoder padding
    out.samples.resize(frames * info.channels);
    std::memcpy(out.samples.data(), bytes.data(), out.samples.size() * 2);
}

}  // namespace

void ffmpeg_decode_xwms(const std::string &ffmpeg, std::vector<XwmJob> &jobs) {
    std::vector<size_t> alone, many;
    std::vector<Track> tracks;
    for (size_t i = 0; i < jobs.size(); i++) {
        XwmJob &j = jobs[i];
        Track t;
        const bool plain = g_many_works && many.size() < 100 && parse_xwm(j.data, j.size, t.info, nullptr) && t.info.format_tag == 0x161 &&
                           !t.info.extra && t.info.channels <= 2 && t.info.payload_size && t.info.block_align > 1 && t.info.avg_bytes;
        if (!plain) {
            alone.push_back(i);
            continue;
        }
        t.header = known_header(t.info);
        many.push_back(i);
        tracks.push_back(t);
    }
    if (many.size() == 1) {
        alone.push_back(many[0]);
        many.clear();
    }
    if (!many.empty()) {
        std::vector<u8> bytes;
        std::string log, spawn_err;
        std::vector<std::vector<u8>> got(many.size());
        bool ok;
        {
            const std::vector<u8> in = make_matroska(tracks);
            ok = run_ffmpeg(ffmpeg, kFfmpegManyArgs, in.data(), in.size(), bytes, log, &spawn_err);
        }
        ok = ok && log.empty() && read_matroska(bytes, got);
        for (size_t k = 0; ok && k < many.size(); k++) ok = got[k].size() >= 2 * tracks[k].info.channels;
        if (ok) {
            for (size_t k = 0; k < many.size(); k++) {
                to_pcm(tracks[k].info, got[k], jobs[many[k]].out);
                std::vector<u8>().swap(got[k]);
                jobs[many[k]].ok = true;
            }
        } else {  // a damaged file among them, or a header not known yet
            bool culprit = false, clean = false;
            for (size_t k = 0; k < many.size(); k++) {
                XwmJob &j = jobs[many[k]];
                j.ok = ffmpeg_decode_xwm(ffmpeg, j.data, j.size, j.out, &j.error, &clean);
                culprit |= !j.ok || !clean || known_header(tracks[k].info) != tracks[k].header;
            }
            if (!culprit) g_many_works = false;
        }
    }
    for (size_t i : alone) jobs[i].ok = ffmpeg_decode_xwm(ffmpeg, jobs[i].data, jobs[i].size, jobs[i].out, &jobs[i].error);
}

bool ffmpeg_decode_xwm(const std::string &ffmpeg, const u8 *data, size_t size, Pcm &out, std::string *err, bool *clean) {
    XwmInfo info;
    if (!parse_xwm(data, size, info, err)) return false;
    if (info.channels > 2) {
        if (err) *err = "more than two channels";
        return false;
    }
    if (!info.payload_size) {
        if (err) *err = "xWMA file without audio data";
        return false;
    }
    const auto key = rate_key(info);
    const Header known = known_header(info);
    // The file as it is first (rate 0), then under the other rates; the first clean decode wins. A wrong rate has no
    // chance of a clean one: every packet's bit offsets and code tables depend on it.
    std::vector<Header> rates{{0, 0}};
    if (const u16 flags2 = xwm_flags2(info); flags2 && info.avg_bytes) rates.push_back({info.avg_bytes * 8, flags2});
    for (u32 r : xwm_repair_rates(info)) rates.push_back({r, 0});
    if (info.avg_bytes) rates.push_back({info.avg_bytes * 8, 0});  // as it is, but under a clean header
    if (known.first) {
        rates.erase(std::remove(rates.begin(), rates.end(), known), rates.end());
        rates.insert(rates.begin(), known);
    }
    Attempt best, first;
    bool found = false;
    for (size_t i = 0; i < rates.size() && !found; i++) {
        Attempt a;
        const u32 rate = rates[i].first;
        if (rate) {
            const std::vector<u8> copy = xwm_with_rate(info, rate, rates[i].second);
            a.ran = run_ffmpeg(ffmpeg, kFfmpegArgs, copy.data(), copy.size(), a.bytes, a.log, &a.spawn_err);
        } else {
            a.ran = run_ffmpeg(ffmpeg, kFfmpegArgs, data, size, a.bytes, a.log, &a.spawn_err);
        }
        if (!a.spawn_err.empty()) {
            if (err) *err = a.spawn_err;
            return false;
        }
        if (!rate) first = a;
        if (a.clean(info)) {
            found = true;
            if (rate && rates[i] != known) {
                std::lock_guard<std::mutex> lock(g_rate_mutex);
                g_rate[key] = rates[i];
            }
            best = std::move(a);
        } else if ((!rate || rate == info.measured_bps) && a.whole(info) &&
                   (!best.ran || a.messages() < best.messages())) {
            best = std::move(a);
        }
    }
    if (!found && !best.ran) {
        if (err) {
            *err = "ffmpeg failed to decode xWMA (" + std::to_string(info.rate) + " Hz x" + std::to_string(info.channels) +
                   ", header " + std::to_string(info.avg_bytes * 8) + " bit/s, measured " + std::to_string(info.measured_bps) +
                   ", block " + std::to_string(info.block_align) + "): " + first.log.substr(0, first.log.find('\n'));
        }
        return false;
    }
    if (clean) *clean = found;
    to_pcm(info, best.bytes, out);
    return true;
}

}  // namespace oskaud
