/* Issue #16, engine/actor/actor.c (included here to reach its static parts; the test does not link osk_actor): the
 * AnimObjects of the clip an actor plays are acquired once, hang on their bones and are drawn while the clip has them in
 * hand; a package's "sneak" takes him down and up again; what a helmet covers is not drawn. The resource cache, the pak
 * index and the frame allocator are stand-ins that count. */
#include "actor/actor.h"
#include "asset/pak.h"
#include "asset/resource.h"
#include "core/frame.h"

const OskPakEntry *t_find(u64 key, OskPak **pak);
OskResMesh t_acquire(u64 key, f32 priority);
void t_release(OskResHandle h);
OskGpuMesh t_draw_info(OskResMesh h, const OskResSubmeshInfo **subs, u32 *n, f32 sphere[4]);
void *t_frame(size_t size, size_t align);
#define osk_assets_find t_find
#define osk_res_mesh_acquire t_acquire
#define osk_res_release t_release
#define osk_res_mesh_draw_info t_draw_info
#define osk_frame_alloc t_frame
#include "../engine/actor/actor.c"

#include "core_check.h"

enum { BOOK = 1, QUILL, AXE, MISSING, MESHES };
static int s_held[MESHES], s_resident, s_acquires, s_frames;
static f32 s_frame[8][12];

static u64 mesh_key(u32 m) { return 0x1000000000ull * m + m; }
static u32 mesh_of(u64 key) { return (u32)key; }
const OskPakEntry *t_find(u64 key, OskPak **pak) {
    static OskPakEntry e;
    (void)pak;
    return mesh_of(key) != MISSING ? &e : NULL;
}
OskResMesh t_acquire(u64 key, f32 priority) {
    (void)priority;
    s_acquires++;
    s_held[mesh_of(key)]++;
    return (OskResMesh)mesh_of(key);
}
void t_release(OskResHandle h) {
    CHECK(h && h < MESHES && s_held[h] > 0);
    s_held[h]--;
}
OskGpuMesh t_draw_info(OskResMesh h, const OskResSubmeshInfo **subs, u32 *n, f32 sphere[4]) {
    (void)sphere;
    *subs = NULL, *n = 1;
    return s_resident ? (OskGpuMesh)(100 + h) : 0;
}
void *t_frame(size_t size, size_t align) {
    (void)align;
    CHECK(size <= sizeof s_frame[0] && s_frames < 8);
    return s_frame[s_frames++];
}

#define B_HAND_L 0x1111u
#define B_HAND_R 0x2222u
static const u64 k_write = 0xAAAA000000000001ull, k_other = 0xBBBB000000000001ull, k_bare = 0xAAAA000000000002ull;

/* 'AOBJ': two clips whose keys share their low half, one that shows nothing of its own. */
static struct {
    OskRecTableHeader h;
    u32 key[4];
    OskRecList row[2];
    OskClipProp prop[5];
} s_aobj;
static OskClipProp prop(u64 clip, u32 mesh, u32 bone, f32 from, f32 until) {
    const u64 m = mesh_key(mesh);
    return (OskClipProp){(u32)(clip >> 32), (u32)m, (u32)(m >> 32), bone, from, until};
}
static void table(void) {
    s_aobj.h.magic = OSK_RECORDS_MAGIC;
    s_aobj.h.version = OSK_RECORDS_VERSION;
    s_aobj.h.count = 1;
    s_aobj.h.row_size = sizeof(OskRecList);
    s_aobj.h.keys_offset = (u32)offsetof(__typeof__(s_aobj), key);
    s_aobj.h.rows_offset = (u32)offsetof(__typeof__(s_aobj), row);
    s_aobj.h.lists_offset = (u32)offsetof(__typeof__(s_aobj), prop);
    s_aobj.h.lists_count = sizeof s_aobj.prop / 4;
    s_aobj.key[0] = 1;
    s_aobj.row[0].first = 0, s_aobj.row[0].count = 5;
    s_aobj.prop[0] = prop(k_write, BOOK, B_HAND_L, 0.f, 0.f);
    s_aobj.prop[1] = prop(k_write, QUILL, B_HAND_R, 1.f, -1.f);
    s_aobj.prop[2] = prop(k_write, MISSING, B_HAND_R, 0.f, 0.f);
    s_aobj.prop[3] = prop(k_write, BOOK, 0x9999u /* no such bone */, 0.f, 0.f);
    s_aobj.prop[4] = prop(k_other, BOOK, B_HAND_L, 0.f, 0.f);
}

