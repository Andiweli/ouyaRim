#include "platform/file.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* The system lets a program have about 64 files open (HARDWARE 2026-12-11: with 60 paks mounted the next ones, the menus
 * and the scripts among them, "cannot open"). An OskFile is a place in this table; at most MAX_OPEN of them hold a real
 * file, the one read longest ago gives its up. */
#define MAX_FILES 256
#define MAX_OPEN 40
#define MAX_RETIRED_FDS 4
typedef struct Slot {
    char *path;
    SceUID fd;      /* -1: not open just now */
    u32 users;      /* reads going on */
    u32 last;
    s64 size;
    SceUID retired[MAX_RETIRED_FDS]; /* stale FDs waiting until users == 0 to close safely */
    u32 nretired;
} Slot;
static Slot s_slot[MAX_FILES];
static u32 s_open_count, s_clock;
static atomic_int s_lock = -1; /* made by the first open */

static void lock(void) { sceKernelLockMutex(atomic_load(&s_lock), 1, NULL); }
static void unlock(void) { sceKernelUnlockMutex(atomic_load(&s_lock), 1); }
static void lock_make(void)
{
    if (atomic_load(&s_lock) >= 0)
        return;
    int none = -1;
    const SceUID mine = sceKernelCreateMutex("osk_files", 0, 0, NULL);
    if (!atomic_compare_exchange_strong(&s_lock, &none, mine)) /* another thread's first open was quicker */
        sceKernelDeleteMutex(mine);
}

/* (locked) */
static void slot_drain_retired(Slot *s)
{
    for (u32 i = 0; i < s->nretired; i++) {
        if (s->retired[i] >= 0)
            sceIoClose(s->retired[i]);
    }
    s->nretired = 0;
}

static void slot_shut(Slot *s)
{
    if (s->fd < 0)
        return;
    sceIoClose(s->fd);
    s->fd = -1;
    s_open_count--;
}

/* (locked) Detach a stale FD so slot_open opens a fresh one immediately even when other readers are active. */
static void slot_retire_stale(Slot *s, SceUID stale_fd)
{
    if (s->fd != stale_fd || stale_fd < 0)
        return;
    if (s->users <= 1) {
        slot_shut(s);
        return;
    }
    s->fd = -1;
    s_open_count--;
    if (s->nretired < MAX_RETIRED_FDS)
        s->retired[s->nretired++] = stale_fd;
    else
        sceIoClose(stale_fd);
}

/* (locked) A real file for the slot: >= 0, or the system's error. */
static SceUID slot_open(Slot *s)
{
    s->last = ++s_clock;
    if (s->fd >= 0)
        return s->fd;
    if (s_open_count >= MAX_OPEN) {
        Slot *old = NULL;
        for (u32 i = 0; i < MAX_FILES; i++)
            if (s_slot[i].path && s_slot[i].fd >= 0 && !s_slot[i].users && (!old || s_slot[i].last < old->last))
                old = &s_slot[i];
        if (old)
            slot_shut(old);
    }
    SceUID fd = sceIoOpen(s->path, SCE_O_RDONLY, 0);
    if (fd < 0 && fd != SCE_ERRNO_ENOENT_CODE) { /* no room for one more, perhaps: the one read longest ago gives its up */
        Slot *old = NULL;
        for (u32 i = 0; i < MAX_FILES; i++)
            if (s_slot[i].path && s_slot[i].fd >= 0 && !s_slot[i].users && (!old || s_slot[i].last < old->last))
                old = &s_slot[i];
        if (old) {
            slot_shut(old);
            fd = sceIoOpen(s->path, SCE_O_RDONLY, 0);
        }
    }
    if (fd >= 0) {
        s->fd = fd;
        s_open_count++;
    }
    return fd;
}

