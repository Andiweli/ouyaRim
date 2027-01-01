/* Weather clouds (osk/env.h "Weather clouds"): the cloud banks placed around the mountains of a worldspace. Skyrim hands every
 * placed one to its Sky object, which keeps it loaded wherever the player is and shows it while the current weather's TNAM
 * list names it (TESV.exe 0x592e20, 0x592c40). So they are not drawn with their cells but by this layer. Main thread. */
#include "world/world_clouds.h"

#include <osk/env.h>
#include <osk/world.h>

#include <math.h>
#include <string.h>

#include "asset/resource.h"
#include "world/cull.h"
#include "world/world.h"

#define KINDS 16u     /* different sets of lists a base is in (Skyrim.esm: 3) */
#define MODELS (W_CLOUD_MODELS - 1u)
#define REFS 1024u    /* placements of one world whose spheres are kept (Skyrim.esm: 775) */
#define NONE 255u
#define KEEP 600u     /* frames a model stays after it was last wanted */
#define LOOK 64u      /* frames between two looks through all of them when nothing changes */

static struct {
    const OskEnvCloudBase *bases;
    const OskEnvCloudWeather *weathers;
    const OskEnvCloudRef *refs;
    u32 base_count, weather_count, ref_count, kinds, sets[KINDS];
    u8 cur[KINDS + 1u][4]; /* the sky statics colour, [3] = how much of it there is; the last one: never */
    u32 world, first, n, frame;
    struct { u64 key; OskResMesh mesh; u32 used; f32 c[3], r; } m[MODELS];
    u32 nm;
    /* of refs[first + i] */
    f32 ball[REFS][4];  /* its sphere in the world, [3] = 0: not known yet */
    f32 x[REFS], y[REFS], z[REFS], r[REFS]; /* the same for osk_cull_spheres; r: OSK_CULL_PAD_RADIUS while it is not to be drawn */
    u8 kind[REFS], slot[REFS]; /* slot: where its model is, NONE = to be looked for */
    u32 shown;          /* the kinds there were some of when that was written down, a bit each */
    u8 todo;            /* a sphere or a model is still to come */
    u16 order[REFS];    /* the farthest first, as they were in the last frame: hardly any changes places in one */
    f32 dist[REFS];
} C;

static u32 find(const OskLeU32 *pairs, u32 n, u32 form) { /* {form, value} sorted by form */
    u32 lo = 0, hi = n;
    while (lo < hi) {
        const u32 mid = (lo + hi) >> 1;
        if (pairs[mid * 2u].v < form) lo = mid + 1;
        else hi = mid;
    }
    return lo < n && pairs[lo * 2u].v == form ? lo : 0xFFFFFFFFu;
}

static u32 s_dropped;
u32 w_clouds_dropped(void) { return s_dropped; }
static void drop_models(void) {
    s_dropped++;
    for (u32 i = 0; i < C.nm; i++)
        if (C.m[i].mesh) osk_res_release(C.m[i].mesh);
    memset(C.m, 0, sizeof C.m);
    memset(C.slot, NONE, sizeof C.slot);
    for (u32 i = 0; i < REFS; i++) C.r[i] = OSK_CULL_PAD_RADIUS;
    C.nm = 0, C.todo = 1;
}

int osk_world_clouds_set(const void *payload, u32 size) {
    drop_models();
    memset(&C, 0, sizeof C);
    if (!payload) return 0;
    const OskEnvCloudHeader *h = (const OskEnvCloudHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_ENV_CLOUDS_MAGIC || h->base_count > 65535u || h->weather_count > 65535u || h->ref_count > 65535u ||
        sizeof *h + ((u64)h->base_count + h->weather_count) * 8u + (u64)h->ref_count * sizeof(OskEnvCloudRef) > size) return -1;
    const OskEnvCloudBase *b = (const OskEnvCloudBase *)(h + 1);
    const OskEnvCloudWeather *w = (const OskEnvCloudWeather *)(b + h->base_count);
    const OskEnvCloudRef *r = (const OskEnvCloudRef *)(w + h->weather_count);
    u32 kinds = 0, sets[KINDS];
    for (u32 i = 0; i < h->base_count; i++) {
        u32 k = 0;
        if (i && b[i].form_id <= b[i - 1].form_id) return -1;
        while (k < kinds && sets[k] != b[i].sets) k++;
        if (k < kinds) continue;
        if (kinds == KINDS) return -1;
        sets[kinds++] = b[i].sets;
    }
    for (u32 i = 0; i < h->weather_count; i++)
        if (w[i].set >= OSK_ENV_CLOUD_SETS || (i && w[i].form_id <= w[i - 1].form_id)) return -1;
    for (u32 i = 0; i < h->ref_count; i++)
        if (r[i].base >= h->base_count || (i && r[i].world_form_id < r[i - 1].world_form_id)) return -1;
#if OSK_BIG_ENDIAN
    for (u32 i = 0; i < h->ref_count; i++) osk_le32_copy((void *)(uintptr_t)r[i].world, r[i].world, sizeof r[i].world); /* pointed at by what is drawn */
#endif
    C.bases = b, C.weathers = w, C.refs = r;
    C.base_count = h->base_count, C.weather_count = h->weather_count, C.ref_count = h->ref_count, C.kinds = kinds;
    memcpy(C.sets, sets, sizeof sets);
    memset(C.cur, 255, KINDS * 4u);
    return (int)C.ref_count;
}

