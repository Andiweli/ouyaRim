/* Player body: see player_body.h (Agent G1). */
#include "game/player_body.h"

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/skin.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim/anim.h"
#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "core/frame.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "game/scabbard.h"
#include "world/cull.h"

#define BMAX_BONES 128
#define BMAX_MESH 16 /* T-CHARGEN: armour + race skin + up to 9 head parts */

enum {
    CL_IDLE = 0, CL_IDLE_ARMED, CL_WALK, CL_WALK_ARMED, CL_RUN, CL_RUN_ARMED, CL_SPRINT, CL_JUMP, CL_FALL, CL_LAND,
    CL_ATT_R, CL_ATT_L, CL_POWER, CL_BLOCK, CL_BLOCK_HIT, CL_STAGGER, CL_EQUIP, CL_UNEQUIP, CL_DEATH,
    CL_DRAW, CL_HOLD, CL_LOOSE,
    CL_SNEAK_IDLE, CL_SNEAK_IDLE_ARMED, CL_SNEAK_IDLE_FISTS, CL_SNEAK_WALK, CL_SNEAK_RUN, /* issue #4: crouched (sneak) */
    CL_SPRINT_SHEATHED, /* CL_SPRINT carries a drawn weapon and goes with the stance */
    CL_COUNT
};
/* action -> clip */
static const int kActClip[OSK_BODY_ACT_COUNT] = {-1, CL_ATT_R, CL_ATT_L, CL_POWER, CL_BLOCK, CL_BLOCK_HIT, CL_STAGGER,
                                                  CL_EQUIP, CL_UNEQUIP, CL_DEATH, CL_DRAW, CL_HOLD, CL_LOOSE};

#define H3 "meshes/actors/character/animations/"
#define H1 "meshes/actors/character/_1stperson/animations/"
static const char *const kClips3[CL_COUNT][3] = {
    {H3 "male/mt_idle.hkx", H3 "mt_idle.hkx", NULL}, {H3 "1hm_idle.hkx", NULL, NULL},
    {H3 "male/mt_walkforward.hkx", H3 "mt_walkforward.hkx", NULL}, {H3 "1hm_walkforward.hkx", NULL, NULL},
    {H3 "male/mt_runforward.hkx", H3 "mt_runforward.hkx", NULL}, {H3 "1hm_runforward.hkx", NULL, NULL},
    {H3 "mt_sprintforwardsword.hkx", NULL, NULL}, {H3 "mt_jump.hkx", NULL, NULL}, {H3 "mt_jumpfall.hkx", NULL, NULL},
    {H3 "mt_jumpland.hkx", NULL, NULL}, {H3 "1hm_attackright.hkx", NULL, NULL}, {H3 "1hm_attackleft.hkx", NULL, NULL},
    {H3 "1hm_attackpower.hkx", NULL, NULL}, {H3 "1hm_blockidle.hkx", NULL, NULL}, {H3 "1hm_blockhit.hkx", NULL, NULL},
    {H3 "1hm_staggerbacksmall.hkx", NULL, NULL}, {H3 "1hm_equip.hkx", NULL, NULL}, {H3 "1hm_unequip.hkx", NULL, NULL},
    {H3 "deathanimationa.hkx", H3 "1hm_staggerbacklargest.hkx", NULL},
    {NULL, NULL, NULL}, {NULL, NULL, NULL}, {NULL, NULL, NULL}, /* bow draw / hold / loose: stance clips */
    /* sneaking: Skyrim's sneak behaviour state (SneakRoot / SneakStart) plays these in the third person */
    {H3 "sneakmtidle.hkx", NULL, NULL}, {H3 "sneak1hm_idle.hkx", NULL, NULL}, {H3 "sneakh2h_idle.hkx", NULL, NULL},
    {H3 "sneakwalk_forward.hkx", NULL, NULL}, {H3 "sneakrun_forward.hkx", NULL, NULL},
    {H3 "male/mt_sprintforward.hkx", H3 "mt_sprintforward.hkx", NULL},
};
static const char *const kClips1[CL_COUNT][3] = {
    {H1 "mt_idle.hkx", NULL, NULL}, {H1 "1hm_idle.hkx", NULL, NULL}, {H1 "1hm_1stp_walk.hkx", NULL, NULL},
    {H1 "1hm_walkforward.hkx", NULL, NULL}, {H1 "1hm_1stp_run.hkx", NULL, NULL}, {H1 "1hm_runforward.hkx", NULL, NULL},
    {H1 "mt_sprintforwardsword.hkx", H1 "mt_sprintforward.hkx", NULL}, {H1 "mt_jump.hkx", NULL, NULL},
    {H1 "mt_jumpfall.hkx", NULL, NULL}, {H1 "mt_jumpland.hkx", NULL, NULL}, {H1 "1hm_attackright.hkx", NULL, NULL},
    {H1 "1hm_attackleft.hkx", NULL, NULL}, {H1 "1hm_attackpower.hkx", NULL, NULL}, {H1 "1hm_blockidle.hkx", NULL, NULL},
    {H1 "1hm_blockhit.hkx", NULL, NULL}, {H1 "1hm_staggerbacksmall.hkx", NULL, NULL}, {H1 "1hm_equip.hkx", NULL, NULL},
    {H1 "1hm_unequip.hkx", NULL, NULL}, {NULL, NULL, NULL},
    {NULL, NULL, NULL}, {NULL, NULL, NULL}, {NULL, NULL, NULL}, /* (bow: stance clips) */
    {NULL, NULL, NULL}, {NULL, NULL, NULL}, {NULL, NULL, NULL}, {NULL, NULL, NULL}, {NULL, NULL, NULL}, /* (sneak: the eye only) */
    {NULL, NULL, NULL}, /* (the arms are out of sight while nothing is drawn) */
};
/* The clips that go with what is fought with (CL_*), by name in each rig's folder; NULL = there is none. */
enum { SC_COUNT = 14 };
static const u8 kStanceSlot[SC_COUNT] = {CL_IDLE_ARMED, CL_WALK_ARMED, CL_RUN_ARMED, CL_SPRINT, CL_ATT_R, CL_ATT_L, CL_POWER,
                                         CL_BLOCK, CL_BLOCK_HIT, CL_EQUIP, CL_UNEQUIP, CL_DRAW, CL_HOLD, CL_LOOSE};
static const char *const kStance3[OSK_STANCE_COUNT][SC_COUNT] = {
    {"1hm_idle", "1hm_walkforward", "1hm_runforward", "mt_sprintforwardsword", "1hm_attackright", "1hm_attackleft", "1hm_attackpower",
     "1hm_blockidle", "1hm_blockhit", "1hm_equip", "1hm_unequip"},
    {"h2h_idle", NULL, NULL, "mt_sprintforwardsword", "h2h_attackright", "h2h_attackleft", "h2h_attackpowerforwardrighthand",
     "1hm_blockidle", "1hm_blockhit", "h2h_equip", "h2h_unequip"},
    {"2hm_idle", "2hm_walkforward", "2hm_runforward", "2hm_sprintforwardsword", "2hm_attackright", "2hm_attackleft", "2hm_attackpower",
     "2hm_blockidle", "2hm_blockhit", "2hw_equip", "2hw_unequip"},
    {"2hw_idle", "2hm_walkforward", "2hm_runforward", "2hw_sprintforwardsword", "2hw_attackright", "2hw_attackleft", "2hw_attackpower",
     "2hw_blockidle", "2hw_blockhit", "2hw_equip", "2hw_unequip"},
    {"bow_idleheld", "bow_walkforward", "bow_runforward", "bow_sprint", NULL, NULL, NULL,
     "bow_blockidle", "bow_blockhit", "bow_equip", "bow_unequip", "bow_drawlight", "bow_idledrawn", "bow_release"},
};
static const char *const kStance1[OSK_STANCE_COUNT][SC_COUNT] = {
    {"1hm_idle", "1hm_walkforward", "1hm_runforward", "mt_sprintforwardsword", "1hm_attackright", "1hm_attackleft", "1hm_attackpower",
     "1hm_blockidle", "1hm_blockhit", "1hm_equip", "1hm_unequip"},
    {"h2h_idle", "h2h_1stp_walk", "h2h_1stp_run", "mt_sprintforward", "h2h_attackright", "h2h_attackleft", "h2h_attackrightpowerforward",
     "1hm_blockidle", "1hm_blockhit", "h2h_equip", "h2h_unequip"},
    {"2hm_idle", "2hm_walkforward", "2hm_runforward", "2hm_sprintforwardsword", "2hm_attackright", "2hm_attackleft", "2hm_attackpower",
     "2hm_blockidle", "2hm_blockhit", "2hw_equip", "2hw_unequip"},
    {"2hw_idle", "2hm_walkforward", "2hm_runforward", "2hw_sprintforwardsword", "2hw_attackright", "2hw_attackleft", "2hw_attackpower",
     "2hw_blockidle", "2hw_blockhit", "2hw_equip", "2hw_unequip"},
    {"bow_idleheld", "bow_walkforward", "bow_runforward", "bow_sprint", NULL, NULL, NULL,
     "bow_blockidle", "bow_blockhit", "bow_equip", "bow_unequip", "bow_drawlight", "bow_idledrawn", "bow_release"},
};
static const char kDir3[] = H3, kDir1[] = H1;
#undef H3
#undef H1

#define CA "meshes/actors/character/character assets/"
static const char *const kMeshes3[] = {
    "meshes/armor/iron/male/cuirasslight_1.nif", "meshes/armor/iron/male/gauntlets_1.nif",
    "meshes/armor/iron/male/boots_1.nif", "meshes/armor/iron/male/helmet.nif",
    "meshes/actors/character/facegendata/facegeom/skyrim.esm/0001bcd8.nif", /* a Nord male FaceGen head (converted) */
    NULL};
static const char *const kMeshes1[] = {
    "meshes/armor/iron/male/1stpersoncuirasslight_1.nif", "meshes/armor/iron/male/gauntlets_1.nif", NULL};
#undef CA

typedef struct BSkin {
    u64 key;
    u64 src_key;
    OskResMesh res;
    u16 submesh_count;
    u8 skin_pending;
    u8 pad_s;
    u32 entries;
    OskSkinSubmesh *subs;
    u16 *entry_skel;
    OskAnimMat34 *entry_inv;
    OskAnimMat34 *pal; /* this frame (frame memory) */
} BSkin;

enum {
    MG_DUAL_IDLE = 0, MG_DUAL_EQUIP, MG_DUAL_UNEQUIP, MG_SPRINT,
    MG_DMAG_PRE_AIM_CON, MG_DMAG_PRE_AIM_CHG, MG_DMAG_AIM_CHG, MG_DMAG_AIM_LOOP, MG_DMAG_AIM_REL,
    MG_DMAG_PRE_SELF_CON, MG_DMAG_PRE_SELF_CHG, MG_DMAG_SELF_CHG, MG_DMAG_SELF_LOOP, MG_DMAG_SELF_REL,
    MG_SHARED_COUNT
};
enum {
    MGH_IDLE = 0, MGH_EQUIP, MGH_UNEQUIP, MGH_WALK, MGH_RUN,
    MGH_PRE_AIM_CON, MGH_AIM_CON, MGH_PRE_SELF_CON, MGH_SELF_CON,
    MGH_PRE_CHARGE, MGH_CHARGE, MGH_READY, MGH_RELEASE,
    MGH_SELF_PRE_CHARGE, MGH_SELF_CHARGE, MGH_SELF_READY, MGH_SELF_RELEASE,
    MGH_PRE_WARD_CHARGE, MGH_WARD_CHARGE, MGH_PRE_WARD_LOOP, MGH_WARD_LOOP,
    MGH_COUNT
};
#define MG_HAND_SLOT(h, k) (MG_SHARED_COUNT + (h) * MGH_COUNT + (k))
#define MG_TOTAL (MG_SHARED_COUNT + 2 * MGH_COUNT)

static const char *const kMagShared[MG_SHARED_COUNT] = {
    "dualmagic_idle", "mrh_and_mlh_equip", "mrh_and_mlh_unequip", "magic_sprintforward",
    "dmagpreaimcon", "dmagpreaimconcharge", "dmagaimconcharge", "dmagaimconloop", "dmagaimrelease",
    "dmagpreselfcon", "dmagpreselfconcharge", "dmagselfconcharge", "dmagselfconloop", "dmagselfrelease",
};
static const char *const kMagHand[2][MGH_COUNT][2] = {
    {
        {"mlh_idle", NULL}, {"mlh_equip", NULL}, {"mlh_unequip", NULL},
        {"magic_lhand_1stp_walk", "mag_walkforward"}, {"magic_lhand_1stp_run", "mag_runforward"},
        {"mlh_preaimedcon", NULL}, {"mlh_aimedconcentration", NULL},
        {"mlh_preselfcon", NULL}, {"mlh_selfconcentration", NULL},
        {"mlh_precharge", NULL}, {"mlh_chargeloop", NULL}, {"mlh_readyloop", NULL}, {"mlh_release", NULL},
        {"mlh_selfprecharge", NULL}, {"mlh_selfchargeloop", NULL}, {"mlh_selfreadyloop", NULL}, {"mlh_selfrelease", NULL},
        {"mlh_prewardcharge", NULL}, {"mlh_wardcharge", NULL}, {"mlh_prewardloop", NULL}, {"mlh_wardloop", NULL},
    },
    {
        {"mrh_idle", NULL}, {"mrh_equip", NULL}, {"mrh_unequip", NULL},
        {"magic_rhand_1stp_walk", "mag_walkforward"}, {"magic_rhand_1stp_run", "mag_runforward"},
        {"mrh_preaimedcon", NULL}, {"mrh_aimedconcentration", NULL},
        {"mrh_preselfcon", NULL}, {"mrh_selfconcentration", NULL},
        {"mrh_precharge", NULL}, {"mrh_chargeloop", NULL}, {"mrh_readyloop", NULL}, {"mrh_release", NULL},
        {"mrh_selfprecharge", NULL}, {"mrh_selfchargeloop", NULL}, {"mrh_selfreadyloop", NULL}, {"mrh_selfrelease", NULL},
        {"mrh_prewardcharge", NULL}, {"mrh_wardcharge", NULL}, {"mrh_prewardloop", NULL}, {"mrh_wardloop", NULL},
    },
};

typedef struct BMagicCache {
    u8 loaded;
    OskAnimClip clip[MG_TOTAL];
    void *mem[MG_TOTAL];
    u32 size[MG_TOTAL];
    u8 have[MG_TOTAL];
} BMagicCache;

typedef struct BStanceCache {
    u8 loaded;
    OskAnimClip clip[SC_COUNT];
    void *mem[SC_COUNT];
    u32 size[SC_COUNT];
    u8 have[SC_COUNT];
    f32 hit_t[SC_COUNT];
} BStanceCache;

#define BMAX_SKIN_CACHE 64
typedef struct BSkinCacheEntry {
    u64 src_key;
    u16 submesh_count;
    u32 entries;
    OskSkinSubmesh *subs;
    u16 *entry_skel;
    OskAnimMat34 *entry_inv;
} BSkinCacheEntry;

