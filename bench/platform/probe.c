/* Vita platform probe: memory budgets, core affinity, memory bandwidth, NEON vs scalar, ux0 read
 * throughput. Writes ux0:data/opensk/probe_<mode>.{csv,log} and exits. No graphics.
 * Numbers from Vita3K prove correctness only and must be labelled EMULATOR. */
#include "core/heap.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/math.h"
#include "core/mem.h"
#include "core/profile.h"
#include "platform/file.h"
#include "platform/input.h"
#include "platform/platform.h"
#include "platform/thread.h"
#include "platform/vmem.h"

#include <psp2/io/fcntl.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/dmac.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Keep malloc small so it does not skew the memory measurements. */
int _newlib_heap_size_user = 2 * 1024 * 1024;

#define MIB (1024u * 1024u)

static char s_csv[16 * 1024];
static u32 s_csv_len;

static void row(const char *section, const char *metric, double value, const char *unit)
{
    int n = snprintf(s_csv + s_csv_len, sizeof s_csv - s_csv_len, "%s,%s,%.3f,%s\n", section,
                     metric, value, unit);
    if (n > 0 && s_csv_len + (u32)n < sizeof s_csv)
        s_csv_len += (u32)n;
    OSK_LOGI("%s %s = %.3f %s", section, metric, value, unit);
}

static void save_csv(void)
{
    char path[256];
    osk_file_write_all(osk_platform_path(path, sizeof path, "probe_" PROBE_MODE ".csv"), s_csv,
                       s_csv_len);
    osk_log_flush();
}

/* ---- memory ---- */

static void report_free(const char *when)
{
    OskVmemFree f;
    char metric[64];
    if (osk_vmem_query_free(&f) != OSK_OK) {
        OSK_LOGE("sceKernelGetFreeMemorySize failed");
        return;
    }
    snprintf(metric, sizeof metric, "free_user_%s", when);
    row("mem", metric, (double)f.user / MIB, "MiB");
    snprintf(metric, sizeof metric, "free_cdram_%s", when);
    row("mem", metric, (double)f.cdram / MIB, "MiB");
    snprintf(metric, sizeof metric, "free_phycont_%s", when);
    row("mem", metric, (double)f.phycont / MIB, "MiB");
}

