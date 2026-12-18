/* Save slots + worker thread: file IO never runs on the game thread. One job at a time; the game thread polls.
 * Owner: U1. */
#include "save/save.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "platform/thread.h"

static struct {
    int ok;
    char dir[256];
    OskThread *thread;
    OskSemaphore wake;
    atomic_int state;        /* 0 idle, 1 queued/running, 2 done (result waiting for poll) */
    atomic_int quit;
    /* job (written by the game thread while idle, read by the worker) */
    int op, slot;
    u8 *wbuf;                /* write image copy */
    u32 wcap, wsize;
    u8 *rbuf;                /* worker read buffer */
    u32 rcap;
    u8 *rpub;                /* main-thread published read copy (never aliased by worker after poll) */
    u32 rpub_cap;
    /* result (written by the worker before state = 2) */
    OskSaveIoResult res;
    OskSaveSlotInfo slots[OSK_SAVE_SLOTS];
    OskSaveSlotInfo slots_work[OSK_SAVE_SLOTS];
} IO;

const char *osk_save_io_dir(void) { return IO.dir; }

void osk_save_slot_path(int slot, char *out, size_t cap) {
    if (slot == OSK_SAVE_SLOT_QUICK) snprintf(out, cap, "%squicksave.oss", IO.dir);
    else if (slot == OSK_SAVE_SLOT_SETTINGS) snprintf(out, cap, "%ssettings.oss", IO.dir);
    else snprintf(out, cap, "%sslot%d.oss", IO.dir, slot);
}

static void scan_slots(void) {
    for (int s = 0; s < OSK_SAVE_SLOTS; s++) {
        char path[320];
        OskSaveSlotInfo *si = &IO.slots_work[s];
        memset(si, 0, sizeof *si);
        osk_save_slot_path(s, path, sizeof path);
        /* the header only (its CRC, the file size): listing 24 slots no longer reads every save whole; a load still
         * checks every chunk (osk_save_read_file) */
        OskResult r = osk_save_read_header(path, &si->hdr);
        if (r == OSK_OK) si->valid = 1;
        else {
            memset(&si->hdr, 0, sizeof si->hdr);
            if (r != OSK_ERR_NOT_FOUND) si->corrupt = 1;
        }
    }
}

static int worker(void *arg) {
    (void)arg;
    for (;;) {
        osk_sem_wait(&IO.wake);
        if (atomic_load(&IO.quit)) break;
        u64 t0 = osk_time_us();
        OskSaveIoResult r;
        memset(&r, 0, sizeof r);
        r.op = IO.op;
        r.slot = IO.slot;
        char path[320];
        osk_save_slot_path(IO.slot, path, sizeof path);
        switch (IO.op) {
        case OSK_SAVE_OP_WRITE:
            r.result = osk_save_write_file(path, IO.wbuf, IO.wsize);
            r.size = IO.wsize;
            scan_slots();
            break;
        case OSK_SAVE_OP_READ: {
            s64 n = osk_save_read_file(path, IO.rbuf, IO.rcap);
            r.result = n < 0 ? (OskResult)n : OSK_OK;
            if (n >= 0) { r.data = IO.rbuf; r.size = (u32)n; }
            break;
        }
        case OSK_SAVE_OP_DELETE:
            r.result = osk_save_remove_file(path);
            scan_slots();
            break;
        case OSK_SAVE_OP_SCAN:
        default:
            scan_slots();
            r.result = OSK_OK;
            break;
        }
        r.io_us = (u32)(osk_time_us() - t0);
        IO.res = r;
        atomic_store_explicit(&IO.state, 2, memory_order_release);
    }
    return 0;
}

OskResult osk_save_io_init(const char *dir, u32 read_cap) {
    memset(&IO, 0, sizeof IO);
    snprintf(IO.dir, sizeof IO.dir, "%s", dir);
    if (osk_savefs_mkdir(IO.dir) != OSK_OK) OSK_LOGW("save: cannot create %s", IO.dir);
    IO.rcap = read_cap ? read_cap : (4u << 20);
    IO.rbuf = (u8 *)malloc(IO.rcap);
    if (!IO.rbuf) return OSK_ERR_NOMEM;
    osk_mem_track(OSK_MEM_CORE, (ptrdiff_t)IO.rcap);
    osk_sem_init(&IO.wake, 0);
    IO.thread = osk_thread_create("osk_save_io", worker, NULL, OSK_PRIO_LOW, OSK_CORE_ANY, 32u * 1024u);
    if (!IO.thread) { free(IO.rbuf); IO.rbuf = NULL; return OSK_ERR_GENERIC; }
    IO.ok = 1;
    OSK_LOGI("save: dir %s", IO.dir);
    return OSK_OK;
}

