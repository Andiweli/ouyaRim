#include "anim/shadow_rig.h"

#include <math.h>
#include <string.h>

static void make_person(OskShadowRig *g, const OskAnimSkeleton *s) {
    static const struct {
        const char *a, *b;
        f32 r, past;
        u8 coarse;
    } k[] = {
        {"NPC Pelvis [Pelv]", "NPC Spine2 [Spn2]", 11.f, 0.f, 1}, {"NPC Spine2 [Spn2]", "NPC Neck [Neck]", 11.f, 0.f, 1},
        {"NPC Neck [Neck]", "NPC Head [Head]", 7.5f, 9.f, 1},
        {"NPC L Thigh [LThg]", "NPC L Calf [LClf]", 7.f, 0.f, 1}, {"NPC L Calf [LClf]", "NPC L Foot [Lft ]", 5.f, 0.f, 1},
        {"NPC R Thigh [RThg]", "NPC R Calf [RClf]", 7.f, 0.f, 1}, {"NPC R Calf [RClf]", "NPC R Foot [Rft ]", 5.f, 0.f, 1},
        {"NPC L UpperArm [LUar]", "NPC L Forearm [LLar]", 4.5f, 0.f, 0}, {"NPC L Forearm [LLar]", "NPC L Hand [LHnd]", 3.5f, 4.f, 0},
        {"NPC R UpperArm [RUar]", "NPC R Forearm [RLar]", 4.5f, 0.f, 0}, {"NPC R Forearm [RLar]", "NPC R Hand [RHnd]", 3.5f, 4.f, 0},
    };
    g->n = 0;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k) && g->n < OSK_SHADOW_RIG_MAX; i++) {
        const int a = osk_anim_skeleton_find(s, osk_anim_name_hash(k[i].a)), b = osk_anim_skeleton_find(s, osk_anim_name_hash(k[i].b));
        if (a < 0 || b < 0) continue;
        g->a[g->n] = (s16)a, g->b[g->n] = (s16)b, g->r[g->n] = k[i].r, g->past[g->n] = k[i].past, g->coarse[g->n] = k[i].coarse;
        g->n++;
    }
}

static const struct {
    const char *b[3];
    f32 r[3], past; /* how far the last joint goes on */
    u8 coarse;
} k_part[OSK_SHADOW_PARTS] = {
    {{"NPC Pelvis [Pelv]", "NPC Spine2 [Spn2]", "NPC Neck [Neck]"}, {11.5f, 12.f, 7.f}, 0.f, 1},
    {{"NPC Neck [Neck]", "NPC Head [Head]", "NPC Head [Head]"}, {5.f, 7.5f, 7.5f}, 9.f, 1},
    {{"NPC L Thigh [LThg]", "NPC L Calf [LClf]", "NPC L Foot [Lft ]"}, {8.f, 5.5f, 4.5f}, 2.f, 1},
    {{"NPC R Thigh [RThg]", "NPC R Calf [RClf]", "NPC R Foot [Rft ]"}, {8.f, 5.5f, 4.5f}, 2.f, 1},
    {{"NPC L UpperArm [LUar]", "NPC L Forearm [LLar]", "NPC L Hand [LHnd]"}, {5.5f, 4.f, 3.5f}, 4.f, 0},
    {{"NPC R UpperArm [RUar]", "NPC R Forearm [RLar]", "NPC R Hand [RHnd]"}, {5.5f, 4.f, 3.5f}, 4.f, 0},
};
static void make_parts(OskShadowRig *g, const OskAnimSkeleton *s) {
    for (u32 i = 0; i < OSK_SHADOW_PARTS; i++)
        for (int j = 0; j < 3; j++) {
            const int b = osk_anim_skeleton_find(s, osk_anim_name_hash(k_part[i].b[j]));
            if (b < 0) g->joint[i][0] = -1;
            if (b < 0 || (j && g->joint[i][0] < 0)) break;
            g->joint[i][j] = (s16)b;
        }
}

