/* See shadow_shape.h. */
#include "anim/shadow_shape.h"

#include "asset/mesh_cloud.h"

#include <string.h>

#define SKEL_MAX 256u
enum { ENDS = 2 * OSK_CLOUD_AXES };
typedef struct Ends { /* the outermost points of one bone, in its space */
    f32 much[ENDS], p[ENDS][3];
    int any;
} Ends;
static Ends s_end[SKEL_MAX]; /* (made on the game's thread, one at a time) */

static void ends_add(Ends *e, const f32 p[3]) {
    const f32 x = p[0], y = p[1], z = p[2], d[OSK_CLOUD_AXES] = {x, y, z, x + y + z, x + y - z, x - y + z, y + z - x};
    for (int k = 0; k < OSK_CLOUD_AXES; k++) {
        if (!e->any || d[k] > e->much[k]) e->much[k] = d[k], memcpy(e->p[k], p, 12);
        if (!e->any || -d[k] > e->much[OSK_CLOUD_AXES + k]) e->much[OSK_CLOUD_AXES + k] = -d[k], memcpy(e->p[OSK_CLOUD_AXES + k], p, 12);
    }
    e->any = 1;
}
static void point(const f32 m[12], const f32 p[3], f32 o[3]) {
    for (int i = 0; i < 3; i++) o[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
}
static void mul(const f32 a[12], const f32 b[12], f32 o[12]) {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) o[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j];
        o[i * 4 + 3] += a[i * 4 + 3];
    }
}
static int inverse(const f32 m[12], f32 o[12]) { /* turned, moved and scaled alike in all directions */
    const f32 s2 = m[0] * m[0] + m[4] * m[4] + m[8] * m[8];
    if (!(s2 > 1e-8f)) return 0;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) o[i * 4 + j] = m[j * 4 + i] / s2;
        o[i * 4 + 3] = -(o[i * 4] * m[3] + o[i * 4 + 1] * m[7] + o[i * 4 + 2] * m[11]);
    }
    return 1;
}

/* A person's bones that keep what hangs on them, and the part each belongs to from near, a little off and from afar. */
static const struct {
    const char *name;
    u8 part[OSK_SHAPE_LEVELS];
} k_bone[] = {
    {"NPC Pelvis [Pelv]", {0, 0, 0}}, {"NPC Spine [Spn0]", {0, 0, 0}}, {"NPC Spine1 [Spn1]", {0, 0, 0}}, {"NPC Spine2 [Spn2]", {0, 0, 0}},
    {"NPC L Clavicle [LClv]", {0, 0, 0}}, {"NPC R Clavicle [RClv]", {0, 0, 0}},
    {"NPC Neck [Neck]", {1, 1, 1}}, {"NPC Head [Head]", {1, 1, 1}},
    {"NPC L Thigh [LThg]", {2, 2, 2}}, {"NPC L Calf [LClf]", {6, 2, 2}}, {"NPC L Foot [Lft ]", {6, 2, 2}},
    {"NPC R Thigh [RThg]", {3, 3, 3}}, {"NPC R Calf [RClf]", {7, 3, 3}}, {"NPC R Foot [Rft ]", {7, 3, 3}},
    {"NPC L UpperArm [LUar]", {4, 4, 0}}, {"NPC L Forearm [LLar]", {8, 4, 0}}, {"NPC L Hand [LHnd]", {8, 4, 0}},
    {"NPC R UpperArm [RUar]", {5, 5, 0}}, {"NPC R Forearm [RLar]", {9, 5, 0}}, {"NPC R Hand [RHnd]", {9, 5, 0}},
};
static const u8 k_parts[OSK_SHAPE_LEVELS] = {10, 6, 4}; /* a person's */
static const u8 k_most[OSK_SHAPE_LEVELS] = {OSK_SHAPE_PARTS, 8, 6}; /* a beast's */

static f32 across(const Ends *e) { /* half of how large it is */
    f32 d = 0.f;
    for (int a = 0; a < 3; a++) d += (e->much[a] + e->much[OSK_CLOUD_AXES + a]) * (e->much[a] + e->much[OSK_CLOUD_AXES + a]);
    return 0.5f * sqrtf(d);
}
static void hang_on(u32 from, u32 to, const f32 (*model)[12]) { /* what one bone has goes with another from now on */
    f32 inv[12], m[12];
    if (inverse(model[to], inv)) {
        mul(inv, model[from], m);
        for (int k = 0; k < ENDS; k++) {
            f32 p[3];
            point(m, s_end[from].p[k], p);
            ends_add(&s_end[to], p);
        }
    }
    s_end[from].any = 0;
}

