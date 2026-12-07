#include "platform/file.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

#define SCE_ERRNO_ENOENT_CODE ((int)0x80010002)

OskResult osk_file_open(OskFile *f, const char *path)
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

s64 osk_file_read_at(OskFile *f, u64 offset, void *dst, size_t size)
{
    u8 *p = dst;
    size_t done = 0;
    while (done < size) {
        int r = sceIoPread((SceUID)f->fd, p + done, size - done, (SceOff)(offset + done));
        if (r < 0)
            return OSK_ERR_IO;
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