static void shown(void) {
    OskClipProp out[OSK_ANIM_PROPS_MAX];
    CHECK(osk_anim_props_of(&s_aobj, k_write, out) == 4 && osk_anim_prop_mesh(&out[0]) == mesh_key(BOOK));
    CHECK(osk_anim_props_of(&s_aobj, k_other, out) == 1 && out[0].clip_hi == 0xBBBB0000u);
    CHECK(osk_anim_props_of(&s_aobj, 0xCCCC000000000001ull, out) == 0); /* only the low half is the same */
    CHECK(osk_anim_props_of(&s_aobj, k_bare, out) == 0 && osk_anim_props_of(NULL, k_write, out) == 0 && osk_anim_props_of(&s_aobj, 0, out) == 0);
    OskClipProp p = prop(1, 1, 1, 0.f, 0.f); /* from the beginning to the end */
    CHECK(osk_anim_prop_shown(&p, 0.f, 4.f) && osk_anim_prop_shown(&p, 4.f, 4.f));
    p.from = 1.f, p.until = 2.f;
    CHECK(!osk_anim_prop_shown(&p, 0.9f, 4.f) && osk_anim_prop_shown(&p, 1.f, 4.f) && !osk_anim_prop_shown(&p, 2.f, 4.f));
    p.from = -3.f, p.until = -1.f; /* counted from the end */
    CHECK(!osk_anim_prop_shown(&p, 0.5f, 4.f) && osk_anim_prop_shown(&p, 1.5f, 4.f) && !osk_anim_prop_shown(&p, 3.5f, 4.f));
}

static void props(void) {
    static OskSkelNameLookup look[2];
    static OskAnimMat34 model[2];
    look[0].hash = B_HAND_L, look[0].bone = 0;
    look[1].hash = B_HAND_R, look[1].bone = 1;
    for (int b = 0; b < 2; b++) {
        memset(model[b], 0, sizeof model[b]);
        model[b][0] = model[b][5] = model[b][10] = 1.f;
        model[b][3] = b ? 20.f : -20.f, model[b][11] = 100.f;
    }
    AnimSet *S = &G.sets[0];
    S->skel.bone_count = 2;
    S->skel.lookup = look;
    S->qidle[0].ok = S->qidle[1].ok = 1;
    S->qidle[0].key = k_write, S->qidle[1].key = k_bare;
    S->qidle[0].clip.duration = S->qidle[1].clip.duration = 4.f;
    G.aobj = &s_aobj;
    static Actor a;
    a.q_dir = 2, a.qi_slot = 0, a.qi_t = 0.f, a.model = model;

    props_step(&a); /* book and quill, not the one that is not installed, nor the one without a bone */
    CHECK(a.prop_n == 2 && s_held[BOOK] == 1 && s_held[QUILL] == 1 && s_held[MISSING] == 0);
    CHECK(a.prop_on == 1); /* the quill comes out a second in */
    const int acquired = s_acquires;
    for (int i = 0; i < 100; i++) props_step(&a);
    CHECK(s_acquires == acquired); /* a clip that goes on asks for nothing */
    a.qi_t = 1.5f;
    props_step(&a);
    CHECK(a.prop_on == 3);

    const f32 w[12] = {0.f, -1.f, 0.f, 1000.f, 1.f, 0.f, 0.f, 2000.f, 0.f, 0.f, 1.f, 50.f}; /* he faces the other way, out there */
    const f32 *aw = NULL;
    const OskResSubmeshInfo *subs;
    u32 n = 0;
    CHECK(prop_draw(&a, 0, w, &aw, &subs, &n) == 0 && s_frames == 0); /* not loaded: nothing drawn, nothing waited for */
    s_resident = 1;
    CHECK(prop_draw(&a, 0, w, &aw, &subs, &n) == 100 + BOOK && n == 1 && fabsf(aw[3] - 1000.f) < 1e-3f && fabsf(aw[7] - 1980.f) < 1e-3f && fabsf(aw[11] - 150.f) < 1e-3f);
    CHECK(prop_draw(&a, 1, w, &aw, &subs, &n) == 100 + QUILL && fabsf(aw[7] - 2020.f) < 1e-3f);
    a.qi_t = 3.5f;
    props_step(&a);
    CHECK(prop_draw(&a, 1, w, &aw, &subs, &n) == 0 && prop_draw(&a, 0, w, &aw, &subs, &n) == 100 + BOOK); /* the quill is away again */

    a.qi_slot = 1; /* another clip: hands empty, meshes given back */
    props_step(&a);
    CHECK(a.prop_n == 0 && a.prop_on == 0 && s_held[BOOK] == 0 && s_held[QUILL] == 0);
    a.qi_slot = 0;
    props_step(&a);
    CHECK(a.prop_n == 2);
    a.combat = 1; /* a fight: he drops them */
    props_step(&a);
    CHECK(a.prop_n == 0 && s_held[BOOK] == 0 && s_held[QUILL] == 0);
    a.combat = 0;
    a.att_res[0] = BOOK, a.attach_count = 1; /* what he wears already is not shown twice */
    props_step(&a);
    CHECK(a.prop_n == 1 && s_held[BOOK] == 0 && s_held[QUILL] == 1);
    props_drop(&a);
    CHECK(s_held[QUILL] == 0);
}

