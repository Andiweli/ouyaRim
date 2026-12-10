#include "platform/file.h"

#include <stdatomic.h>

#include "core/log.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#define SCE_ERRNO_ENOENT_CODE ((int)0x80010002)

static SceUID s_game_thread = -1;
static OskFileSyncStats s_sync;

static OskResult open_file(OskFile *f, const char *path);

OskResult osk_file_open(OskFile *f, const char *path)
{
    if (!(s_game_thread >= 0 && sceKernelGetThreadId() == s_game_thread))
        return open_file(f, path);
    u64 t0 = sceKernelGetProcessTimeWide();
    OskResult r = open_file(f, path);
    u32 us = (u32)(sceKernelGetProcessTimeWide() - t0);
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
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0)
        return fd == SCE_ERRNO_ENOENT_CODE ? OSK_ERR_NOT_FOUND : OSK_ERR_IO;
    SceIoStat st;
    if (sceIoGetstatByFd(fd, &st) < 0) {
        sceIoClose(fd);
        return OSK_ERR_IO;
    }
    f->fd = fd;
    f->size = (u64)st.st_size;
    return OSK_OK;
}


void osk_file_mark_game_thread(void) { s_game_thread = sceKernelGetThreadId(); }
const OskFileSyncStats *osk_file_game_thread_stats(void) { return &s_sync; }

static s64 read_at(OskFile *f, u64 offset, void *dst, size_t size);

s64 osk_file_read_at(OskFile *f, u64 offset, void *dst, size_t size)
{
    if (s_game_thread < 0 || sceKernelGetThreadId() != s_game_thread)
        return read_at(f, offset, dst, size);
    u64 t0 = sceKernelGetProcessTimeWide();
    s64 r = read_at(f, offset, dst, size);
    u32 us = (u32)(sceKernelGetProcessTimeWide() - t0);
    s_sync.reads++;
    s_sync.bytes += r > 0 ? (u64)r : 0;
    s_sync.us += us;
    if (us > s_sync.max_us)
        s_sync.max_us = us;
    return r;
}

static atomic_uint s_read_errors;
u32 osk_file_read_errors(void) { return atomic_load_explicit(&s_read_errors, memory_order_relaxed); }

static s64 read_at(OskFile *f, u64 offset, void *dst, size_t size)
{
    u8 *p = dst;
    size_t done = 0;
    while (done < size) {
        int r = sceIoPread((SceUID)f->fd, p + done, size - done, (SceOff)(offset + done));
        if (r < 0) {
            if (atomic_fetch_add_explicit(&s_read_errors, 1, memory_order_relaxed) < 8)
                OSK_LOGE("file: storage read error 0x%08X, %u of %u bytes at offset %llu, file size %llu", (unsigned)r,
                         (unsigned)(size - done), (unsigned)size, (unsigned long long)(offset + done),
                         (unsigned long long)f->size);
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
        sceIoClose((SceUID)f->fd);
    f->fd = -1;
}

OskResult osk_file_write_all(const char *path, const void *data, size_t size)
{
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0)
        return OSK_ERR_IO;
    const u8 *p = data;
    while (size) {
        int w = sceIoWrite(fd, p, size);
        if (w <= 0) {
            sceIoClose(fd);
            return OSK_ERR_IO;
        }
        p += w;
        size -= (size_t)w;
    }
    return sceIoClose(fd) >= 0 ? OSK_OK : OSK_ERR_IO;
}