typedef struct BRig {
    int ok;
    OskAnimSkeleton skel;  /* the skeleton the body is posed and drawn on */
    OskAnimSkeleton base;  /* the one the clips were converted against (skel_mem); skel is base or extends / matches it */
    void *skel_mem;
    void *alt_mem;         /* skel's payload when it is not base (issue 4: beast tails, the female rig) */
    s16 tail[8];           /* TailBone01.. of skel, root first (procedural sway) */
    u32 tail_n;
    OskAnimClip clip[CL_COUNT];
    void *clip_mem[CL_COUNT];
    u32 clip_size[CL_COUNT];
    u8 have[CL_COUNT];
    f32 hit_t[CL_COUNT];
    BStanceCache stances[OSK_STANCE_COUNT];
    BMagicCache mag;
    BSkinCacheEntry skin_cache[BMAX_SKIN_CACHE];
    u32 skin_cache_n;
    u8 upper[BMAX_BONES], lower[BMAX_BONES];
    u8 arm_l[BMAX_BONES], arm_r[BMAX_BONES];
    int spine;
    int weapon_bone, shield_bone, sheath_bone, cam_bone, quiver_bone;
    int lmag_bone, rmag_bone;
    f32 walk_speed, run_speed, sneak_walk_speed, sneak_run_speed;
    BSkin skin[BMAX_MESH];
    u32 skin_count;
    OskAnimMat34 model[BMAX_BONES];
    f32 world[12];
    OskShadowRig shadow;
    int model_valid;
} BRig;

typedef struct BStatic {
    u64 key;
    OskResMesh res;
    f32 axis_tip[3]; /* blade tip in mesh space (largest bounds extent) */
    u32 scb;         /* issue 4: the scabbard's submeshes (osk_scabbard_mask): left on the sheath while drawn */
    int ok;
    u8 bounds_pending;
} BStatic;

static struct {
    int ok;
    OskBodyConfig cfg;
    BRig r3, r1;
    BStatic weapon, shield, quiver, arrow;
    u32 stance, weapon_anim;
    u32 action;
    f32 action_t;
    OskAnimPose *pa, *pb, *pc, *mag_last, *mag_snap;
    f32 tail_phase; /* 0..2 pi */
    f32 t_idle, t_loco, phase, t_air, t_land, air_grace, walk_w, run_w, sprint_w, air_w, land_w, act_w, sneak_w;
    int mag_clip[2];
    f32 mag_xfade[2], mag_xfade_rate[2], mag_spine_xfade;
    u8 mag_rel_on[2], mag_rel_kind[2], mag_rel_dual[2], mag_prev_state[2], mag_last_valid, mag_was_dmag, mag_prev_fp;
    f32 mag_rel_t[2];
    u32 last_action;
    u8 was_grounded, first_person, hidden, weapon_drawn;
    f32 actor_fade, eff_fade; /* 3rd-person close-camera visibility (0..1; default 1.0) */
    u8 wblood_on;    /* issue #4: the weapon drew blood wblood_t seconds ago (osk_body_weapon_blood) */
    f32 wblood_t;
    f32 hilt[3], tip[3];
    int blade_ok;
    OskBodyStats st;
    size_t tracked;
} B;

/* M1 magic: spell hands hide the drawn weapon (right) / shield (left) and drive per-hand magic poses & hand origins. */
static struct {
    u8 magic[2];
    OskBodyMagicHand hand[2];
    u8 ok[2];
    f32 pos[2][3];
    f32 xform[2][12];
} BH;

/* ------------------------------------------------------------------ loading */
static void *load_payload(u64 key, u32 *size_out) {
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(key, &pak);
    if (!e) return NULL;
    void *p = malloc(e->size + 16);
    if (!p) return NULL;
    if (osk_pak_read_sync(pak, e, 0, p, e->size) != (s64)e->size) { free(p); return NULL; }
    B.tracked += e->size;
    if (size_out) *size_out = e->size;
    return p;
}

static int find_bone(const OskAnimSkeleton *s, const char *name) { return osk_anim_skeleton_find(s, osk_anim_name_hash(name)); }

static f32 clip_speed(const OskAnimClip *c, const OskAnimSkeleton *s) {
    if (c->duration <= 0.f) return 0.f;
    f32 d[3] = {0, 0, 0}, yaw = 0.f;
    osk_anim_root_motion(c, s, 0.f, c->duration * 0.999f, 1, d, &yaw);
    return sqrtf(d[0] * d[0] + d[1] * d[1]) / (c->duration * 0.999f);
}

static void hit_event(void *user, const OskAnimEvent *ev, const char *text) {
    f32 *out = (f32 *)user;
    if (text && (!strcmp(text, "HitFrame") || !strcmp(text, "hitframe")) && *out < 0.f) *out = ev->time;
}

static int clip_load(BRig *r, int c, const char *path) {
    u32 size = 0;
    void *p = load_payload(osk_path_key(path), &size);
    if (!p) return 0;
    if (osk_anim_clip_bind(&r->clip[c], p, size) != OSK_OK || !osk_anim_clip_matches(&r->clip[c], &r->base, &r->base)) {
        B.tracked -= size;
        free(p);
        return 0;
    }
    r->clip_mem[c] = p;
    r->clip_size[c] = size;
    r->have[c] = 1;
    r->hit_t[c] = -1.f;
    osk_anim_events(&r->clip[c], 0.f, r->clip[c].duration, 0, hit_event, &r->hit_t[c]);
    return 1;
}
/* Preload a stance's clip set once into r->stances[stance] (cached for the session: zero ux0: I/O on stance switches). */
static void rig_stance_prewarm(BRig *r, u32 stance, const char *dir, const char *const names[SC_COUNT]) {
    if (!r->ok || stance >= OSK_STANCE_COUNT || r->stances[stance].loaded) return;
    BStanceCache *sc = &r->stances[stance];
    sc->loaded = 1;
    for (u32 k = 0; k < SC_COUNT; k++) {
        sc->hit_t[k] = -1.f;
        if (!names[k]) continue;
        char path[160];
        snprintf(path, sizeof path, "%s%s.hkx", dir, names[k]);
        u32 size = 0;
        void *p = load_payload(osk_path_key(path), &size);
        if (!p) continue;
        if (osk_anim_clip_bind(&sc->clip[k], p, size) != OSK_OK || !osk_anim_clip_matches(&sc->clip[k], &r->base, &r->base)) {
            B.tracked -= size;
            free(p);
            continue;
        }
        sc->mem[k] = p;
        sc->size[k] = size;
        sc->have[k] = 1;
        osk_anim_events(&sc->clip[k], 0.f, sc->clip[k].duration, 0, hit_event, &sc->hit_t[k]);
    }
}

/* Switch active stance clips from cache in ~1 us (zero disk I/O after first load / boot prewarm). */
static void rig_stance(BRig *r, u32 stance, const char *dir, const char *const names[SC_COUNT]) {
    if (!r->ok || stance >= OSK_STANCE_COUNT) return;
    if (!r->stances[stance].loaded) rig_stance_prewarm(r, stance, dir, names);
    const BStanceCache *sc = &r->stances[stance];
    for (u32 k = 0; k < SC_COUNT; k++) {
        const int c = kStanceSlot[k];
        if (c == CL_IDLE_ARMED && r->have[CL_IDLE] && !r->clip_mem[CL_IDLE]) continue;
        r->clip[c] = sc->clip[k];
        r->have[c] = sc->have[k];
        r->hit_t[c] = sc->hit_t[k];
    }
}

/* Lazy-load per-hand magic clips once into r->mag (cached for the session: zero I/O after first magic equip). */
static int mag_load_one(BRig *r, int slot, const char *dir, const char *name) {
    if (!name) return 0;
    char path[160];
    snprintf(path, sizeof path, "%s%s.hkx", dir, name);
    u32 size = 0;
    void *p = load_payload(osk_path_key(path), &size);
    if (!p) return 0;
    if (osk_anim_clip_bind(&r->mag.clip[slot], p, size) != OSK_OK || !osk_anim_clip_matches(&r->mag.clip[slot], &r->base, &r->base)) {
        B.tracked -= size;
        free(p);
        return 0;
    }
    r->mag.mem[slot] = p;
    r->mag.size[slot] = size;
    r->mag.have[slot] = 1;
    return 1;
}

static void rig_magic_ensure(BRig *r, const char *dir, int is_first_person) {
    if (!r->ok || r->mag.loaded) return;
    size_t before = B.tracked;
    r->mag.loaded = 1;
    u32 loaded = 0;
    for (int i = 0; i < MG_SHARED_COUNT; i++)
        loaded += (u32)mag_load_one(r, i, dir, kMagShared[i]);
    for (int h = 0; h < 2; h++) {
        for (int k = 0; k < MGH_COUNT; k++) {
            const int slot = MG_HAND_SLOT(h, k);
            /* 3rd person prefers full-body mag_walkforward/mag_runforward over 1st-person *_1stp_* clips */
            const char *a = kMagHand[h][k][0], *b = kMagHand[h][k][1];
            if (!is_first_person && b) { const char *tmp = a; a = b; b = tmp; }
            if (mag_load_one(r, slot, dir, a) || mag_load_one(r, slot, dir, b)) loaded++;
        }
    }
    if (B.tracked > before) osk_mem_track(OSK_MEM_ACTORS, (ptrdiff_t)(B.tracked - before));
    OSK_LOGI("body: loaded %u/%d %s magic clips", loaded, MG_TOTAL, is_first_person ? "1st-person" : "3rd-person");
}

/* Bone indices and the upper / lower body and left / right arm masks of r->skel. */
static void rig_bones(BRig *r) {
    r->weapon_bone = find_bone(&r->skel, "WEAPON");
    r->shield_bone = find_bone(&r->skel, "SHIELD");
    r->sheath_bone = find_bone(&r->skel, "WeaponSword");
    r->cam_bone = find_bone(&r->skel, "Camera1st [Cam1]");
    r->quiver_bone = find_bone(&r->skel, "QUIVER");
    r->lmag_bone = find_bone(&r->skel, "NPC L MagicNode [LMag]");
    r->rmag_bone = find_bone(&r->skel, "NPC R MagicNode [RMag]");
    /* upper body = descendants of the first spine bone (parents are stored before children) */
    int spine = find_bone(&r->skel, "NPC Spine [Spn0]");
    int lclv = find_bone(&r->skel, "NPC L Clavicle [LClv]");
    int rclv = find_bone(&r->skel, "NPC R Clavicle [RClv]");
    int lpld = find_bone(&r->skel, "NPC L Pauldron");
    int rpld = find_bone(&r->skel, "NPC R Pauldron");
    for (u32 b = 0; b < r->skel.bone_count; b++) {
        int p = r->skel.parent[b];
        r->upper[b] = (u8)((int)b == spine || (p >= 0 && r->upper[p]));
        r->lower[b] = !r->upper[b];
        r->arm_l[b] = (u8)((int)b == lclv || (int)b == lpld || (p >= 0 && r->arm_l[p]));
        r->arm_r[b] = (u8)((int)b == rclv || (int)b == rpld || (p >= 0 && r->arm_r[p]));
    }
    r->spine = spine;
    r->tail_n = 0;
    for (u32 i = 1; i <= 8; i++) {
        char nm[16];
        snprintf(nm, sizeof nm, "TailBone%02u", i);
        int b = find_bone(&r->skel, nm);
        if (b < 0) break;
        r->tail[r->tail_n++] = (s16)b;
    }
}

static int rig_load(BRig *r, const char *skeleton, const char *const clips[][3]) {
    memset(r, 0, sizeof *r);
    r->weapon_bone = r->shield_bone = r->sheath_bone = r->cam_bone = r->lmag_bone = r->rmag_bone = -1;
    u32 size = 0;
    u64 skel_key = osk_path_key(skeleton);
    r->skel_mem = load_payload(skel_key, &size);
    if (!r->skel_mem || osk_anim_skeleton_bind(&r->skel, r->skel_mem, size, skel_key) != OSK_OK || r->skel.bone_count > BMAX_BONES) {
        OSK_LOGW("body: skeleton %s missing/invalid", skeleton);
        free(r->skel_mem);
        r->skel_mem = NULL;
        return 0;
    }
    r->base = r->skel;
    for (int c = 0; c < CL_COUNT; c++) {
        r->hit_t[c] = -1.f;
        for (int k = 0; k < 3 && clips[c][k]; k++) {
            if (clip_load(r, c, clips[c][k])) break;
        }
    }
    if (!r->have[CL_IDLE] && r->have[CL_IDLE_ARMED]) { /* 1st person: armed idle doubles as idle */
        r->clip[CL_IDLE] = r->clip[CL_IDLE_ARMED];
        r->have[CL_IDLE] = 1;
    }
    if (!r->have[CL_IDLE]) { OSK_LOGW("body: no idle clip for %s", skeleton); return 0; }
    /* Move initial stance 0 clip buffers into r->stances[0] so rig_stance switches never free/reload them. */
    r->stances[0].loaded = 1;
    for (u32 k = 0; k < SC_COUNT; k++) {
        const int c = kStanceSlot[k];
        r->stances[0].clip[k] = r->clip[c];
        r->stances[0].mem[k] = r->clip_mem[c];
        r->stances[0].size[k] = r->clip_size[c];
        r->stances[0].have[k] = r->have[c];
        r->stances[0].hit_t[k] = r->hit_t[c];
        r->clip_mem[c] = NULL;
        r->clip_size[c] = 0;
    }
    rig_bones(r);
    r->walk_speed = r->have[CL_WALK] ? clip_speed(&r->clip[CL_WALK], &r->base) : 0.f;
    r->run_speed = r->have[CL_RUN] ? clip_speed(&r->clip[CL_RUN], &r->base) : 0.f;
    if (r->walk_speed < 10.f) r->walk_speed = 82.5f; /* male mt_walkforward root motion (docs/anim) */
    if (r->run_speed < r->walk_speed * 1.2f) r->run_speed = 351.f;
    r->sneak_walk_speed = r->have[CL_SNEAK_WALK] ? clip_speed(&r->clip[CL_SNEAK_WALK], &r->skel) : 0.f;
    r->sneak_run_speed = r->have[CL_SNEAK_RUN] ? clip_speed(&r->clip[CL_SNEAK_RUN], &r->skel) : 0.f;
    if (r->sneak_walk_speed < 10.f) r->sneak_walk_speed = r->walk_speed * 0.5f;
    if (r->sneak_run_speed < r->sneak_walk_speed * 1.2f) r->sneak_run_speed = r->sneak_walk_speed * 2.5f;
    u32 n = 0;
    for (int c = 0; c < CL_COUNT; c++) n += r->have[c];
    r->ok = 1;
    OSK_LOGI("body: %s: %u bones, %u/%d clips, walk %.0f run %.0f u/s, sneak %.0f / %.0f u/s, weapon bone %d shield %d cam %d",
             skeleton, r->skel.bone_count, n, CL_COUNT, (double)r->walk_speed, (double)r->run_speed,
             (double)r->sneak_walk_speed, (double)r->sneak_run_speed, r->weapon_bone, r->shield_bone,
             r->cam_bone);
    return (int)n;
}

/* T-CHARGEN: meshes built on the CPU (osk_res_mesh_from_memory, synthetic key) read their skin palette from the
 * original pak entry they were made from. */
#define BMAX_ALIAS 32
static struct { u64 key, src; } g_alias[BMAX_ALIAS];