/* Anything else: its longest bones, a fifth as thick as they are long. */
static void make_other(OskShadowRig *g, const OskAnimSkeleton *s, const f32 (*model)[12]) {
    g->n = 0;
    f32 len[OSK_SHADOW_RIG_MAX];
    for (u32 b = 0; b < s->bone_count; b++) {
        const s32 p = s->parent[b];
        if (p <= 0) continue; /* not from the root: it stands on the ground */
        const f32 dx = model[b][3] - model[p][3], dy = model[b][7] - model[p][7], dz = model[b][11] - model[p][11];
        const f32 l = sqrtf(dx * dx + dy * dy + dz * dz);
        if (l < 6.f) continue;
        u32 at = g->n;
        while (at && len[at - 1] < l) at--;
        if (at >= OSK_SHADOW_RIG_MAX) continue;
        const u32 last = g->n < OSK_SHADOW_RIG_MAX ? g->n++ : OSK_SHADOW_RIG_MAX - 1u;
        for (u32 k = last; k > at; k--) len[k] = len[k - 1], g->a[k] = g->a[k - 1], g->b[k] = g->b[k - 1], g->r[k] = g->r[k - 1];
        len[at] = l, g->a[at] = (s16)p, g->b[at] = (s16)b;
        g->r[at] = l * 0.2f < 3.f ? 3.f : l * 0.2f > 25.f ? 25.f : l * 0.2f;
    }
    for (u32 k = 0; k < g->n; k++) g->past[k] = 0.f, g->coarse[k] = k < 6u;
}

static void make(OskShadowRig *g, const OskAnimSkeleton *s, const f32 (*model)[12]) {
    if (g->state) return;
    make_person(g, s);
    g->state = 1;
    if (g->n < 7u) make_other(g, s, model), g->state = 2;
    else make_parts(g, s);
}
int osk_shadow_rig_person(OskShadowRig *g, const OskAnimSkeleton *s, const f32 (*model)[12]) {
    make(g, s, model);
    return g->state == 1;
}
u32 osk_shadow_rig_caps(OskShadowRig *g, const OskAnimSkeleton *s, const f32 (*model)[12], const f32 w[12], int coarse,
                        OskShadowCap *out, u32 max) {
    make(g, s, model);
    const f32 scale = sqrtf(w[2] * w[2] + w[6] * w[6] + w[10] * w[10]);
    u32 n = 0;
    for (u32 k = 0; k < g->n && n < max; k++) {
        if (coarse && !g->coarse[k]) continue;
        const f32 *A = model[g->a[k]], *B = model[g->b[k]];
        f32 a[3] = {A[3], A[7], A[11]}, b[3] = {B[3], B[7], B[11]};
        const f32 dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], l = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!(l < 4000.f)) continue;
        if (g->past[k] > 0.f && l > 0.1f) {
            const f32 q = g->past[k] / l;
            b[0] += dx * q, b[1] += dy * q, b[2] += dz * q;
        }
        OskShadowCap *c = &out[n++];
        for (int i = 0; i < 3; i++) {
            c->a[i] = w[i * 4] * a[0] + w[i * 4 + 1] * a[1] + w[i * 4 + 2] * a[2] + w[i * 4 + 3];
            c->b[i] = w[i * 4] * b[0] + w[i * 4 + 1] * b[1] + w[i * 4 + 2] * b[2] + w[i * 4 + 3];
        }
        c->r = g->r[k] * scale;
    }
    return n;
}

void osk_shadow_sun(OskShadowSun *o, const f32 sun[3], const f32 from[3]) {
    f32 (*ax)[3] = o->axis;
    const f32 sl = 1.f / sqrtf(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]), flat = sqrtf(sun[0] * sun[0] + sun[1] * sun[1]);
    for (int k = 0; k < 3; k++) ax[2][k] = -sun[k] * sl, o->from[k] = from[k];
    ax[0][0] = flat > 1e-3f ? -ax[2][1] / (flat * sl) : 1.f, ax[0][1] = flat > 1e-3f ? ax[2][0] / (flat * sl) : 0.f, ax[0][2] = 0.f;
    ax[1][0] = ax[2][1] * ax[0][2] - ax[2][2] * ax[0][1], ax[1][1] = ax[2][2] * ax[0][0] - ax[2][0] * ax[0][2], ax[1][2] = ax[2][0] * ax[0][1] - ax[2][1] * ax[0][0];
}

/* The outline of a part as the sun sees it, the same way round for all, and how deep each of its corners lies. q: the joints
 * (right, up, away from the sun). */
