/* Reading ahead while the program starts: pak.h "reading ahead". */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/asset_shim.h"
#include "asset/pak_internal.h"

/* A piece at a time: what else reads just then waits for one of them at most (some 20 ms on a card). */
#define PIECE (256u * 1024u)

enum { WAITS = 0, READS, READY, TAKEN };
typedef struct Item {
    OskPakAhead what;
    atomic_int state; /* WAITS -> READS -> READY by the thread; WAITS or READY -> TAKEN by the one who needs it */
    _Atomic(OskPak *) pak; /* OPEN: whoever opened it */
    void *mem;
    u32 bytes;
} Item;

static struct {
    char root[256];
    Item item[OSK_PAK_AHEAD_MAX];
    u32 n;
    atomic_int on, stop;
    OskThread *thread;
    u32 paks, entries, taken, read_ms;
    u64 bytes, waited_us;
} H;

static int is(Item *it, int from, int to) { return atomic_compare_exchange_strong(&it->state, &from, to); }

static Item *open_item(const char *name) {
    for (u32 i = 0; i < H.n; i++)
        if (H.item[i].what.key == OSK_PAK_AHEAD_OPEN && !strcmp(H.item[i].what.name, name)) return &H.item[i];
    return NULL;
}
static Item *item_of(const char *path) {
    const size_t n = strlen(H.root);
    return strncmp(path, H.root, n) ? NULL : open_item(path + n);
}

static void *read_all(OskPak *pak, u64 offset, u64 size) {
    u8 *m = size && size < 0x40000000u ? (u8 *)malloc((size_t)size) : NULL;
    for (u64 at = 0; m && at < size; at += PIECE) {
        const u32 k = size - at < PIECE ? (u32)(size - at) : PIECE;
        if (!atomic_load(&H.stop) && oskshim_file_read_at(&pak->file, m + at, k, offset + at) == (s64)k) continue;
        free(m);
        m = NULL;
    }
    return m;
}

static void read_item(Item *it) {
    if (it->what.key == OSK_PAK_AHEAD_OPEN) {
        char path[512];
        snprintf(path, sizeof path, "%s%s", H.root, it->what.name);
        OskPak *p = osk_pak_load(path, 1);
        atomic_store(&it->pak, p);
        H.paks += p != NULL;
        return;
    }
    Item *o = open_item(it->what.name);
    OskPak *pak = o ? atomic_load(&o->pak) : NULL;
    if (!pak) return;
    if (it->what.key == OSK_PAK_AHEAD_ALL) {
        const u64 size = (u64)oskshim_file_size(&pak->file);
        if (!(it->mem = read_all(pak, 0, size))) return;
        it->bytes = (u32)size;
        atomic_store(&it->pak, pak);
        atomic_store(&pak->ram, (u8 *)it->mem);
    } else {
        const OskPakEntry *e = osk_pak_find(pak, it->what.key);
        if (!e || (e->flags & OSK_PAK_F_LZ4) || !(it->mem = read_all(pak, e->offset, e->size))) return;
        it->bytes = e->size;
        atomic_store(&it->pak, pak);
    }
    H.entries++;
    H.bytes += it->bytes;
}

static int reader(void *arg) {
    (void)arg;
    const u64 t0 = oskshim_time_us();
    for (u32 i = 0; i < H.n && !atomic_load(&H.stop); i++) {
        if (!is(&H.item[i], WAITS, READS)) continue;
        read_item(&H.item[i]);
        atomic_store(&H.item[i].state, READY);
    }
    H.read_ms = (u32)((oskshim_time_us() - t0) / 1000u);
    return 0;
}

void osk_pak_ahead_start(const char *root, const OskPakAhead *list, u32 n) {
    osk_pak_ahead_end();
    if (!root || strlen(root) >= sizeof H.root || !n) return;
    memset(&H, 0, sizeof H);
    snprintf(H.root, sizeof H.root, "%s", root);
    H.n = n < OSK_PAK_AHEAD_MAX ? n : OSK_PAK_AHEAD_MAX;
    for (u32 i = 0; i < H.n; i++) H.item[i].what = list[i];
    atomic_store(&H.on, 1);
    H.thread = osk_thread_create("osk_read_ahead", reader, NULL, OSK_PRIO_NORMAL, OSK_CORE_1 | OSK_CORE_2, 0);
    if (!H.thread) atomic_store(&H.on, 0);
}

/* 1 = the thread has done it, and it is the caller's; 0 = the caller's to do. Waits while the thread is at it. */
static int take(Item *it) {
    u64 t0 = 0;
    for (;;) {
        if (is(it, READY, TAKEN)) break;
        if (is(it, WAITS, TAKEN) || atomic_load(&it->state) == TAKEN) return 0;
        if (!t0) t0 = oskshim_time_us();
        oskshim_sleep_us(500);
    }
    if (t0) H.waited_us += oskshim_time_us() - t0;
    return 1;
}

OskPak *osk_pak_ahead_take(const char *path) {
    Item *it = atomic_load(&H.on) ? item_of(path) : NULL;
    OskPak *p = it && take(it) ? atomic_load(&it->pak) : NULL;
    H.taken += p != NULL;
    return p;
}

void osk_pak_ahead_mine(const char *path, OskPak *pak) {
    Item *it = atomic_load(&H.on) ? item_of(path) : NULL;
    if (it) atomic_store(&it->pak, pak); /* its entries can be read ahead all the same */
}

void *osk_pak_ahead_entry(const OskPak *pak, u64 key) {
    if (!atomic_load(&H.on) || key <= OSK_PAK_AHEAD_ALL) return NULL;
    for (u32 i = 0; i < H.n; i++) {
        Item *it = &H.item[i];
        if (it->what.key != key || strncmp(pak->path, H.root, strlen(H.root)) || strcmp(pak->path + strlen(H.root), it->what.name)) continue;
        if (!take(it)) return NULL;
        void *m = it->mem;
        it->mem = NULL;
        H.taken += m != NULL;
        return m;
    }
    return NULL;
}

void osk_pak_ahead_end(void) {
    if (!atomic_load(&H.on)) return;
    atomic_store(&H.stop, 1);
    osk_thread_join(H.thread);
    atomic_store(&H.on, 0);
    for (u32 i = 0; i < H.n; i++) {
        Item *it = &H.item[i];
        if (it->what.key != OSK_PAK_AHEAD_ALL || !it->mem) continue;
        OskPak *p = atomic_load(&it->pak);
        atomic_store(&p->ram, NULL);
        while (atomic_load(&p->ram_users)) oskshim_sleep_us(100); /* a copy that is being made */
    }
    char unused[256] = " -"; /* for the list's upkeep */
    size_t at = 0;
    for (u32 i = 0; i < H.n; i++) {
        Item *it = &H.item[i];
        OskPak *pak = it->what.key == OSK_PAK_AHEAD_OPEN && atomic_load(&it->state) == READY ? atomic_load(&it->pak) : NULL;
        if ((pak || (it->mem && it->what.key != OSK_PAK_AHEAD_ALL)) && at < sizeof unused) at += (size_t)snprintf(unused + at, sizeof unused - at, " %s", it->what.name);
        if (pak) osk_pak_drop(pak);
        free(it->mem);
        it->mem = NULL;
    }
    OSK_LOGI("pak: read ahead %u paks and %u pieces, %u KB, in %u ms; %u taken, waited %u ms for it; not needed:%s", (unsigned)H.paks,
             (unsigned)H.entries, (unsigned)(H.bytes >> 10), (unsigned)H.read_ms, (unsigned)H.taken, (unsigned)(H.waited_us / 1000u), unused);
}
