/* See prop_clip.h. */
#include "world/prop_clip.h"

#include <math.h>
#include <string.h>

#define PI_F 3.14159265f

/* ---------------- matrices ---------------- */
void osk_m34_mul(const f32 a[12], const f32 b[12], f32 o[12]) {
    f32 r[12];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + (j == 3 ? a[i * 4 + 3] : 0.f);
    memcpy(o, r, sizeof r);
}
void osk_m34_point(const f32 m[12], const f32 p[3], f32 o[3]) {
    const f32 x = p[0], y = p[1], z = p[2];
    for (int i = 0; i < 3; i++) o[i] = m[i * 4] * x + m[i * 4 + 1] * y + m[i * 4 + 2] * z + m[i * 4 + 3];
}
void osk_m34_from_quat(const f32 q[4], const f32 pos[3], f32 s, f32 o[12]) {
    const f32 n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], k = n > 1e-12f ? 1.f / sqrtf(n) : 0.f;
    const f32 x = q[0] * k, y = q[1] * k, z = q[2] * k, w = k > 0.f ? q[3] * k : 1.f;
    o[0] = s * (1.f - 2.f * (y * y + z * z)), o[1] = s * 2.f * (x * y - w * z), o[2] = s * 2.f * (x * z + w * y), o[3] = pos[0];
    o[4] = s * 2.f * (x * y + w * z), o[5] = s * (1.f - 2.f * (x * x + z * z)), o[6] = s * 2.f * (y * z - w * x), o[7] = pos[1];
    o[8] = s * 2.f * (x * z - w * y), o[9] = s * 2.f * (y * z + w * x), o[10] = s * (1.f - 2.f * (x * x + y * y)), o[11] = pos[2];
}
void osk_m34_to_quat(const f32 m[12], f32 scale, f32 q[4]) {
    const f32 k = scale > 1e-6f ? 1.f / scale : 1.f;
    const f32 r[3][3] = {{m[0] * k, m[1] * k, m[2] * k}, {m[4] * k, m[5] * k, m[6] * k}, {m[8] * k, m[9] * k, m[10] * k}};
    const f32 tr = r[0][0] + r[1][1] + r[2][2];
    if (tr > 0.f) {
        const f32 s = sqrtf(tr + 1.f) * 2.f;
        q[3] = 0.25f * s, q[0] = (r[2][1] - r[1][2]) / s, q[1] = (r[0][2] - r[2][0]) / s, q[2] = (r[1][0] - r[0][1]) / s;
    } else {
        const int i = r[0][0] > r[1][1] ? (r[0][0] > r[2][2] ? 0 : 2) : (r[1][1] > r[2][2] ? 1 : 2), j = (i + 1) % 3, l = (i + 2) % 3;
        const f32 d = r[i][i] - r[j][j] - r[l][l] + 1.f, s = sqrtf(d > 1e-9f ? d : 1e-9f) * 2.f;
        q[i] = 0.25f * s, q[j] = (r[j][i] + r[i][j]) / s, q[l] = (r[l][i] + r[i][l]) / s, q[3] = (r[l][j] - r[j][l]) / s;
    }
    const f32 n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; i++) q[i] = n > 1e-9f ? q[i] / n : (i == 3 ? 1.f : 0.f);
}
f32 osk_quat_angle(const f32 a[4], const f32 b[4]) {
    const f32 d = fabsf(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
    return d >= 1.f ? 0.f : 2.f * acosf(d);
}
void osk_quat_slerp(const f32 a[4], const f32 b[4], f32 t, f32 o[4]) {
    f32 d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], sgn = 1.f, ka = 1.f - t, kb = t;
    if (d < 0.f) d = -d, sgn = -1.f;
    if (d < 0.9995f) {
        const f32 th = acosf(d), s = 1.f / sinf(th);
        ka = sinf((1.f - t) * th) * s, kb = sinf(t * th) * s;
    }
    f32 n = 0.f;
    for (int i = 0; i < 4; i++) o[i] = ka * a[i] + sgn * kb * b[i], n += o[i] * o[i];
    n = 1.f / sqrtf(n > 1e-12f ? n : 1.f);
    for (int i = 0; i < 4; i++) o[i] *= n;
}
static void identity(f32 m[12]) {
    memset(m, 0, 12 * sizeof m[0]);
    m[0] = m[5] = m[10] = 1.f;
}
static int is_identity(const f32 m[12]) {
    for (int i = 0; i < 12; i++) {
        const f32 want = i == 0 || i == 5 || i == 10 ? 1.f : 0.f, tol = (i & 3) == 3 ? 1e-2f : 1e-4f;
        if (!(fabsf(m[i] - want) <= tol)) return 0;
    }
    return 1;
}