static OskResult open_file(OskFile *f, const char *path)
{
    f->fd = -1;
    f->size = 0;
    lock_make();
    lock();
    Slot *s = NULL;
    for (u32 i = 0; i < MAX_FILES && !s; i++)
        if (!s_slot[i].path)
            s = &s_slot[i];
    char *copy = s ? strdup(path) : NULL;
    if (!copy) {
        unlock();
        return OSK_ERR_IO;
    }
    s->path = copy;
    s->fd = -1;
    s->users = 0;
    s->nretired = 0;
    for (u32 i = 0; i < MAX_FILES; i++) { /* open already (is it there? and then the pak): the first read opens it again */
        if (&s_slot[i] == s || !s_slot[i].path || strcmp(s_slot[i].path, path))
            continue;
        s->size = s_slot[i].size;
        unlock();
        f->fd = (intptr_t)(s - s_slot);
        f->size = (u64)s->size;
        return OSK_OK;
    }
    SceIoStat st;
    SceUID fd = slot_open(s);
    int bad = fd < 0 ? (int)fd : sceIoGetstatByFd(fd, &st);
    if (bad < 0) {
        slot_shut(s);
        free(s->path);
        s->path = NULL;
        unlock();
        if (bad != SCE_ERRNO_ENOENT_CODE)
            OSK_LOGW("file: cannot open %s: 0x%08X", path, (unsigned)bad);
        return bad == SCE_ERRNO_ENOENT_CODE ? OSK_ERR_NOT_FOUND : OSK_ERR_IO;
    }
    s->size = st.st_size;
    unlock();
    f->fd = (intptr_t)(s - s_slot);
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
    if (f->fd < 0)
        return OSK_ERR_IO;
    Slot *s = &s_slot[f->fd];
    u8 *p = dst;
    size_t done = 0;
    /* a file that went stale (the Vita slept) is opened anew; the card itself may take a moment to come back */
    int again = s_game_thread >= 0 && sceKernelGetThreadId() == s_game_thread ? 3 : 20;
    const int most = again;
    lock();
    s->users++;
    SceUID fd = slot_open(s);
    unlock();
    s64 result = OSK_ERR_IO;
    for (;;) {
        if (done == size) {
            result = (s64)done;
            break;
        }
        int r = fd < 0 ? (int)fd : sceIoPread(fd, p + done, size - done, (SceOff)(offset + done));
        if (r == 0) {
            result = (s64)done;
            break;
        }
        if (r > 0) {
            done += (size_t)r;
            continue;
        }
        if (!again) {
            fd = r;
            break;
        }
        if (again-- != most) /* (the first time at once) */
            sceKernelDelayThread(50 * 1000);
        lock();
        slot_retire_stale(s, fd);
        fd = slot_open(s);
        unlock();
    }
    if (result < 0 && atomic_fetch_add_explicit(&s_read_errors, 1, memory_order_relaxed) < 8)
        OSK_LOGE("file: storage read error 0x%08X, %u of %u bytes at offset %llu, %s", (unsigned)fd, (unsigned)(size - done),
                 (unsigned)size, (unsigned long long)(offset + done), s->path);
    lock();
    s->users--;
    if (s->users == 0 && s->nretired)
        slot_drain_retired(s);
    unlock();
    return result;
}

void osk_file_close(OskFile *f)
{
    if (f->fd >= 0) {
        Slot *s = &s_slot[f->fd];
        lock();
        slot_shut(s);
        slot_drain_retired(s);
        free(s->path);
        s->path = NULL;
        unlock();
    }
    f->fd = -1;
}

OskResult osk_file_write_all(const char *path, const void *data, size_t size)
{
    char tmp[512], bak[512];
    int use_tmp = snprintf(tmp, sizeof tmp, "%s.tmp", path) < (int)sizeof tmp &&
                  snprintf(bak, sizeof bak, "%s.bak", path) < (int)sizeof bak;
    const char *wpath = use_tmp ? tmp : path;
    SceUID fd = sceIoOpen(wpath, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0 && s_lock >= 0) {
        /* Evict an idle read slot if we hit the Vita open-FD limit and retry once */
        lock();
        Slot *old = NULL;
        for (u32 i = 0; i < MAX_FILES; i++)
            if (s_slot[i].path && s_slot[i].fd >= 0 && !s_slot[i].users && (!old || s_slot[i].last < old->last))
                old = &s_slot[i];
        if (old)
            slot_shut(old);
        unlock();
        fd = sceIoOpen(wpath, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    }
    if (fd < 0)
        return OSK_ERR_IO;
    const u8 *p = data;
    while (size) {
        size_t chunk = size > (1u << 20) ? (1u << 20) : size;
        int w = sceIoWrite(fd, p, chunk);
        if (w <= 0) {
            sceIoClose(fd);
            if (use_tmp)
                sceIoRemove(tmp);
            return OSK_ERR_IO;
        }
        p += w;
        size -= (size_t)w;
    }
    if (sceIoClose(fd) < 0) {
        if (use_tmp)
            sceIoRemove(tmp);
        return OSK_ERR_IO;
    }
    if (!use_tmp)
        return OSK_OK;
    SceIoStat st;
    int had = sceIoGetstat(path, &st) >= 0;
    if (had) {
        sceIoRemove(bak);
        if (sceIoRename(path, bak) < 0) {
            sceIoRemove(tmp);
            return OSK_ERR_IO;
        }
    }
    if (sceIoRename(tmp, path) < 0) {
        if (had)
            sceIoRename(bak, path);
        sceIoRemove(tmp);
        return OSK_ERR_IO;
    }
    if (had)
        sceIoRemove(bak);
    return OSK_OK;
}