/* The farthest points to the right, up right, up ... of a part: its outline, counter-clockwise. */
typedef struct Round { f32 most[8]; } Round;
static inline void round_add(Round *r, f32 (*ring)[3], f32 x, f32 y, f32 z) {
    const f32 u = x + y, v = y - x;
#define END(K, D) \
    if ((D) > r->most[K]) r->most[K] = (D), ring[K][0] = x, ring[K][1] = y, ring[K][2] = z;
    END(0, x) END(1, u) END(2, y) END(3, v) END(4, -x) END(5, -u) END(6, -y) END(7, -v)
#undef END
}
static void round_start(Round *r) {
    for (int k = 0; k < 8; k++) r->most[k] = -1e30f;
}

/* A beast's bones are sorted by what it looks like: small pictures of it from four sides; those two that hang together and as one
 * outline darken the fewest places that are not the beast become one part, until there are few enough. */
#define SIDES 4
#define DOTS 32
typedef struct Look { /* a part from all sides */
    Round r[SIDES];
    f32 ring[SIDES][8][3];
} Look;
static void look_join(const Look *a, const Look *b, Look *o) {
    *o = *a;
    for (int s = 0; s < SIDES; s++)
        for (int k = 0; k < 8; k++)
            if (b->r[s].most[k] > o->r[s].most[k]) o->r[s].most[k] = b->r[s].most[k], memcpy(o->ring[s][k], b->ring[s][k], 12);
}
static void look_paint(const Look *l, u32 dots[SIDES][DOTS]) { /* the places its outline covers */
    memset(dots, 0, SIDES * DOTS * sizeof(u32));
    for (int s = 0; s < SIDES; s++) {
        const f32 (*p)[3] = l->ring[s];
        const int y0 = (int)fmaxf(ceilf(p[6][1] - 0.5f), 0.f), y1 = (int)fminf(floorf(p[2][1] - 0.5f), DOTS - 1.f);
        for (int y = y0; y <= y1; y++) {
            const f32 at = (f32)y + 0.5f;
            f32 lo = 1e9f, hi = -1e9f;
            for (int k = 0; k < 8; k++) {
                const f32 *a = p[k], *b = p[(k + 1) & 7];
                if ((a[1] <= at) == (b[1] <= at)) continue;
                const f32 x = a[0] + (b[0] - a[0]) * (at - a[1]) / (b[1] - a[1]);
                lo = fminf(lo, x), hi = fmaxf(hi, x);
            }
            const int x0 = (int)fmaxf(ceilf(lo - 0.5f), 0.f), x1 = (int)fminf(floorf(hi - 0.5f), DOTS - 1.f);
            if (x0 <= x1) dots[s][y] = (0xffffffffu >> (31 - x1)) & (0xffffffffu << x0);
        }
    }
}
static u32 bits(u32 x) {
    x -= x >> 1 & 0x55555555u;
    x = (x & 0x33333333u) + (x >> 2 & 0x33333333u);
    return ((x + (x >> 4)) & 0x0f0f0f0fu) * 0x01010101u >> 24;
}
static void beast_parts(OskShadowShape *o, const OskAnimSkeleton *s, const f32 (*model)[12]) {
    static Look look[OSK_SHAPE_BONES]; /* of the part that goes by this bone */
    static u32 with[OSK_SHAPE_BONES][SIDES][DOTS], all[SIDES][DOTS]; /* it and the one it hangs on as one; what the beast covers */
    static const f32 k_right[SIDES][3] = {{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.7071f, -0.7071f, 0.f}, {0.7071f, 0.7071f, 0.f}};
    static const f32 k_up[SIDES][3] = {{0.f, 0.f, 1.f}, {0.f, 0.f, 1.f}, {0.4082f, 0.4082f, 0.8165f}, {-0.4082f, 0.4082f, 0.8165f}};
    s8 up[OSK_SHAPE_BONES];
    u8 at[OSK_SHAPE_BONES], fresh[OSK_SHAPE_BONES];
    f32 lo[SIDES][2], hi[SIDES][2], mid[OSK_SHAPE_BONES][3];
    const u32 n = o->bones;
    for (int v = 0; v < SIDES; v++) lo[v][0] = lo[v][1] = 1e9f, hi[v][0] = hi[v][1] = -1e9f;
    for (int turn = 0; turn < 2; turn++) /* how large it is; then each bone's outline, to fit the pictures */
        for (u32 i = 0; i < n; i++) {
            for (int v = 0; turn && v < SIDES; v++) round_start(&look[i].r[v]);
            f32 sum[3] = {0.f, 0.f, 0.f};
            for (u32 k = o->first[i]; k < o->first[i + 1u]; k++) {
                f32 p[3];
                point(model[o->bone[i]], o->point[k], p);
                for (int a = 0; a < 3; a++) sum[a] += p[a];
                for (int v = 0; v < SIDES; v++) {
                    f32 x = p[0] * k_right[v][0] + p[1] * k_right[v][1], y = p[0] * k_up[v][0] + p[1] * k_up[v][1] + p[2] * k_up[v][2];
                    if (turn) {
                        const f32 big = fmaxf(fmaxf(hi[v][0] - lo[v][0], hi[v][1] - lo[v][1]), 1.f);
                        round_add(&look[i].r[v], look[i].ring[v], (x - lo[v][0]) / big * DOTS, (y - lo[v][1]) / big * DOTS, 0.f);
                    } else {
                        lo[v][0] = fminf(lo[v][0], x), hi[v][0] = fmaxf(hi[v][0], x);
                        lo[v][1] = fminf(lo[v][1], y), hi[v][1] = fmaxf(hi[v][1], y);
                    }
                }
            }
            for (int a = 0; a < 3; a++) mid[i][a] = sum[a] / (f32)(o->first[i + 1u] - o->first[i]);
        }
    memset(all, 0, sizeof all);
    for (u32 i = 0; i < n; i++) {
        up[i] = -1, at[i] = (u8)i, fresh[i] = 1;
        for (s32 b = s->parent[o->bone[i]]; b >= 0 && up[i] < 0; b = s->parent[b])
            for (u32 j = 0; j < i; j++)
                if (o->bone[j] == b) up[i] = (s8)j;
        f32 best = 1e30f;
        for (u32 j = 0; j < i && (up[i] < 0 || best < 1e30f); j++) { /* it hangs on nothing: on whatever is nearest */
            const f32 x = mid[i][0] - mid[j][0], y = mid[i][1] - mid[j][1], z = mid[i][2] - mid[j][2], d = x * x + y * y + z * z;
            if (d < best) best = d, up[i] = (s8)j;
        }
        look_paint(&look[i], with[i]);
        for (u32 k = 0; k < SIDES * DOTS; k++) all[0][k] |= with[i][0][k];
    }
    u32 left = n;
    for (u32 level = 0; level < OSK_SHAPE_LEVELS; level++) {
        for (;;) {
            u32 best = ~0u, a = 0, b = 0;
            for (u32 i = 1; i < n; i++) {
                if (at[i] != i) continue; /* (each part goes by its topmost bone) */
                const u32 j = at[(u32)up[i]];
                if (fresh[i] || fresh[j]) {
                    Look l;
                    look_join(&look[j], &look[i], &l);
                    look_paint(&l, with[i]);
                }
                u32 cost = 0;
                for (u32 k = 0; k < SIDES * DOTS; k++) cost += bits(with[i][0][k] & ~all[0][k]);
                if (cost < best) best = cost, a = j, b = i;
            }
            memset(fresh, 0, n);
            if (best == ~0u || (left <= k_most[level] && best > level * 4u)) break;
            for (u32 k = 0; k < SIDES * DOTS; k++) all[0][k] |= with[b][0][k];
            look_join(&look[a], &look[b], &look[a]);
            for (u32 i = 0; i < n; i++)
                if (at[i] == b) at[i] = (u8)a;
            fresh[a] = 1;
            left--;
        }
        u32 np = 0;
        for (u32 i = 0; i < n; i++)
            if (at[i] == i) {
                for (u32 k = 0; k < n; k++)
                    if (at[k] == i) o->part[level][k] = (u8)np;
                np++;
            }
        o->parts[level] = (u8)np;
    }
}