/* ---------------- names ---------------- */
static char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int same(const char *a, const char *b) {
    while (*a && low(*a) == low(*b)) a++, b++;
    return low(*a) == low(*b);
}
static int has(const char *s, const char *word) { /* word in lower case */
    for (; *s; s++) {
        u32 k = 0;
        while (word[k] && low(s[k]) == word[k]) k++;
        if (!word[k]) return 1;
    }
    return 0;
}
static int has_any(const char *s, const char *const *w) {
    for (; *w; w++)
        if (has(s, *w)) return 1;
    return 0;
}
/* Words every class reads the same way. "up" / "down" are not among them: a gate goes up to open, a lever down. */
static const char *const kBack[] = {"close", "shut", "reset", "backward", "deactivate", "unpull", NULL};
static const char *const kThere[] = {"open", "pull", "forward", "play", "activate", "trigger", "break", NULL};
static const char *const kTurn[] = {"rotate", "turn", "spin", "stage", "cycle", NULL};
static const char *const kUp[] = {"raise", "up", NULL};
static const char *const kDown[] = {"lower", "down", NULL};

/* ---------------- OSPA ---------------- */
static int span(u32 off, u32 count, u32 stride, u32 size) { return !(off & 3u) && (u64)off + (u64)count * stride <= size; }
static int part(u32 first, u32 count, u32 total) { return (u64)first + count <= total; }
static int sane(const f32 *v, u32 n) {
    for (u32 i = 0; i < n; i++)
        if (!(v[i] > -1e7f && v[i] < 1e7f)) return 0; /* NaN too */
    return 1;
}
#define SEQS(h) ((const OskPropSeq *)(const void *)((const u8 *)(h) + (h)->seq_offset))
#define TRACKS(h) ((const OskPropTrack *)(const void *)((const u8 *)(h) + (h)->track_offset))
#define KEYS(h) ((const OskPropKey *)(const void *)((const u8 *)(h) + (h)->key_offset))
#define TEXTS(h) ((const OskPropTextKey *)(const void *)((const u8 *)(h) + (h)->text_offset))
#define NAMES(h) ((const char *)(h) + (h)->names_offset)

const OskPropAnimHeader *osk_prop_anim_bind(const void *payload, u32 size) {
    const OskPropAnimHeader *h = (const OskPropAnimHeader *)payload;
    if (!h || ((uintptr_t)payload & 3u) || size < sizeof *h || h->magic != OSK_PROP_ANIM_MAGIC ||
        h->version != OSK_PROP_ANIM_VERSION || h->total_size > size || h->total_size < sizeof *h)
        return NULL;
    size = h->total_size;
    if (!span(h->seq_offset, h->seq_count, sizeof(OskPropSeq), size) || !span(h->track_offset, h->track_count, sizeof(OskPropTrack), size) ||
        !span(h->key_offset, h->key_count, sizeof(OskPropKey), size) || !span(h->text_offset, h->text_count, sizeof(OskPropTextKey), size) ||
        !span(h->names_offset, h->names_size, 1, size) || !h->names_size || NAMES(h)[h->names_size - 1])
        return NULL;
    for (u32 i = 0; i < h->seq_count; i++) {
        const OskPropSeq *s = &SEQS(h)[i];
        if (s->name >= h->names_size || !(s->duration >= 0.f && s->duration < 1e6f) || s->track_count > OSK_PROP_TRACKS ||
            !part(s->track_first, s->track_count, h->track_count) || !part(s->text_first, s->text_count, h->text_count))
            return NULL;
        for (u32 k = 1; k < s->text_count; k++)
            if (!(TEXTS(h)[s->text_first + k].t >= TEXTS(h)[s->text_first + k - 1].t)) return NULL;
    }
    for (u32 i = 0; i < h->text_count; i++)
        if (TEXTS(h)[i].name >= h->names_size || !sane(&TEXTS(h)[i].t, 1)) return NULL;
    for (u32 i = 0; i < h->track_count; i++) {
        const OskPropTrack *t = &TRACKS(h)[i];
        if (!part(t->key_first, t->key_count, h->key_count) || !sane(t->sphere, 4)) return NULL;
        for (u32 k = 1; k < t->key_count; k++)
            if (!(KEYS(h)[t->key_first + k].t >= KEYS(h)[t->key_first + k - 1].t)) return NULL;
    }
    for (u32 i = 0; i < h->key_count; i++)
        if (!sane(&KEYS(h)[i].t, sizeof(OskPropKey) / sizeof(f32))) return NULL;
    return h;
}

