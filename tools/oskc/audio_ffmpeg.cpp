// xWMA decode through an external ffmpeg process (never linked).
#include "audio_encode.h"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace oskaud {

bool ffmpeg_decode_xwm(const std::string &ffmpeg, const u8 *data, size_t size, Pcm &out, std::string *err) {
    XwmInfo info;
    if (!parse_xwm(data, size, info, err)) return false;
    if (info.channels > 2) {
        if (err) *err = "more than two channels";
        return false;
    }
    static std::once_flag once;
    std::call_once(once, [] { std::signal(SIGPIPE, SIG_IGN); });

    int in[2], po[2];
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
        for (int fd : {in[0], in[1], po[0], po[1]}) fcntl(fd, F_SETFD, FD_CLOEXEC);
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, in[0], 0);
        posix_spawn_file_actions_adddup2(&fa, po[1], 1);
        const char *argv[] = {ffmpeg.c_str(), "-v", "error", "-nostdin", "-f", "xwma", "-i", "pipe:0",
                              "-f", "s16le", "-acodec", "pcm_s16le", "pipe:1", nullptr};
        // -nostdin only disables interactive key handling; the input pipe is still read.
        int rc = posix_spawnp(&pid, ffmpeg.c_str(), &fa, nullptr, const_cast<char **>(argv), environ);
        posix_spawn_file_actions_destroy(&fa);
        close(in[0]);
        close(po[1]);
        if (rc) {
            close(in[1]);
            close(po[0]);
            if (err) *err = std::string("cannot run ") + ffmpeg + ": " + std::strerror(rc);
            return false;
        }
    }
    fcntl(in[1], F_SETFL, O_NONBLOCK);
    std::vector<u8> bytes;
    size_t sent = 0;
    u8 buf[65536];
    bool writing = true, reading = true;
    while (reading) {
        pollfd fds[2] = {{po[0], POLLIN, 0}, {writing ? in[1] : -1, POLLOUT, 0}};
        if (poll(fds, 2, -1) < 0) {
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
    }
    if (writing) close(in[1]);
    close(po[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || bytes.size() < 2 * info.channels) {
        if (err) *err = "ffmpeg failed to decode xWMA";
        return false;
    }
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
