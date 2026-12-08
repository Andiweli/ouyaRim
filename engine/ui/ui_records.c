/* Journal + map data for the menus, from records.osk tables streamed on the IO thread (no game-thread reads).
 *   QUST + STRP: kept resident for the journal (objective texts; quest state itself comes from engine/quest).
 *   LCTN + REFL: reduced at arrival to map markers (location name + MNAM marker position), then freed.
 * The quest module holds its own copies of QUST/STRP; an accessor would save ~2 MB (interface request).
 * Owner: U1. */
#include "ui/ui.h"

#include <osk/hash.h>
#include <osk/records.h>
#include <osk/records_quest.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "asset/stream.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "platform/thread.h"
#include "quest/quest.h"

#define T_QUST 0
#define T_STRP 1
#define T_LCTN 2
#define T_REFL 3
#define T_COUNT 4
#define MAX_MARKERS 768
#define MAX_PENDING 768
#define DISCOVER_RADIUS 3000.f

static struct {
    void *buf[T_COUNT];
    u32 size[T_COUNT];
    int state[T_COUNT];  /* 0 none, 1 loading, 2 ready, 3 failed */
    int inflight;
    int built;
    u64 t0;
    OskUiMarker markers[MAX_MARKERS];
    u32 nmarkers;
    u32 pending[MAX_PENDING]; /* discovered location forms waiting for the markers */
    u32 npending;
} R;

static const u32 k_fourcc[T_COUNT] = {OSK_FOURCC('Q', 'U', 'S', 'T'), OSK_FOURCC('S', 'T', 'R', 'P'),
                                      OSK_FOURCC('L', 'C', 'T', 'N'), OSK_FOURCC('R', 'E', 'F', 'L')};

static int table_ok(int t) {
    if (R.state[t] != 2 || R.size[t] < sizeof(OskRecTableHeader)) return 0;
    const OskRecTableHeader *h = (const OskRecTableHeader *)R.buf[t];
    if (h->magic != OSK_RECORDS_MAGIC) return 0;
    if (t == T_STRP) return (u64)h->rows_offset + h->count <= R.size[t];
    return (u64)h->keys_offset + (u64)h->count * 4u <= R.size[t] &&
           (u64)h->rows_offset + (u64)h->count * h->row_size <= R.size[t] &&
           (u64)h->lists_offset + (u64)h->lists_count * 4u <= R.size[t];
}

static const char *strp(u32 off) {
    if (!table_ok(T_STRP)) return "";
    const OskRecTableHeader *h = (const OskRecTableHeader *)R.buf[T_STRP];
    if (off >= h->count) return "";
    return (const char *)R.buf[T_STRP] + h->rows_offset + off;
}

static void apply_pending(void) {
    for (u32 i = 0; i < R.npending; i++)
        for (u32 m = 0; m < R.nmarkers; m++)
            if (R.markers[m].location == R.pending[i]) R.markers[m].discovered = 1;
    R.npending = 0;
}

static void build_markers(void) {
    R.nmarkers = 0;
    if (table_ok(T_LCTN) && table_ok(T_REFL)) {
        const OskRecTableHeader *lh = (const OskRecTableHeader *)R.buf[T_LCTN];
        const u32 *lkeys = (const u32 *)((const u8 *)R.buf[T_LCTN] + lh->keys_offset);
        for (u32 i = 0; i < lh->count && R.nmarkers < MAX_MARKERS; i++) {
            const OskRecLctn *l = (const OskRecLctn *)((const u8 *)R.buf[T_LCTN] + lh->rows_offset + (size_t)i * lh->row_size);
            if (!l->marker || !l->name) continue;
            const OskRecRefLoc *ref = (const OskRecRefLoc *)osk_rec_find(R.buf[T_REFL], l->marker);
            if (!ref || !ref->world || ref->cell) continue; /* map markers of interiors are not drawn */
            OskUiMarker *m = &R.markers[R.nmarkers++];
            memset(m, 0, sizeof *m);
            m->location = lkeys[i];
            m->ref = l->marker;
            m->world = ref->world;
            m->pos[0] = ref->pos[0];
            m->pos[1] = ref->pos[1];
            osk_ui_sanitize(m->name, sizeof m->name, strp(l->name));
        }
    }
    apply_pending();
    for (int t = T_LCTN; t <= T_REFL; t++) { /* only needed for the reduction */
        osk_mem_track(OSK_MEM_CORE, -(ptrdiff_t)R.size[t]);
        free(R.buf[t]);
        R.buf[t] = NULL;
        R.state[t] = 0;
    }
    R.built = 1;
    OSK_LOGI("ui: records ready in %.1f ms: %u map markers, journal tables %s", (double)(osk_time_us() - R.t0) / 1000.0,
             (unsigned)R.nmarkers, table_ok(T_QUST) && table_ok(T_STRP) ? "ok" : "missing");
}