void osk_body_alias_mesh(u64 key, u64 src_key) {
    int free_i = -1;
    for (int i = 0; i < BMAX_ALIAS; i++) {
        if (g_alias[i].key == key) { g_alias[i].src = src_key; if (!src_key) g_alias[i].key = 0; return; }
        if (!g_alias[i].key && free_i < 0) free_i = i;
    }
    if (src_key && free_i >= 0) g_alias[free_i].key = key, g_alias[free_i].src = src_key;
}

static u64 alias_src(u64 key) {
    for (int i = 0; i < BMAX_ALIAS; i++)
        if (g_alias[i].key == key) return g_alias[i].src;
    return key;
}

static const BSkinCacheEntry *skin_cache_find(const BRig *r, u64 src_key) {
    if (!r || !r->ok || !src_key) return NULL;
    for (u32 i = 0; i < r->skin_cache_n; i++)
        if (r->skin_cache[i].src_key == src_key) return &r->skin_cache[i];
    return NULL;
}

static const BSkinCacheEntry *skin_cache_insert(BRig *r, u64 src_key, const OskMeshHeader *h, u32 base, const u8 *raw, u32 n) {
    if (!r || !r->ok || !raw || n < sizeof(OskSkinHeader)) return NULL;
    const BSkinCacheEntry *ex = skin_cache_find(r, src_key);
    if (ex) return ex;
    const OskSkinHeader *sh = (const OskSkinHeader *)raw;
    int ok = sh->magic == OSK_SKIN_MAGIC && sh->submesh_count == h->submesh_count && sh->bone_name_offset >= base &&
             sh->inv_bind_offset >= base && sh->palette_offset >= base && sh->palette_index_offset >= base &&
             sh->palette_index_offset - base + 2u * sh->palette_index_count <= n &&
             sh->palette_offset - base + 12u * sh->submesh_count <= n && sh->inv_bind_offset - base + 48u * sh->bone_count <= n &&
             sh->bone_name_offset - base + 4u * sh->bone_count <= n;
    BSkinCacheEntry tmp = {0};
    if (ok) {
        tmp.src_key = src_key;
        tmp.submesh_count = sh->submesh_count;
        tmp.entries = sh->palette_index_count;
        tmp.subs = (OskSkinSubmesh *)malloc(sizeof(OskSkinSubmesh) * tmp.submesh_count);
        tmp.entry_skel = (u16 *)malloc(2u * tmp.entries + 2);
        tmp.entry_inv = (OskAnimMat34 *)malloc(sizeof(OskAnimMat34) * tmp.entries + 4);
        ok = tmp.subs && tmp.entry_skel && tmp.entry_inv;
    }
    if (ok) {
        memcpy(tmp.subs, raw + (sh->palette_offset - base), sizeof(OskSkinSubmesh) * tmp.submesh_count);
        const u16 *mesh_bone = (const u16 *)(raw + (sh->palette_index_offset - base));
        const u32 *name_off = (const u32 *)(raw + (sh->bone_name_offset - base));
        const f32 *inv = (const f32 *)(raw + (sh->inv_bind_offset - base));
        u16 root = r->skel.hdr->root_bone < r->skel.bone_count ? r->skel.hdr->root_bone : 0;
        for (u32 j = 0; j < tmp.entries; j++) {
            u32 b = mesh_bone[j];
            u16 bone = root;
            if (b < sh->bone_count && name_off[b] >= base && name_off[b] - base < n) {
                int k = osk_anim_skeleton_find(&r->skel, osk_anim_name_hash((const char *)(raw + (name_off[b] - base))));
                if (k >= 0) bone = (u16)k;
            }
            tmp.entry_skel[j] = bone;
            memcpy(tmp.entry_inv[j], b < sh->bone_count ? inv + b * 12 : inv, sizeof(OskAnimMat34));
        }
        B.tracked += tmp.entries * (2 + sizeof(OskAnimMat34)) + sizeof(OskSkinSubmesh) * tmp.submesh_count;
    }
    if (!ok) {
        free(tmp.subs); free(tmp.entry_skel); free(tmp.entry_inv);
        return NULL;
    }
    if (r->skin_cache_n < BMAX_SKIN_CACHE) {
        r->skin_cache[r->skin_cache_n] = tmp;
        return &r->skin_cache[r->skin_cache_n++];
    }
    /* Cache full: evict oldest slot 0 */
    BSkinCacheEntry *ev = &r->skin_cache[0];
    B.tracked -= ev->entries * (2 + sizeof(OskAnimMat34)) + sizeof(OskSkinSubmesh) * ev->submesh_count;
    free(ev->subs); free(ev->entry_skel); free(ev->entry_inv);
    memmove(&r->skin_cache[0], &r->skin_cache[1], sizeof(BSkinCacheEntry) * (BMAX_SKIN_CACHE - 1));
    r->skin_cache[BMAX_SKIN_CACHE - 1] = tmp;
    return &r->skin_cache[BMAX_SKIN_CACHE - 1];
}

static const BSkinCacheEntry *skin_cache_get(BRig *r, u64 src_key) {
    const BSkinCacheEntry *hit = skin_cache_find(r, src_key);
    if (hit || !r || !r->ok || !src_key) return hit;
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(src_key, &pak);
    OskMeshHeader h;
    if (!e || e->size < sizeof h || osk_pak_read_sync(pak, e, 0, &h, sizeof h) != (s64)sizeof h) return NULL;
    if (h.magic != OSK_MESH_MAGIC || !(h.flags & OSK_MESH_F_SKINNED) || h.vertex_format != OSK_VF_SKINNED ||
        h.reserved[0] == 0 || h.reserved[0] >= e->size)
        return NULL;
    u32 base = h.reserved[0], n = e->size - base;
    u8 *raw = (u8 *)malloc(n);
    if (!raw || osk_pak_read_sync(pak, e, base, raw, n) != (s64)n) { free(raw); return NULL; }
    const BSkinCacheEntry *ce = skin_cache_insert(r, src_key, &h, base, raw, n);
    free(raw);
    return ce;
}

typedef struct BSkinAsyncReq {
    u32 gen;
    u8 is_r1;
    u64 src_key;
    OskStreamId sid;
    u8 *buf;
    struct BSkinAsyncReq *next;
} BSkinAsyncReq;
static u32 s_skin_gen = 1u;
static BSkinAsyncReq *s_skin_reqs;

static void skin_async_cancel_all(void) {
    s_skin_gen++;
    while (s_skin_reqs) {
        BSkinAsyncReq *req = s_skin_reqs;
        s_skin_reqs = req->next;
        req->next = NULL;
        if (req->sid && osk_stream_cancel(req->sid) == 1) {
            free(req->buf);
            free(req);
        }
        /* else callback will run with OSK_STREAM_CANCELLED and free req->buf + req */
    }
}

static void on_skin_stream(void *user, OskStreamId id, OskResult result, void *dst, u32 size) {
    (void)id;
    BSkinAsyncReq *req = (BSkinAsyncReq *)user;
    if (req->gen == s_skin_gen) {
        /* Unlink from active list */
        BSkinAsyncReq **pp = &s_skin_reqs;
        while (*pp && *pp != req) pp = &(*pp)->next;
        if (*pp == req) *pp = req->next;
        if (result == OSK_OK && dst && size >= sizeof(OskMeshHeader)) {
            const OskMeshHeader *h = (const OskMeshHeader *)dst;
            if (h->magic == OSK_MESH_MAGIC && (h->flags & OSK_MESH_F_SKINNED) && h->vertex_format == OSK_VF_SKINNED &&
                h->reserved[0] > 0 && h->reserved[0] < size) {
                BRig *r = req->is_r1 ? &B.r1 : &B.r3;
                if (r->ok) {
                    size_t before = B.tracked;
                    (void)skin_cache_insert(r, req->src_key, h, h->reserved[0], (const u8 *)dst + h->reserved[0],
                                            size - h->reserved[0]);
                    if (B.tracked != before) osk_mem_track(OSK_MEM_ACTORS, (ptrdiff_t)B.tracked - (ptrdiff_t)before);
                }
            }
        }
    }
    free(dst);
    free(req);
}

static int skin_async_start(BRig *r, u64 src_key) {
    if (!r || !r->ok || !src_key || !osk_stream_initialized()) return 0;
    const u8 is_r1 = (r == &B.r1) ? 1u : 0u;
    for (BSkinAsyncReq *q = s_skin_reqs; q; q = q->next)
        if (q->is_r1 == is_r1 && q->src_key == src_key) return 1; /* already in flight */
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(src_key, &pak);
    if (!e || e->size < sizeof(OskMeshHeader) || (e->flags & OSK_PAK_F_LZ4)) return 0;
    u8 *buf = (u8 *)malloc(e->size);
    BSkinAsyncReq *req = (BSkinAsyncReq *)malloc(sizeof *req);
    if (!buf || !req) { free(buf); free(req); return 0; }
    req->gen = s_skin_gen;
    req->is_r1 = is_r1;
    req->src_key = src_key;
    req->buf = buf;
    req->sid = osk_stream_request_entry(pak, e, 0, buf, e->size, 0x7ffffe00u, on_skin_stream, req);
    if (!req->sid) { free(buf); free(req); return 0; }
    req->next = s_skin_reqs;
    s_skin_reqs = req;
    return 1;
}

static int skin_populate_from_cache(BSkin *s, const BSkinCacheEntry *ce) {
    s->submesh_count = ce->submesh_count;
    s->entries = ce->entries;
    s->subs = (OskSkinSubmesh *)malloc(sizeof(OskSkinSubmesh) * s->submesh_count);
    s->entry_skel = (u16 *)malloc(2u * s->entries + 2);
    s->entry_inv = (OskAnimMat34 *)malloc(sizeof(OskAnimMat34) * s->entries + 4);
    if (!s->subs || !s->entry_skel || !s->entry_inv) {
        free(s->subs); free(s->entry_skel); free(s->entry_inv);
        s->subs = NULL; s->entry_skel = NULL; s->entry_inv = NULL;
        s->submesh_count = 0; s->entries = 0;
        return 0;
    }
    memcpy(s->subs, ce->subs, sizeof(OskSkinSubmesh) * s->submesh_count);
    memcpy(s->entry_skel, ce->entry_skel, 2u * s->entries);
    memcpy(s->entry_inv, ce->entry_inv, sizeof(OskAnimMat34) * s->entries);
    B.tracked += s->entries * (2 + sizeof(OskAnimMat34)) + sizeof(OskSkinSubmesh) * s->submesh_count;
    s->skin_pending = 0;
    return 1;
}

static int skin_load_key(BRig *r, BSkin *s, u64 key) {
    memset(s, 0, sizeof *s);
    s->key = key;
    s->src_key = alias_src(key);
    const BSkinCacheEntry *ce = skin_cache_find(r, s->src_key);
    if (!ce) {
        /* When streaming is active (in-game play), load uncached armor skin headers asynchronously so equipping
         * newly looted armor never stalls the game thread on ux0: memory card reads. */
        if (B.ok && osk_stream_initialized() && skin_async_start(r, s->src_key)) {
            s->skin_pending = 1;
            s->res = osk_res_mesh_acquire(s->key, 1e6f);
            return 1;
        }
        ce = skin_cache_get(r, s->src_key);
    }
    if (!ce || !skin_populate_from_cache(s, ce)) {
        memset(s, 0, sizeof *s);
        return 0;
    }
    s->res = osk_res_mesh_acquire(s->key, 1e6f);
    return 1;
}

static int skin_load(BRig *r, BSkin *s, const char *path) {
    return skin_load_key(r, s, osk_path_key(path));
}

static void rig_meshes(BRig *r, const char *const *list) {
    for (u32 i = 0; list && list[i] && r->skin_count < BMAX_MESH; i++) {
        if (skin_load(r, &r->skin[r->skin_count], list[i])) r->skin_count++;
        else OSK_LOGW("body: skinned mesh %s missing or not skinned", list[i]);
    }
}

static void skin_cache_clear(BRig *r) {
    for (u32 i = 0; i < r->skin_cache_n; i++) {
        BSkinCacheEntry *ce = &r->skin_cache[i];
        B.tracked -= ce->entries * (2 + sizeof(OskAnimMat34)) + sizeof(OskSkinSubmesh) * ce->submesh_count;
        free(ce->subs); free(ce->entry_skel); free(ce->entry_inv);
    }
    memset(r->skin_cache, 0, sizeof r->skin_cache);
    r->skin_cache_n = 0;
}

/* Issue 4: the skeleton the body is drawn on, by path key (0 = the one the clips were made for). Beast races have
 * TailBone01..05 appended (skeletonbeast(_female).hkx, OSK_SKEL_F_EXTENDS): on the human rig the tail's bones were
 * missing, so its vertices hung on the root bone (on the ground, left behind in a jump). A skeleton the clips cannot
 * play on is refused (returns 0, the rig is unchanged). Load time only (synchronous read). */
static int rig_use_skeleton(BRig *r, u64 key) {
    if (!r->ok) return 0;
    if (!key) key = r->base.key;
    if (r->skel.key == key) return 1;
    OskAnimSkeleton s;
    void *mem = NULL;
    if (key == r->base.key) {
        s = r->base;
    } else {
        u32 size = 0;
        mem = load_payload(key, &size);
        int ok = mem && osk_anim_skeleton_bind(&s, mem, size, key) == OSK_OK && s.bone_count <= BMAX_BONES &&
                 r->have[CL_IDLE] && osk_anim_clip_matches(&r->clip[CL_IDLE], &r->base, &s);
        if (!ok) {
            if (mem) B.tracked -= size;
            free(mem);
            return 0;
        }
    }
    if (r->alt_mem) {
        OskPak *pak = NULL;
        const OskPakEntry *e = osk_assets_find(r->skel.key, &pak);
        if (e) B.tracked -= e->size;
        free(r->alt_mem);
    }
    r->alt_mem = mem;
    r->skel = s;
    rig_bones(r);
    memset(&r->shadow, 0, sizeof r->shadow);
    r->model_valid = 0;
    /* the skins' bones by name again (a bone the old skeleton lacked was bound to the root) */
    skin_async_cancel_all();
    skin_cache_clear(r);
    for (u32 i = 0; i < r->skin_count; i++) {
        BSkin *sk = &r->skin[i];
        if (sk->skin_pending) continue;
        const BSkinCacheEntry *ce = skin_cache_get(r, alias_src(sk->key));
        if (ce && ce->entries == sk->entries) memcpy(sk->entry_skel, ce->entry_skel, 2u * sk->entries);
    }
    OSK_LOGI("body: drawn on %u bones (%016llx), %u tail bones", r->skel.bone_count, (unsigned long long)key, r->tail_n);
    return 1;
}

static void static_resolve_bounds(BStatic *s) {
    if (!s->ok || !s->bounds_pending || !s->res) return;
    f32 bmin[3], bmax[3];
    if (!osk_res_mesh_bounds(s->res, bmin, bmax)) return;
    int ax = 0;
    f32 best = 0.f;
    for (int i = 0; i < 3; i++) {
        f32 ext = fabsf(bmax[i]) > fabsf(bmin[i]) ? bmax[i] : bmin[i];
        if (fabsf(ext) > fabsf(best)) { best = ext; ax = i; }
    }
    s->axis_tip[0] = s->axis_tip[1] = s->axis_tip[2] = 0.f;
    s->axis_tip[ax] = best;
    s->bounds_pending = 0;
}