const char *osk_prop_anim_name(const OskPropAnimHeader *h, u32 name) { return NAMES(h) + name; }
const OskPropTrack *osk_prop_anim_tracks(const OskPropAnimHeader *h, const OskPropSeq *s) { return TRACKS(h) + s->track_first; }
const OskPropTextKey *osk_prop_anim_text(const OskPropAnimHeader *h, const OskPropSeq *s) { return TEXTS(h) + s->text_first; }

static const OskPropSeq *find_exact(const OskPropAnimHeader *h, const char *name) {
    for (u32 i = 0; i < h->seq_count; i++)
        if (same(NAMES(h) + SEQS(h)[i].name, name)) return &SEQS(h)[i];
    return NULL;
}
const OskPropSeq *osk_prop_anim_find(const OskPropAnimHeader *h, const char *name) {
    static const char *const there[] = {"open", "forward", "down", "lower", "pull", "play", NULL};
    static const char *const back[] = {"close", "backward", "up", "raise", "push", "reset", NULL};
    const OskPropSeq *s = find_exact(h, name);
    if (s || has_any(name, kTurn)) return s; /* a step of its own: no other one stands in for it */
    /* "back" first: deactivate has activate in it */
    const char *const *alt = has_any(name, kBack) || has_any(name, kUp) || has(name, "push") ? back
                             : has_any(name, kThere) || has_any(name, kDown)                 ? there
                                                                                             : NULL;
    for (; alt && *alt && !s; alt++) s = find_exact(h, *alt);
    return s;
}

int osk_prop_anim_sample(const OskPropAnimHeader *h, const OskPropTrack *t, f32 time, f32 m[12]) {
    identity(m);
    if (!t->key_count) return 0;
    const OskPropKey *k = KEYS(h) + t->key_first;
    u32 lo = 0, hi = t->key_count; /* the last key at or before `time` */
    while (hi - lo > 1) {
        const u32 mid = (lo + hi) >> 1;
        if (k[mid].t <= time) lo = mid;
        else hi = mid;
    }
    const OskPropKey *a = &k[lo], *b = lo + 1 < t->key_count ? a + 1 : a;
    const f32 span_t = b->t - a->t, u0 = span_t > 1e-6f ? (time - a->t) / span_t : 0.f, u = u0 < 0.f ? 0.f : u0 > 1.f ? 1.f : u0;
    f32 p[3], q[4], dot = 0.f;
    for (int i = 0; i < 3; i++) p[i] = a->pos[i] + (b->pos[i] - a->pos[i]) * u;
    for (int i = 0; i < 4; i++) dot += a->rot[i] * b->rot[i];
    for (int i = 0; i < 4; i++) q[i] = a->rot[i] * (1.f - u) + (dot < 0.f ? -u : u) * b->rot[i];
    const int seen = a->scale >= 0.5f; /* it is there until the key that hides it, and does not shrink on the way to it */
    osk_m34_from_quat(q, p, !seen ? 0.f : b->scale < 0.5f ? a->scale : a->scale + (b->scale - a->scale) * u, m);
    if (!seen) return -1;
    if (!is_identity(m)) return 1;
    identity(m);
    return 0;
}

