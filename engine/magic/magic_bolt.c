/* Procedural lightning: see magic_bolt.h. The rule is that of the exe (LE 0xb270c0 the strip, 0xb26e50 its bends, 0xb27000
 * where a branch starts, 0xb27cf0 how many there are), the numbers are the controllers' and their sequences' in each NIF. */
#include "magic/magic_bolt.h"

#include "asset/resource.h"
#include "core/frame.h"
#include "core/log.h"
#include "world/synth_mesh.h"

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/mesh.h>

#include <math.h>
#include <string.h>

/* What the strips are drawn with: all ShockBoltTile01, coloured by a gradient. */
enum { L_VIO35, L_VIO40, L_EXP28, L_EXP40, L_EXP20, L_MAGNUS, LOOKS };
static const struct { const char *gradient; f32 mult; u8 alpha; } kLook[LOOKS] = {
    {"textures/effects/gradients/gradviobright.dds", 3.5f, 0},      {"textures/effects/gradients/gradviobright.dds", 4.f, 0},
    {"textures/effects/gradients/gradshockexplosion.dds", 2.8f, 1}, {"textures/effects/gradients/gradshockexplosion.dds", 4.f, 1},
    {"textures/effects/gradients/gradshockexplosion.dds", 2.f, 1},  {"textures/effects/gradients/gradmagicanomaly.dds", 2.f, 1}};

typedef struct Strip {
    u8 look, sub, branch, branch_var; /* 1 << sub parts; branch +- branch_var of them, but not less than none */
    u8 fade;                          /* the main strip pales towards its end too (branches always do) */
    f32 len, len_var, width, child;   /* a branch: half as long, `child` times as wide */
    f32 arc[3];                       /* how far it bends: from arc[0] to arc[1] each time it is made; made only once: at 0, .125 and .5 s */
    f32 period, first;                /* made anew every so many seconds, the first time at `first`; 0 = once */
    f32 red, alpha, tile, shift;      /* gradient row, opacity, times the texture goes along it, from where */
    f32 node[12];                     /* its place in the model (rows), all 0 = the model's own */
    f32 life, len1, len2, width1;     /* > 0: gone after that long; its length at .433 and .933 s, its width after 2 s */
} Strip;

#define BOLT_MAIN(look, w, a, b) {look, 6, 0, 1, 0, 512.f, 0.f, w, .75f, {a, b, 0.f}, .2f, .133f, .62f, 1.f, 1.f, 0.f, {0}, 0, 0, 0, 0}
#define BOLT_SIDE(look, n, w, child, first, alpha) {look, 6, n, 1, 1, 512.f, 30.f, w, child, {20.f, 46.f, 0.f}, .2f, first, .51f, alpha, 5.f, 0.f, {0}, 0, 0, 0, 0}
static const Strip kSparks[] = {BOLT_MAIN(L_VIO35, 4.5f, 14.f, 25.f), BOLT_SIDE(L_VIO40, 1, 2.5f, .75f, 0.f, .78f), BOLT_SIDE(L_EXP40, 1, 2.5f, .75f, .067f, .78f)};
static const Strip kBolt[] = {{L_EXP28, 6, 0, 1, 0, 512.f, 0.f, 14.f, .75f, {15.f, 18.2f, 45.f}, 0.f, 0.f, .62f, 1.f, 1.f, 0.f, {0}, 0, 0, 0, 0},
                              BOLT_SIDE(L_VIO40, 1, 5.f, .5f, 0.f, .7f), BOLT_SIDE(L_EXP40, 1, 5.f, .5f, .067f, .7f)};