void osk_save_io_shutdown(void) {
    if (!IO.ok) return;
    while (atomic_load(&IO.state) == 1) osk_thread_sleep_us(1000); /* let a running write finish */
    atomic_store(&IO.quit, 1);
    osk_sem_signal(&IO.wake, 1);
    osk_thread_join(IO.thread);
    osk_sem_destroy(&IO.wake);
    osk_mem_track(OSK_MEM_CORE, -(ptrdiff_t)IO.rcap);
    osk_mem_track(OSK_MEM_CORE, -(ptrdiff_t)IO.rpub_cap);
    osk_mem_track(OSK_MEM_CORE, -(ptrdiff_t)IO.wcap);
    free(IO.rbuf);
    free(IO.rpub);
    free(IO.wbuf);
    memset(&IO, 0, sizeof IO);
}

int osk_save_io_busy(void) { return IO.ok && atomic_load(&IO.state) != 0; }

static OskResult submit(int op, int slot) {
    if (!IO.ok) return OSK_ERR_GENERIC;
    if (slot < 0 || slot > OSK_SAVE_SLOT_SETTINGS) return OSK_ERR_NOT_FOUND;
    if (atomic_load(&IO.state) != 0) return OSK_ERR_BUSY;
    IO.op = op;
    IO.slot = slot;
    atomic_store(&IO.state, 1);
    osk_sem_signal(&IO.wake, 1);
    return OSK_OK;
}

OskResult osk_save_io_write(int slot, const void *image, u32 size) {
    if (!IO.ok) return OSK_ERR_GENERIC;
    if (atomic_load(&IO.state) != 0) return OSK_ERR_BUSY;
    if (size > IO.wcap) {
        u8 *nb = (u8 *)realloc(IO.wbuf, size);
        if (!nb) return OSK_ERR_NOMEM;
        osk_mem_track(OSK_MEM_CORE, (ptrdiff_t)size - (ptrdiff_t)IO.wcap);
        IO.wbuf = nb;
        IO.wcap = size;
    }
    memcpy(IO.wbuf, image, size);
    IO.wsize = size;
    return submit(OSK_SAVE_OP_WRITE, slot);
}

OskResult osk_save_io_read(int slot) { return submit(OSK_SAVE_OP_READ, slot); }
OskResult osk_save_io_scan(void) { return submit(OSK_SAVE_OP_SCAN, 0); }
OskResult osk_save_io_delete(int slot) { return submit(OSK_SAVE_OP_DELETE, slot); }

int osk_save_io_poll(OskSaveIoResult *out) {
    if (!IO.ok || atomic_load_explicit(&IO.state, memory_order_acquire) != 2) return 0;
    *out = IO.res;
    if (IO.res.op == OSK_SAVE_OP_READ && IO.res.result == OSK_OK && IO.res.data && IO.res.size) {
        if (IO.res.size > IO.rpub_cap) {
            u8 *nb = (u8 *)realloc(IO.rpub, IO.res.size);
            if (!nb) {
                out->result = OSK_ERR_NOMEM;
                out->data = NULL;
                out->size = 0;
                atomic_store_explicit(&IO.state, 0, memory_order_release);
                return 1;
            }
            osk_mem_track(OSK_MEM_CORE, (ptrdiff_t)IO.res.size - (ptrdiff_t)IO.rpub_cap);
            IO.rpub = nb;
            IO.rpub_cap = IO.res.size;
        }
        memcpy(IO.rpub, IO.rbuf, IO.res.size);
        out->data = IO.rpub;
    } else if (IO.res.op == OSK_SAVE_OP_READ) {
        out->data = NULL;
    }
    if (IO.res.op != OSK_SAVE_OP_READ) memcpy(IO.slots, IO.slots_work, sizeof IO.slots);
    atomic_store_explicit(&IO.state, 0, memory_order_release);
    return 1;
}

const OskSaveSlotInfo *osk_save_io_slot(int slot) {
    if (slot < 0 || slot >= OSK_SAVE_SLOTS) return NULL;
    return &IO.slots[slot];
}

int osk_save_io_latest(void) {
    int best = -1;
    for (int s = 0; s < OSK_SAVE_SLOTS; s++) {
        const OskSaveSlotInfo *si = &IO.slots[s];
        if (!si->valid) continue;
        if (best < 0) { best = s; continue; }
        const OskSaveHeader *a = &si->hdr, *b = &IO.slots[best].hdr;
        if (a->save_index > b->save_index || (a->save_index == b->save_index && a->timestamp > b->timestamp)) best = s;
    }
    return best;
}