static void sneaks(void) {
    AnimSet *S = &G.sets[0];
    S->set_flags = OSK_ASET_HUMAN;
    S->sneak_keys = 1;
    for (int c = 0; c < SN_COUNT; c++) S->sneak[c].ok = 1, S->sneak[c].key = 1;
    S->sneak_speed[0] = 47.f, S->sneak_speed[1] = 133.f;
    S->walk_speed = 80.f, S->run_speed = 370.f;
    static Actor a;
    memset(&a, 0, sizeof a);
    a.bl_st = BS_NONE;
    a.q_dir = 1;
    for (int i = 0; i < 60; i++) sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w == 0.f); /* nobody told him */
    a.q_sneak = 1;
    sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w > 0.f && a.sneak_w < 0.2f); /* down, not at once */
    for (int i = 0; i < 60; i++) sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w == 1.f);
    f32 cycle, speed;
    gait(&a, S, 0.f, &cycle, &speed);
    CHECK(fabsf(speed - 47.f) < 1e-3f);
    gait(&a, S, 1.f, &cycle, &speed);
    CHECK(fabsf(speed - 133.f) < 1e-3f);
    a.combat = 1; /* the bear woke up */
    for (int i = 0; i < 60; i++) sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w == 0.f);
    a.combat = 0;
    for (int i = 0; i < 60; i++) sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w == 1.f);
    a.q_sneak = 0; /* past it: the next package does not sneak */
    for (int i = 0; i < 60; i++) sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w == 0.f);
    gait(&a, S, 0.f, &cycle, &speed);
    CHECK(fabsf(speed - 80.f) < 1e-3f);
    a.q_dir = 0, a.pk_sneak = 1; /* the schedule's package says so */
    sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w > 0.f);
    S->set_flags = 0; /* a set without the clips stays as it is */
    for (int i = 0; i < 60; i++) sneak_step(&a, S, 1.f / 60.f);
    CHECK(a.sneak_w == 0.f);
}

/* The captain's black spots: hair (131), long hair (141) and ears (143) under what covers those slots. */
static void helmets(void) {
    const u32 helmet = 1u << 1 | 1u << 12 /* slots 31 and 42 */, hood = helmet | 1u << 11 | 1u << 13, closed = 1u;
    static const u32 part[] = {0, 130, 131, 141, 142, 143, 230, 65535};
    static const u8 want[3][8] = {{0, 0, 1, 0, 1, 0, 0, 0}, {0, 0, 1, 1, 1, 1, 0, 0}, {1, 1, 1, 1, 1, 1, 0, 1}};
    for (u32 i = 0; i < 8; i++) {
        CHECK(!osk_head_part_hidden(part[i], 0)); /* bare-headed */
        CHECK(!osk_head_part_hidden(part[i], 1u << 2 | 1u << 3 | 1u << 7)); /* cuirass, gloves and boots */
        CHECK(osk_head_part_hidden(part[i], helmet) == want[0][i]);
        CHECK(osk_head_part_hidden(part[i], hood) == want[1][i]);
        CHECK(osk_head_part_hidden(part[i], closed) == want[2][i]);
    }
    CHECK(osk_look_head_first(OSK_LOOK_F_FACEGEN | 4u << OSK_LOOK_HEAD_SHIFT, 9) == 3);
    CHECK(osk_look_head_first(OSK_LOOK_F_FACEGEN, 9) == 9); /* a table from before it was written: nothing is the head's */
}

int main(void) {
    table();
    shown();
    props();
    sneaks();
    helmets();
    puts("actor_props_test: ok");
    return 0;
}