void osk_shadow_shape_make(OskShadowShape *o, OskShadowRig *rig, const OskAnimSkeleton *s, const f32 (*model)[12],
                           const OskShadowMesh *mesh, u32 count) {
    o->bones = 0;
    const u32 bones = s->bone_count < SKEL_MAX ? s->bone_count : SKEL_MAX;
    const int person = osk_shadow_rig_person(rig, s, model);
    for (u32 b = 0; b < bones; b++) s_end[b].any = 0;
    for (u32 m = 0; m < count; m++) { /* all points, by bone */
        const OskMeshCloud *c = mesh[m].cloud;
        if (!c) continue;
        const u32 *slot = osk_cloud_slot(c), *at = osk_cloud_at(c);
        const s16 *pt = osk_cloud_points(c);
        for (u32 i = 0; i < c->submeshes && i < mesh[m].submeshes; i++) {
            if (i < 64u && (mesh[m].skip >> i & 1u)) continue;
            for (u32 k = slot[i]; k < slot[i + 1u]; k++) {
                const u32 e = mesh[m].subs[i].palette_first + (k - slot[i]);
                if (e >= mesh[m].entries || k - slot[i] >= mesh[m].subs[i].palette_count || mesh[m].entry_skel[e] >= bones) continue;
                for (u32 j = at[k]; j < at[k + 1u]; j++) {
                    f32 q[3], p[3];
                    for (int a = 0; a < 3; a++) q[a] = (f32)pt[j * 3u + (u32)a] * c->scale[a] + c->bias[a];
                    point(mesh[m].entry_inv[e], q, p);
                    ends_add(&s_end[mesh[m].entry_skel[e]], p);
                }
            }
        }
    }
    s16 key[OSK_ARRAY_COUNT(k_bone)];
    u8 which[SKEL_MAX]; /* + 1 */
    if (person) { /* fingers with the hand, a skirt with the hips and so on */
        memset(which, 0, bones);
        for (u32 k = 0; k < OSK_ARRAY_COUNT(k_bone); k++)
            if ((key[k] = (s16)osk_anim_skeleton_find(s, osk_anim_name_hash(k_bone[k].name))) >= 0 && (u32)key[k] < bones) which[key[k]] = (u8)(k + 1u);
        for (u32 b = bones; b-- > 0;) {
            if (!s_end[b].any || which[b]) continue;
            s32 up = s->parent[b];
            while (up >= 0 && !which[up]) up = s->parent[up];
            if (up < 0) up = key[0];
            if (up >= 0) hang_on(b, (u32)up, model);
        }
    } else {
        f32 most = 0.f;
        u32 n = 0;
        for (u32 b = 0; b < bones; b++)
            if (s_end[b].any) most = fmaxf(most, across(&s_end[b])), n++;
        for (u32 b = bones; b-- > 0;) { /* what is small, and what is too many, with what it hangs on */
            if (!s_end[b].any || (n <= OSK_SHAPE_BONES && across(&s_end[b]) > 0.2f * most)) continue;
            s32 up = s->parent[b];
            while (up >= 0 && !s_end[up].any) up = s->parent[up];
            if (up >= 0) hang_on(b, (u32)up, model), n--;
        }
    }
    u32 np = 0;
    for (u32 b = 0; b < bones && o->bones < OSK_SHAPE_BONES; b++) {
        if (!s_end[b].any) continue;
        const u32 i = o->bones, from = np;
        for (int k = 0; k < ENDS && np < OSK_SHAPE_POINTS; k++) {
            int again = 0;
            for (u32 j = from; j < np; j++) again |= !memcmp(o->point[j], s_end[b].p[k], 12);
            if (!again) memcpy(o->point[np++], s_end[b].p[k], 12);
        }
        if (np == from) break;
        o->bone[i] = (s16)b, o->first[i] = (u16)from, o->first[i + 1u] = (u16)np;
        for (u32 l = 0; person && l < OSK_SHAPE_LEVELS; l++) o->part[l][i] = which[b] ? k_bone[which[b] - 1u].part[l] : 0;
        o->bones++;
    }
    if (person) memcpy(o->parts, k_parts, sizeof o->parts);
    else beast_parts(o, s, model);
}