static const Strip kStorm[] = {{L_EXP28, 7, 1, 1, 0, 515.f, 0.f, 46.f, .5f, {265.f, 273.f, 496.f}, 0.f, 0.f, .62f, 1.f, 1.f, -2.f, {0}, 0, 0, 0, 0}};
static const Strip kExpert[] = {{L_EXP20, 6, 2, 1, 0, 515.f, 0.f, 24.f, .4f, {59.4f, 76.9f, 201.f}, 0.f, 0.f, .62f, 1.f, 1.f, 0.f, {0}, 0, 0, 0, 0}};
static const Strip kSpider[] = {{L_VIO40, 6, 3, 1, 1, 512.f, 30.f, 2.5f, .75f, {38.f, 47.f, 0.f}, .05f, .017f, .51f, .8f, 5.f, 0.f, {0}, 0, 0, 0, 0}};
static const Strip kMass[] = {BOLT_MAIN(L_VIO35, 5.f, 14.f, 25.f), BOLT_SIDE(L_VIO40, 1, 5.f, .75f, .067f, .78f), BOLT_SIDE(L_VIO40, 1, 5.f, .75f, 0.f, .78f)};
static const Strip kMagnus[] = {{L_MAGNUS, 6, 0, 1, 0, 512.f, 0.f, 8.f, .75f, {14.f, 25.f, 0.f}, .2f, .133f, .75f, .78f, 2.f, 0.f, {0}, 0, 0, 0, 0},
                                {L_MAGNUS, 6, 1, 1, 1, 512.f, 30.f, 8.f, .75f, {20.f, 46.f, 0.f}, .2f, .067f, .75f, .78f, 2.f, 0.f, {0}, 0, 0, 0, 0},
                                {L_MAGNUS, 6, 1, 1, 1, 512.f, 30.f, 5.f, .75f, {20.f, 46.f, 0.f}, .2f, 0.f, .75f, .78f, 2.f, 0.f, {0}, 0, 0, 0, 0}};
#define BLAST(n, a, b, first, life, l1, l2, ...) {L_VIO40, 5, n, 1, 1, 250.f, 60.f, 16.f, .45f, {a, b, 0.f}, .1f, first, .51f, .78f, 5.f, 0.f, __VA_ARGS__, life, l1, l2, 9.f}
static const Strip kBlast[] = {
    BLAST(1, 45.6f, 60.f, .033f, 1.4f, 400.f, 320.f, {.962f, -.010f, -.275f, 48.2f, -.269f, -.235f, -.934f, 44.2f, -.055f, .972f, -.228f, 5.6f}),
    BLAST(1, 48.2f, 63.f, 0.f, 1.333f, 460.f, 100.f, {-.931f, -.364f, -.024f, -60.5f, -.023f, -.009f, 1.f, 0.f, -.364f, .931f, 0.f, 3.8f}),
    BLAST(2, 47.4f, 62.f, .067f, 1.3f, 400.f, 320.f, {.587f, -.195f, .786f, 50.5f, .768f, -.174f, -.616f, -40.6f, .257f, .965f, .048f, 4.f}),
    BLAST(1, 33.f, 60.f, .033f, 1.4f, 400.f, 320.f, {.399f, -.828f, .395f, 67.f, .916f, .344f, -.204f, -12.2f, .033f, .443f, .896f, 5.6f}),
    BLAST(1, 51.3f, 60.f, 0.f, 1.333f, 400.f, 320.f, {-.367f, .210f, .906f, -19.f, .197f, -.934f, .297f, 67.7f, .909f, .288f, .301f, 3.8f}),
    BLAST(1, 41.2f, 58.f, .067f, 1.3f, 460.f, 100.f, {.965f, .222f, .136f, -8.9f, -.187f, .954f, -.234f, -50.f, -.182f, .200f, .963f, 4.f})};
#define HIT(...) {L_VIO40, 5, 1, 1, 1, 135.f, 50.f, 6.f, .5f, {45.f, 47.f, 52.f}, 0.f, 0.f, .51f, 1.f, 1.f, 0.f, __VA_ARGS__, .333f, 135.f, 135.f, 6.f}
static const Strip kHit[] = {HIT({.712f, .675f, -.194f, 0.f, -.701f, .665f, -.258f, 0.f, -.045f, .319f, .947f, 0.f}),
                             HIT({.165f, -.972f, .169f, 0.f, .986f, .162f, -.033f, 0.f, .004f, .172f, .985f, 0.f}),
                             HIT({-.985f, .174f, 0.f, 0.f, -.157f, -.893f, .423f, 0.f, .073f, .416f, .906f, 0.f})};
