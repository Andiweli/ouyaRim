#include "platform/file.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

OskResult osk_file_open(OskFile *f, const char *path)
{
    f->fd = -1;
    f->size = 0;
    int fd = open(path, O_RDONLY);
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

s64 osk_file_read_at(OskFile *f, u64 offset, void *dst, size_t size)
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

OskResult osk_file_write_all(const char *path, const void *data, size_t size)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return OSK_ERR_IO;
    const u8 *p = data;
    while (size) {
        ssize_t w = write(fd, p, size);
        if (w <= 0) {
            close(fd);
            return OSK_ERR_IO;
        }
        p += w;
        size -= (size_t)w;
    }
    return close(fd) == 0 ? OSK_OK : OSK_ERR_IO;
}