static void to_sun(const OskShadowSun *sun, const f32 w[12], f32 o[12]) {
    const f32 t[3] = {w[3] - sun->from[0], w[7] - sun->from[1], w[11] - sun->from[2]};
    for (int i = 0; i < 3; i++) {
        const f32 *a = sun->axis[i];
        for (int j = 0; j < 3; j++) o[i * 4 + j] = a[0] * w[j] + a[1] * w[4 + j] + a[2] * w[8 + j];
        o[i * 4 + 3] = a[0] * t[0] + a[1] * t[1] + a[2] * t[2];
    }
}

u32 osk_shadow_shape_parts(const OskShadowShape *h, const f32 (*model)[12], const f32 w[12], const OskShadowSun *sun, u32 level,
                           u32 who, OskShadowPart *out, u32 max) {
    const u32 parts = h->bones ? h->parts[level] : 0;
    if (!parts || parts > max || parts > OSK_SHAPE_PARTS) return 0;
    Round r[OSK_SHAPE_PARTS];
    f32 s[12], m[12];
    for (u32 p = 0; p < parts; p++) round_start(&r[p]);
    to_sun(sun, w, s);
    for (u32 i = 0; i < h->bones; i++) {
        const u32 p = h->part[level][i];
        mul(s, model[h->bone[i]], m);
        const f32 (*q)[3] = h->point + h->first[i];
        for (u32 k = h->first[i + 1u] - h->first[i]; k--; q++) {
            const f32 a = q[0][0], b = q[0][1], c = q[0][2];
            round_add(&r[p], out[p].ring, m[0] * a + m[1] * b + m[2] * c + m[3], m[4] * a + m[5] * b + m[6] * c + m[7],
                      m[8] * a + m[9] * b + m[10] * c + m[11]);
        }
    }
    u32 n = 0;
    f32 low = 1e9f;
    for (u32 p = 0; p < parts; p++) {
        if (!(r[p].most[0] > -1e29f) || !(r[p].most[0] + r[p].most[4] < 4000.f && r[p].most[2] + r[p].most[6] < 4000.f)) continue;
        if (n != p) memcpy(out[n].ring, out[p].ring, sizeof out[p].ring);
        for (int k = 0; k < 8; k++) low = fminf(low, out[n].ring[k][1] * sun->axis[1][2] + out[n].ring[k][2] * sun->axis[2][2]);
        out[n].who = who, out[n++].much = 1.f;
    }
    for (u32 p = 0; p < n; p++) out[p].low = low + sun->from[2];
    return n;
}