static void on_read(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)id;
    (void)dst;
    int t = (int)(intptr_t)user;
    R.inflight--;
    R.state[t] = r == OSK_OK ? 2 : 3;
    if (r == OSK_OK) R.size[t] = size;
    if (!R.inflight) build_markers();
}

int osk_ui_records_load(void) {
    if (R.inflight || R.built) return 1;
    R.t0 = osk_time_us();
    for (int t = 0; t < T_COUNT; t++) {
        u64 key = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, k_fourcc[t], 0);
        const OskPakEntry *e = osk_assets_find(key, NULL);
        if (!e) { R.state[t] = 3; continue; }
        R.buf[t] = malloc(e->size ? e->size : 4);
        if (!R.buf[t]) { R.state[t] = 3; continue; }
        osk_mem_track(OSK_MEM_CORE, (ptrdiff_t)e->size);
        R.size[t] = e->size;
        R.state[t] = 1;
        R.inflight++;
        /* lowest priority: never competes with world streaming */
        if (!osk_stream_request(key, R.buf[t], e->size, 1, on_read, (void *)(intptr_t)t)) {
            R.inflight--;
            R.state[t] = 3;
        }
    }
    if (!R.inflight) {
        build_markers();
        return R.nmarkers > 0;
    }
    return 1;
}

int osk_ui_records_ready(void) { return R.built; }

void osk_ui_records_shutdown(void) {
    for (u32 spin = 0; R.inflight && spin < 20000; spin++) {
        osk_stream_pump(1000);
        if (R.inflight) osk_thread_sleep_us(100);
    }
    for (int t = 0; t < T_COUNT; t++) {
        if (R.buf[t]) osk_mem_track(OSK_MEM_CORE, -(ptrdiff_t)R.size[t]);
        free(R.buf[t]);
    }
    memset(&R, 0, sizeof R);
}

/* ------------------------------------------------------------------ map */
void osk_ui_map_update(const f32 p[3], u32 world, int interior) {
    if (interior || !R.built) return;
    for (u32 i = 0; i < R.nmarkers; i++) {
        OskUiMarker *m = &R.markers[i];
        if (m->discovered || m->world != world) continue;
        f32 dx = m->pos[0] - p[0], dy = m->pos[1] - p[1];
        if (dx * dx + dy * dy < DISCOVER_RADIUS * DISCOVER_RADIUS) {
            m->discovered = 1;
            OSK_LOGI("ui: discovered %s", m->name);
        }
    }
}

u32 osk_ui_map_markers(const OskUiMarker **out) {
    *out = R.markers;
    return R.nmarkers;
}

const OskUiMarker *osk_ui_map_nearest(const f32 p[3], u32 world, int discovered_only, f32 *dist) {
    const OskUiMarker *best = NULL;
    f32 bd = 1e30f;
    for (u32 i = 0; i < R.nmarkers; i++) {
        const OskUiMarker *m = &R.markers[i];
        if (m->world != world || (discovered_only && !m->discovered)) continue;
        f32 dx = m->pos[0] - p[0], dy = m->pos[1] - p[1], d = dx * dx + dy * dy;
        if (d < bd) bd = d, best = m;
    }
    if (dist) *dist = best ? sqrtf(bd) : 0.f;
    return best;
}

void osk_ui_map_reset_discovered(void) {
    for (u32 i = 0; i < R.nmarkers; i++) R.markers[i].discovered = 0;
    R.npending = 0;
}

void osk_ui_map_write_chunk(OskSaveWriter *w) {
    u32 room = 0;
    u8 *p = osk_save_begin(w, OSK_SAVE_CHUNK_MAP, 1, &room);
    if (!p) return;
    u32 n = 0, cap = room >= 4 ? (room - 4) / 4 : 0;
    u32 *ids = (u32 *)(void *)p; /* chunk payloads are 4-byte aligned */
    if (R.built) {
        for (u32 i = 0; i < R.nmarkers && n < cap; i++)
            if (R.markers[i].discovered) ids[1 + n++] = R.markers[i].location;
    } else {
        for (u32 i = 0; i < R.npending && n < cap; i++) ids[1 + n++] = R.pending[i];
    }
    if (cap) ids[0] = n;
    osk_save_end(w, cap ? 4 + n * 4 : 0);
}