u32 osk_world_cloud_count(void) { return C.ref_count; }

static u32 sets_of(u32 weather) { /* the bit of its list; a weather the table does not know shows none */
    const u32 i = find((const OskLeU32 *)(const void *)C.weathers, C.weather_count, weather);
    return i == 0xFFFFFFFFu ? 0u : 1u << C.weathers[i].set;
}

void osk_world_clouds_update(u32 weather, u32 previous, f32 share, const f32 rgb[3]) {
    if (!C.kinds) return;
    const u32 now = sets_of(weather), was = previous ? sets_of(previous) : now;
    share = share < 0.f ? 0.f : share > 1.f ? 1.f : share;
    for (u32 k = 0; k < C.kinds; k++) {
        const f32 a = (C.sets[k] & now ? share : 0.f) + (C.sets[k] & was ? 1.f - share : 0.f);
        for (int i = 0; i < 3; i++) C.cur[k][i] = (u8)(rgb[i] < 0.f ? 0 : rgb[i] > 1.f ? 255 : (int)(rgb[i] * 255.f + 0.5f));
        C.cur[k][3] = (u8)(a * 255.f + 0.5f);
    }
}

static u32 kind_of(u32 base) {
    u32 k = 0;
    while (k < C.kinds && C.sets[k] != C.bases[base].sets) k++;
    return k;
}

s32 osk_world_cloud_kind(u32 base_form_id, u16 ref_flags) {
    if (!C.base_count) return -1;
    const u32 b = find((const OskLeU32 *)(const void *)C.bases, C.base_count, base_form_id);
    if (b == 0xFFFFFFFFu) return -1;
    return ref_flags & (OSK_REFF_ENABLE_PARENT | OSK_REFF_DISABLED) ? (s32)kind_of(b) : (s32)KINDS; /* (cell_build leaves the first kind out of refs) */
}

const u8 *osk_world_cloud_color(u32 kind) { return C.cur[kind < C.kinds ? kind : KINDS]; }

static void slot_gone(u32 k, u32 now) { /* the models: k is no more, or another one stands there now */
    for (u32 i = 0; i < C.n; i++) {
        if (C.slot[i] == k) C.slot[i] = NONE, C.r[i] = OSK_CULL_PAD_RADIUS, C.todo = 1;
        else if (C.slot[i] == now) C.slot[i] = (u8)k;
    }
}

static u32 model(u64 key) {
    u32 i = 0, old = 0;
    for (; i < C.nm && C.m[i].key != key; i++)
        if (C.m[i].used < C.m[old].used) old = i;
    if (i == C.nm) {
        if (C.nm < MODELS) C.nm++;
        else {
            i = old;
            if (C.m[i].mesh) osk_res_release(C.m[i].mesh);
            slot_gone(i, NONE + 1u);
        }
        memset(&C.m[i], 0, sizeof C.m[i]);
        C.m[i].key = key;
    }
    return i;
}

/* What the weather shows of them, with their models and spheres. Reads the placements (775 of them are 60 KB), so only when
 * something of that changed, and now and then to say that the models are still wanted. */