static void static_load_key(BStatic *s, u64 key, const char *path) {
    memset(s, 0, sizeof *s);
    if (!key) return;
    if (!osk_assets_find(key, NULL)) {
        OSK_LOGW("body: static mesh %s missing", path ? path : "(by key)");
        return;
    }
    /* Zero synchronous disk I/O on weapon/shield equip: resolve exact axis_tip lazily from resident mesh bounds. */
    s->axis_tip[1] = 64.f;
    s->res = osk_res_mesh_acquire(key, 1e6f);
    s->scb = osk_scabbard_mask(key);
    s->ok = 1;
    s->bounds_pending = 1;
    s->key = key;
    static_resolve_bounds(s);
}

static void static_load(BStatic *s, const char *path) {
    if (!path || !*path) { memset(s, 0, sizeof *s); return; }
    static_load_key(s, osk_path_key(path), path);
}

void osk_body_default_config(OskBodyConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->data_root = "";
    cfg->weapon_mesh = "meshes/weapons/iron/longsword.nif";
    cfg->shield_mesh = "meshes/armor/iron/shield.nif";
    cfg->mount_paks = 1;
}

static void mount(const char *root, const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s%s", root ? root : "", name);
    if (osk_pak_mount(path)) OSK_LOGI("body: mounted %s", path);
}

OskResult osk_body_init(const OskBodyConfig *cfg) {
    memset(&B, 0, sizeof B);
    B.cfg = *cfg;
    B.actor_fade = B.eff_fade = 1.0f;
    if (cfg->mount_paks) {
        mount(cfg->data_root, "player_anims.osk"); /* 1st-person skeleton + clips (G1) */
        mount(cfg->data_root, "player_moves.osk"); /* ... of fighting with other than a one-handed weapon */
        mount(cfg->data_root, "arrows.osk");       /* arrows in flight */
        mount(cfg->data_root, "player_skin.osk");  /* 1st-person arm meshes + player armour (G1) */
        if (!osk_assets_find(osk_path_key("meshes/actors/character/character assets/skeleton.hkx"), NULL))
            mount(cfg->data_root, "anims.osk");
    }
    B.pa = (OskAnimPose *)calloc(5, sizeof(OskAnimPose));
    if (!B.pa) return OSK_ERR_NOMEM;
    B.pb = B.pa + 1;
    B.pc = B.pa + 2;
    B.mag_last = B.pa + 3;
    B.mag_snap = B.pa + 4;
    B.tracked += sizeof(OskAnimPose) * 5;
    B.st.clips3 = (u32)rig_load(&B.r3, "meshes/actors/character/character assets/skeleton.hkx", kClips3);
    B.st.clips1 = (u32)rig_load(&B.r1, "meshes/actors/character/_1stperson/characterassets/skeletonfirst.hkx", kClips1);
    B.st.ok3 = (u32)B.r3.ok;
    B.st.ok1 = (u32)B.r1.ok;
    if (B.r3.ok) {
        rig_meshes(&B.r3, cfg->meshes_3rd ? cfg->meshes_3rd : kMeshes3);
        /* Prewarm ALL weapon stances + magic clips + early-game armor skin headers behind boot splash -> zero 75-150ms equip hitches! */
        for (u32 st = 1; st < OSK_STANCE_COUNT; st++)
            rig_stance_prewarm(&B.r3, st, kDir3, kStance3[st]);
        rig_magic_ensure(&B.r3, kDir3, 0);
        static const char *const kPre3[] = {
            "meshes/clothes/prisoner/prisonerclothes_1.nif", "meshes/clothes/prisoner/prisonershoes_1.nif",
            "meshes/clothes/prisoner/prisonercuffs_1.nif", "meshes/actors/character/character assets/malebody_1.nif",
            "meshes/actors/character/character assets/malehands_1.nif", "meshes/actors/character/character assets/malefeet_1.nif",
            "meshes/armor/imperial/m/cuirasslight_1.nif", "meshes/armor/imperial/m/bootslight_1.nif",
            "meshes/armor/imperial/m/bracerslight_1.nif", "meshes/armor/imperial/m/helmetlight_1.nif",
            "meshes/armor/stormcloaks/cuirassm_1.nif", "meshes/armor/stormcloaks/bootsm_1.nif",
            "meshes/armor/stormcloaks/gauntletsm_1.nif", "meshes/armor/stormcloaks/helmetm_1.nif",
            "meshes/armor/iron/male/cuirass_1.nif", "meshes/armor/iron/male/boots_1.nif",
            "meshes/armor/iron/male/gauntlets_1.nif", "meshes/armor/iron/male/helmet_1.nif",
            "meshes/clothes/mageapprentice/m/robes_1.nif", "meshes/clothes/mageapprentice/m/hood_1.nif",
            NULL};
        for (u32 i = 0; kPre3[i]; i++) (void)skin_cache_get(&B.r3, osk_path_key(kPre3[i]));
    }
    if (B.r1.ok) {
        rig_meshes(&B.r1, cfg->meshes_1st ? cfg->meshes_1st : kMeshes1);
        for (u32 st = 1; st < OSK_STANCE_COUNT; st++)
            rig_stance_prewarm(&B.r1, st, kDir1, kStance1[st]);
        rig_magic_ensure(&B.r1, kDir1, 1);
        static const char *const kPre1[] = {
            "meshes/clothes/prisoner/1stpersonprisonerclothes_1.nif", "meshes/clothes/prisoner/prisonercuffs_1.nif",
            "meshes/actors/character/character assets/1stpersonmalebody_1.nif",
            "meshes/actors/character/character assets/1stpersonmalehands_1.nif",
            "meshes/armor/imperial/m/1stpersoncuirasslight_1.nif", "meshes/armor/imperial/m/1stpersonbracerslight_1.nif",
            "meshes/armor/stormcloaks/1stpersoncuirassm_1.nif", "meshes/armor/stormcloaks/1stpersongauntletsm_1.nif",
            "meshes/armor/iron/male/1stpersoncuirass_1.nif", "meshes/armor/iron/male/1stpersongauntlets_1.nif",
            "meshes/clothes/mageapprentice/m/1stpersonrobes_1.nif", NULL};
        for (u32 i = 0; kPre1[i]; i++) (void)skin_cache_get(&B.r1, osk_path_key(kPre1[i]));
    }
    static_load(&B.weapon, cfg->weapon_mesh);
    static_load(&B.shield, cfg->shield_mesh);
    osk_mem_track(OSK_MEM_ACTORS, (ptrdiff_t)B.tracked);
    /* Prewarm 1P+3P magic clips after initial mem_track (rig_magic_ensure tracks its own delta): removes the ~507 ms
     * synchronous I/O freeze on the first spell equip in gameplay (112 clips from player_anims.osk / anims.osk). */
    if (B.r1.ok) rig_magic_ensure(&B.r1, kDir1, 1);
    if (B.r3.ok) rig_magic_ensure(&B.r3, kDir3, 0);
    B.ok = B.r3.ok || B.r1.ok;
    B.last_action = OSK_BODY_ACT_COUNT;
    B.mag_clip[0] = B.mag_clip[1] = -1;
    B.mag_xfade[0] = B.mag_xfade[1] = B.mag_spine_xfade = 1.f;
    B.mag_last_valid = B.mag_was_dmag = 0;
    OSK_LOGI("body: 3rd %s (%u meshes), 1st %s (%u meshes), weapon %s, shield %s, %u KB", B.r3.ok ? "ok" : "missing",
             B.r3.skin_count, B.r1.ok ? "ok" : "missing", B.r1.skin_count, B.weapon.ok ? "ok" : "missing",
             B.shield.ok ? "ok" : "missing", (unsigned)(B.tracked >> 10));
    return OSK_OK;
}

static void rig_free(BRig *r) {
    for (u32 i = 0; i < r->skin_count; i++) {
        if (r->skin[i].res) osk_res_release(r->skin[i].res);
        free(r->skin[i].subs); free(r->skin[i].entry_skel); free(r->skin[i].entry_inv);
    }
    for (int c = 0; c < CL_COUNT; c++) free(r->clip_mem[c]);
    for (u32 st = 0; st < OSK_STANCE_COUNT; st++)
        for (u32 k = 0; k < SC_COUNT; k++) free(r->stances[st].mem[k]);
    for (int k = 0; k < MG_TOTAL; k++) free(r->mag.mem[k]);
    for (u32 i = 0; i < r->skin_cache_n; i++) {
        free(r->skin_cache[i].subs); free(r->skin_cache[i].entry_skel); free(r->skin_cache[i].entry_inv);
    }
    free(r->skel_mem);
    free(r->alt_mem);
}

void osk_body_shutdown(void) {
    skin_async_cancel_all();
    rig_free(&B.r3);
    rig_free(&B.r1);
    if (B.weapon.res) osk_res_release(B.weapon.res);
    if (B.shield.res) osk_res_release(B.shield.res);
    if (B.quiver.res) osk_res_release(B.quiver.res);
    if (B.arrow.res) osk_res_release(B.arrow.res);
    free(B.pa);
    if (B.tracked) osk_mem_track(OSK_MEM_ACTORS, -(ptrdiff_t)B.tracked);
    memset(&B, 0, sizeof B);
    memset(&BH, 0, sizeof BH);
}

/* ------------------------------------------------------------------ equipment (I1) */
static void skin_free(BSkin *s) {
    if (s->res) osk_res_release(s->res);
    B.tracked -= s->entries * (2 + sizeof(OskAnimMat34)) + sizeof(OskSkinSubmesh) * s->submesh_count;
    free(s->subs); free(s->entry_skel); free(s->entry_inv);
    memset(s, 0, sizeof *s);
}

/* Keeps skins already in `keys`, frees the others, loads the missing ones (order = keys order). Returns loaded. */
static u32 rig_set(BRig *r, const u64 *keys, u32 n) {
    if (!r->ok) return 0;
    BSkin old[BMAX_MESH];
    u32 nold = r->skin_count;
    memcpy(old, r->skin, sizeof(BSkin) * nold);
    u8 kept[BMAX_MESH] = {0};
    r->skin_count = 0;
    u32 loaded = 0;
    for (u32 i = 0; i < n && r->skin_count < BMAX_MESH; i++) {
        if (!keys[i]) continue;
        int dup = 0;
        for (u32 k = 0; k < r->skin_count; k++) dup |= r->skin[k].key == keys[i];
        if (dup) continue;
        int found = -1;
        for (u32 k = 0; k < nold && found < 0; k++)
            if (!kept[k] && old[k].key == keys[i]) found = (int)k;
        if (found >= 0) {
            kept[found] = 1;
            r->skin[r->skin_count++] = old[found];
        } else if (skin_load_key(r, &r->skin[r->skin_count], keys[i])) {
            r->skin_count++;
            loaded++;
        } else {
            OSK_LOGW("body: equipment mesh %016llx missing or not skinned", (unsigned long long)keys[i]);
        }
    }
    for (u32 k = 0; k < nold; k++)
        if (!kept[k]) skin_free(&old[k]);
    return loaded;
}

void osk_body_set_equipment(const OskBodyEquip *e) {
    if (!B.ok || !e) return;
    size_t before = B.tracked;
    const u64 was_skel = B.r3.skel.key;
    int skel_ok = 0; /* issue 4: the race's / sex's skeleton (beast tails), the first the clips play on */
    for (u32 i = 0; i < 3 && e->skeletons_3rd[i] && !skel_ok; i++) skel_ok = rig_use_skeleton(&B.r3, e->skeletons_3rd[i]);
    if (!skel_ok) rig_use_skeleton(&B.r3, 0);
    const int reskel = B.r3.skel.key != was_skel;
    u32 l3 = rig_set(&B.r3, e->meshes_3rd, e->count_3rd < BMAX_MESH ? e->count_3rd : BMAX_MESH);
    u32 l1 = rig_set(&B.r1, e->meshes_1st, e->count_1st < BMAX_MESH ? e->count_1st : BMAX_MESH);
    if (B.weapon.key != e->weapon_key) {
        B.wblood_on = 0; /* issue #4: another weapon, clean */
        if (B.weapon.res) osk_res_release(B.weapon.res);
        static_load_key(&B.weapon, e->weapon_key, NULL);
    }
    if (B.shield.key != e->shield_key) {
        if (B.shield.res) osk_res_release(B.shield.res);
        static_load_key(&B.shield, e->shield_key, NULL);
    }
    if (B.quiver.key != e->quiver_key) {
        if (B.quiver.res) osk_res_release(B.quiver.res);
        static_load_key(&B.quiver, e->quiver_key, NULL);
    }
    if (B.arrow.key != e->arrow_key) {
        if (B.arrow.res) osk_res_release(B.arrow.res);
        static_load_key(&B.arrow, e->arrow_key, NULL);
    }
    const u32 stance = osk_body_stance_of(e->weapon_anim, e->weapon_key != 0 || e->weapon_anim);
    if (stance != B.stance) {
        B.stance = stance;
        rig_stance(&B.r3, stance, kDir3, kStance3[stance]);
        rig_stance(&B.r1, stance, kDir1, kStance1[stance]);
    }
    if (e->weapon_anim != B.weapon_anim || reskel) { /* where it hangs when put away */
        static const char *const kSheath[10] = {"WeaponSword", "WeaponSword", "WeaponDagger", "WeaponAxe", "WeaponMace", "WeaponBack", "WeaponBack", "WeaponBow", "WeaponSword", "WeaponBow"};
        B.weapon_anim = e->weapon_anim;
        const char *nm = kSheath[e->weapon_anim < 10 ? e->weapon_anim : 1];
        B.r3.sheath_bone = find_bone(&B.r3.skel, nm);
        B.r1.sheath_bone = find_bone(&B.r1.skel, nm);
    }
    B.blade_ok = 0;
    osk_mem_track(OSK_MEM_ACTORS, (ptrdiff_t)B.tracked - (ptrdiff_t)before);
    OSK_LOGI("body: equipment 3rd %u meshes (%u new), 1st %u (%u new), weapon %s, shield %s", B.r3.skin_count, l3,
             B.r1.skin_count, l1, B.weapon.ok ? "yes" : "none", B.shield.ok ? "yes" : "none");
}

