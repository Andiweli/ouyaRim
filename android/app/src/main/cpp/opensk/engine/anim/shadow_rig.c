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

u32 osk_shadow_rig_caps(OskShadowRig *g, const OskAnimSkeleton *s, const f32 (*model)[12], const f32 w[12], int coarse,
                        OskShadowCap *out, u32 max) {
    if (!g->state) {
        make_person(g, s);
        g->state = 1;
        if (g->n < 7u) make_other(g, s, model), g->state = 2;
    }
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