static void look_through(const f32 cam[3]) {
    C.todo = 0;
    for (u32 i = 0; i < C.n; i++) {
        C.r[i] = OSK_CULL_PAD_RADIUS;
        if (!(C.shown >> C.kind[i] & 1u)) continue;
        const OskEnvCloudRef *r = &C.refs[C.first + i];
        u32 k = C.slot[i];
        if (k == NONE) k = model(r->mesh_key), C.slot[i] = (u8)k;
        C.m[k].used = C.frame;
        f32 *b = C.ball[i];
        if (!C.m[k].mesh) {
            const f32 dx = r->world[3] - cam[0], dy = r->world[7] - cam[1], dz = r->world[11] - cam[2];
            C.m[k].mesh = osk_res_mesh_acquire(r->mesh_key, osk_res_priority(sqrtf(dx * dx + dy * dy + dz * dz), 8000.f, 500.f, 1.f));
            if (!C.m[k].mesh) { C.todo = 1; continue; }
        }
        if (!(b[3] > 0.f)) {
            if (!(C.m[k].r > 0.f)) {
                f32 lo[3], hi[3];
                if (!osk_res_mesh_bounds(C.m[k].mesh, lo, hi)) { C.todo = 1; continue; }
                f32 q = 0.f;
                for (int a = 0; a < 3; a++) C.m[k].c[a] = 0.5f * (lo[a] + hi[a]), q += 0.25f * (hi[a] - lo[a]) * (hi[a] - lo[a]);
                C.m[k].r = sqrtf(q);
            }
            const f32 *w = r->world, *c = C.m[k].c;
            for (int a = 0; a < 3; a++) b[a] = w[a * 4] * c[0] + w[a * 4 + 1] * c[1] + w[a * 4 + 2] * c[2] + w[a * 4 + 3];
            b[3] = C.m[k].r * sqrtf(w[0] * w[0] + w[4] * w[4] + w[8] * w[8]);
        }
        C.x[i] = b[0], C.y[i] = b[1], C.z[i] = b[2], C.r[i] = b[3];
    }
    for (u32 i = 0; i < C.nm;) { /* what this weather does not show */
        if (C.m[i].used + KEEP >= C.frame) { i++; continue; }
        if (C.m[i].mesh) osk_res_release(C.m[i].mesh);
        C.m[i] = C.m[--C.nm];
        slot_gone(i, C.nm);
    }
}

u32 w_clouds_draws(u32 world, const f32 cam[3], f32 far_plane, const OskFrustum *fr, WCloudDraw *out, u32 max) {
    if (world != C.world) {
        C.world = world, C.n = 0;
        for (C.first = 0; C.first < C.ref_count && C.refs[C.first].world_form_id != world;) C.first++;
        while (C.first + C.n < C.ref_count && C.n < REFS && C.refs[C.first + C.n].world_form_id == world) C.n++;
        memset(C.ball, 0, sizeof C.ball), memset(C.slot, NONE, sizeof C.slot);
        for (u32 i = 0; i < C.n; i++) C.kind[i] = (u8)kind_of(C.refs[C.first + i].base), C.order[i] = (u16)i;
        for (u32 i = C.n; i < REFS; i++) C.r[i] = OSK_CULL_PAD_RADIUS;
        C.todo = 1;
    }
    C.frame++;
    u32 shown = 0;
    for (u32 k = 0; k < C.kinds; k++) shown |= C.cur[k][3] ? 1u << k : 0u;
    if (shown != C.shown || C.todo || !(C.frame % LOOK)) C.shown = shown, look_through(cam);
    const OskCullParams cp = {.frustum = fr, .test_planes = 6, .cam = {cam[0], cam[1], cam[2]}, .size_k = 0.f};
    static u16 seen[REFS + 4u], at[REFS]; /* what is in the picture; where in the order those are, and which they are */
    static u8 in[REFS];
    memset(in, 0, C.n);
    u32 ns = 0, n = 0;
    const u32 nc = shown ? osk_cull_spheres(C.x, C.y, C.z, C.r, (C.n + 3u) & ~3u, &cp, seen, NULL) : 0u;
    for (u32 j = 0; j < nc; j++) {
        const u32 i = seen[j];
        const f32 dx = C.x[i] - cam[0], dy = C.y[i] - cam[1], dz = C.z[i] - cam[2], dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dist - C.r[i] > far_plane) continue;
        C.dist[i] = dist, in[i] = 1;
    }
    for (u32 j = 0; j < C.n && nc; j++) /* (those in the picture change places among themselves only) */
        if (in[C.order[j]]) at[ns] = (u16)j, seen[ns++] = C.order[j];
    for (u32 j = 1; j < ns; j++) {
        const u16 o = seen[j];
        const f32 d = C.dist[o];
        u32 k = j;
        for (; k && C.dist[seen[k - 1u]] < d; k--) seen[k] = seen[k - 1u];
        seen[k] = o;
    }
    for (u32 j = 0; j < ns; j++) {
        const u32 i = seen[j], k = C.slot[i];
        C.order[at[j]] = (u16)i;
        if (n == max) continue;
        out[n].mesh = C.m[k].mesh, out[n].world = C.refs[C.first + i].world, out[n].ball = C.ball[i], out[n].tint = C.cur[C.kind[i]];
        out[n].dist = C.dist[i], out[n].radius = C.r[i], out[n].model = k, out[n].id = i;
        n++;
    }
    return n;
}

void w_clouds_close(void) { drop_models(); }