#define RUNE(first, life, a, b, ...) {L_VIO40, 6, 1, 1, 1, 128.f, 30.f, 2.5f, .75f, {a, b, 0.f}, .1f, first, .51f, .78f, 5.f, -.1f, __VA_ARGS__, life, 210.f, 128.f, 2.5f}
static const Strip kRune[] = {RUNE(0.f, 1.333f, 33.f, 60.f, {-.110f, .994f, .007f, -63.4f, -.023f, -.009f, 1.f, .1f, .994f, .110f, .024f, 3.8f}),
                              RUNE(.033f, 1.4f, 33.f, 60.f, {-.709f, -.692f, .136f, 45.3f, .696f, -.718f, -.028f, 44.3f, .117f, .075f, .990f, 5.6f}),
                              RUNE(.067f, 1.3f, 27.f, 38.f, {.718f, -.695f, .046f, 47.6f, .694f, .708f, -.131f, -40.5f, .058f, .126f, .990f, 4.f})};
static const Strip kWall[] = {{L_VIO40, 6, 1, 1, 1, 180.f, 30.f, 4.2f, .8f, {40.f, 68.f, 0.f}, .2f, .167f, .51f, 1.f, 5.f, 0.f, {0}, 0, 0, 0, 0}};

#define MODEL(path, s, flicker) {"meshes/magic/" path ".nif", s, (u32)(sizeof(s) / sizeof *(s)), flicker}
static const struct { const char *path; const Strip *strip; u32 count; u8 flicker; } kModel[] = {
    MODEL("lightningbolt01", kSparks, 0), MODEL("lightningbolt02", kBolt, 0), MODEL("lightningbolt03", kStorm, 0), MODEL("lightningbolt04", kExpert, 0),
    MODEL("lightningboltdwarvenspider", kSpider, 0), MODEL("lightningmassbolt03", kMass, 0), MODEL("staffofmagnusbolt01", kMagnus, 0),
    MODEL("explosionshock01", kBlast, 0), MODEL("explosionatronachstormattack", kBlast, 0), MODEL("impactshock02", kHit, 0),
    MODEL("runelightningprojectile01", kRune, 0), MODEL("shockwallfx01", kWall, 1)};
#define MODELS (sizeof kModel / sizeof *kModel)

static struct {
    u64 key[MODELS];
    OskResMesh mesh[LOOKS];
    int ok;
} B;

/* ---------------- shape ---------------- */
typedef struct Rng { u32 s; } Rng;
static u32 roll(Rng *r) { /* xorshift; its own for every shape, so that one is the same in every frame it lasts */
    r->s ^= r->s << 13, r->s ^= r->s >> 17, r->s ^= r->s << 5;
    return r->s;
}
static f32 unit(Rng *r) { return (f32)(roll(r) >> 8) * (1.f / 16777216.f); }
static Rng rng(u32 seed) {
    seed = (seed ^ seed >> 16) * 0x7feb352du, seed = (seed ^ seed >> 15) * 0x846ca68bu, seed ^= seed >> 16;
    return (Rng){seed ? seed : 1u};
}
/* All between a and b go one way, the middle the farthest; then each half by itself, half as far. */
static void bend(Rng *r, f32 (*xz)[2], u32 a, u32 b, f32 amp) {
    if (b - a < 2u) return;
    const f32 way = unit(r) * 6.2831853f, x = cosf(way) * amp, z = sinf(way) * amp, k = 1.f / (f32)(b - a);
    for (u32 i = a + 1u; i < b; i++) {
        const f32 t = 1.f - fabsf(2.f * (f32)(i - a) * k - 1.f);
        xz[i][0] += x * t, xz[i][1] += z * t;
    }
    const u32 mid = (a + b) / 2u;
    bend(r, xz, a, mid, amp * 0.5f), bend(r, xz, mid, b, amp * 0.5f);
}
void osk_bolt_shape(u32 seed, u32 sub, f32 (*xz)[2]) {
    Rng r = rng(seed);
    const u32 n = 1u << sub;
    memset(xz, 0, (n + 1u) * sizeof *xz);
    bend(&r, xz, 0, n, 1.f);
}

/* ---------------- one strip and its branches ---------------- */
#define SUB_MAX 7u
static u32 room_for(u32 sub, u32 branch, u32 var) { /* points, at the most */
    return (1u << sub) + 1u + (sub > 1u && branch + var ? (branch + var) * room_for(sub - 1u, branch >> 1, var >> 1) : 0u);
}
typedef struct Build {
    const Strip *s;
    f32 len, arc, width, fade, scroll, unit; /* unit: units a step of the vertices is */
    OskSynthVert *v;
    u16 *ix;
    u32 nv, ni, room;
} Build;
static s16 q16(f32 x) { return (s16)(x < -32767.f ? -32767.f : x > 32767.f ? 32767.f : x); }