static void outline(const f32 q[3][3], const f32 r[3], f32 o[OSK_SHADOW_CORNERS][3]) {
    f32 d[2][2], n[3][2], t[2][2];
    const f32 ax = q[2][0] - q[0][0], ay = q[2][1] - q[0][1], al = sqrtf(ax * ax + ay * ay);
    for (int i = 0; i < 2; i++) {
        const f32 x = q[i + 1][0] - q[i][0], y = q[i + 1][1] - q[i][1], l = sqrtf(x * x + y * y);
        if (l > 0.5f) d[i][0] = x / l, d[i][1] = y / l;
        else if (al > 0.5f) d[i][0] = ax / al, d[i][1] = ay / al;
        else d[i][0] = 1.f, d[i][1] = 0.f; /* it points at the sun */
    }
    for (int i = 0; i < 2; i++) n[i * 2][0] = -d[i][1], n[i * 2][1] = d[i][0];
    n[1][0] = n[0][0] + n[2][0], n[1][1] = n[0][1] + n[2][1];
    const f32 m = sqrtf(n[1][0] * n[1][0] + n[1][1] * n[1][1]);
    if (m > 0.3f) n[1][0] /= m, n[1][1] /= m;
    else n[1][0] = n[0][0], n[1][1] = n[0][1]; /* bent back on itself */
    for (int e = 0; e < 2; e++) { /* the ends are round: a point ahead, and the sides a little before the joint */
        const f32 *j = q[e * 2], *f = d[e], s = e ? r[2] : -r[0];
        t[e][0] = f[0] * s, t[e][1] = f[1] * s;
        o[e * 4][0] = j[0] + t[e][0], o[e * 4][1] = j[1] + t[e][1], o[e * 4][2] = j[2];
    }
    for (int i = 0; i < 3; i++) {
        const f32 w = i == 1 ? r[1] : 0.9f * r[i], bx = i == 1 ? 0.f : 0.42f * t[i >> 1][0], by = i == 1 ? 0.f : 0.42f * t[i >> 1][1];
        f32 *a = o[1 + i], *b = o[7 - i];
        a[0] = q[i][0] + bx - n[i][0] * w, a[1] = q[i][1] + by - n[i][1] * w, a[2] = q[i][2];
        b[0] = q[i][0] + bx + n[i][0] * w, b[1] = q[i][1] + by + n[i][1] * w, b[2] = q[i][2];
    }
}

static void placed(const f32 w[12], const f32 p[3], f32 out[3]) {
    for (int i = 0; i < 3; i++) out[i] = w[i * 4] * p[0] + w[i * 4 + 1] * p[1] + w[i * 4 + 2] * p[2] + w[i * 4 + 3];
}
u32 osk_shadow_rig_parts(OskShadowRig *g, const OskAnimSkeleton *s, const f32 (*model)[12], const f32 w[12],
                         const OskShadowSun *sun, int coarse, u32 who, OskShadowPart *out, u32 max) {
    make(g, s, model);
    const f32 scale = sqrtf(w[2] * w[2] + w[6] * w[6] + w[10] * w[10]);
    const int person = g->state == 1;
    const u32 all = person ? OSK_SHADOW_PARTS : g->n;
    u32 n = 0;
    f32 low = 1e9f;
    for (u32 k = 0; k < all && n < max; k++) {
        if (coarse && !(person ? k_part[k].coarse : g->coarse[k])) continue;
        if (person && g->joint[k][0] < 0) continue;
        const f32 *A = model[person ? g->joint[k][0] : g->a[k]], *B = model[person ? g->joint[k][1] : g->b[k]], *C = person ? model[g->joint[k][2]] : B;
        f32 q[3][3] = {{A[3], A[7], A[11]}, {B[3], B[7], B[11]}, {C[3], C[7], C[11]}};
        if (!person) for (int i = 0; i < 3; i++) q[1][i] = 0.5f * (q[0][i] + q[2][i]);
        const int from = person && g->joint[k][1] != g->joint[k][2]; /* (the head goes on in the neck's direction) */
        const f32 past = person ? k_part[k].past : g->past[k];
        f32 d[3], l = 0.f;
        for (int i = 0; i < 3; i++) d[i] = q[2][i] - q[from][i], l += d[i] * d[i];
        if (!(l < 16e6f)) continue;
        if (past > 0.f && l > 0.01f) {
            const f32 m = past / sqrtf(l);
            for (int i = 0; i < 3; i++) q[2][i] += d[i] * m;
        }
        OskShadowPart *o = &out[n++];
        f32 at[3][3], r[3];
        for (int j = 0; j < 3; j++) {
            f32 p[3];
            placed(w, q[j], p);
            r[j] = (person ? k_part[k].r[j] : g->r[k]) * scale;
            low = fminf(low, p[2] - r[j]);
            for (int i = 0; i < 3; i++) p[i] -= sun->from[i];
            for (int i = 0; i < 3; i++) at[j][i] = p[0] * sun->axis[i][0] + p[1] * sun->axis[i][1] + p[2] * sun->axis[i][2];
        }
        outline((const f32(*)[3])at, r, o->ring);
        o->who = who, o->much = 1.f;
    }
    for (u32 k = 0; k < n; k++) out[k].low = low;
    return n;
}
