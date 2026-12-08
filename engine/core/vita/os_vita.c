#include "core/os.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <string.h>

OSK_STATIC_ASSERT(sizeof(SceKernelLwMutexWork) <= sizeof(((OskOsLock *)0)->storage), "lock storage");

u64 osk_os_time_us(void)
{
    return sceKernelGetProcessTimeWide();
}

u32 osk_os_thread_id(void)
{
    return (u32)sceKernelGetThreadId();
}

void osk_os_lock(OskOsLock *l)
{
    SceKernelLwMutexWork *work = (SceKernelLwMutexWork *)l->storage;
    if (atomic_load_explicit(&l->state, memory_order_acquire) != 2) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&l->state, &expected, 1)) {
            sceKernelCreateLwMutex(work, "osk_core_lock", 0, 0, NULL);
            atomic_store_explicit(&l->state, 2, memory_order_release);
        } else {
            while (atomic_load_explicit(&l->state, memory_order_acquire) != 2)
                sceKernelDelayThread(10);
        }
    }
    sceKernelLockLwMutex(work, 1, NULL);
}

void osk_os_unlock(OskOsLock *l)
{
    sceKernelUnlockLwMutex((SceKernelLwMutexWork *)l->storage, 1);
}

void osk_os_console(int level, const char *line)
{
    (void)level;
    sceClibPrintf("%s", line);
}

int osk_os_file_create(const char *path)
{
    char tmp[256];
    size_t n = strlen(path);
    if (n >= sizeof tmp)
        return -1;
    memcpy(tmp, path, n + 1);
    /* Skip the "ux0:" device prefix, then create each directory level. */
    char *p = strchr(tmp, ':');
    p = p ? p + 1 : tmp;
    if (*p == '/')
        p++;
    for (; *p; p++) {
        if (*p == '/') {
            *p = 0;
            sceIoMkdir(tmp, 0777);
            *p = '/';
        }
    }
    return sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
}

int osk_os_file_write(int fd, const void *data, u32 size)
{
    const u8 *p = data;
    u32 left = size;
    while (left) {
        int w = sceIoWrite(fd, p, left);
        if (w <= 0)
            return -1;
        p += w;
        left -= (u32)w;
    }
    return (int)size;
}

void osk_os_file_close(int fd)
{
    sceIoClose(fd);
}

const char *osk_os_default_log_path(void)
{
    return "ux0:data/opensk/log.txt";
}

typedef struct OsThreadArgs { int (*fn)(void *); void *arg; } OsThreadArgs;

static int os_thread_entry(SceSize args, void *argp)
{
    (void)args;
    OsThreadArgs a = *(OsThreadArgs *)argp;
    return a.fn(a.arg);
}

int osk_os_thread_start(const char *name, int (*fn)(void *), void *arg)
{
    /* 0x10000100 = default user priority; +24 = below the game, stream IO and audio threads */
    SceUID id = sceKernelCreateThread(name, os_thread_entry, 0x10000100 + 24, 16 * 1024, 0, 0, NULL);
    if (id < 0)
        return -1;
    OsThreadArgs a = {fn, arg}; /* copied onto the new thread's stack by sceKernelStartThread */
    if (sceKernelStartThread(id, sizeof a, &a) < 0) {
        sceKernelDeleteThread(id);
        return -1;
    }
    return 0;
}

void osk_os_sleep_us(u32 us)
{
    sceKernelDelayThread(us);
}