static void strip(Build *b, Rng *r, u32 sub, u32 depth, u32 branch, u32 var, const f32 from[3]) {
    const Strip *s = b->s;
    const u32 n = 1u << sub;
    if (b->nv + (n + 1u) * 4u > b->room) return;
    f32 xz[(1u << SUB_MAX) + 1u][2];
    memset(xz, 0, (n + 1u) * sizeof *xz);
    const f32 half = powf(0.5f, (f32)depth), len = b->len * half + unit(r) * s->len_var * half * half, step = len / (f32)n;
    const f32 w = b->width * powf(s->child, (f32)depth) * 0.5f, k = 1.f / b->unit;
    bend(r, xz, 0, n, b->arc * half);
    const u32 v0 = b->nv;
    for (u32 i = 0; i <= n; i++) {
        const f32 u = (f32)i / (f32)n, x = from[0] + xz[i][0], y = from[1] + (f32)i * step, z = from[2] + xz[i][1];
        f32 a = depth || s->fade ? 1.f - u * u : 1.f;
        if (i == n || (!i && !depth)) a = 0.f;
        const u16 tv = osk_f32_to_f16(u * s->tile + b->scroll);
        const f32 p[4][2] = {{x - w, z}, {x + w, z}, {x, z + w}, {x, z - w}};
        for (u32 c = 0; c < 4u; c++) {
            OskSynthVert *v = &b->v[b->nv++];
            memset(v, 0, sizeof *v);
            v->pos[0] = q16(p[c][0] * k), v->pos[1] = q16(y * k), v->pos[2] = q16(p[c][1] * k);
            v->nrm[c < 2u ? 2 : 0] = 127;
            v->uv[0] = (c & 1u) ? 0x3C00u : 0u, v->uv[1] = tv;
            v->col[0] = v->col[1] = v->col[2] = (u8)(s->red * 255.f + 0.5f);
            v->col[3] = (u8)(a * s->alpha * b->fade * 255.f + 0.5f);
        }
        if (!i) continue;
        const u32 q = v0 + (i - 1u) * 4u;
        for (u32 c = 0; c < 4u; c += 2u) {
            const u16 t[6] = {(u16)(q + c), (u16)(q + c + 1u), (u16)(q + c + 5u), (u16)(q + c), (u16)(q + c + 5u), (u16)(q + c + 4u)};
            memcpy(b->ix + b->ni, t, sizeof t), b->ni += 6u;
        }
    }
    const u32 lo = branch > var ? branch - var : 0u, count = sub > 1u ? lo + roll(r) % (branch + var - lo + 1u) : 0u;
    for (u32 c = 0; c < count; c++) { /* from somewhere on its first half */
        const u32 i = roll(r) % (1u << (sub - 1u));
        strip(b, r, sub - 1u, depth + 1u, branch >> 1, var >> 1, (f32[3]){from[0] + xz[i][0], from[1] + (f32)i * step, from[2] + xz[i][1]});
    }
}

