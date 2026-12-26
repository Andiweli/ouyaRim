/* The beast races' tails: see tails.h. */
#include "game/tails.h"

#include "asset/pak.h"
#include "asset/stream.h"
#include "core/log.h"

#include <osk/hash.h>
#include <osk/tails.h>

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

enum { TC_NONE = 0, TC_WANTED, TC_FLIGHT, TC_READ, TC_READY, TC_FAILED };
#define READS 4 /* clips on their way at once */

typedef struct TailClip {
    OskAnimClip c;
    void *mem;
    _Atomic u8 st;
} TailClip;
static struct {
    u8 *mem; /* the table: header, rows, clip places */
    const OskTailsHeader *h;
    const OskTailsRow *row;
    const OskTailsClip *place;
    TailClip *clip;
    _Atomic u8 st;    /* TC_* of the table */
    _Atomic int wants; /* a clip was asked for since the last update */
    int own;
} T;

static u32 table_size(const OskTailsHeader *h) { return (u32)(sizeof *h + h->row_count * sizeof(OskTailsRow) + h->clip_count * sizeof(OskTailsClip)); }
static int header_ok(const OskTailsHeader *h, u32 size) {
    return h->magic == OSK_TAILS_MAGIC && h->version == OSK_TAILS_VERSION && h->clip_count && h->clip_count < 4096u && h->row_count < 65536u &&
           h->idle < h->clip_count && h->first_bone + OSK_TAILS_BONES <= OSK_ANIM_MAX_BONES && h->total_size <= size && table_size(h) <= h->total_size;
}
static int table_use(const u8 *p) {
    const OskTailsHeader *h = (const OskTailsHeader *)p;
    T.row = (const OskTailsRow *)(h + 1);
    T.place = (const OskTailsClip *)(T.row + h->row_count);
    for (u32 i = 0; i < h->row_count; i++) if (T.row[i].clip >= h->clip_count || (i && T.row[i].key <= T.row[i - 1].key)) return 0;
    for (u32 i = 0; i < h->clip_count; i++) if ((T.place[i].offset & 15u) || (u64)T.place[i].offset + T.place[i].size > h->total_size) return 0;
    T.clip = (TailClip *)calloc(h->clip_count, sizeof *T.clip);
    if (!T.clip) return 0;
    T.h = h;
    return 1;
}
static int clip_use(TailClip *c, const void *p, u32 size) {
    return osk_anim_clip_bind(&c->c, p, size) == OSK_OK && c->c.hdr->skeleton_bones <= T.h->first_bone + OSK_TAILS_BONES;
}

static void table_read(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)user, (void)id, (void)dst, (void)size;
    atomic_store(&T.st, r == OSK_OK ? TC_READ : TC_FAILED);
}
static void clip_read(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)id, (void)dst, (void)size;
    atomic_store(&((TailClip *)user)->st, r == OSK_OK ? TC_READ : TC_FAILED);
}
void osk_tails_update(void) {
    const u8 st = atomic_load(&T.st);
    if (st == TC_FAILED) return;
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(osk_path_key(OSK_TAILS_KEY_PATH), &pak);
    if (st == TC_NONE) { /* the table: as much as it takes for what the game's clips come to */
        const u32 most = 32u << 10, n = e && e->size < most ? e->size : most;
        if (!e || e->size < sizeof(OskTailsHeader) || !(T.mem = (u8 *)malloc(n))) { atomic_store(&T.st, TC_FAILED); return; }
        T.own = 1;
        atomic_store(&T.st, TC_FLIGHT);
        if (!osk_stream_request_entry(pak, e, 0, T.mem, n, 0x7ffffd00u, table_read, NULL)) free(T.mem), T.mem = NULL, atomic_store(&T.st, TC_NONE); /* queue full */
        return;
    }
    if (st == TC_READ) {
        const OskTailsHeader *h = (const OskTailsHeader *)T.mem;
        if (!e || !header_ok(h, e->size) || table_size(h) > (32u << 10) || !table_use(T.mem)) {
            OSK_LOGW("tails: %s is not usable", OSK_TAILS_KEY_PATH);
            free(T.mem), T.mem = NULL;
            atomic_store(&T.st, TC_FAILED);
            return;
        }
        atomic_store(&T.clip[h->idle].st, TC_WANTED), atomic_store(&T.wants, 1);
        atomic_store(&T.st, TC_READY);
    }
    if (atomic_load(&T.st) != TC_READY || !T.own || !e || !atomic_exchange(&T.wants, 0)) return;
    u32 going = 0, left = 0;
    for (u32 i = 0; i < T.h->clip_count; i++) going += atomic_load(&T.clip[i].st) == TC_FLIGHT;
    for (u32 i = 0; i < T.h->clip_count; i++) {
        TailClip *c = &T.clip[i];
        const u32 size = T.place[i].size;
        const u8 cs = atomic_load(&c->st);
        if (cs == TC_READ) atomic_store(&c->st, clip_use(c, c->mem, size) ? TC_READY : TC_FAILED);
        else if (cs == TC_FLIGHT) left = 1;
        else if (cs == TC_WANTED) {
            left = 1;
            if (going >= READS) continue;
            if (!c->mem && !(c->mem = malloc(size))) { atomic_store(&c->st, TC_FAILED); continue; }
            atomic_store(&c->st, TC_FLIGHT);
            if (osk_stream_request_entry(pak, e, T.place[i].offset, c->mem, size, 0x7ffffd00u, clip_read, c)) going++;
            else atomic_store(&c->st, TC_WANTED);
        }
    }
    if (left) atomic_store(&T.wants, 1);
}
void osk_tails_shutdown(void) {
    int busy = atomic_load(&T.st) == TC_FLIGHT;
    for (u32 i = 0; T.clip && i < T.h->clip_count; i++) busy |= atomic_load(&T.clip[i].st) == TC_FLIGHT;
    if (busy) return; /* (a read still writes there: it all stays, and is good for the next start) */
    if (T.own && T.clip) for (u32 i = 0; i < T.h->clip_count; i++) free(T.clip[i].mem);
    free(T.clip);
    if (T.own) free(T.mem);
    memset(&T, 0, sizeof T);
}
OskResult osk_tails_load_memory(const void *payload, u32 size) {
    osk_tails_shutdown();
    if (!payload) return OSK_OK;
    const OskTailsHeader *h = (const OskTailsHeader *)payload;
    if (size < sizeof *h || !header_ok(h, size) || !table_use((const u8 *)payload)) return OSK_ERR_FORMAT;
    for (u32 i = 0; i < h->clip_count; i++) {
        if (!clip_use(&T.clip[i], (const u8 *)payload + T.place[i].offset, T.place[i].size)) { osk_tails_shutdown(); return OSK_ERR_FORMAT; }
        atomic_store(&T.clip[i].st, TC_READY);
    }
    atomic_store(&T.st, TC_READY);
    return OSK_OK;
}