u32 osk_prop_anim_from_door(void *mem, u32 cap, const OskRecDoorAnim *a, const f32 (*key)[OSK_DOOR_KEYS][7]) {
    static const char names[12] = "open\0close";
    const u32 np = a->parts, frame = a->frame_sphere[3] > 0.f && (a->frame[0] | a->frame[1]), nt = np + frame;
    if (!np || np > OSK_DOOR_PARTS) return 0;
    OskPropAnimHeader h = {OSK_PROP_ANIM_MAGIC, OSK_PROP_ANIM_VERSION, 0, 0, 2, 0, nt * 2, 0, np * OSK_DOOR_KEYS * 2, 0, 0, 0, sizeof names, 0};
    h.seq_offset = (u32)sizeof h;
    h.track_offset = h.seq_offset + h.seq_count * (u32)sizeof(OskPropSeq);
    h.key_offset = h.track_offset + h.track_count * (u32)sizeof(OskPropTrack);
    h.text_offset = h.names_offset = h.key_offset + h.key_count * (u32)sizeof(OskPropKey);
    h.total_size = h.names_offset + h.names_size;
    if (!mem) return h.total_size;
    if (cap < h.total_size) return 0;
    u8 *b = (u8 *)mem;
    memset(b, 0, h.total_size);
    memcpy(b, &h, sizeof h);
    memcpy(b + h.names_offset, names, sizeof names);
    OskPropSeq *sq = (OskPropSeq *)(void *)(b + h.seq_offset);
    OskPropTrack *tr = (OskPropTrack *)(void *)(b + h.track_offset);
    OskPropKey *kk = (OskPropKey *)(void *)(b + h.key_offset);
    u32 nk = 0;
    for (u32 s = 0; s < 2; s++) {
        /* t of the row: 0 = as the model lies, which for a REVERSED one is open */
        const int forward = (s == 0) != ((a->flags & OSK_DOORF_REVERSED) != 0);
        const f32 len = s == 0 ? a->open_s : a->close_s;
        sq[s].name = s ? 5u : 0u;
        sq[s].duration = len > 0.f ? len : 0.f;
        sq[s].track_count = (u16)nt;
        sq[s].track_first = s * nt;
        for (u32 p = 0; p < nt; p++) {
            OskPropTrack *t = &tr[s * nt + p];
            memcpy(t->mesh, p < np ? a->part[p].mesh : a->frame, sizeof t->mesh);
            memcpy(t->sphere, p < np ? a->part[p].sphere : a->frame_sphere, sizeof t->sphere);
            t->key_first = p < np ? nk : 0;
            if (p >= np) continue;
            t->key_count = OSK_DOOR_KEYS;
            t->flags = a->flags & OSK_DOORF_SCRIPTED ? 0 : OSK_PROP_TRACK_PASSABLE; /* people walk through an open door's leaf */
            for (u32 k = 0; k < OSK_DOOR_KEYS; k++, nk++) {
                const f32 *v = key[p][forward ? k : OSK_DOOR_KEYS - 1u - k];
                kk[nk].t = sq[s].duration * (f32)k / (f32)(OSK_DOOR_KEYS - 1);
                memcpy(kk[nk].pos, v, sizeof kk[nk].pos);
                memcpy(kk[nk].rot, v + 3, sizeof kk[nk].rot);
                kk[nk].scale = 1.f;
            }
        }
    }
    return h.total_size;
}