/* ------------------------------------------------------------------ timing API */
f32 osk_body_action_duration(u32 a) {
    static const f32 kFallback[OSK_BODY_ACT_COUNT] = {0.f, 0.9f, 0.9f, 1.5f, 1.f, 0.6f, 1.0f, 1.0f, 1.0f, 2.5f, 1.6667f, 1.f, 0.8f};
    if (a >= OSK_BODY_ACT_COUNT || a == OSK_BODY_ACT_NONE) return 0.f;
    if ((a == OSK_BODY_ACT_EQUIP || a == OSK_BODY_ACT_UNEQUIP) && (BH.magic[0] || BH.magic[1]) &&
        (BH.magic[1] || !B.weapon.ok)) {
        const BRig *r = B.r1.ok && B.r1.mag.loaded ? &B.r1 : (B.r3.ok && B.r3.mag.loaded ? &B.r3 : NULL);
        if (r) {
            const int eq = a == OSK_BODY_ACT_EQUIP;
            const int dual = eq ? MG_DUAL_EQUIP : MG_DUAL_UNEQUIP;
            const int hl = MG_HAND_SLOT(0, eq ? MGH_EQUIP : MGH_UNEQUIP);
            const int hr = MG_HAND_SLOT(1, eq ? MGH_EQUIP : MGH_UNEQUIP);
            if (BH.magic[0] && BH.magic[1] && r->mag.have[dual]) return r->mag.clip[dual].duration;
            if (BH.magic[0] && r->mag.have[hl]) return r->mag.clip[hl].duration;
            if (BH.magic[1] && r->mag.have[hr]) return r->mag.clip[hr].duration;
        }
        return 0.4f;
    }
    int c = kActClip[a];
    if (B.r3.ok && B.r3.have[c]) return B.r3.clip[c].duration;
    return kFallback[a];
}

f32 osk_body_action_hit_time(u32 a) {
    if (a >= OSK_BODY_ACT_COUNT || a == OSK_BODY_ACT_NONE) return 0.f;
    int c = kActClip[a];
    if (B.r3.ok && B.r3.have[c] && B.r3.hit_t[c] >= 0.f) return B.r3.hit_t[c];
    return 0.4f * osk_body_action_duration(a);
}

u32 osk_body_action_events(u32 a, f32 t0, f32 t1, OskAnimEventFn fn, void *user) {
    if (a >= OSK_BODY_ACT_COUNT || a == OSK_BODY_ACT_NONE || t1 <= t0) return 0;
    const int c = kActClip[a];
    return B.r3.ok && B.r3.have[c] ? osk_anim_events(&B.r3.clip[c], t0, t1 - t0, 0, fn, user) : 0;
}

int osk_body_blade(f32 hilt[3], f32 tip[3]) {
    if (!B.blade_ok) return 0;
    memcpy(hilt, B.hilt, sizeof B.hilt);
    memcpy(tip, B.tip, sizeof B.tip);
    return 1;
}

const OskBodyStats *osk_body_stats(void) { return &B.st; }

/* ------------------------------------------------------------------ animation */
static f32 approach(f32 v, f32 target, f32 rate, f32 dt) {
    f32 s = rate * dt;
    return v < target ? (v + s > target ? target : v + s) : (v - s < target ? target : v - s);
}

/* out[b] = nlerp(out[b], src[b], w) only for masked bones. */
static void blend_masked(OskAnimPose *out, const OskAnimPose *src, f32 w, const u8 *mask, u32 n) {
    if (w >= 1.f) {
        for (u32 b = 0; b < n; b++) {
            if (!mask[b]) continue;
            out->qx[b] = src->qx[b];
            out->qy[b] = src->qy[b];
            out->qz[b] = src->qz[b];
            out->qw[b] = src->qw[b];
            out->tx[b] = src->tx[b];
            out->ty[b] = src->ty[b];
            out->tz[b] = src->tz[b];
            out->s[b] = src->s[b];
        }
        return;
    }
    for (u32 b = 0; b < n; b++) {
        if (!mask[b]) continue;
        f32 d = out->qx[b] * src->qx[b] + out->qy[b] * src->qy[b] + out->qz[b] * src->qz[b] + out->qw[b] * src->qw[b];
        f32 s = d < 0.f ? -w : w, iw = 1.f - w;
        f32 x = out->qx[b] * iw + src->qx[b] * s, y = out->qy[b] * iw + src->qy[b] * s;
        f32 z = out->qz[b] * iw + src->qz[b] * s, q = out->qw[b] * iw + src->qw[b] * s;
        f32 l = sqrtf(x * x + y * y + z * z + q * q);
        l = l > 1e-8f ? 1.f / l : 0.f;
        out->qx[b] = x * l, out->qy[b] = y * l, out->qz[b] = z * l, out->qw[b] = q * l;
        out->tx[b] += (src->tx[b] - out->tx[b]) * w;
        out->ty[b] += (src->ty[b] - out->ty[b]) * w;
        out->tz[b] += (src->tz[b] - out->tz[b]) * w;
        out->s[b] += (src->s[b] - out->s[b]) * w;
    }
}

static void sample_into(const BRig *r, int c, f32 t, int loop, OskAnimPose *p) {
    osk_anim_pose_bind(&r->skel, p);
    osk_anim_sample(&r->clip[c], osk_anim_time(&r->clip[c], t, loop), p);
}

/* Which way a bone points in the model, in a pose (x y z w). */
static void bone_turn(const BRig *r, const OskAnimPose *p, int bone, f32 q[4]) {
    q[0] = q[1] = q[2] = 0.f, q[3] = 1.f;
    for (int b = bone; b >= 0; b = r->skel.parent[b]) { /* q = local(b) * q */
        const f32 ax = p->qx[b], ay = p->qy[b], az = p->qz[b], aw = p->qw[b], x = q[0], y = q[1], z = q[2], w = q[3];
        q[0] = aw * x + ax * w + ay * z - az * y;
        q[1] = aw * y - ax * z + ay * w + az * x;
        q[2] = aw * z + ax * y - ay * x + az * w;
        q[3] = aw * w - ax * x - ay * y - az * z;
    }
}
/* The upper body of `act` over legs that do something else: its spine keeps the way it points (an archer's hips are
 * turned aside, and the aim with them). */
static void spine_keep(const BRig *r, const OskAnimPose *legs, OskAnimPose *act) {
    const int s = r->spine;
    if (s < 0 || r->skel.parent[s] < 0) return;
    f32 want[4], par[4];
    bone_turn(r, act, s, want);
    bone_turn(r, legs, r->skel.parent[s], par);
    const f32 ax = -par[0], ay = -par[1], az = -par[2], aw = par[3], x = want[0], y = want[1], z = want[2], w = want[3];
    act->qx[s] = aw * x + ax * w + ay * z - az * y;
    act->qy[s] = aw * y - ax * z + ay * w + az * x;
    act->qz[s] = aw * z + ax * y - ay * x + az * w;
    act->qw[s] = aw * w - ax * x - ay * y - az * z;
}

/* Issue 4: Skyrim moves a beast tail by physics; the clips have no tail tracks and the bind pose holds it straight out
 * behind. Each tail bone turns in its own frame (x = across the body, y = the tail's up, z = along it): down at the root
 * and curling back out along the tail, lifted on the move and in the air, with a side-to-side wave travelling down it.
 * 5 bones, two quaternion products each, before the model matrices. */
static void quat_post(OskAnimPose *p, int b, f32 x, f32 y, f32 z, f32 w) { /* local(b) = local(b) * (x y z w) */
    const f32 ax = p->qx[b], ay = p->qy[b], az = p->qz[b], aw = p->qw[b];
    p->qx[b] = aw * x + ax * w + ay * z - az * y;
    p->qy[b] = aw * y - ax * z + ay * w + az * x;
    p->qz[b] = aw * z + ax * y - ay * x + az * w;
    p->qw[b] = aw * w - ax * x - ay * y - az * z;
}
/* The sway's own clock: its speed follows the gait, so the angle is what adds up. (speed * time since the start jumps by
 * whole turns a second when the speed changes, the more the longer the game has run.) */
static void tail_tick(f32 dt) {
    const f32 turn = 2.f * 3.14159265f;
    B.tail_phase += turn * (0.40f + 0.50f * B.walk_w) * dt;
    B.tail_phase -= turn * floorf(B.tail_phase / turn);
}
static void tail_pose(const BRig *r, OskAnimPose *p) {
    if (!r->tail_n) return;
    const f32 move = B.walk_w, air = B.air_w;
    const f32 amp = 0.10f + 0.10f * move;
    for (u32 i = 0; i < r->tail_n; i++) {
        const f32 pitch = i == 0 ? 1.20f - 0.45f * move - 0.50f * air : -0.10f - 0.04f * move;
        const f32 yaw = amp * sinf(B.tail_phase - 0.8f * (f32)i);
        quat_post(p, r->tail[i], sinf(0.5f * pitch), 0.f, 0.f, cosf(0.5f * pitch));
        quat_post(p, r->tail[i], 0.f, sinf(0.5f * yaw), 0.f, cosf(0.5f * yaw));
    }
}

/* The sprint of a rig: with the weapon in hand, or arms free. -1 = it has none. */
static int sprint_clip(const BRig *r, int armed) {
    if (!armed && r->have[CL_SPRINT_SHEATHED]) return CL_SPRINT_SHEATHED;
    return r->have[CL_SPRINT] ? CL_SPRINT : r->have[CL_SPRINT_SHEATHED] ? CL_SPRINT_SHEATHED : -1;
}

static f32 loco_time(const BRig *r, const OskAnimClip *c) {
    /* 1st-person *_1stp_walk / *_1stp_run / magic_sprintforward clips are multi-stride continuous loops (1.6..12 s),
     * not single-cycle 3rd-person gait clips: multiplying by 3P B.phase would speed them up 2.4x-14x! */
    return (r == &B.r1 && c->duration > 1.3f) ? B.t_loco : B.phase * c->duration;
}

static void sample_mag_into(const BRig *r, int slot, f32 t, int loop, OskAnimPose *p) {
    osk_anim_pose_bind(&r->skel, p);
    osk_anim_sample(&r->mag.clip[slot], osk_anim_time(&r->mag.clip[slot], t, loop), p);
}

/* True when both hands are synchronized in a Skyrim converged-hands dual cast (Aimed Conc, Aimed FF, Self FF).
 * Self Conc (Healing) and Ward keep symmetric two-hand poses (mlh_* + mrh_*) as in native Skyrim LE. */
static int mag_is_dmag_pose(const OskBodyMagicHand *mh, int rel_dual, u8 rel_kind) {
    if (mh->dual && (mh->state == OSK_BODY_MAG_CHARGING || mh->state == OSK_BODY_MAG_READY ||
                     mh->state == OSK_BODY_MAG_CASTING)) {
        return mh->kind == OSK_BODY_MAG_AIMED_CONC || mh->kind == OSK_BODY_MAG_AIMED_FF ||
               mh->kind == OSK_BODY_MAG_SELF_FF;
    }
    if (rel_dual) {
        return rel_kind == OSK_BODY_MAG_AIMED_CONC || rel_kind == OSK_BODY_MAG_AIMED_FF ||
               rel_kind == OSK_BODY_MAG_SELF_FF;
    }
    return 0;
}