int osk_tail_first(const OskAnimSkeleton *s) {
    static const char *const n[OSK_TAILS_BONES] = {"TailBone01", "TailBone02", "TailBone03", "TailBone04", "TailBone05"};
    const int first = osk_anim_skeleton_find(s, osk_anim_name_hash(n[0]));
    for (u32 i = 1; first >= 0 && i < OSK_TAILS_BONES; i++) if (osk_anim_skeleton_find(s, osk_anim_name_hash(n[i])) != first + (int)i) return -1;
    return first;
}
int osk_tails_ready(void) { return atomic_load(&T.st) == TC_READY && atomic_load(&T.clip[T.h->idle].st) == TC_READY; }

void osk_tails_sample(const OskAnimClip *body, f32 t, f32 clock, OskAnimPose *pose) {
    if (!osk_tails_ready()) return;
    const OskTailsRow *row = NULL;
    for (u32 lo = 0, hi = T.h->row_count; lo < hi && !row;) {
        const u32 m = (lo + hi) / 2u;
        if (T.row[m].key == body->key) row = &T.row[m];
        else if (T.row[m].key < body->key) lo = m + 1u;
        else hi = m;
    }
    TailClip *c = row ? &T.clip[row->clip] : NULL;
    if (c) {
        u8 none = TC_NONE;
        if (atomic_compare_exchange_strong(&c->st, &none, TC_WANTED)) atomic_store(&T.wants, 1);
        if (atomic_load(&c->st) != TC_READY) c = NULL;
    }
    const OskAnimClip *k = c ? &c->c : &T.clip[T.h->idle].c;
    const f32 d = k->duration, b = body->duration;
    if (!c) t = clock;
    else if (row->flags & OSK_TAIL_HOLD) t = d;
    else if (b > 0.f && fabsf(d - b) < 0.25f * b) t = t * d / b; /* (as long as the body's, or it keeps its step) */
    if (d > 0.f && t > d + 1e-3f) t = fmodf(t, d);
    osk_anim_sample(k, t < 0.f ? 0.f : t, pose);
}

/* Each tail bone turns in its own frame (x = across the body, y = the tail's up, z = along it): down at the root and curling
 * back out along the tail, lifted on the move and in the air, with a side-to-side wave travelling down it. */
static void quat_post(OskAnimPose *p, int b, f32 x, f32 y, f32 z, f32 w) { /* local(b) = local(b) * (x y z w) */
    const f32 ax = p->qx[b], ay = p->qy[b], az = p->qz[b], aw = p->qw[b];
    p->qx[b] = aw * x + ax * w + ay * z - az * y;
    p->qy[b] = aw * y - ax * z + ay * w + az * x;
    p->qz[b] = aw * z + ax * y - ay * x + az * w;
    p->qw[b] = aw * w - ax * x - ay * y - az * z;
}
void osk_tail_hang(OskAnimPose *pose, int first, f32 phase, f32 move, f32 air) {
    const f32 amp = 0.10f + 0.10f * move;
    for (int i = 0; i < (int)OSK_TAILS_BONES; i++) {
        const f32 pitch = i == 0 ? 1.20f - 0.45f * move - 0.50f * air : -0.10f - 0.04f * move;
        const f32 yaw = amp * sinf(phase - 0.8f * (f32)i);
        quat_post(pose, first + i, sinf(0.5f * pitch), 0.f, 0.f, cosf(0.5f * pitch));
        quat_post(pose, first + i, 0.f, sinf(0.5f * yaw), 0.f, cosf(0.5f * yaw));
    }
}
