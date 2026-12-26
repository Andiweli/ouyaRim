#include "platform/file.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <pthread.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

static pthread_t s_game_thread;
static int s_game_thread_set;
static OskFileSyncStats s_sync;

/* T-P4: OSK_SYNC_IO_TRACE=1 prints a backtrace for every counted game-thread file call (find the caller). */
static void trace(const char *what, u64 offset, size_t size)
{
    static int on = -1;
    if (on < 0) on = getenv("OSK_SYNC_IO_TRACE") != NULL;
    if (!on) return;
    fprintf(stderr, "[sync_io] %s offset %llu size %zu\n", what, (unsigned long long)offset, size);
}

static u64 now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000u + (u64)ts.tv_nsec / 1000u;
}

static OskResult open_file(OskFile *f, const char *path);

OskResult osk_file_open(OskFile *f, const char *path)
{
    if (!(s_game_thread_set && pthread_equal(pthread_self(), s_game_thread)))
        return open_file(f, path);
    u64 t0 = now_us();
    OskResult r = open_file(f, path);
    u32 us = (u32)(now_us() - t0);
    trace(path, 0, 0);
    s_sync.opens++;
    s_sync.us += us;
    if (us > s_sync.max_us)
        s_sync.max_us = us;
    return r;
}

static OskResult open_file(OskFile *f, const char *path)
{
    f->fd = -1;
    f->size = 0;
    int fd;
    do {
        char mp[1024];
        fd = open(osk_path_map(path, 0, mp, sizeof mp), O_RDONLY);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0)
        return errno == ENOENT ? OSK_ERR_NOT_FOUND : OSK_ERR_IO;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        return OSK_ERR_IO;
    }
    f->fd = fd;
    f->size = (u64)st.st_size;
    return OSK_OK;
}


void osk_file_mark_game_thread(void) { s_game_thread = pthread_self(); s_game_thread_set = 1; }
const OskFileSyncStats *osk_file_game_thread_stats(void) { return &s_sync; }
u32 osk_file_read_errors(void) { return 0; }


static s64 read_at(OskFile *f, u64 offset, void *dst, size_t size);

/* A bad card: OSK_DAMAGE_READS="SEED RATE [FROM]" spoils one read in RATE (a byte, a word, a sector of zeros or of noise), the
 * same ones every time for a seed; FROM: only after that many reads. For finding what a damaged file does to the game (osk-sim, sanitizers). */
static u32 s_dmg_seed, s_dmg_rate, s_dmg_from;
static void damage_init(void)
{
    const char *e = getenv("OSK_DAMAGE_READS");
    if (e) sscanf(e, "%u %u %u", &s_dmg_seed, &s_dmg_rate, &s_dmg_from);
}
static s64 read_maybe_damaged(OskFile *f, u64 offset, void *dst, size_t size)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    static atomic_uint nread;
    pthread_once(&once, damage_init);
    s64 r = read_at(f, offset, dst, size);
    if (!s_dmg_rate || r <= 0 || atomic_fetch_add(&nread, 1u) < s_dmg_from) return r;
    u64 x = (offset * 0x9E3779B97F4A7C15ull) ^ (f->size << 20) ^ size ^ ((u64)s_dmg_seed << 40);
#define NEXT (x ^= x >> 12, x ^= x << 25, x ^= x >> 27, (u32)((x * 0x2545F4914F6CDD1Dull) >> 32))
    (void)NEXT;
    if (NEXT % s_dmg_rate) return r;
    u8 *p = dst;
    const size_t head = NEXT % 2u && r > 256 ? 256 : (size_t)r; /* half of them in the header */
    size_t at = NEXT % head;
    const u32 kind = NEXT % 5u, v = NEXT;
    size_t n = kind == 0 ? 1 : kind < 3 ? 4 : 512;
    if (kind) at &= ~(size_t)3;
    if (n > (size_t)r - at) n = (size_t)r - at;
    for (size_t i = 0; i < n; i++) p[at + i] = kind < 2 ? (u8)(v >> 8u * (i & 3u)) : kind == 2 ? (v & 1u ? 0xFFu : 0u) : kind == 3 ? 0u : (u8)NEXT;
#undef NEXT
    if (getenv("OSK_DAMAGE_LOG")) fprintf(stderr, "damaged read: file of %llu bytes, %llu + %zu (%zu bytes, kind %u)\n", (unsigned long long)f->size, (unsigned long long)offset, at, n, kind);
    return r;
}

s64 osk_file_read_at(OskFile *f, u64 offset, void *dst, size_t size)
{
    if (!s_game_thread_set || !pthread_equal(pthread_self(), s_game_thread))
        return read_maybe_damaged(f, offset, dst, size);
    u64 t0 = now_us();
    s64 r = read_maybe_damaged(f, offset, dst, size);
    u32 us = (u32)(now_us() - t0);
    trace("read", offset, size);
    s_sync.reads++;
    s_sync.bytes += r > 0 ? (u64)r : 0;
    s_sync.us += us;
    if (us > s_sync.max_us)
        s_sync.max_us = us;
    return r;
}

static s64 read_at(OskFile *f, u64 offset, void *dst, size_t size)
{
    u8 *p = dst;
    size_t done = 0;
    while (done < size) {
        ssize_t r = pread((int)f->fd, p + done, size - done, (off_t)(offset + done));
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return OSK_ERR_IO;
        }
        if (r == 0)
            break;
        done += (size_t)r;
    }
    return (s64)done;
}

void osk_file_close(OskFile *f)
{
    if (f->fd >= 0)
        close((int)f->fd);
    f->fd = -1;
}

static atomic_uint s_tmp_seq;

OskResult osk_file_write_all(const char *path, const void *data, size_t size)
{
    char mp[1024];
    path = osk_path_map(path, 1, mp, sizeof mp);
    char tmp[1024];
    unsigned seq = atomic_fetch_add_explicit(&s_tmp_seq, 1u, memory_order_relaxed);
    int use_tmp = snprintf(tmp, sizeof tmp, "%s.tmp.%u.%u", path, (unsigned)getpid(), seq) < (int)sizeof tmp;
    const char *wpath = use_tmp ? tmp : path;
    int fd;
    do {
        fd = open(wpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0)
        return OSK_ERR_IO;
    const u8 *p = data;
    while (size) {
        ssize_t w = write(fd, p, size);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            close(fd);
            if (use_tmp)
                unlink(tmp);
            return OSK_ERR_IO;
        }
        if (w == 0) {
            close(fd);
            if (use_tmp)
                unlink(tmp);
            return OSK_ERR_IO;
        }
        p += w;
        size -= (size_t)w;
    }
    int ok = 1;
    while (fsync(fd) < 0) {
        if (errno == EINTR)
            continue;
        if (errno != EINVAL && errno != EROFS)
            ok = 0;
        break;
    }
    if (close(fd) != 0)
        ok = 0;
    if (!ok) {
        if (use_tmp)
            unlink(tmp);
        return OSK_ERR_IO;
    }
    if (use_tmp && rename(tmp, path) != 0) {
        unlink(tmp);
        return OSK_ERR_IO;
    }
    return OSK_OK;
}