/* Pick the magic clip (MG_* slot, or -1 if none loaded), time and loop flag for hand h (0 left, 1 right). */
static int mag_pick_clip(const BRig *r, int h, const OskBodyFrame *f, f32 *t_out, int *loop_out, int *is_idle_out) {
    const u8 *have = r->mag.have;
    const OskAnimClip *cl = r->mag.clip;
    const int idle_s = (BH.magic[0] && BH.magic[1] && have[MG_DUAL_IDLE]) ? MG_DUAL_IDLE : MG_HAND_SLOT(h, MGH_IDLE);
    *t_out = B.t_idle;
    *loop_out = 1;
    *is_idle_out = 0;

    const OskBodyMagicHand *mh = &BH.hand[h];
    const u8 st = mh->state;
    const u8 kind = mh->kind;

    if (f->action == OSK_BODY_ACT_UNEQUIP || (f->action == OSK_BODY_ACT_EQUIP && st == OSK_BODY_MAG_IDLE)) {
        const int eq = f->action == OSK_BODY_ACT_EQUIP;
        int s = (BH.magic[0] && BH.magic[1] && have[eq ? MG_DUAL_EQUIP : MG_DUAL_UNEQUIP])
                    ? (eq ? MG_DUAL_EQUIP : MG_DUAL_UNEQUIP)
                    : MG_HAND_SLOT(h, eq ? MGH_EQUIP : MGH_UNEQUIP);
        if (have[s]) {
            const f32 d3 = osk_body_action_duration(f->action), d = cl[s].duration;
            *t_out = d3 > 0.f ? f->action_t * d / d3 : f->action_t;
            *loop_out = 0;
            return s;
        }
    }

    /* Native Skyrim LE dual-casting clips (dmag*): both hands converge smoothly from dualmagic_idle to center. */
    if (BH.magic[0] && BH.magic[1] && mag_is_dmag_pose(mh, B.mag_rel_on[h] && B.mag_rel_dual[h], B.mag_rel_kind[h])) {
        const int self_ff = (st == OSK_BODY_MAG_CHARGING || st == OSK_BODY_MAG_READY || st == OSK_BODY_MAG_CASTING)
                                ? (kind == OSK_BODY_MAG_SELF_FF)
                                : (B.mag_rel_kind[h] == OSK_BODY_MAG_SELF_FF);
        if (st == OSK_BODY_MAG_CASTING) {
            /* Dual aimed conc (Flames/Sparks/Frostbite): sweep hands together (dmagpreaimconcharge at 1.8x) ->
             * thrust forward (dmagpreaimcon) -> sustain (dmagaimconloop). */
            const int pre_c = MG_DMAG_PRE_AIM_CHG, pre = MG_DMAG_PRE_AIM_CON, lp = MG_DMAG_AIM_LOOP;
            f32 t = mh->t;
            if (have[pre_c]) {
                const f32 d = cl[pre_c].duration / 1.8f;
                if (t < d) { *t_out = t * 1.8f; *loop_out = 0; return pre_c; }
                t -= d;
            }
            if (have[pre]) {
                if (t < cl[pre].duration) { *t_out = t; *loop_out = 0; return pre; }
                t -= cl[pre].duration;
            }
            if (have[lp]) { *t_out = t; *loop_out = 1; return lp; }
        } else if (st == OSK_BODY_MAG_CHARGING) {
            const int pre = self_ff ? MG_DMAG_PRE_SELF_CHG : MG_DMAG_PRE_AIM_CHG;
            const int ch = self_ff ? MG_DMAG_SELF_CHG : MG_DMAG_AIM_CHG;
            const f32 target_d = mh->duration > 0.1f ? mh->duration : (have[pre] ? cl[pre].duration : 0.5f);
            if (have[pre] && mh->t < target_d) {
                *t_out = mh->t * (cl[pre].duration / target_d);
                *loop_out = 0;
                return pre;
            }
            if (have[ch]) { *t_out = mh->t > target_d ? mh->t - target_d : 0.f; *loop_out = 1; return ch; }
        } else if (st == OSK_BODY_MAG_READY) {
            const int ch = self_ff ? MG_DMAG_SELF_CHG : MG_DMAG_AIM_CHG;
            const int lp = self_ff ? MG_DMAG_SELF_LOOP : MG_DMAG_AIM_LOOP;
            if (have[ch]) { *t_out = mh->t; *loop_out = 1; return ch; }
            if (have[lp]) { *t_out = mh->t; *loop_out = 1; return lp; }
        } else if (B.mag_rel_on[h] && B.mag_rel_dual[h]) {
            const int rel = self_ff ? MG_DMAG_SELF_REL : MG_DMAG_AIM_REL;
            if (have[rel]) { *t_out = B.mag_rel_t[h]; *loop_out = 0; return rel; }
        }
    }

    if (st == OSK_BODY_MAG_CASTING) {
        if (kind == OSK_BODY_MAG_SELF_CONC) {
            const int pre = MG_HAND_SLOT(h, MGH_PRE_SELF_CON), con = MG_HAND_SLOT(h, MGH_SELF_CON);
            if (have[pre] && mh->t < cl[pre].duration) { *t_out = mh->t; *loop_out = 0; return pre; }
            if (have[con]) { *t_out = have[pre] ? mh->t - cl[pre].duration : mh->t; *loop_out = 1; return con; }
        } else if (kind == OSK_BODY_MAG_WARD) {
            /* Real Skyrim Ward: prewardcharge (1.8x -> 0.26s) -> prewardloop (1.5x -> 0.15s) -> wardloop (0.41s total).
             * Fallback (no prewardcharge): wardcharge (0.25s) -> wardloop. */
            const int pwc = MG_HAND_SLOT(h, MGH_PRE_WARD_CHARGE), wc = MG_HAND_SLOT(h, MGH_WARD_CHARGE);
            const int pwl = MG_HAND_SLOT(h, MGH_PRE_WARD_LOOP), wl = MG_HAND_SLOT(h, MGH_WARD_LOOP);
            f32 t = mh->t;
            if (have[pwc]) {
                const f32 d = cl[pwc].duration / 1.8f;
                if (t < d) { *t_out = t * 1.8f; *loop_out = 0; return pwc; }
                t -= d;
                if (have[pwl]) {
                    const f32 dl = cl[pwl].duration / 1.5f;
                    if (t < dl) { *t_out = t * 1.5f; *loop_out = 0; return pwl; }
                    t -= dl;
                }
            } else if (have[wc]) {
                if (t < 0.25f) { *t_out = t; *loop_out = 0; return wc; }
                t -= 0.25f;
            }
            if (have[wl]) { *t_out = t; *loop_out = 1; return wl; }
        } else { /* OSK_BODY_MAG_AIMED_CONC (Flames, Sparks, Frostbite) */
            const int pre = MG_HAND_SLOT(h, MGH_PRE_AIM_CON), con = MG_HAND_SLOT(h, MGH_AIM_CON);
            if (have[pre] && mh->t < cl[pre].duration) { *t_out = mh->t; *loop_out = 0; return pre; }
            if (have[con]) { *t_out = have[pre] ? mh->t - cl[pre].duration : mh->t; *loop_out = 1; return con; }
        }
    } else if (st == OSK_BODY_MAG_CHARGING) {
        if (kind == OSK_BODY_MAG_SELF_FF) {
            const int pre = MG_HAND_SLOT(h, MGH_SELF_PRE_CHARGE), ch = MG_HAND_SLOT(h, MGH_SELF_CHARGE);
            const f32 target_d = mh->duration > 0.1f ? mh->duration : (have[pre] ? cl[pre].duration : 0.5f);
            if (have[pre] && mh->t < target_d) { *t_out = mh->t * (cl[pre].duration / target_d); *loop_out = 0; return pre; }
            if (have[ch]) { *t_out = mh->t > target_d ? mh->t - target_d : 0.f; *loop_out = 1; return ch; }
        } else if (kind == OSK_BODY_MAG_WARD) {
            const int pwc = MG_HAND_SLOT(h, MGH_PRE_WARD_CHARGE), wc = MG_HAND_SLOT(h, MGH_WARD_CHARGE);
            if (have[pwc] && mh->t < cl[pwc].duration) { *t_out = mh->t; *loop_out = 0; return pwc; }
            if (have[wc]) { *t_out = have[pwc] ? mh->t - cl[pwc].duration : mh->t; *loop_out = 1; return wc; }
        } else {
            /* mrh_precharge / mlh_precharge is 4.0s long: its [0, 1.8s] pull-back ramp matches chargeloop; scale that
             * ramp across the spell's charge_time (0.5s) so the hand pulls back smoothly into the cupped hold! */
            const int pre = MG_HAND_SLOT(h, MGH_PRE_CHARGE), ch = MG_HAND_SLOT(h, MGH_CHARGE);
            const f32 target_d = mh->duration > 0.1f ? mh->duration : 0.5f;
            if (have[pre] && mh->t < target_d) {
                const f32 ramp = cl[pre].duration > 1.8f ? 1.8f : cl[pre].duration;
                *t_out = mh->t * (ramp / target_d);
                *loop_out = 0;
                return pre;
            }
            if (have[ch]) { *t_out = mh->t > target_d ? mh->t - target_d : 0.f; *loop_out = 1; return ch; }
        }
    } else if (st == OSK_BODY_MAG_READY) {
        /* Aimed FF ready hold uses chargeloop (cupped pulled-back hand matching native Skyrim LE); Self FF uses selfreadyloop. */
        const int rd = MG_HAND_SLOT(h, kind == OSK_BODY_MAG_SELF_FF ? MGH_SELF_READY : MGH_CHARGE);
        if (have[rd]) { *t_out = mh->t; *loop_out = 1; return rd; }
        const int fb_rd = MG_HAND_SLOT(h, MGH_READY);
        if (have[fb_rd]) { *t_out = mh->t; *loop_out = 1; return fb_rd; }
    } else if (B.mag_rel_on[h]) {
        const int self_rel = B.mag_rel_kind[h] == OSK_BODY_MAG_SELF_FF || B.mag_rel_kind[h] == OSK_BODY_MAG_SELF_CONC ||
                             B.mag_rel_kind[h] == OSK_BODY_MAG_WARD;
        const int rel = MG_HAND_SLOT(h, self_rel ? MGH_SELF_RELEASE : MGH_RELEASE);
        if (have[rel]) { *t_out = B.mag_rel_t[h]; *loop_out = 0; return rel; }
    }

    *is_idle_out = 1;
    if (have[idle_s]) return idle_s;
    const int fb = MG_HAND_SLOT(h, MGH_IDLE);
    return have[fb] ? fb : -1;
}

/* True for continuous multi-stage clip chains (e.g. preaimedcon -> aimedconcentration, prewardcharge -> prewardloop ->
 * wardloop, dmagpreaimconcharge -> dmagpreaimcon -> dmagaimconloop, precharge -> chargeloop) that should stitch rapidly
 * without a noticeable stop-start freeze. */
static int mag_is_chained_clip(int prev, int next) {
    if (prev < 0 || next < 0 || prev == next) return 0;
    if ((prev == MG_DMAG_PRE_AIM_CHG && (next == MG_DMAG_PRE_AIM_CON || next == MG_DMAG_AIM_CHG)) ||
        (prev == MG_DMAG_PRE_AIM_CON && next == MG_DMAG_AIM_LOOP) ||
        (prev == MG_DMAG_PRE_SELF_CHG && next == MG_DMAG_SELF_CHG) ||
        (prev == MG_DMAG_SELF_CHG && next == MG_DMAG_SELF_LOOP))
        return 1;
    if (prev >= MG_SHARED_COUNT && next >= MG_SHARED_COUNT) {
        const int hp = (prev - MG_SHARED_COUNT) / MGH_COUNT, hn = (next - MG_SHARED_COUNT) / MGH_COUNT;
        if (hp == hn) {
            const int kp = (prev - MG_SHARED_COUNT) % MGH_COUNT, kn = (next - MG_SHARED_COUNT) % MGH_COUNT;
            if ((kp == MGH_PRE_AIM_CON && kn == MGH_AIM_CON) || (kp == MGH_PRE_SELF_CON && kn == MGH_SELF_CON) ||
                (kp == MGH_PRE_CHARGE && (kn == MGH_CHARGE || kn == MGH_READY)) ||
                (kp == MGH_CHARGE && kn == MGH_READY) ||
                (kp == MGH_SELF_PRE_CHARGE && (kn == MGH_SELF_CHARGE || kn == MGH_SELF_READY)) ||
                (kp == MGH_SELF_CHARGE && kn == MGH_SELF_READY) ||
                (kp == MGH_PRE_WARD_CHARGE && (kn == MGH_PRE_WARD_LOOP || kn == MGH_WARD_CHARGE || kn == MGH_WARD_LOOP)) ||
                (kp == MGH_WARD_CHARGE && kn == MGH_WARD_LOOP) ||
                (kp == MGH_PRE_WARD_LOOP && kn == MGH_WARD_LOOP))
                return 1;
        }
    }
    return 0;
}

/* Pose of one rig into r->model. scale_t: 1st-person action clips are played over the 3rd-person clip's duration. */
static void rig_pose(BRig *r, const OskBodyFrame *f, int armed, f32 dt) {
    u32 n = r->skel.bone_count;
    int idle = armed && r->have[CL_IDLE_ARMED] ? CL_IDLE_ARMED : CL_IDLE;
    int walk = armed && r->have[CL_WALK_ARMED] ? CL_WALK_ARMED : CL_WALK;
    int run = armed && r->have[CL_RUN_ARMED] ? CL_RUN_ARMED : CL_RUN;
    sample_into(r, idle, B.t_idle, 1, B.pa);
    if (r->have[walk] && B.walk_w > 0.f) {
        const int pure_run = r->have[run] && B.run_w >= 0.995f;
        if (!pure_run) {
            const OskAnimClip *wc = &r->clip[walk];
            /* Align 3P walk phase (+0.20) with run clip foot plants so walk<->run crossfades never cancel stride. */
            f32 wt = (r == &B.r3 && r->have[run]) ? fmodf(B.phase + 0.20f, 1.f) * wc->duration : loco_time(r, wc);
            sample_into(r, walk, wt, 1, B.pb);
            osk_anim_blend(B.pa, B.pa, B.pb, B.walk_w, n);
        }
        if (r->have[run] && B.run_w > 0.f) {
            sample_into(r, run, loco_time(r, &r->clip[run]), 1, B.pb);
            osk_anim_blend(B.pa, B.pa, B.pb, pure_run ? B.walk_w : B.run_w * B.walk_w, n);
            const int sprint = sprint_clip(r, armed);
            if (sprint >= 0 && B.sprint_w > 0.f) {
                sample_into(r, sprint, loco_time(r, &r->clip[sprint]), 1, B.pb);
                osk_anim_blend(B.pa, B.pa, B.pb, B.sprint_w * B.walk_w, n);
            }
        }
    }
    if (B.sneak_w > 0.f && r->have[CL_SNEAK_IDLE]) { /* crouched: the same gait weights on the sneak clips */
        OskAnimPose *s = B.pc;
        const int si = armed && B.stance == OSK_STANCE_FISTS && r->have[CL_SNEAK_IDLE_FISTS] ? CL_SNEAK_IDLE_FISTS
                       : armed && r->have[CL_SNEAK_IDLE_ARMED] ? CL_SNEAK_IDLE_ARMED : CL_SNEAK_IDLE;
        sample_into(r, si, B.t_idle, 1, s);
        if (r->have[CL_SNEAK_WALK] && B.walk_w > 0.f) {
            sample_into(r, CL_SNEAK_WALK, B.phase * r->clip[CL_SNEAK_WALK].duration, 1, B.pb);
            osk_anim_blend(s, s, B.pb, B.walk_w, n);
            if (r->have[CL_SNEAK_RUN] && B.run_w > 0.f) {
                sample_into(r, CL_SNEAK_RUN, B.phase * r->clip[CL_SNEAK_RUN].duration, 1, B.pb);
                osk_anim_blend(s, s, B.pb, B.run_w * B.walk_w, n);
            }
        }
        osk_anim_blend(B.pa, B.pa, s, B.sneak_w, n);
    }
    if (B.air_w > 0.f && (r->have[CL_JUMP] || r->have[CL_FALL])) {
        int c = (B.t_air < (r->have[CL_JUMP] ? r->clip[CL_JUMP].duration : 0.f) || !r->have[CL_FALL]) ? CL_JUMP : CL_FALL;
        f32 t = c == CL_JUMP ? B.t_air : B.t_air - (r->have[CL_JUMP] ? r->clip[CL_JUMP].duration : 0.f);
        sample_into(r, c, t, c == CL_FALL, B.pb);
        osk_anim_blend(B.pa, B.pa, B.pb, B.air_w, n);
    }
    if (B.land_w > 0.f && r->have[CL_LAND]) {
        sample_into(r, CL_LAND, B.t_land, 0, B.pb);
        osk_anim_blend(B.pa, B.pa, B.pb, B.land_w, n);
    }
    u32 a = f->action;
    if (a > OSK_BODY_ACT_NONE && a < OSK_BODY_ACT_COUNT && B.act_w > 0.f) {
        int c = kActClip[a];
        if (r->have[c]) {
            f32 d3 = osk_body_action_duration(a), d = r->clip[c].duration;
            f32 t = d3 > 0.f ? f->action_t * d / d3 : f->action_t;
            if (a == OSK_BODY_ACT_BOW_HOLD) t = f->action_t;
            sample_into(r, c, t, a == OSK_BODY_ACT_BLOCK || a == OSK_BODY_ACT_BOW_HOLD, B.pb);
            if (a == OSK_BODY_ACT_DEATH) osk_anim_blend(B.pa, B.pa, B.pb, B.act_w, n);
            else if (r == &B.r1) osk_anim_blend(B.pa, B.pa, B.pb, B.act_w, n); /* (the arms and where the eyes are, as one) */
            else { /* on the spot with the whole body, else the upper part alone */
                const f32 stand = (1.f - B.walk_w) * (1.f - B.air_w);
                if (stand > 0.f) blend_masked(B.pa, B.pb, B.act_w * stand, r->lower, n);
                spine_keep(r, B.pa, B.pb);
                blend_masked(B.pa, B.pb, B.act_w, r->upper, n);
            }
        }
    }
    /* Per-hand magic animation overlay (left arm = r->arm_l, right arm = r->arm_r, or r->upper for dmag* dual casts):
     * keeps spell hands in Skyrim's open-palm magic stance & per-spell casting clips instead of punching or weapon grip. */
    const int active_rig = f->first_person ? (r == &B.r1) : (r == &B.r3);
    if (active_rig && B.mag_prev_fp != (u8)f->first_person) {
        B.mag_prev_fp = (u8)f->first_person;
        B.mag_last_valid = 0;
        B.mag_was_dmag = 0;
        B.mag_clip[0] = B.mag_clip[1] = -1;
        B.mag_xfade[0] = B.mag_xfade[1] = B.mag_spine_xfade = 1.f;
    }
    if ((armed || a == OSK_BODY_ACT_EQUIP || a == OSK_BODY_ACT_UNEQUIP) && (BH.magic[0] || BH.magic[1]) &&
        a != OSK_BODY_ACT_DEATH && r->mag.loaded) {
        /* When both hands hold spells, seat the upper torso in dualmagic_idle rather than sword+shield 1hm_idle so the
         * spine never lurches when entering/exiting converged dual-cast clips or finishing equip/stagger actions. */
        if (BH.magic[0] && BH.magic[1] && r->mag.have[MG_DUAL_IDLE]) {
            const f32 dual_w = (a == OSK_BODY_ACT_NONE) ? 1.f : (1.f - B.act_w);
            if (dual_w > 0.f) {
                sample_mag_into(r, MG_DUAL_IDLE, B.t_idle, 1, B.pb);
                blend_masked(B.pa, B.pb, dual_w, r->upper, n);
            }
        }
        const u8 *masks[2] = {r->arm_l, r->arm_r};
        int frame_dmag = 0;
        for (int h = 0; h < 2; h++) {
            if (!BH.magic[h]) {
                /* In 1st person, if only one hand holds a spell and the other hand has no weapon/shield, keep the
                 * empty hand relaxed (mt_idle) instead of raising a clenched punching fist! */
                const int empty = h ? !B.weapon.ok : !B.shield.ok;
                const int hand_busy = (a != OSK_BODY_ACT_NONE && a != OSK_BODY_ACT_EQUIP && a != OSK_BODY_ACT_UNEQUIP);
                if (r == &B.r1 && empty && !hand_busy && r->have[CL_IDLE]) {
                    sample_into(r, CL_IDLE, B.t_idle, 1, B.pb);
                    blend_masked(B.pa, B.pb, 1.f, masks[h], n);
                }
                continue;
            }
            f32 mt = B.t_idle;
            int mloop = 1, is_idle = 0;
            int mc = mag_pick_clip(r, h, f, &mt, &mloop, &is_idle);
            if (mc < 0) continue;
            const int is_dmag = mc >= MG_DMAG_PRE_AIM_CON && mc < MG_SHARED_COUNT;
            if (is_dmag) frame_dmag = 1;
            if (is_dmag && h == 1) continue; /* dual-cast clip poses spine + both arms in a single upper-body pass */
            u8 dmag_mask[BMAX_BONES];
            if (is_dmag) {
                for (u32 i = 0; i < n; i++) dmag_mask[i] = r->upper[i] | r->arm_l[i] | r->arm_r[i];
            }
            const u8 *mask = is_dmag ? dmag_mask : masks[h];
            if (active_rig) {
                const int changed = (B.mag_clip[h] != mc) || (is_dmag && B.mag_clip[1] != mc);
                if (changed) {
                    if (B.mag_last_valid) {
                        /* Snapshot the actual previous final pose for these bones so single<->dual and chained
                         * transitions never pop to bind pose or jump back to an unblended source clip. */
                        blend_masked(B.mag_snap, B.mag_last, 1.f, mask, n);
                        B.mag_xfade[h] = 0.f;
                        const f32 rate = mag_is_chained_clip(B.mag_clip[h], mc) ? 22.f : (is_idle ? 10.f : 13.f);
                        B.mag_xfade_rate[h] = rate;
                        if (is_dmag) {
                            B.mag_xfade[1] = 0.f;
                            B.mag_xfade_rate[1] = rate;
                            B.mag_spine_xfade = 0.f;
                        }
                    }
                    B.mag_clip[h] = mc;
                    if (is_dmag) B.mag_clip[1] = mc;
                }
                /* Advance crossfade AFTER detecting clip changes so frame 0 immediately begins moving (no dead freeze!). */
                if (B.mag_xfade[h] < 1.f) {
                    const f32 rate = B.mag_xfade_rate[h] > 0.f ? B.mag_xfade_rate[h] : 12.f;
                    B.mag_xfade[h] = approach(B.mag_xfade[h], 1.f, rate, dt);
                    if (is_dmag) B.mag_xfade[1] = B.mag_xfade[h];
                }
            }
            sample_mag_into(r, mc, mt, mloop, B.pb);
            if (is_idle && B.walk_w > 0.f) {
                const int mw = MG_HAND_SLOT(h, MGH_WALK), mr = MG_HAND_SLOT(h, MGH_RUN);
                if (r->mag.have[mw]) {
                    sample_mag_into(r, mw, loco_time(r, &r->mag.clip[mw]), 1, B.pc);
                    blend_masked(B.pb, B.pc, B.walk_w, mask, n);
                    if (r->mag.have[mr] && B.run_w > 0.f) {
                        sample_mag_into(r, mr, loco_time(r, &r->mag.clip[mr]), 1, B.pc);
                        blend_masked(B.pb, B.pc, B.run_w * B.walk_w, mask, n);
                    }
                    if (r->mag.have[MG_SPRINT] && B.sprint_w > 0.f) {
                        sample_mag_into(r, MG_SPRINT, loco_time(r, &r->mag.clip[MG_SPRINT]), 1, B.pc);
                        blend_masked(B.pb, B.pc, B.sprint_w * B.walk_w, mask, n);
                    }
                }
            }
            if (active_rig && B.mag_last_valid && B.mag_xfade[h] < 1.f) {
                const f32 u = B.mag_xfade[h];
                /* Responsive ease-out: moves immediately on input instead of stalling at slope 0 like cubic smoothstep. */
                const f32 sm = 1.f - (1.f - u) * (1.f - u);
                *B.pc = *B.mag_snap;
                blend_masked(B.pc, B.pb, sm, mask, n);
                blend_masked(B.pa, B.pc, 1.f, mask, n);
            } else {
                blend_masked(B.pa, B.pb, 1.f, mask, n);
            }
        }
        if (active_rig) {
            if (B.mag_was_dmag && !frame_dmag && B.mag_last_valid) {
                blend_masked(B.mag_snap, B.mag_last, 1.f, r->upper, n);
                B.mag_spine_xfade = 0.f;
            }
            if (!frame_dmag && B.mag_spine_xfade < 1.f) B.mag_spine_xfade = approach(B.mag_spine_xfade, 1.f, 12.f, dt);
            if (!frame_dmag && B.mag_last_valid && B.mag_spine_xfade < 1.f) {
                u8 spine_only[BMAX_BONES];
                for (u32 i = 0; i < n; i++) spine_only[i] = (u8)(r->upper[i] && !r->arm_l[i] && !r->arm_r[i]);
                const f32 u = B.mag_spine_xfade;
                const f32 sm = 1.f - (1.f - u) * (1.f - u);
                *B.pc = *B.mag_snap;
                blend_masked(B.pc, B.pa, sm, spine_only, n);
                blend_masked(B.pa, B.pc, 1.f, spine_only, n);
            }
            B.mag_was_dmag = (u8)frame_dmag;
            *B.mag_last = *B.pa;
            B.mag_last_valid = 1;
        }
    } else if (active_rig) {
        B.mag_last_valid = 0;
        B.mag_was_dmag = 0;
        B.mag_clip[0] = B.mag_clip[1] = -1;
        B.mag_xfade[0] = B.mag_xfade[1] = B.mag_spine_xfade = 1.f;
    }
    tail_pose(r, B.pa);
    osk_anim_model_matrices(&r->skel, B.pa, r->model);
    r->model_valid = 1;
}

