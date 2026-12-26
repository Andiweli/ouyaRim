#include "core/fidelity.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FID_MAX 384
#define FID_STR 64

typedef struct FidKey {
    char cat[24];
    char name[FID_STR];
    u32 hash, count;
    double first, last;
} FidKey;

static FidKey s_keys[FID_MAX];
static u32 s_nkeys, s_dropped;
static double s_time;
static int s_trace_off;

void osk_fid_set_time(double seconds) { s_time = seconds; }
double osk_fid_time(void) { return s_time; }

static u32 fnv(const char *a, const char *b) {
    u32 h = 2166136261u;
    for (; *a; a++) h = (h ^ (u8)*a) * 16777619u;
    h = (h ^ 0x1fu) * 16777619u;
    for (; b && *b; b++) h = (h ^ (u8)*b) * 16777619u;
    return h;
}

static FidKey *find(const char *cat, const char *name, int make) {
    if (!cat) cat = "";
    if (!name) name = "";
    const u32 h = fnv(cat, name);
    for (u32 i = 0; i < s_nkeys; i++) {
        FidKey *k = &s_keys[i];
        if (k->hash == h && !strncmp(k->cat, cat, sizeof k->cat - 1) && !strncmp(k->name, name, FID_STR - 1)) return k;
    }
    if (!make) return NULL;
    if (s_nkeys >= FID_MAX) { s_dropped++; return NULL; }
    FidKey *k = &s_keys[s_nkeys++];
    memset(k, 0, sizeof *k);
    snprintf(k->cat, sizeof k->cat, "%s", cat);
    snprintf(k->name, sizeof k->name, "%s", name);
    k->hash = h;
    k->first = s_time;
    return k;
}

/* notes come from the game thread and the render thread (governor): a spin lock around the table */
static char s_lock;
static void lock(void) { while (__atomic_test_and_set(&s_lock, __ATOMIC_ACQUIRE)) {} }
static void unlock(void) { __atomic_clear(&s_lock, __ATOMIC_RELEASE); }

void osk_fid_note(const char *category, const char *name) {
    lock();
    FidKey *k = find(category, name, 1);
    const int first = k && !k->count;
    if (k) {
        if (first) k->first = s_time;
        k->count++;
        k->last = s_time;
    }
    unlock();
    if (first) osk_trace("fidelity", "%s %s (first)", category ? category : "", name ? name : "");
}

u32 osk_fid_count(const char *category, const char *name) {
    if (name) {
        const FidKey *k = find(category, name, 0);
        return k ? k->count : 0;
    }
    u32 n = 0;
    for (u32 i = 0; i < s_nkeys; i++)
        if (!strcmp(s_keys[i].cat, category ? category : "")) n += s_keys[i].count;
    return n;
}

u32 osk_fid_keys(void) { return s_nkeys; }

static int cmp_key(const void *a, const void *b) {
    const FidKey *x = (const FidKey *)a, *y = (const FidKey *)b;
    int c = strcmp(x->cat, y->cat);
    if (c) return c;
    return x->count < y->count ? 1 : x->count > y->count ? -1 : strcmp(x->name, y->name);
}

void osk_fid_report(void) {
    static FidKey sorted[FID_MAX];
    lock();
    const u32 n = s_nkeys;
    memcpy(sorted, s_keys, n * sizeof *s_keys);
    unlock();
    qsort(sorted, n, sizeof *sorted, cmp_key);
    OSK_LOGI("fidelity: %u keys%s (categories: native.unbound/stub/nohook, fallback, approx, budget)", n,
             s_dropped ? " (table full, some dropped)" : "");
    for (u32 i = 0; i < n; i++)
        OSK_LOGI("fidelity: %-15s %-48s x%-6u first %.1f last %.1f", sorted[i].cat, sorted[i].name, sorted[i].count,
                 sorted[i].first, sorted[i].last);
}

void osk_fid_reset(void) {
    lock();
    s_nkeys = 0;
    s_dropped = 0;
    unlock();
}

void osk_trace_enable(int on) { s_trace_off = !on; }

void osk_trace(const char *kind, const char *fmt, ...) {
    if (s_trace_off) return;
    char b[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    osk_log(OSK_LOG_INFO, "TRACE %9.2f %s %s", s_time, kind, b);
}
