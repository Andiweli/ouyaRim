/* Save file system primitives, Vita (SceIo). sceIoRename does not replace an existing file, so replace() moves
 * the old save to .bak first, renames the temp file into place, then drops the .bak; a crash in between leaves
 * either the .bak or the new file, and osk_save_read_file falls back to the .bak. Owner: U1. */
#include "save/save.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/rtc.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

OskResult osk_savefs_mkdir(const char *path) {
    char p[512];
    snprintf(p, sizeof p, "%s", path);
    size_t n = strlen(p);
    if (n && p[n - 1] == '/') p[n - 1] = 0;
    for (char *s = strchr(p, ':') ? strchr(p, ':') + 2 : p + 1; *s; s++) { /* mkdir -p after "ux0:" */
        if (*s != '/') continue;
        *s = 0;
        sceIoMkdir(p, 0777);
        *s = '/';
    }
    sceIoMkdir(p, 0777);
    SceIoStat st;
    return sceIoGetstat(p, &st) >= 0 ? OSK_OK : OSK_ERR_IO;
}

OskResult osk_savefs_remove(const char *path) {
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return OSK_OK;
    return sceIoRemove(path) >= 0 ? OSK_OK : OSK_ERR_IO;
}

OskResult osk_savefs_replace(const char *tmp, const char *dst) {
    char bak[512];
    snprintf(bak, sizeof bak, "%s.bak", dst);
    SceIoStat st;
    int had = sceIoGetstat(dst, &st) >= 0;
    if (had) {
        osk_savefs_remove(bak);
        if (sceIoRename(dst, bak) < 0) return OSK_ERR_IO;
    }
    if (sceIoRename(tmp, dst) < 0) {
        if (had) sceIoRename(bak, dst); /* put the old save back */
        return OSK_ERR_IO;
    }
    if (had) sceIoRemove(bak);
    return OSK_OK;
}

OskResult osk_savefs_write(const char *path, const void *data, u32 size) {
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return OSK_ERR_IO;
    const u8 *p = (const u8 *)data;
    while (size) {
        int w = sceIoWrite(fd, p, size > (1u << 20) ? (1u << 20) : size);
        if (w <= 0) { sceIoClose(fd); return OSK_ERR_IO; }
        p += w;
        size -= (u32)w;
    }
    return sceIoClose(fd) >= 0 ? OSK_OK : OSK_ERR_IO;
}

u64 osk_savefs_now(void) {
    SceDateTime t;
    if (sceRtcGetCurrentClock(&t, 0) < 0) return 0;
    time_t tt = 0;
    if (sceRtcGetTime_t(&t, &tt) < 0) return 0;
    return (u64)tt;
}