static void mat34_mul(const f32 *a, const f32 *b, f32 *o) {
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c];
        o[r * 4 + 3] = a[r * 4] * b[3] + a[r * 4 + 1] * b[7] + a[r * 4 + 2] * b[11] + a[r * 4 + 3];
    }
}

static void mat34_point(const f32 *m, const f32 p[3], f32 o[3]) {
    for (int r = 0; r < 3; r++) o[r] = m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3];
}

static void heading_world(f32 *w, f32 heading, const f32 pos[3]) {
    f32 c = cosf(heading), s = sinf(heading);
    w[0] = c;  w[1] = s; w[2] = 0;  w[3] = pos[0];
    w[4] = -s; w[5] = c; w[6] = 0;  w[7] = pos[1];
    w[8] = 0;  w[9] = 0; w[10] = 1; w[11] = pos[2];
}

void osk_body_weapon_blood(void) {
    if (!B.wblood_on) OSK_LOGI("body: weapon bloody (blood submeshes %u)", B.weapon.res ? osk_res_mesh_blood_subs(B.weapon.res, &(const OskResSubmeshInfo *){NULL}) : 0u);
    B.wblood_on = 1, B.wblood_t = 0.f;
}
static void body_magic_ensure_loaded(void) {
    if (!B.ok || (!BH.magic[0] && !BH.magic[1])) return;
    if (B.r1.ok && !B.r1.mag.loaded) rig_magic_ensure(&B.r1, kDir1, 1);
    if (B.r3.ok && !B.r3.mag.loaded) rig_magic_ensure(&B.r3, kDir3, 0);
}
void osk_body_set_magic_hands(int left, int right) {
    BH.magic[0] = left != 0;
    BH.magic[1] = right != 0;
    for (int h = 0; h < 2; h++) {
        if (!BH.magic[h]) memset(&BH.hand[h], 0, sizeof BH.hand[h]);
        else if (BH.hand[h].state == OSK_BODY_MAG_NONE) BH.hand[h].state = OSK_BODY_MAG_IDLE;
    }
    body_magic_ensure_loaded();
}
void osk_body_set_magic_state(const OskBodyMagicHand hands[2]) {
    if (!hands) return;
    for (int h = 0; h < 2; h++) {
        BH.hand[h] = hands[h];
        BH.magic[h] = hands[h].state != OSK_BODY_MAG_NONE;
    }
    body_magic_ensure_loaded();
}

int osk_body_hand_pos(int hand, f32 out[3]) {
    if (hand < 0 || hand > 1 || !BH.ok[hand]) return 0;
    memcpy(out, BH.pos[hand], sizeof BH.pos[hand]);
    return 1;
}

int osk_body_hand_xform(int hand, f32 out[12]) {
    if (hand < 0 || hand > 1 || !BH.ok[hand]) return 0;
    memcpy(out, BH.xform[hand], sizeof BH.xform[hand]);
    return 1;
}

static void body_hands_update(const BRig *r) {
    BH.ok[0] = BH.ok[1] = 0;
    if (!r || !r->ok || !r->model_valid) return;
    for (int h = 0; h < 2; h++) {
        int b = BH.magic[h] ? (h ? r->rmag_bone : r->lmag_bone) : -1;
        if (b < 0) b = h ? r->weapon_bone : r->shield_bone;
        if (b < 0) continue;
        f32 wm[12], o[3] = {0, 0, 0};
        mat34_mul(r->world, r->model[b], wm);
        memcpy(BH.xform[h], wm, sizeof wm);
        mat34_point(wm, o, BH.pos[h]);
        BH.ok[h] = 1;
    }
}

