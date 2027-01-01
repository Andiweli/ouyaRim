#include "platform/file_list.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/log.h"

#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#define ENOENT_CODE ((int)0x80010002)

/* the system's own (-Wl,--wrap) */
SceUID __real_sceIoOpen(const char *file, int flags, SceMode mode);
int __real_sceIoGetstat(const char *file, SceIoStat *stat);
int __real_sceIoMkdir(const char *dir, SceMode mode);
int __real_sceIoRmdir(const char *path);
int __real_sceIoRemove(const char *file);
int __real_sceIoRename(const char *oldname, const char *newname);

static atomic_int s_on;
static SceUID s_lock = -1;
static SceIoStat *s_stat; /* one for every name of the list */
static int s_stat_good;   /* the folder says of its files what the system says when it is asked for one */
static u32 s_count, s_absent, s_there;

static void lock(void) { sceKernelLockMutex(s_lock, 1, NULL); }
static void unlock(void) { sceKernelUnlockMutex(s_lock, 1); }

/* 1 = every name of the folder is in the list */
static int fill(const char *folder) {
    s_count = 0;
    s_stat_good = 0;
    char big[256 + 128] = "";
    if (!osk_file_list_new(folder)) return 0;
    snprintf(big, sizeof big, "%.*s", (int)strlen(folder) - 1, folder); /* without its last slash */
    const SceUID d = sceIoDopen(big);
    if (d < 0) return 0;
    SceIoDirent e;
    SceOff big_size = 0;
    u32 cap = 0;
    int r;
    big[0] = 0;
    memset(&e, 0, sizeof e);
    while ((r = sceIoDread(d, &e)) > 0) {
        if (s_count == cap) {
            cap = cap ? cap * 2u : 256u;
            SceIoStat *m = (SceIoStat *)realloc(s_stat, cap * sizeof *m);
            if (!m) break;
            s_stat = m;
        }
        if (!osk_file_list_add(e.d_name)) break;
        s_stat[s_count++] = e.d_stat;
        if (SCE_S_ISREG(e.d_stat.st_mode) && e.d_stat.st_size > big_size) {
            big_size = e.d_stat.st_size;
            snprintf(big, sizeof big, "%s%s", folder, e.d_name);
        }
        memset(&e, 0, sizeof e);
    }
    sceIoDclose(d);
    SceIoStat st; /* asked once: the biggest file, which is a pak and not the log */
    s_stat_good = big[0] && __real_sceIoGetstat(big, &st) >= 0 && st.st_size == big_size && SCE_S_ISREG(st.st_mode);
    return r == 0 && s_count > 0;
}

void osk_file_list_begin(const char *folder) {
    const u64 t0 = sceKernelGetProcessTimeWide();
    if (s_lock < 0) s_lock = sceKernelCreateMutex("osk_file_list", 0, 0, NULL);
    if (s_lock < 0 || atomic_load(&s_on)) return;
    const int ok = fill(folder);
    OSK_LOGI("files: %s has %u names, read in %u us%s%s", folder, (unsigned)s_count, (unsigned)(sceKernelGetProcessTimeWide() - t0),
             s_stat_good ? "" : ", sizes not usable", ok ? "" : ", list NOT used");
    s_absent = s_there = 0;
    atomic_store(&s_on, ok);
}

void osk_file_list_end(void) {
    if (!atomic_exchange(&s_on, 0)) return;
    lock();
    osk_file_list_free();
    free(s_stat);
    s_stat = NULL;
    unlock();
    OSK_LOGI("files: the list answered for %u files that are not there and %u that are", (unsigned)s_absent, (unsigned)s_there);
}

static OskFileListIs is(const char *path, SceIoStat *st) {
    if (!atomic_load(&s_on)) return OSK_FILE_LIST_ASK;
    lock();
    u32 i = 0;
    OskFileListIs r = atomic_load(&s_on) ? osk_file_list_find(path, &i) : OSK_FILE_LIST_ASK;
    if (r == OSK_FILE_LIST_ABSENT) s_absent++;
    if (r == OSK_FILE_LIST_THERE && st) {
        if (s_stat_good) *st = s_stat[i], s_there++;
        else r = OSK_FILE_LIST_ASK;
    }
    unlock();
    return r;
}

static void changed(const char *path) {
    if (!atomic_load(&s_on)) return;
    lock();
    osk_file_list_changed(path);
    unlock();
}

SceUID __wrap_sceIoOpen(const char *file, int flags, SceMode mode) {
    if (flags & (SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC | SCE_O_APPEND)) changed(file);
    else if (is(file, NULL) == OSK_FILE_LIST_ABSENT) return ENOENT_CODE;
    return __real_sceIoOpen(file, flags, mode);
}

int __wrap_sceIoGetstat(const char *file, SceIoStat *stat) {
    const OskFileListIs r = is(file, stat);
    return r == OSK_FILE_LIST_ABSENT ? ENOENT_CODE : r == OSK_FILE_LIST_THERE ? 0 : __real_sceIoGetstat(file, stat);
}

int __wrap_sceIoMkdir(const char *dir, SceMode mode) {
    changed(dir);
    return __real_sceIoMkdir(dir, mode);
}

int __wrap_sceIoRmdir(const char *path) {
    changed(path);
    return __real_sceIoRmdir(path);
}

int __wrap_sceIoRemove(const char *file) {
    changed(file);
    return __real_sceIoRemove(file);
}

int __wrap_sceIoRename(const char *oldname, const char *newname) {
    changed(oldname);
    changed(newname);
    return __real_sceIoRename(oldname, newname);
}
