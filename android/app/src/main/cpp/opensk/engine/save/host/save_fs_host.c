/* Save file system primitives, host (POSIX): rename(2) replaces atomically. Owner: U1. */
#include "save/save.h"

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

OskResult osk_savefs_mkdir(const char *path) {
    char p[512], mp[1024];
    snprintf(p, sizeof p, "%s", osk_path_map(path, 1, mp, sizeof mp));
    for (char *s = p + 1; *s; s++) { /* mkdir -p */
        if (*s != '/') continue;
        *s = 0;
        mkdir(p, 0755);
        *s = '/';
    }
    if (mkdir(p, 0755) == 0 || errno == EEXIST) return OSK_OK;
    return OSK_ERR_IO;
}

OskResult osk_savefs_replace(const char *tmp, const char *dst) { char a[1024], b[1024]; return rename(osk_path_map(tmp, 1, a, sizeof a), osk_path_map(dst, 1, b, sizeof b)) == 0 ? OSK_OK : OSK_ERR_IO; }

OskResult osk_savefs_remove(const char *path) { char a[1024]; return (unlink(osk_path_map(path, 1, a, sizeof a)) == 0 || errno == ENOENT) ? OSK_OK : OSK_ERR_IO; }

OskResult osk_savefs_write(const char *path, const void *data, u32 size) {
    FILE *f = fopen(path, "wb");
    if (!f) return errno == ENOSPC ? OSK_ERR_NOMEM : OSK_ERR_IO;
    errno = 0;
    size_t n = size ? fwrite(data, 1, size, f) : 0;
    int ok = n == size && fflush(f) == 0 && fsync(fileno(f)) == 0;
    int full = !ok && errno == ENOSPC;
    if (fclose(f) != 0) full |= errno == ENOSPC, ok = 0;
    return ok ? OSK_OK : full ? OSK_ERR_NOMEM : OSK_ERR_IO;
}

u64 osk_savefs_now(void) { return (u64)time(NULL); }