int osk_shadow_thing_part(const f32 mn[3], const f32 mx[3], const f32 place[12], const OskShadowSun *sun, f32 low, u32 who, OskShadowPart *out) {
    f32 half[3], mid[3], m[12];
    int a = 0; /* its longest way, the next one, the thinnest */
    for (int i = 0; i < 3; i++) {
        half[i] = 0.5f * (mx[i] - mn[i]), mid[i] = 0.5f * (mx[i] + mn[i]);
        if (half[i] > half[a]) a = i;
    }
    int b = (a + 1) % 3, c = (a + 2) % 3;
    if (half[c] > half[b]) { const int t = b; b = c, c = t; }
    if (half[a] < 20.f || half[a] > 200.f) return 0;
    Round r;
    round_start(&r);
    to_sun(sun, place, m);
    const int round = half[b] > 0.6f * half[a]; /* a shield; else a blade or a shaft, whose box is as wide as its guard */
    const f32 cut = round ? 0.45f : 1.f;
    if (!round) half[b] = fminf(half[b], 0.07f * half[a]), half[c] = fminf(half[c], half[b]);
    for (int i = 0; i < 16; i++) {
        f32 p[3];
        p[a] = mid[a] + (i & 1 ? half[a] : -half[a]) * (i & 8 ? 1.f : cut);
        p[b] = mid[b] + (i & 2 ? half[b] : -half[b]) * (i & 8 ? cut : 1.f);
        p[c] = mid[c] + (i & 4 ? half[c] : -half[c]);
        f32 q[3];
        point(m, p, q);
        round_add(&r, out->ring, q[0], q[1], q[2]);
    }
    out->low = low, out->who = who, out->much = 1.f;
    return 1;
}
