// xWMA decode through an external ffmpeg process (never linked).
#include "audio_encode.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>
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

static const char *const kFfmpegArgs[] = {"-v", "error", "-nostdin", "-f", "xwma", "-i", "pipe:0",
                                          "-f", "s16le", "-acodec", "pcm_s16le", "pipe:1"};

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

static bool run_ffmpeg(const std::string &ffmpeg, const u8 *data, size_t size, std::vector<u8> &bytes, std::string &log,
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
        for (const char *a : kFfmpegArgs) cmd += std::string(" ") + a;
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
static bool run_ffmpeg(const std::string &ffmpeg, const u8 *data, size_t size, std::vector<u8> &bytes, std::string &log,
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
        const char *argv[2 + sizeof kFfmpegArgs / sizeof kFfmpegArgs[0]] = {ffmpeg.c_str()};
        for (size_t i = 0; i < sizeof kFfmpegArgs / sizeof kFfmpegArgs[0]; i++) argv[1 + i] = kFfmpegArgs[i];
        // -nostdin only disables interactive key handling; the input pipe is still read.
        int rc = posix_spawnp(&pid, ffmpeg.c_str(), &fa, nullptr, const_cast<char **>(argv), environ);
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

}  // namespace

bool ffmpeg_decode_xwm(const std::string &ffmpeg, const u8 *data, size_t size, Pcm &out, std::string *err) {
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
    const auto key = std::make_tuple(info.rate, info.channels, info.block_align, info.avg_bytes);
    Header known{0, 0};
    {
        std::lock_guard<std::mutex> lock(g_rate_mutex);
        if (auto it = g_rate.find(key); it != g_rate.end()) known = it->second;
    }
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
            a.ran = run_ffmpeg(ffmpeg, copy.data(), copy.size(), a.bytes, a.log, &a.spawn_err);
        } else {
            a.ran = run_ffmpeg(ffmpeg, data, size, a.bytes, a.log, &a.spawn_err);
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
    const std::vector<u8> &bytes = best.bytes;
    out = Pcm();
    out.rate = info.rate;
    out.channels = info.channels;
    size_t frames = bytes.size() / (2 * info.channels);
    if (info.frames && info.frames < frames) frames = info.frames;  // drop decoder padding
    out.samples.resize(frames * info.channels);
    std::memcpy(out.samples.data(), bytes.data(), out.samples.size() * 2);
    return true;
}

}  // namespace oskaud