/* ---------------- looks ---------------- */
static OskResMesh look_mesh(u32 l) {
    const OskSynthLayout at = osk_synth_layout(1, 1, 3, 3);
    u8 *buf = (u8 *)osk_frame_alloc(at.size, 16);
    if (!buf) return 0;
    memset(buf, 0, at.size);
    OskMeshHeader *h = (OskMeshHeader *)buf;
    osk_synth_header(h, &at, OSK_SYNTH_RIBBON, 1, 1, 3, 3);
    for (int k = 0; k < 3; k++) h->bounds_min[k] = -32767.f, h->bounds_max[k] = 32767.f, h->pos_scale[k] = 1.f;
    h->sphere[3] = 1.5f * 32767.f;
    OskSubmesh *sm = (OskSubmesh *)(buf + at.submesh_offset);
    sm->vertex_count = 3, sm->index_count = 3, sm->sphere[3] = h->sphere[3];
    OskMaterial *mt = (OskMaterial *)(buf + at.material_offset);
    mt->diffuse_key = osk_path_key("textures/effects/shockbolttile01.dds");
    mt->env_mask_key = osk_path_key(kLook[l].gradient);
    mt->flags = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_VERTEX_COLOR | OSK_MAT_VERTEX_ALPHA | OSK_MAT_NO_ZWRITE | OSK_MAT_TWO_SIDED |
                OSK_MAT_PALETTE_COLOR | (kLook[l].alpha ? (u32)OSK_MAT_PALETTE_ALPHA : 0u);
    mt->shader_class = OSK_SHADER_EFFECT;
    mt->blend_src = 6, mt->blend_dst = 0; /* SRC_ALPHA, ONE */
    mt->uv_scale[0] = mt->uv_scale[1] = 1.f;
    mt->emissive[0] = mt->emissive[1] = mt->emissive[2] = 1.f, mt->emissive[3] = kLook[l].mult;
    mt->alpha = 1.f;
    u16 *ix = (u16 *)(buf + at.index_offset);
    ix[1] = 1, ix[2] = 2;
    return osk_res_mesh_from_memory(osk_synth_key(OSK_ASSET_MESH, OSK_FOURCC('B', 'O', 'L', 'T'), l, 0), buf, at.size, 1000.f);
}
void osk_bolt_init(const OskGpuApi *gpu) {
    memset(&B, 0, sizeof B);
    for (u32 i = 0; i < MODELS; i++) B.key[i] = osk_path_key(kModel[i].path);
    if (!gpu) return;
    for (u32 l = 0; l < LOOKS; l++) B.mesh[l] = look_mesh(l), B.ok |= B.mesh[l] != 0;
}
void osk_bolt_shutdown(void) {
    for (u32 l = 0; l < LOOKS; l++) if (B.mesh[l]) osk_res_release(B.mesh[l]);
    memset(&B, 0, sizeof B);
}
void osk_bolt_frame(void) {
    for (u32 l = 0; l < LOOKS; l++) if (B.mesh[l]) osk_res_touch(B.mesh[l], 1000.f);
}
static int model_of(u64 model) {
    for (u32 i = 0; model && i < MODELS; i++) if (B.key[i] == model) return (int)i;
    return -1;
}
int osk_bolt_has(u64 model) { return model_of(model) >= 0; }

/* ---------------- draw ---------------- */
static f32 mix3(f32 t, f32 t1, f32 t2, f32 a, f32 b, f32 c) { return t < t1 ? a + (b - a) * (t / t1) : t < t2 ? b + (c - b) * ((t - t1) / (t2 - t1)) : c; }
/* A wall of lightning shows its bolt five times in three seconds, each time leaping up another way. */
static int wall_node(f32 age, u32 seed, f32 node[12]) {
    static const f32 on[5][2] = {{.4f, .55f}, {.933f, 1.08f}, {1.7f, 1.85f}, {2.3f, 2.45f}, {2.633f, 2.78f}};
    const f32 t = fmodf(age, 2.967f);
    for (u32 i = 0; i < 5u; i++) {
        if (t < on[i][0] || t >= on[i][1]) continue;
        Rng r = rng(seed * 31u + i + (u32)(age / 2.967f) * 5u);
        const f32 yaw = unit(&r) * 6.2831853f, up = 0.55f + unit(&r) * 0.85f, c = cosf(yaw), s = sinf(yaw), cu = cosf(up), su = sinf(up);
        const f32 m[12] = {c, -s * cu, s * su, 0.f, s, c * cu, -c * su, 0.f, 0.f, su, cu, -8.1f};
        memcpy(node, m, sizeof m);
        return 1;
    }
    return 0;
}