/* Largest block of `type` that can be allocated right now, in units of `step`. Keeps it. */
static SceUID alloc_largest(SceKernelMemBlockType type, u32 step, u32 limit, u32 *size_out)
{
    u32 lo = 0, hi = limit / step; /* lo = known good */
    while (lo < hi) {
        u32 mid = (lo + hi + 1) / 2;
        SceUID id = sceKernelAllocMemBlock("probe", type, mid * step, NULL);
        if (id >= 0) {
            sceKernelFreeMemBlock(id);
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    *size_out = lo * step;
    return lo ? sceKernelAllocMemBlock("probe", type, lo * step, NULL) : -1;
}

static void probe_type(const char *name, SceKernelMemBlockType type, u32 step, u32 limit)
{
    SceUID ids[64];
    u32 n = 0, total = 0, largest = 0;
    char metric[64];
    while (n < 64) {
        u32 size;
        SceUID id = alloc_largest(type, step, limit, &size);
        if (id < 0)
            break;
        if (!n)
            largest = size;
        ids[n++] = id;
        total += size;
        if (total >= 1024u * MIB)
            break; /* emulator without budgets */
    }
    while (n)
        sceKernelFreeMemBlock(ids[--n]);
    snprintf(metric, sizeof metric, "%s_largest_block", name);
    row("alloc", metric, (double)largest / MIB, "MiB");
    snprintf(metric, sizeof metric, "%s_total", name);
    row("alloc", metric, (double)total / MIB, "MiB");
}

static void probe_memory(void)
{
    report_free("start");
    probe_type("user_rw", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, MIB, 512 * MIB);
    probe_type("user_rw_uncache", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, MIB, 512 * MIB);
    probe_type("cdram_rw", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 256 * 1024, 128 * MIB);
    probe_type("phycont_rw", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, MIB, 64 * MIB);
    probe_type("phycont_nc_rw", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, MIB, 64 * MIB);
    report_free("after");
}

/* ---- threads ---- */

typedef struct CoreProbe {
    u32 seen; /* bit per core observed */
} CoreProbe;

static int core_thread(void *arg)
{
    CoreProbe *p = arg;
    for (int i = 0; i < 200; i++) {
        int c = sceKernelGetCpuId();
        if (c >= 0 && c < 32)
            p->seen |= 1u << c;
        volatile u32 spin = 0;
        while (spin < 2000)
            spin++;
        if ((i & 31) == 31)
            sceKernelDelayThread(50);
    }
    return 0;
}

static int sce_entry(SceSize args, void *argp)
{
    (void)args;
    core_thread(*(CoreProbe **)argp);
    return 0;
}

static void probe_threads(void)
{
    char metric[64];
    row("thread", "main_thread_core", sceKernelGetCpuId(), "core");
    for (u32 c = 0; c < 4; c++) {
        CoreProbe p = { 0 };
        if (c < 3) {
            OskThread *t = osk_thread_create("probe_core", core_thread, &p, OSK_PRIO_NORMAL,
                                             1u << c, 0);
            snprintf(metric, sizeof metric, "core%u_create_ok", (unsigned)c);
            row("thread", metric, t != NULL, "bool");
            if (t)
                osk_thread_join(t);
        } else {
            /* Bypass the wrapper: ask the kernel for the system-reserved core. */
            SceUID id = sceKernelCreateThread("probe_core3", sce_entry, 0x10000100, 0x4000, 0,
                                              0x80000, NULL);
            row("thread", "core3_create_ok", id >= 0, "bool");
            if (id >= 0) {
                CoreProbe *pp = &p;
                int rc = sceKernelStartThread(id, sizeof pp, &pp);
                row("thread", "core3_start_ok", rc >= 0, "bool");
                if (rc >= 0) {
                    SceUInt timeout = 2000000;
                    sceKernelWaitThreadEnd(id, NULL, &timeout);
                }
                sceKernelDeleteThread(id);
            } else {
                OSK_LOGI("core3 refused: 0x%08x", (unsigned)id);
            }
        }
        snprintf(metric, sizeof metric, "core%u_cores_seen_mask", (unsigned)c);
        row("thread", metric, p.seen, "mask");
    }
}

/* ---- bandwidth ---- */

#define COPY_SIZE (2u * MIB)

static void bench_copy(const char *name, void *dst, const void *src, u32 size, u32 iters, int dma)
{
    /* one untimed pass warms caches and faults pages */
    memcpy(dst, src, size);
    u64 t0 = osk_time_us();
    for (u32 i = 0; i < iters; i++) {
        if (dma)
            sceDmacMemcpy(dst, src, size);
        else
            memcpy(dst, src, size);
        __asm__ volatile("" : : "r"(dst) : "memory");
    }
    u64 us = osk_time_us() - t0;
    row("bandwidth", name, us ? (double)size * iters / MIB / ((double)us * 1e-6) : 0.0, "MiB/s");
}

static void probe_bandwidth(void)
{
    OskVmemBlock a, b, nc, cd, ph;
    if (osk_vmem_alloc(OSK_VMEM_MAIN_CACHED, COPY_SIZE, &a) != OSK_OK ||
        osk_vmem_alloc(OSK_VMEM_MAIN_CACHED, COPY_SIZE, &b) != OSK_OK) {
        OSK_LOGE("bandwidth: no memory");
        return;
    }
    memset(a.base, 0x5a, COPY_SIZE);
    memset(b.base, 0, COPY_SIZE);
    bench_copy("cached_to_cached_16k", b.base, a.base, 16 * 1024, 4000, 0);
    bench_copy("cached_to_cached_128k", b.base, a.base, 128 * 1024, 500, 0);
    bench_copy("cached_to_cached_2m", b.base, a.base, COPY_SIZE, 32, 0);
    if (osk_vmem_alloc(OSK_VMEM_MAIN_UNCACHED_GPU, COPY_SIZE, &nc) == OSK_OK) {
        bench_copy("cached_to_uncached", nc.base, a.base, COPY_SIZE, 32, 0);
        bench_copy("uncached_to_cached", b.base, nc.base, COPY_SIZE, 4, 0);
        osk_vmem_free(&nc);
    }
    if (osk_vmem_alloc(OSK_VMEM_CDRAM, COPY_SIZE, &cd) == OSK_OK) {
        bench_copy("cached_to_cdram", cd.base, a.base, COPY_SIZE, 32, 0);
        bench_copy("cdram_to_cached", b.base, cd.base, COPY_SIZE, 4, 0);
        bench_copy("cached_to_cdram_dmac", cd.base, a.base, COPY_SIZE, 32, 1);
        osk_vmem_free(&cd);
    } else {
        OSK_LOGE("bandwidth: no CDRAM");
    }
    if (osk_vmem_alloc(OSK_VMEM_PHYCONT, COPY_SIZE, &ph) == OSK_OK) {
        bench_copy("cached_to_phycont_nc", ph.base, a.base, COPY_SIZE, 32, 0);
        bench_copy("phycont_nc_to_cached", b.base, ph.base, COPY_SIZE, 4, 0);
        osk_vmem_free(&ph);
    } else {
        OSK_LOGE("bandwidth: no phycont");
    }
    osk_vmem_free(&a);
    osk_vmem_free(&b);
}

/* ---- NEON vs scalar ---- */

#define POINTS 4096
#define ROUNDS 200

static OskVec3 s_src[POINTS], s_dst[POINTS], s_ref[POINTS];
static OskSphere s_spheres[POINTS];

static void probe_simd(void)
{
    OskMat4 view = osk_mat4_look_at(osk_v3(0, 0, 100), osk_v3(0, 1000, 100), osk_v3(0, 0, 1));
    OskMat4 proj = osk_mat4_perspective(1.1f, 960.0f / 544.0f, 8.0f, 40000.0f);
    OskMat4 vp;
    osk_mat4_mul(&vp, &proj, &view);
    OskFrustum fr;
    osk_frustum_from_view_proj(&fr, &vp);
    u32 rng = 1;
    for (u32 i = 0; i < POINTS; i++) {
        f32 v[4];
        for (int k = 0; k < 4; k++) {
            rng = rng * 1664525u + 1013904223u;
            v[k] = (f32)(rng >> 16) / 65535.0f;
        }
        s_src[i] = osk_v3(v[0] * 8192 - 4096, v[1] * 8192 - 4096, v[2] * 1024);
        OskSphere s = { s_src[i].x, s_src[i].y, s_src[i].z, v[3] * 200 };
        s_spheres[i] = s;
    }

    u64 t0 = osk_time_us();
    for (u32 r = 0; r < ROUNDS; r++) {
        osk_transform_points_3x4_scalar(s_ref, &view.m[0][0], s_src, POINTS);
        __asm__ volatile("" : : "r"(s_ref) : "memory");
    }
    u64 scalar = osk_time_us() - t0;
    t0 = osk_time_us();
    for (u32 r = 0; r < ROUNDS; r++) {
        osk_transform_points_3x4(s_dst, &view.m[0][0], s_src, POINTS);
        __asm__ volatile("" : : "r"(s_dst) : "memory");
    }
    u64 neon = osk_time_us() - t0;
    double per = 1000.0 / ((double)POINTS * ROUNDS); /* us -> ns per element */
    row("simd", "transform_scalar", (double)scalar * per, "ns/point");
    row("simd", "transform_neon", (double)neon * per, "ns/point");
    f32 err = 0;
    for (u32 i = 0; i < POINTS; i++)
        err = fmaxf(err, osk_v3_length(osk_v3_sub(s_dst[i], s_ref[i])));
    row("simd", "transform_max_error", err, "units");

    u32 mismatches = 0, sink_s = 0, sink_n = 0;
    t0 = osk_time_us();
    for (u32 r = 0; r < ROUNDS; r++)
        for (u32 i = 0; i < POINTS; i += 4)
            sink_s += osk_sphere_vs_frustum_x4_scalar(&fr, &s_spheres[i]);
    scalar = osk_time_us() - t0;
    t0 = osk_time_us();
    for (u32 r = 0; r < ROUNDS; r++)
        for (u32 i = 0; i < POINTS; i += 4)
            sink_n += osk_sphere_vs_frustum_x4(&fr, &s_spheres[i]);
    neon = osk_time_us() - t0;
    for (u32 i = 0; i < POINTS; i += 4)
        mismatches += osk_sphere_vs_frustum_x4(&fr, &s_spheres[i]) !=
                      osk_sphere_vs_frustum_x4_scalar(&fr, &s_spheres[i]);
    row("simd", "cull_scalar", (double)scalar * per, "ns/sphere");
    row("simd", "cull_neon", (double)neon * per, "ns/sphere");
    row("simd", "cull_mismatch_groups", mismatches, "count");
    OSK_LOGI("cull sinks %u %u", (unsigned)sink_s, (unsigned)sink_n);

    OskMat4 m = view;
    t0 = osk_time_us();
    for (u32 r = 0; r < 100000; r++) {
        osk_mat4_mul_scalar(&m, &proj, &view);
        __asm__ volatile("" : : "r"(&m) : "memory");
    }
    row("simd", "mat4_mul_scalar", (double)(osk_time_us() - t0) / 100.0, "ns/op");
    t0 = osk_time_us();
    for (u32 r = 0; r < 100000; r++) {
        osk_mat4_mul(&m, &proj, &view);
        __asm__ volatile("" : : "r"(&m) : "memory");
    }
    row("simd", "mat4_mul_neon", (double)(osk_time_us() - t0) / 100.0, "ns/op");
}

/* ---- jobs ---- */

static atomic_uint s_job_sum;
static void tiny_job(void *arg) { atomic_fetch_add(&s_job_sum, (u32)(uintptr_t)arg); }

static void probe_jobs(void)
{
    if (osk_jobs_init(2) != OSK_OK) {
        OSK_LOGE("jobs init failed");
        return;
    }
    atomic_store(&s_job_sum, 0);
    u64 t0 = osk_time_us();
    for (int r = 0; r < 20; r++) {
        OskJobCounter c = { 0 };
        for (int i = 0; i < 256; i++)
            osk_jobs_submit(tiny_job, (void *)(uintptr_t)1, &c);
        osk_jobs_wait(&c);
    }
    u64 us = osk_time_us() - t0;
    row("jobs", "completed", atomic_load(&s_job_sum), "jobs");
    row("jobs", "submit_run_wait", (double)us / (20.0 * 256.0), "us/job");
    osk_jobs_shutdown();
}

/* ---- file IO ---- */

#define IO_FILE_MIB 32u
#define IO_BLOCK (64u * 1024u)
#define IO_RANDOM_READS 256u

static void probe_io(void)
{
    OskVmemBlock buf;
    if (osk_vmem_alloc(OSK_VMEM_MAIN_CACHED, MIB, &buf) != OSK_OK)
        return;
    char path[256];
    osk_platform_path(path, sizeof path, "probe_io.bin");
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) {
        OSK_LOGE("io: cannot create %s 0x%08x", path, (unsigned)fd);
        osk_vmem_free(&buf);
        return;
    }
    memset(buf.base, 0xa5, MIB);
    u64 t0 = osk_time_us();
    for (u32 i = 0; i < IO_FILE_MIB; i++) {
        ((u32 *)buf.base)[0] = i;
        if (sceIoWrite(fd, buf.base, MIB) != (int)MIB) {
            OSK_LOGE("io: write failed at %u MiB", (unsigned)i);
            break;
        }
    }
    sceIoClose(fd);
    row("io", "write_seq_1m", IO_FILE_MIB / ((double)(osk_time_us() - t0) * 1e-6), "MiB/s");
    osk_platform_keep_awake();

    OskFile f;
    if (osk_file_open(&f, path) == OSK_OK) {
        const u32 blocks = (u32)(osk_file_size(&f) / IO_BLOCK);
        u32 bad = 0;
        t0 = osk_time_us();
        for (u32 i = 0; i < blocks; i++)
            bad += osk_file_read_at(&f, (u64)i * IO_BLOCK, buf.base, IO_BLOCK) != IO_BLOCK;
        u64 us = osk_time_us() - t0;
        row("io", "read_seq_64k", us ? (double)blocks * IO_BLOCK / MIB / ((double)us * 1e-6) : 0,
            "MiB/s");
        u32 rng = 12345;
        t0 = osk_time_us();
        for (u32 i = 0; i < IO_RANDOM_READS && blocks; i++) {
            rng = rng * 1664525u + 1013904223u;
            u32 block = (rng >> 8) % blocks;
            bad += osk_file_read_at(&f, (u64)block * IO_BLOCK, buf.base, IO_BLOCK) != IO_BLOCK;
        }
        us = osk_time_us() - t0;
        row("io", "read_random_64k",
            us ? (double)IO_RANDOM_READS * IO_BLOCK / MIB / ((double)us * 1e-6) : 0, "MiB/s");
        row("io", "read_random_64k_latency", (double)us / IO_RANDOM_READS / 1000.0, "ms/read");
        t0 = osk_time_us();
        for (u32 i = 0; i < IO_FILE_MIB; i++)
            bad += osk_file_read_at(&f, (u64)i * MIB, buf.base, MIB) != (s64)MIB;
        us = osk_time_us() - t0;
        row("io", "read_seq_1m", us ? IO_FILE_MIB / ((double)us * 1e-6) : 0, "MiB/s");
        /* content check of the last block read */
        bad += ((u32 *)buf.base)[0] != IO_FILE_MIB - 1;
        row("io", "read_errors", bad, "count");
        osk_file_close(&f);
    } else {
        OSK_LOGE("io: reopen failed");
    }
    sceIoRemove(path);
    osk_vmem_free(&buf);
}

/* ---- self test: the Vita implementations that host tests cannot reach ---- */

static u32 s_checks, s_failures;
#define CHECK(c)                                                  \
    do {                                                          \
        s_checks++;                                               \
        if (!(c)) {                                               \
            s_failures++;                                         \
            OSK_LOGE("selftest line %d failed: %s", __LINE__, #c); \
        }                                                         \
    } while (0)

typedef struct Sync {
    OskMutex mutex;
    OskSemaphore done;
    OskEvent go;
    u32 counter;
} Sync;

static int sync_thread(void *arg)
{
    Sync *s = arg;
    osk_event_wait(&s->go);
    for (int i = 0; i < 2000; i++) {
        osk_mutex_lock(&s->mutex);
        s->counter++;
        osk_mutex_unlock(&s->mutex);
    }
    osk_sem_signal(&s->done, 1);
    return 5;
}

static void selftest_sync(void)
{
    static Sync s;
    OskEvent once;
    osk_mutex_init(&s.mutex);
    osk_sem_init(&s.done, 0);
    osk_event_init(&s.go, 1);
    osk_event_init(&once, 0);
    OskThread *a = osk_thread_create("sync_a", sync_thread, &s, 0, OSK_CORE_1, 0);
    OskThread *b = osk_thread_create("sync_b", sync_thread, &s, 0, OSK_CORE_2, 0);
    CHECK(a && b);
    CHECK(!osk_sem_wait_timeout(&s.done, 2000));
    osk_event_set(&s.go); /* manual reset releases both */
    if (a && b) {
        CHECK(osk_sem_wait_timeout(&s.done, 2000000));
        CHECK(osk_sem_wait_timeout(&s.done, 2000000));
        CHECK(osk_thread_join(a) == 5);
        CHECK(osk_thread_join(b) == 5);
        CHECK(s.counter == 4000);
    }
    CHECK(osk_event_wait_timeout(&s.go, 1000)); /* stays set */
    osk_event_reset(&s.go);
    CHECK(!osk_event_wait_timeout(&s.go, 1000));
    CHECK(!osk_event_wait_timeout(&once, 1000));
    osk_event_set(&once);
    CHECK(osk_event_wait_timeout(&once, 1000));
    CHECK(!osk_event_wait_timeout(&once, 1000)); /* auto reset consumed it */
    CHECK(osk_mutex_trylock(&s.mutex));
    osk_mutex_unlock(&s.mutex);
    osk_mutex_destroy(&s.mutex);
    osk_sem_destroy(&s.done);
    osk_event_destroy(&s.go);
    osk_event_destroy(&once);
}

static void selftest_heap(void)
{
    OskVmemBlock block;
    CHECK(osk_vmem_alloc(OSK_VMEM_MAIN_CACHED, MIB, &block) == OSK_OK);
    if (!block.base)
        return;
    OskHeap *h = osk_heap_create(block.base, block.size);
    CHECK(h != NULL);
    static void *live[128];
    u32 rng = 99;
    for (int i = 0; h && i < 4000; i++) {
        rng = rng * 1664525u + 1013904223u;
        u32 k = (rng >> 4) & 127;
        if (live[k]) {
            osk_heap_free(h, live[k]);
            live[k] = NULL;
        } else {
            u32 size = (rng >> 12) % 6000;
            u32 align = (rng >> 28) == 0 ? 256 : 0;
            live[k] = osk_heap_alloc(h, size, align);
            if (live[k]) {
                CHECK(((uintptr_t)live[k] & (align ? 255u : 15u)) == 0);
                memset(live[k], (int)k, size);
            }
        }
    }
    for (u32 k = 0; h && k < 128; k++) {
        osk_heap_free(h, live[k]);
        live[k] = NULL;
    }
    if (h) {
        OskHeapStats st;
        osk_heap_stats(h, &st);
        CHECK(osk_heap_check(h) && st.used == 0 && st.free_blocks == 1);
    }
    osk_vmem_free(&block);
}

static void selftest_misc(void)
{
    char path[256];
    OskFile f;
    CHECK(osk_file_open(&f, osk_platform_path(path, sizeof path, "does_not_exist")) ==
          OSK_ERR_NOT_FOUND);
    osk_platform_path(path, sizeof path, "probe_selftest.bin");
    CHECK(osk_file_write_all(path, "0123456789", 10) == OSK_OK);
    if (osk_file_open(&f, path) == OSK_OK) {
        char buf[16];
        CHECK(osk_file_size(&f) == 10);
        CHECK(osk_file_read_at(&f, 7, buf, 16) == 3 && memcmp(buf, "789", 3) == 0);
        osk_file_close(&f);
    } else {
        CHECK(!"reopen");
    }
    sceIoRemove(path);

    OskInput in;
    osk_input_poll(&in);
    CHECK(in.lx >= -1 && in.lx <= 1 && in.ry >= -1 && in.ry <= 1);
    OSK_LOGI("input: buttons 0x%04x sticks %.2f %.2f %.2f %.2f", (unsigned)in.buttons,
             (double)in.lx, (double)in.ly, (double)in.rx, (double)in.ry);

    /* profiler: zones and export on the real clock */
    static u8 history[64 * 280];
    osk_prof_init(history, sizeof history);
    for (int i = 0; i < 40; i++) {
        osk_prof_frame_begin();
        OSK_ZONE_BEGIN("sleep");
        sceKernelDelayThread(1000);
        OSK_ZONE_END();
        osk_prof_frame_end();
    }
    CHECK(osk_prof_total_frames() == 40 && osk_prof_zone_last_ms("sleep") >= 0.9f);
    CHECK(osk_prof_export_csv(osk_platform_path(path, sizeof path, "probe_frames.csv")) == OSK_OK);
    CHECK(osk_prof_export_json(osk_platform_path(path, sizeof path, "probe_frames.json")) == OSK_OK);
    osk_prof_report();
    osk_prof_init(NULL, 0);
}

static void probe_selftest(void)
{
    selftest_sync();
    selftest_heap();
    selftest_misc();
    row("selftest", "checks", s_checks, "count");
    row("selftest", "failures", s_failures, "count");
}

int main(void)
{
    char path[256];
    osk_platform_init();
    osk_log_set_file(osk_platform_path(path, sizeof path, "probe_" PROBE_MODE ".log"));
    OSK_LOGI("OSK platform probe, mode=" PROBE_MODE ", built " __DATE__ " " __TIME__);
    s_csv_len = (u32)snprintf(s_csv, sizeof s_csv, "section,metric,value,unit\n");

    osk_platform_set_clocks(444, 222, 222);
    OskClocks c;
    osk_platform_get_clocks(&c);
    row("clock", "cpu", c.cpu_mhz, "MHz");
    row("clock", "gpu", c.gpu_mhz, "MHz");
    row("clock", "bus", c.bus_mhz, "MHz");
    row("clock", "gpu_xbar", c.gpu_xbar_mhz, "MHz");

    probe_selftest();
    save_csv(); /* keep partial results if a later stage crashes */
    probe_memory();
    save_csv();
    osk_platform_keep_awake();
    probe_threads();
    save_csv();
    probe_bandwidth();
    save_csv();
    osk_platform_keep_awake();
    probe_simd();
    save_csv();
    probe_jobs();
    save_csv();
    probe_io();

    osk_mem_report();
    row("done", "ok", 1, "bool");
    save_csv();
    osk_platform_shutdown();
    sceKernelExitProcess(0);
    return 0;
}
