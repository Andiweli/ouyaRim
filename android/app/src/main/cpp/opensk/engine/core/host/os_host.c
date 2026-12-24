#include "core/os.h"
#include <android/log.h>

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

OSK_STATIC_ASSERT(sizeof(pthread_mutex_t) <= sizeof(((OskOsLock *)0)->storage), "lock storage");

u64 osk_os_time_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000u + (u64)ts.tv_nsec / 1000u;
}

u32 osk_os_thread_id(void)
{
    return (u32)(uintptr_t)pthread_self();
}

void osk_os_lock(OskOsLock *l)
{
    if (atomic_load_explicit(&l->state, memory_order_acquire) != 2) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&l->state, &expected, 1)) {
            pthread_mutex_init((pthread_mutex_t *)l->storage, NULL);
            atomic_store_explicit(&l->state, 2, memory_order_release);
        } else {
            while (atomic_load_explicit(&l->state, memory_order_acquire) != 2)
                sched_yield();
        }
    }
    pthread_mutex_lock((pthread_mutex_t *)l->storage);
}

void osk_os_unlock(OskOsLock *l)
{
    pthread_mutex_unlock((pthread_mutex_t *)l->storage);
}

void osk_os_console(int level, const char *line)
{
    __android_log_write(level >= 2 ? ANDROID_LOG_WARN : ANDROID_LOG_INFO, "ouyaRim", line);
}

int osk_os_file_create(const char *path)
{
    char tmp[512], mp[1024];
    path = osk_path_map(path, 1, mp, sizeof mp);
    size_t n = strlen(path);
    if (n >= sizeof tmp)
        return -1;
    memcpy(tmp, path, n + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
}

int osk_os_file_write(int fd, const void *data, u32 size)
{
    const u8 *p = data;
    u32 left = size;
    while (left) {
        ssize_t w = write(fd, p, left);
        if (w <= 0)
            return -1;
        p += w;
        left -= (u32)w;
    }
    return (int)size;
}

void osk_os_file_close(int fd)
{
    close(fd);
}

const char *osk_os_default_log_path(void)
{
    return NULL;
}

typedef struct OsThreadArgs { int (*fn)(void *); void *arg; } OsThreadArgs;

static void *os_thread_entry(void *p)
{
    OsThreadArgs a = *(OsThreadArgs *)p;
    free(p);
    a.fn(a.arg);
    return NULL;
}

int osk_os_thread_start(const char *name, int (*fn)(void *), void *arg)
{
    (void)name;
    OsThreadArgs *a = (OsThreadArgs *)malloc(sizeof *a);
    if (!a)
        return -1;
    a->fn = fn;
    a->arg = arg;
    pthread_t t;
    if (pthread_create(&t, NULL, os_thread_entry, a) != 0) {
        free(a);
        return -1;
    }
    pthread_detach(t);
    return 0;
}

void osk_os_sleep_us(u32 us)
{
    struct timespec ts = {(time_t)(us / 1000000u), (long)(us % 1000000u) * 1000};
    nanosleep(&ts, NULL);
}