/* ---------------- parametric motion ---------------- */
int osk_prop_class_of(const char *s) {
    static const struct { const char *word; u8 cls; } w[] = { /* the first that fits: a "gate lever" is a lever */
        {"lever", OSK_PROP_LEVER}, {"pullchain", OSK_PROP_LEVER}, {"pullbar", OSK_PROP_LEVER}, {"handle", OSK_PROP_LEVER},
        {"switch", OSK_PROP_LEVER}, {"pillar", OSK_PROP_PILLAR}, {"puzzlering", OSK_PROP_PILLAR}, {"bridge", OSK_PROP_BRIDGE},
        {"portcullis", OSK_PROP_SLIDE}, {"gate", OSK_PROP_SLIDE}, {"trapdoor", OSK_PROP_BRIDGE}, {"door", OSK_PROP_HINGE}};
    for (u32 i = 0; s && i < OSK_ARRAY_COUNT(w); i++)
        if (has(s, w[i].word)) return w[i].cls;
    return OSK_PROP_AUTO;
}
int osk_prop_class_of_anim(const char *n, int is_door) {
    if (has_any(n, kTurn)) return OSK_PROP_PILLAR;
    if (is_door) return OSK_PROP_HINGE;
    if (has(n, "pull") || has(n, "push")) return OSK_PROP_LEVER;
    if (has(n, "open") || has(n, "close") || has(n, "shut") || has_any(n, kUp) || has_any(n, kDown)) return OSK_PROP_SLIDE;
    return OSK_PROP_AUTO;
}
/* The end of [lo, hi] a thing turns on: the model's origin when that is at (or past) an end, else the low end. */
static f32 hinge_end(f32 lo, f32 hi) {
    const f32 near = 0.2f * (hi - lo);
    return lo > -near || hi < near ? 0.f : lo;
}
void osk_prop_motion_fit(OskPropMotion *m, const f32 mn[3], const f32 mx[3]) {
    static const f32 amount[] = {0.f, 50.f * PI_F / 180.f, 120.f * PI_F / 180.f, 0.f, 90.f * PI_F / 180.f, 90.f * PI_F / 180.f, 0.f};
    static const f32 seconds[] = {1.f, 0.8f, 1.5f, 2.f, 1.f, 3.f, 1.f};
    static const u8 axis[] = {3, 1, 3, 3, 3, 1, 3};
    if (m->cls > OSK_PROP_STILL) m->cls = OSK_PROP_STILL;
    const f32 d[3] = {mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]};
    if (!(m->seconds > 0.f)) m->seconds = seconds[m->cls];
    if (!m->axis || m->axis > 3) m->axis = axis[m->cls];
    if (!m->has_pivot) {
        memset(m->pivot, 0, sizeof m->pivot);
        if (m->cls == OSK_PROP_HINGE) {
            const int a = d[0] >= d[1] ? 0 : 1; /* across the opening */
            m->pivot[a] = hinge_end(mn[a], mx[a]);
        } else if (m->cls == OSK_PROP_BRIDGE) {
            const int a = m->axis == 2 ? 0 : 1; /* along the planks */
            m->pivot[a] = hinge_end(mn[a], mx[a]);
            m->pivot[2] = mn[2];
        }
        m->has_pivot = 1;
    }
    if (m->cls == OSK_PROP_BRIDGE) {
        const int a = m->axis == 2 ? 0 : 1;
        m->flat = d[a] >= d[2];
        if (m->amount == 0.f) { /* up from lying, down from standing; whichever way it points from its hinge */
            const f32 side = 0.5f * (mn[a] + mx[a]) < m->pivot[a] ? -1.f : 1.f;
            m->amount = amount[m->cls] * (m->flat ? side : -1.f) * (a == 0 ? -1.f : 1.f);
        }
    }
    if (m->amount == 0.f) m->amount = m->cls == OSK_PROP_SLIDE ? d[m->axis - 1] : amount[m->cls];
}
static int number_at_end(const char *s, f32 *v) {
    size_t n = strlen(s), k = n;
    while (k && s[k - 1] >= '0' && s[k - 1] <= '9') k--;
    if (k == n || n - k > 3) return 0;
    u32 x = 0;
    for (; k < n; k++) x = x * 10u + (u32)(s[k] - '0');
    *v = (f32)x;
    return 1;
}
int osk_prop_motion_target(const OskPropMotion *m, const char *n, f32 v, f32 *to) {
    const int cls = m->cls;
    f32 num;
    *to = v;
    if (cls == OSK_PROP_STILL || cls == OSK_PROP_AUTO) return 0;
    if (cls == OSK_PROP_PILLAR) {
        if (has_any(n, kBack)) *to = 0.f;
        else if (number_at_end(n, &num)) *to = num;
        else *to = floorf(v + 0.5f) + 1.f;
        return 1;
    }
    const int lying = cls == OSK_PROP_BRIDGE && m->flat; /* placed open: v = 1 is shut */
    if (has_any(n, kBack)) { *to = lying && !has(n, "reset") ? 1.f : 0.f; return 1; }
    if (has(n, "push")) { *to = cls == OSK_PROP_LEVER && v <= 0.f ? -1.f : 0.f; return 1; }
    const int up = has_any(n, kUp), down = has_any(n, kDown);
    if (up || down) { *to = (cls == OSK_PROP_SLIDE || lying ? up : down) ? 1.f : 0.f; return 1; }
    if (has_any(n, kThere)) { *to = lying ? 0.f : 1.f; return 1; }
    if (has_any(n, kTurn)) { *to = v > 0.5f ? 0.f : 1.f; return 1; } /* a wheel that turns on a lever or a door */
    return 0;
}
int osk_prop_motion_at(const OskPropMotion *m, f32 v, f32 o[12]) {
    identity(o);
    const f32 x = v * m->amount;
    if (m->cls == OSK_PROP_AUTO || m->cls == OSK_PROP_STILL || v == 0.f) return 0;
    const int a = (m->axis ? m->axis : 3) - 1;
    if (m->cls == OSK_PROP_SLIDE) {
        o[a * 4 + 3] = x;
    } else {
        const int i = (a + 1) % 3, j = (a + 2) % 3;
        const f32 c = cosf(x), s = sinf(x);
        o[i * 4 + i] = c, o[i * 4 + j] = -s, o[j * 4 + i] = s, o[j * 4 + j] = c;
        for (int r = 0; r < 3; r++) o[r * 4 + 3] = m->pivot[r] - (o[r * 4] * m->pivot[0] + o[r * 4 + 1] * m->pivot[1] + o[r * 4 + 2] * m->pivot[2]);
    }
    return !is_identity(o);
}