u32 osk_bolt_draw(u64 model, const f32 world[12], f32 len, f32 age, f32 fade, u32 seed, const OskFrameView *view, OskDrawList *out) {
    const int mi = B.ok && view && out ? model_of(model) : -1;
    if (mi < 0 || fade <= 0.004f) return 0;
    const f32 own = sqrtf(world[1] * world[1] + world[5] * world[5] + world[9] * world[9]);
    if (!(own > 1e-4f)) return 0;
    u32 added = 0;
    for (u32 i = 0; i < kModel[mi].count; i++) {
        const Strip *s = &kModel[mi].strip[i];
        const OskGpuMesh g = B.mesh[s->look] ? osk_res_mesh_gpu(B.mesh[s->look]) : 0;
        f32 node[12];
        memcpy(node, s->node, sizeof node);
        if (!g || (s->life > 0.f ? age >= s->life : len <= 0.f && !kModel[mi].flicker) || out->count >= out->capacity || (kModel[mi].flicker && !wall_node(age, seed, node))) continue;
        Build b;
        memset(&b, 0, sizeof b);
        b.s = s;
        b.len = len > 0.f ? len / own : s->life > 0.f ? mix3(age, .433f, .933f, s->len, s->len1, s->len2) : s->len;
        b.width = s->life > 0.f ? s->width + (s->width1 - s->width) * fminf(age * 0.5f, 1.f) : s->width;
        b.fade = fade > 1.f ? 1.f : fade;
        b.scroll = fmodf(s->shift - 1.5f * age, 1.f);
        u32 made = 0;
        if (s->period > 0.f) {
            const f32 t = age - s->first;
            made = t < 0.f ? 0u : 1u + (u32)(t / s->period);
            const f32 in = t < 0.f ? age : t - (f32)(made - 1u) * s->period;
            b.arc = s->arc[0] + (s->arc[1] - s->arc[0]) * fminf(in / s->period, 1.f);
        } else b.arc = mix3(age, .125f, .5f, s->arc[0], s->arc[1], s->arc[2]);
        const f32 reach = b.len * 1.6f + s->len_var + b.arc * 3.f + b.width;
        b.unit = reach / 32767.f;
        b.room = room_for(s->sub, s->branch, s->branch_var) * 4u;
        b.v = (OskSynthVert *)osk_frame_alloc(b.room * sizeof(OskSynthVert), 16);
        b.ix = (u16 *)osk_frame_alloc(b.room * 3u * sizeof(u16), 16);
        f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
        OskParticleDraw *pd = (OskParticleDraw *)osk_frame_alloc(sizeof *pd, 8);
        if (!b.v || !b.ix || !w || !pd) break;
        Rng r = rng(seed * 2654435761u + i * 1597334677u + made * 3812015801u);
        strip(&b, &r, s->sub, 0, s->branch, s->branch_var, (f32[3]){0.f, 0.f, 0.f});
        if (node[0] == 0.f && node[4] == 0.f && node[8] == 0.f) memcpy(w, world, 12 * sizeof(f32));
        else
            for (int k = 0; k < 3; k++)
                for (int c = 0; c < 4; c++) w[k * 4 + c] = world[k * 4] * node[c] + world[k * 4 + 1] * node[4 + c] + world[k * 4 + 2] * node[8 + c] + (c == 3 ? world[k * 4 + 3] : 0.f);
        const f32 mid[3] = {w[3] + w[1] * b.len * 0.5f, w[7] + w[5] * b.len * 0.5f, w[11] + w[9] * b.len * 0.5f};
        for (int k = 0; k < 3; k++) for (int c = 0; c < 3; c++) w[k * 4 + c] *= b.unit;
        memset(pd, 0, sizeof *pd);
        pd->verts = b.v, pd->nverts = b.nv, pd->idx = b.ix, pd->nidx = b.ni;
        memcpy(pd->sphere, mid, sizeof mid), pd->sphere[3] = reach * own;
        const f32 d[3] = {mid[0] - view->cam_pos[0], mid[1] - view->cam_pos[1], mid[2] - view->cam_pos[2]};
        const f32 range = view->z_far > view->z_near ? view->z_far - view->z_near : 1.f, t = (sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - view->z_near) / range;
        OskDrawItem *it = &out->items[out->count++];
        memset(it, 0, sizeof *it);
        it->sort_key = ((u64)OSK_PASS_TRANSLUCENT << OSK_SORT_PASS_SHIFT) | (u64)(0xFFFFFFu - (u32)((t < 0.f ? 0.f : t > 1.f ? 1.f : t) * 16777215.f));
        it->mesh = g, it->pass = OSK_PASS_TRANSLUCENT, it->world = w, it->particles = pd;
        added++;
    }
    return added;
}