void osk_ui_map_read_chunk(const OskSaveImage *img) {
    u32 size = 0;
    const u32 *ids = (const u32 *)osk_save_find(img, OSK_SAVE_CHUNK_MAP, &size, NULL);
    osk_ui_map_reset_discovered();
    if (!ids || size < 4) return;
    u32 n = ids[0];
    if (n > (size - 4) / 4) n = (size - 4) / 4;
    for (u32 i = 0; i < n && R.npending < MAX_PENDING; i++) R.pending[R.npending++] = ids[1 + i];
    if (R.built) apply_pending();
}

/* ------------------------------------------------------------------ journal */
static const OskRecQust *qust_row(u32 quest) {
    return table_ok(T_QUST) ? (const OskRecQust *)osk_rec_find(R.buf[T_QUST], quest) : NULL;
}

/* "<Alias=Foo>" -> "Foo" (the quest module substitutes real names only for the HUD objective). */
static void strip_alias_tokens(char *dst, u32 cap, const char *src) {
    char tmp[256];
    u32 n = 0;
    while (*src && n + 1 < sizeof tmp) {
        if (*src == '<') {
            const char *eq = strchr(src, '='), *gt = strchr(src, '>');
            if (eq && gt && eq < gt) {
                for (const char *c = eq + 1; c < gt && n + 1 < sizeof tmp; c++) tmp[n++] = *c;
                src = gt + 1;
                continue;
            }
        }
        tmp[n++] = *src++;
    }
    tmp[n] = 0;
    osk_ui_sanitize(dst, cap, tmp);
}

u32 osk_ui_journal_objectives(OskQuestSys *qs, u32 quest, OskUiJournalObjective *out, u32 cap) {
    const OskRecQust *q = qust_row(quest);
    if (!qs || !q) return 0;
    const OskRecQuestObjective *o = (const OskRecQuestObjective *)osk_rec_list(R.buf[T_QUST], q->objectives, 8);
    u32 n = 0;
    for (u32 i = 0; i < q->objectives.count && n < cap; i++) {
        int st = osk_quest_objective_state(qs, quest, o[i].index);
        if (st < 0 || !(st & OSK_QOBJ_DISPLAYED)) continue;
        out[n].index = o[i].index;
        out[n].state = (u8)st;
        strip_alias_tokens(out[n].text, sizeof out[n].text, strp(o[i].text));
        if (!out[n].text[0]) snprintf(out[n].text, sizeof out[n].text, "OBJECTIVE %u", (unsigned)o[i].index);
        n++;
    }
    return n;
}

u32 osk_ui_journal_build(OskQuestSys *qs, OskUiJournalQuest *out, u32 cap) {
    if (!qs || !table_ok(T_QUST)) return 0;
    static u32 forms[2048];
    u32 nt = osk_quest_list_touched(qs, forms, 2048), n = 0;
    for (int pass = 0; pass < 3; pass++) { /* running with objectives, completed, then named in-progress quests */
        for (u32 i = 0; i < nt && n < cap; i++) {
            int done = osk_quest_is_completed(qs, forms[i]);
            int running = osk_quest_is_running(qs, forms[i]);
            if (pass == 0 ? !running || done : pass == 1 ? !done : !running || done) continue;
            const OskRecQust *q = qust_row(forms[i]);
            if (!q) continue;
            if (pass == 2) { /* no displayed objective yet: list named quests that advanced past stage 0 */
                int shown_any = 0;
                for (u32 k = 0; k < n; k++) shown_any |= out[k].form == forms[i];
                if (shown_any || !q->name || osk_quest_get_stage(qs, forms[i]) <= 0) continue;
                out[n].form = forms[i];
                out[n].completed = 0;
                out[n].objective_count = 0;
                osk_ui_sanitize(out[n].name, sizeof out[n].name, strp(q->name));
                n++;
                continue;
            }
            const OskRecQuestObjective *o = (const OskRecQuestObjective *)osk_rec_list(R.buf[T_QUST], q->objectives, 8);
            u32 shown = 0;
            for (u32 k = 0; k < q->objectives.count; k++) {
                int st = osk_quest_objective_state(qs, forms[i], o[k].index);
                shown += st > 0 && (st & OSK_QOBJ_DISPLAYED);
            }
            if (!shown) continue;
            out[n].form = forms[i];
            out[n].completed = (u8)(done != 0);
            out[n].objective_count = (u8)(shown > 255 ? 255 : shown);
            osk_ui_sanitize(out[n].name, sizeof out[n].name, q->name ? strp(q->name) : osk_quest_name(qs, forms[i]));
            n++;
        }
    }
    return n;
}
