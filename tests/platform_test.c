#include "core_check.h"
#include "core/log.h"
#include "core/mem.h"
#include "platform/file.h"
#include "platform/input.h"
#include "platform/platform.h"
#include "platform/thread.h"
#include "platform/vmem.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>

typedef struct Shared {
    OskMutex mutex;
    OskSemaphore items;
    OskEvent go, done;
    u32 counter;
    atomic_uint arrived;
} Shared;

static int worker(void *arg)
{
    Shared *s = arg;
    atomic_fetch_add(&s->arrived, 1);
    osk_event_wait(&s->go); /* manual reset: releases everyone */
    for (int i = 0; i < 10000; i++) {
        osk_mutex_lock(&s->mutex);
        s->counter++;
        osk_mutex_unlock(&s->mutex);
    }
    osk_sem_signal(&s->items, 1);
    return 3;
}

static void test_threads(void)
{
    static Shared s;
    osk_mutex_init(&s.mutex);
    osk_sem_init(&s.items, 0);
    osk_event_init(&s.go, 1);
    osk_event_init(&s.done, 0);
    CHECK(osk_thread_create("bad", worker, &s, 0, 8u, 0) == NULL); /* core 3 refused */
    OskThread *t[4];
    for (int i = 0; i < 4; i++)
        CHECK((t[i] = osk_thread_create("w", worker, &s, OSK_PRIO_NORMAL, OSK_CORE_ANY, 0)) != NULL);
    CHECK(!osk_sem_wait_timeout(&s.items, 1000));
    osk_event_set(&s.go);
    for (int i = 0; i < 4; i++)
        osk_sem_wait(&s.items);
    for (int i = 0; i < 4; i++)
        CHECK(osk_thread_join(t[i]) == 3);
    CHECK(s.counter == 40000 && atomic_load(&s.arrived) == 4);
    CHECK(osk_mutex_trylock(&s.mutex));
    osk_mutex_unlock(&s.mutex);
    CHECK(!osk_event_wait_timeout(&s.done, 1000));
    osk_event_set(&s.done);
    CHECK(osk_event_wait_timeout(&s.done, 1000));  /* auto reset: consumed */
    CHECK(!osk_event_wait_timeout(&s.done, 1000));
    osk_event_reset(&s.go);
    CHECK(!osk_event_wait_timeout(&s.go, 1000));
    osk_mutex_destroy(&s.mutex);
    osk_sem_destroy(&s.items);
    osk_event_destroy(&s.go);
    osk_event_destroy(&s.done);
}

static void test_file(void)
{
    char path[1100];
    CHECK(osk_platform_path(path, sizeof path, "platform_test.bin"));
    CHECK(osk_platform_path(path, 4, "x") == NULL);
    CHECK(osk_platform_path(path, sizeof path, "platform_test.bin"));
    static u8 data[200000], back[200000];
    for (u32 i = 0; i < sizeof data; i++)
        data[i] = (u8)rnd();
    CHECK(osk_file_write_all(path, data, sizeof data) == OSK_OK);
    OskFile f;
    CHECK(osk_file_open(&f, path) == OSK_OK);
    CHECK(osk_file_size(&f) == sizeof data);
    CHECK(osk_file_read_at(&f, 0, back, sizeof back) == (s64)sizeof back);
    CHECK(memcmp(back, data, sizeof data) == 0);
    CHECK(osk_file_read_at(&f, 12345, back, 777) == 777 && memcmp(back, data + 12345, 777) == 0);
    CHECK(osk_file_read_at(&f, sizeof data - 10, back, 100) == 10);
    CHECK(osk_file_read_at(&f, sizeof data + 5, back, 100) == 0);
    osk_file_close(&f);
    osk_file_close(&f);
    /* Atomic overwrite replaces existing file cleanly */
    const char *msg = "atomic-overwrite-payload-v2";
    CHECK(osk_file_write_all(path, msg, strlen(msg)) == OSK_OK);
    CHECK(osk_file_open(&f, path) == OSK_OK);
    CHECK(osk_file_size(&f) == strlen(msg));
    memset(back, 0, 64);
    CHECK(osk_file_read_at(&f, 0, back, strlen(msg)) == (s64)strlen(msg));
    CHECK(memcmp(back, msg, strlen(msg)) == 0);
    osk_file_close(&f);
    remove(path);
    CHECK(osk_file_open(&f, path) == OSK_ERR_NOT_FOUND && f.fd == -1);
}