void osk_body_update(const OskBodyFrame *f, f32 dt) {
    if (!B.ok) return;
    u64 t0 = osk_time_us();
    B.first_person = f->first_person;
    B.hidden = f->hidden;
    B.weapon_drawn = f->weapon_drawn;
    B.action = f->action;
    B.action_t = f->action_t;
    {
        f32 fo = f->actor_fade_out < 0.f ? 0.f : f->actor_fade_out > 1.f ? 1.f : f->actor_fade_out;
        B.eff_fade = B.actor_fade * (1.f - fo);
    }
    if (B.wblood_on && !osk_weapon_blood_alpha(B.wblood_t += dt)) B.wblood_on = 0; /* issue #4: dried off */
    /* locomotion weights from ground speed (3rd-person clip speeds) */
    const BRig *L = B.r3.ok ? &B.r3 : &B.r1;
    /* Ignore brief <=0.12 s ungrounding on terrain ripples when not jumping so running never stutters into land/idle. */
    if (f->grounded) {
        if (!B.was_grounded && B.air_grace > 0.12f) B.t_land = 0.f, B.land_w = 1.f;
        B.air_grace = 0.f;
    } else {
        if (f->jumped) B.air_grace = 0.25f, B.t_air = 0.f;
        else if (B.was_grounded) B.t_air = 1e3f; /* walked off a ledge: fall loop */
        B.air_grace += dt;
        B.t_air += dt;
    }
    const int eff_ground = f->grounded || (!f->jumped && B.air_grace <= 0.12f);
    const int sneak = f->sneaking && eff_ground && L->have[CL_SNEAK_IDLE];
    B.sneak_w = approach(B.sneak_w, sneak ? 1.f : 0.f, 5.f, dt);
    /* gait speeds: discrete walk vs run selection (matching Skyrim LE) so armor weight / slight speed reductions
     * never trap the body in an out-of-phase walk+run blend that produces choppy short steps. */
    f32 ws = L->walk_speed + (L->sneak_walk_speed - L->walk_speed) * B.sneak_w;
    f32 rs = L->run_speed + (L->sneak_run_speed - L->run_speed) * B.sneak_w, sp = eff_ground ? f->speed : 0.f;
    f32 want_walk = sp < 5.f ? 0.f : sp >= ws ? 1.f : sp / ws;
    f32 want_run = sp > ws * 1.45f ? 1.f : 0.f;
    f32 want_sprint = f->sprinting && !sneak && sp > rs * 0.95f ? 1.f : 0.f;
    B.walk_w = approach(B.walk_w, want_walk, 8.f, dt);
    B.run_w = approach(B.run_w, want_run, 7.f, dt);
    B.sprint_w = approach(B.sprint_w, want_sprint, 6.f, dt);
    B.t_land += dt;
    if (B.t_land > 0.35f) B.land_w = approach(B.land_w, 0.f, 4.f, dt);
    B.air_w = approach(B.air_w, eff_ground ? 0.f : 1.f, 8.f, dt);
    B.was_grounded = f->grounded;
    /* clocks */
    B.t_idle += dt;
    tail_tick(dt);
    const OskAnimClip *wc = L->have[CL_WALK] ? &L->clip[CL_WALK] : &L->clip[CL_IDLE];
    const OskAnimClip *rc = L->have[CL_RUN] ? &L->clip[CL_RUN] : wc;
    f32 cycle = wc->duration + (rc->duration - wc->duration) * B.run_w;
    const int sc = sprint_clip(L, f->weapon_drawn);
    if (sc >= 0 && B.sprint_w > 0.f) cycle += (L->clip[sc].duration - cycle) * B.sprint_w;
    if (B.sneak_w > 0.f && L->have[CL_SNEAK_WALK]) { /* the crouched gait's own cycle */
        const f32 sw = L->clip[CL_SNEAK_WALK].duration, sr = L->have[CL_SNEAK_RUN] ? L->clip[CL_SNEAK_RUN].duration : sw;
        cycle += (sw + (sr - sw) * B.run_w - cycle) * B.sneak_w;
    }
    if (cycle > 0.f && B.walk_w > 0.f) {
        /* playback rate follows actual speed vs the active gait speed (including 500 u/s sprint) with a tight cap so
         * fast movement never speeds the leg cycle into frantic baby steps. */
        f32 clip_v = ws + (rs - ws) * B.run_w;
        if (B.sprint_w > 0.f) clip_v += (500.f - clip_v) * B.sprint_w;
        f32 rate = clip_v > 1.f && sp > 1.f ? sp / clip_v : 1.f;
        if (rate > 1.25f) rate = 1.25f;
        if (rate < 0.65f) rate = 0.65f;
        B.phase += dt * rate / cycle;
        B.phase -= floorf(B.phase);
        B.t_loco += dt * rate;
    }
    body_magic_ensure_loaded();
    /* Per-hand fire-and-forget release follow-through (concentration spells blend smoothly straight back to idle). */
    for (int h = 0; h < 2; h++) {
        const u8 st = BH.magic[h] ? BH.hand[h].state : OSK_BODY_MAG_NONE;
        const u8 kd = BH.hand[h].kind;
        const int is_ff = kd == OSK_BODY_MAG_AIMED_FF || kd == OSK_BODY_MAG_SELF_FF;
        if (!f->weapon_drawn && f->action == OSK_BODY_ACT_NONE) {
            B.mag_rel_on[h] = 0;
            B.mag_rel_dual[h] = 0;
            B.mag_rel_t[h] = 0.f;
        } else if (st == OSK_BODY_MAG_RELEASE && B.mag_prev_state[h] != OSK_BODY_MAG_RELEASE && is_ff) {
            B.mag_rel_on[h] = 1;
            B.mag_rel_kind[h] = kd;
            B.mag_rel_dual[h] = BH.hand[h].dual;
            B.mag_rel_t[h] = 0.f;
        } else if (st == OSK_BODY_MAG_CHARGING || st == OSK_BODY_MAG_READY || st == OSK_BODY_MAG_CASTING ||
                   st == OSK_BODY_MAG_NONE) {
            B.mag_rel_on[h] = 0;
            B.mag_rel_dual[h] = 0;
            B.mag_rel_t[h] = 0.f;
        }
        if (B.mag_rel_on[h]) {
            B.mag_rel_t[h] += dt;
            const int self_rel = B.mag_rel_kind[h] == OSK_BODY_MAG_SELF_FF;
            const int rel_slot = B.mag_rel_dual[h]
                                     ? (self_rel ? MG_DMAG_SELF_REL : MG_DMAG_AIM_REL)
                                     : MG_HAND_SLOT(h, self_rel ? MGH_SELF_RELEASE : MGH_RELEASE);
            f32 dur = (B.r1.ok && B.r1.mag.loaded && B.r1.mag.have[rel_slot]) ? B.r1.mag.clip[rel_slot].duration : 0.45f;
            if (dur > 0.45f) dur = 0.45f;
            if (B.mag_rel_t[h] >= dur) B.mag_rel_on[h] = 0, B.mag_rel_dual[h] = 0, B.mag_rel_t[h] = 0.f;
        }
        B.mag_prev_state[h] = st;
    }
    /* action blend in/out */
    if (f->action != B.last_action) {
        if (B.last_action == OSK_BODY_ACT_COUNT || f->action == OSK_BODY_ACT_DEATH) B.act_w = f->action ? 1.f : 0.f;
        B.last_action = f->action;
    }
    f32 want_act = f->action != OSK_BODY_ACT_NONE ? 1.f : 0.f;
    if (f->action != OSK_BODY_ACT_NONE && f->action != OSK_BODY_ACT_BLOCK && f->action != OSK_BODY_ACT_DEATH &&
        f->action != OSK_BODY_ACT_BOW_DRAW && f->action != OSK_BODY_ACT_BOW_HOLD) {
        f32 d = osk_body_action_duration(f->action);
        if (d > 0.f && f->action_t > d - 0.12f) want_act = 0.f; /* ease out at the end */
    }
    B.act_w = approach(B.act_w, want_act, 8.f, dt);
    int armed = f->weapon_drawn;
    /* 3rd-person rig is only needed when visible in 3rd person or for 1st-person melee blade sweep. */
    const int need_blade = B.weapon.ok && armed && B.r3.weapon_bone >= 0 && B.stance != OSK_STANCE_BOW;
    const int r3_drawn = !f->hidden && !f->first_person;
    if (B.r3.ok) {
        heading_world(B.r3.world, f->heading, f->pos);
        B.blade_ok = 0;
        if (r3_drawn || need_blade || !B.r3.model_valid) {
            rig_pose(&B.r3, f, armed, dt);
            /* blade from the WEAPON bone (drawn) */
            if (need_blade) {
                if (B.weapon.bounds_pending) static_resolve_bounds(&B.weapon);
                f32 wm[12], o[3] = {0, 0, 0};
                mat34_mul(B.r3.world, B.r3.model[B.r3.weapon_bone], wm);
                mat34_point(wm, o, B.hilt);
                mat34_point(wm, B.weapon.axis_tip, B.tip);
                B.blade_ok = 1;
            }
        }
    } else {
        B.blade_ok = 0;
    }
    const int fp_drawn = f->weapon_drawn || f->action == OSK_BODY_ACT_EQUIP || f->action == OSK_BODY_ACT_UNEQUIP ||
                         BH.magic[0] || BH.magic[1] || B.mag_rel_on[0] || B.mag_rel_on[1] ||
                         f->action != OSK_BODY_ACT_NONE;
    const int r1_drawn = f->first_person && !f->hidden && fp_drawn;
    if (B.r1.ok && f->first_person && !f->hidden && (fp_drawn || !B.r1.model_valid)) {
        rig_pose(&B.r1, f, 1, dt);
        /* first person: skeleton placed so that the camera bone sits at the eye, rotated by yaw then pitch */
        f32 cam[3] = {0.f, 0.f, 120.f};
        if (B.r1.cam_bone >= 0) cam[0] = B.r1.model[B.r1.cam_bone][3], cam[1] = B.r1.model[B.r1.cam_bone][7], cam[2] = B.r1.model[B.r1.cam_bone][11];
        f32 cy = cosf(f->yaw), sy = sinf(f->yaw), cp = cosf(f->pitch), spp = sinf(f->pitch);
        /* R = Ryaw * Rpitch: Rpitch about +X (forward +Y tilts to +Z for pitch > 0) */
        f32 R[9] = {cy, sy * cp, -sy * spp, -sy, cy * cp, -cy * spp, 0.f, spp, cp};
        f32 *w = B.r1.world;
        for (int r = 0; r < 3; r++) {
            w[r * 4 + 0] = R[r * 3 + 0];
            w[r * 4 + 1] = R[r * 3 + 1];
            w[r * 4 + 2] = R[r * 3 + 2];
            w[r * 4 + 3] = f->eye[r] - (R[r * 3] * cam[0] + R[r * 3 + 1] * cam[1] + R[r * 3 + 2] * cam[2]);
        }
    }
    /* palettes (frame memory) for the rig that will be drawn */
    BRig *dr = f->first_person ? &B.r1 : &B.r3;
    const int dr_drawn = f->first_person ? r1_drawn : r3_drawn;
    B.st.palette_bones = 0;
    B.st.meshes = B.st.meshes_ready = B.st.meshes_failed = 0;
    for (int k = 0; k < 2; k++) {
        BRig *r = k ? &B.r1 : &B.r3;
        for (u32 m = 0; m < r->skin_count; m++) {
            BSkin *s = &r->skin[m];
            s->pal = NULL;
            if (s->skin_pending) {
                const BSkinCacheEntry *ce = skin_cache_find(r, s->src_key);
                if (ce) {
                    size_t before = B.tracked;
                    skin_populate_from_cache(s, ce);
                    if (B.tracked != before) osk_mem_track(OSK_MEM_ACTORS, (ptrdiff_t)B.tracked - (ptrdiff_t)before);
                }
            }
            B.st.meshes++;
            osk_res_touch(s->res, 1e6f);
            if (!s->skin_pending && osk_res_mesh_gpu(s->res)) B.st.meshes_ready++;
            else if (osk_res_state(s->res) == OSK_RES_FAILED) B.st.meshes_failed++;
            if (r != dr || !dr_drawn || s->skin_pending || !r->model_valid || f->hidden || !osk_res_mesh_gpu(s->res)) continue;
            s->pal = (OskAnimMat34 *)osk_frame_alloc(sizeof(OskAnimMat34) * (s->entries ? s->entries : 1), 16);
            if (!s->pal) continue;
            osk_anim_skin_matrices((const OskAnimMat34 *)r->model, s->entry_skel, (const OskAnimMat34 *)s->entry_inv,
                                   s->entries, s->pal);
            B.st.palette_bones += s->entries;
        }
    }
    if (B.weapon.res) osk_res_touch(B.weapon.res, 1e6f);
    if (B.shield.res) osk_res_touch(B.shield.res, 1e6f);
    body_hands_update(dr); /* M1 */
    B.st.update_us = (u32)(osk_time_us() - t0);
}

/* ------------------------------------------------------------------ draws */
static u8 g_skin[4]; /* OskDrawItem.actor_tint of the player's skin */
void osk_body_set_skin(const u8 rgba[4]) { memcpy(g_skin, rgba, 4); }
void osk_body_set_actor_fade(f32 visibility) {
    if (!isfinite(visibility)) return;
    B.actor_fade = visibility < 0.f ? 0.f : visibility > 1.f ? 1.f : visibility;
}

static int emit(OskDrawList *out, OskGpuMesh g, const OskResSubmeshInfo *sub, const f32 *w, const f32 *bones) {
    if (out->count >= out->capacity) return 0;
    OskDrawItem *it = &out->items[out->count++];
    memset(it->tint, 0, sizeof it->tint);
    memset(it->actor_tint, 0, sizeof it->actor_tint);
    if (sub->shader == OSK_SHADER_SKIN) memcpy(it->actor_tint, g_skin, 4);
    it->sun_shade = 0; /* T-CHARS3 */
    u16 dither = 0u;
    if (!B.first_person && B.eff_fade < 0.995f) {
        int df = (int)(B.eff_fade * 254.0f + 0.5f);
        if (df < 1) df = 1;
        if (df > 254) df = 254;
        dither = (u16)df;
    }
    it->dither_fade = dither;
    it->snow = OSK_DRAW_BODY;
    u32 pass = sub->pass;
    u32 shader = pass == OSK_PASS_TRANSLUCENT ? 0 : sub->shader;
    u32 mat = pass == OSK_PASS_TRANSLUCENT ? 0 : sub->material_sort;
    u32 dd = pass == OSK_PASS_TRANSLUCENT ? 0xFFFFFFu : 0u;
    it->sort_key = ((u64)(pass & 0xFu) << OSK_SORT_PASS_SHIFT) | ((u64)(shader & 0x3Fu) << OSK_SORT_SHADER_SHIFT) |
                   ((u64)(mat & 0x3FFFFFFFu) << OSK_SORT_MATERIAL_SHIFT) | (u64)dd;
    it->mesh = g;
    it->submesh = sub->submesh;
    it->pass = (u8)pass;
    it->lod = 0;
    it->world = w;
    it->bones = bones;
    return 1;
}

/* `drop`: submesh bits left out (issue 4: the scabbard of a drawn weapon, or all but it); `blood`: the weapon blood's
 * alpha (issue #4), 0 = none */
static void emit_static(OskDrawList *out, const BStatic *s, const f32 *rig_world, const f32 *bone, int solid, u32 drop, u8 blood) {
    if (!s->ok || !s->res) return;
    const OskResSubmeshInfo *subs = NULL;
    u32 n = 0;
    OskGpuMesh g = osk_res_mesh_draw_info(s->res, &subs, &n, NULL);
    if (!g) return;
    f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
    if (!w) return;
    mat34_mul(rig_world, bone, w);
    for (u32 k = 0; k < n; k++)
        if (!(solid && subs[k].pass == OSK_PASS_TRANSLUCENT) && !(subs[k].submesh < 32 && (drop >> subs[k].submesh & 1)) &&
            emit(out, g, &subs[k], w, NULL))
            B.st.draws++;
    const u32 bn = blood ? osk_res_mesh_blood_subs(s->res, &subs) : 0;
    for (u32 k = 0; k < bn; k++)
        if (emit(out, g, &subs[k], w, NULL)) {
            OskDrawItem *it = &out->items[out->count - 1];
            it->tint[0] = it->tint[1] = it->tint[2] = 255, it->tint[3] = blood;
            B.st.draws++;
        }
}

u32 osk_body_shadows(OskShadowCap *out, u32 max) {
    BRig *r = &B.r3;
    if (!B.ok || B.hidden || B.first_person || !r->ok || !r->model_valid) return 0;
    return osk_shadow_rig_caps(&r->shadow, &r->skel, (const f32(*)[12])r->model, r->world, 0, out, max);
}

u32 osk_body_build_draws(const OskFrameView *v, OskDrawList *out) {
    B.st.draws = 0;
    if (!B.ok || !out || B.hidden) return 0;
    u64 t0 = osk_time_us();
    int fp = B.first_person;
    BRig *r = fp ? &B.r1 : &B.r3;
    if (!r->ok || !r->model_valid) return 0;
    if (fp && !B.weapon_drawn && B.action != OSK_BODY_ACT_EQUIP && B.action != OSK_BODY_ACT_UNEQUIP) return 0; /* hide arms while sheathed */
    if (!fp && B.eff_fade <= 0.05f) return 0; /* 3P camera pulled against head: hide opaque body */
    if (!fp && v) { /* out of view or camera inside the 3P body/head capsule (free camera or tight indoor corner) */
        const f32 dx = v->cam_pos[0] - r->world[3], dy = v->cam_pos[1] - r->world[7], dz = v->cam_pos[2] - r->world[11];
        if (dx * dx + dy * dy < 32.f * 32.f && dz >= -16.f && dz <= 155.f) return 0;
        OskFrustum fr;
        const f32 c[3] = {r->world[3], r->world[7], r->world[11] + 70.f};
        osk_frustum_from_matrix(&fr, v->view_proj);
        if (!osk_frustum_sphere(&fr, c, 180.f)) return 0;
    }
    f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
    if (!w) return 0;
    memcpy(w, r->world, sizeof r->world);
    for (u32 m = 0; m < r->skin_count; m++) {
        BSkin *s = &r->skin[m];
        if (!s->pal) continue;
        const OskResSubmeshInfo *subs = NULL;
        u32 n = 0;
        OskGpuMesh g = osk_res_mesh_draw_info(s->res, &subs, &n, NULL);
        if (!g) continue;
        for (u32 k = 0; k < n; k++) {
            u32 sm = subs[k].submesh;
            if (sm >= s->submesh_count || s->subs[sm].palette_count == 0) continue;
            if (emit(out, g, &subs[k], w, (const f32 *)s->pal[s->subs[sm].palette_first])) B.st.draws++;
        }
    }
    const int bow = B.stance == OSK_STANCE_BOW && !BH.magic[0] && !BH.magic[1];
    const int drawn_or_eq = B.weapon_drawn || B.action == OSK_BODY_ACT_EQUIP || B.action == OSK_BODY_ACT_UNEQUIP;
    int wb = drawn_or_eq ? (bow ? r->shield_bone : r->weapon_bone) : r->sheath_bone; /* a bow is held in the left hand */
    const u32 scb = B.weapon_drawn ? B.weapon.scb : 0; /* issue 4: the blade leaves its scabbard on the hip / back */
    const u8 blood = B.wblood_on ? osk_weapon_blood_alpha(B.wblood_t) : 0; /* issue #4 */
    if (wb >= 0 && !(drawn_or_eq && BH.magic[1])) emit_static(out, &B.weapon, w, r->model[wb], 0, scb, blood); /* M1: spell in hand */
    if (scb && !fp && r->sheath_bone >= 0) emit_static(out, &B.weapon, w, r->model[r->sheath_bone], 0, ~scb, 0);
    if (r->shield_bone >= 0 && (drawn_or_eq || !fp) && !BH.magic[0]) emit_static(out, &B.shield, w, r->model[r->shield_bone], 0, 0, 0);
    if (bow && !fp && r->quiver_bone >= 0) emit_static(out, &B.quiver, w, r->model[r->quiver_bone], 0, 0, 0);
    if (bow && B.weapon_drawn && r->weapon_bone >= 0 && (B.action == OSK_BODY_ACT_BOW_HOLD || (B.action == OSK_BODY_ACT_BOW_DRAW && B.action_t > 0.35f)))
        emit_static(out, &B.arrow, w, r->model[r->weapon_bone], 1, 0, 0);
    B.st.build_us = (u32)(osk_time_us() - t0);
    return B.st.draws;
}
