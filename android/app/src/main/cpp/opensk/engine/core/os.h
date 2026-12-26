/* PRIVATE to engine/core: the few OS services core needs without depending on engine/platform.
 * Implemented in core/vita/os_vita.c and core/host/os_host.c. Other modules use engine/platform. */
#ifndef OSK_CORE_OS_H
#define OSK_CORE_OS_H

#include <osk/types.h>
#include <stdatomic.h>

u64 osk_os_time_us(void);
u32 osk_os_thread_id(void);

/* Statically zero-initialisable mutex (created on first use). */
typedef struct OskOsLock {
    atomic_int state; /* 0 = not created, 1 = creating, 2 = ready */
    u64 storage[8];
} OskOsLock;

void osk_os_lock(OskOsLock *l);
void osk_os_unlock(OskOsLock *l);

void osk_os_console(int level, const char *line);

/* Returns a descriptor >= 0 or negative. Creates the parent directory chain. Truncates. */
int osk_os_file_create(const char *path);
int osk_os_file_write(int fd, const void *data, u32 size);
void osk_os_file_close(int fd);

/* Background thread for core services (T-P3 log writer): low priority, any core, small stack, never joined.
 * Returns 0 on success. */
int osk_os_thread_start(const char *name, int (*fn)(void *), void *arg);
void osk_os_sleep_us(u32 us);

/* Default log sink path, or NULL for none. */
const char *osk_os_default_log_path(void);

#endif