static void test_vmem(void)
{
    osk_mem_reset();
    CHECK(osk_vmem_round(OSK_VMEM_MAIN_CACHED, 1) == 4096);
    CHECK(osk_vmem_round(OSK_VMEM_CDRAM, 1) == 256 * 1024);
    CHECK(osk_vmem_round(OSK_VMEM_PHYCONT, 1) == 1024 * 1024);
    osk_mem_set_budget(OSK_MEM_TEXTURE, 512 * 1024);
    OskVmemBlock a, b;
    CHECK(osk_vmem_alloc_tagged(OSK_VMEM_CDRAM, 300 * 1024, OSK_MEM_TEXTURE, &a) == OSK_OK);
    CHECK(a.size == 512 * 1024 && ((uintptr_t)a.base % (256 * 1024)) == 0);
    memset(a.base, 1, a.size);
    CHECK(osk_vmem_alloc_tagged(OSK_VMEM_CDRAM, 1, OSK_MEM_TEXTURE, &b) == OSK_ERR_NOMEM);
    CHECK(b.base == NULL && osk_mem_used(OSK_MEM_TEXTURE) == 512 * 1024);
    CHECK(osk_vmem_alloc(OSK_VMEM_MAIN_CACHED, 5000, &b) == OSK_OK);
    CHECK(b.size == 8192 && osk_mem_used(OSK_MEM_CORE) == 8192);
    CHECK(osk_vmem_used(OSK_VMEM_CDRAM) == 512 * 1024);
    osk_vmem_free(&a);
    osk_vmem_free(&a);
    osk_vmem_free(&b);
    CHECK(osk_mem_used(OSK_MEM_TEXTURE) == 0 && osk_mem_used(OSK_MEM_CORE) == 0);
    CHECK(osk_vmem_used(OSK_VMEM_CDRAM) == 0);
    CHECK(osk_vmem_alloc(OSK_VMEM_MAIN_CACHED, 0, &b) != OSK_OK);
}

static void test_input(void)
{
    f32 x = 0.1f, y = 0.1f;
    osk_input_apply_deadzone(&x, &y, 0.2f);
    CHECK(x == 0 && y == 0);
    x = 1.0f;
    y = 0.0f;
    osk_input_apply_deadzone(&x, &y, 0.2f);
    CHECK(fabsf(x - 1.0f) < 1e-6f);
    x = 0.6f;
    y = 0.0f;
    osk_input_apply_deadzone(&x, &y, 0.2f);
    CHECK(fabsf(x - 0.5f) < 1e-6f);
    x = 1.0f;
    y = 1.0f;
    osk_input_apply_deadzone(&x, &y, 0.2f);
    CHECK(fabsf(x * x + y * y - 1.0f) < 1e-5f);
    CHECK(osk_input_axis(0) == -1.0f && osk_input_axis(255) == 1.0f);

    osk_input_script_clear();
    OskInput a = { 0 }, out;
    a.buttons = OSK_BTN_CROSS;
    a.ly = 1.0f;
    CHECK(osk_input_script_push(&a));
    CHECK(osk_input_script_push(&a));
    osk_input_poll(&out);
    CHECK(out.buttons == OSK_BTN_CROSS && out.pressed == OSK_BTN_CROSS && out.ly > 0.99f);
    osk_input_poll(&out);
    CHECK(out.buttons == OSK_BTN_CROSS && out.pressed == 0);
    osk_input_poll(&out);
    CHECK(out.buttons == 0 && out.pressed == 0 && out.ly == 0);
}

static void test_log(void)
{
    const char *path = "platform_test_log.txt";
    osk_log_set_file(path);
    OSK_LOGI("hello %d", 42);
    OSK_LOGW("warn %s", "w");
    osk_log(OSK_LOG_DEBUG, "dropped");
    char big[2000];
    memset(big, 'x', sizeof big - 1);
    big[sizeof big - 1] = 0;
    OSK_LOGI("%s", big); /* truncated, still newline terminated */
    osk_log_shutdown();
    FILE *f = fopen(path, "rb");
    CHECK(f);
    static char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    CHECK(strstr(buf, "I hello 42\n") && strstr(buf, "W warn w\n") && !strstr(buf, "dropped"));
    CHECK(buf[n - 1] == '\n' && n < 700);
    remove(path);
}

int main(void)
{
    setenv("OSK_DATA", "platform_test_data", 1);
    CHECK(strcmp(osk_data_root(), "platform_test_data/") == 0);
    CHECK(osk_platform_init() == OSK_OK);
    test_log();
    test_threads();
    test_file();
    test_vmem();
    test_input();
    osk_platform_shutdown();
    remove("platform_test_data");
    puts("platform: OK");
    return 0;
}
