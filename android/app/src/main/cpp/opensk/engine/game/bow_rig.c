/* Bows that bend: see bow_rig.h. */
#include "game/bow_rig.h"

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/skin.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim/anim.h"
#include "asset/pak.h"
#include "core/frame.h"
#include "core/log.h"
#include "core/mem.h"

#define BOW_BONES 24 /* (the skeletons have 7 and 8) */
#define BOW_MAX 40

enum { BC_DRAW = 0, BC_REST, BC_HOLD, BC_RELEASE, BC_COUNT };
static const char *const kClip[BC_COUNT] = {"bow_drawlight", "bow_drawheavy", "bow_idledrawn", "bow_release"}; /* rest: DrawHeavy's first frame */
#define BOW_SETS 4
static const struct { const char *skel, *clips; } kDir[BOW_SETS] = {
    {"meshes/weapons/bow/character assets", "meshes/weapons/bow/animations"},
    {"meshes/weapons/boundweapons/boundbow/character assets", "meshes/weapons/boundweapons/boundbow/animations"},
    {"meshes/dlc01/weapons/crossbow/character assets", "meshes/dlc01/weapons/crossbow/animations"}, /* (Dawnguard) */
    {"meshes/dlc01/weapons/crossbow/character assets dwarven", "meshes/dlc01/weapons/crossbow/animationsdwarven"},
};
static const char *const kClipX[BC_COUNT] = {"crossbow_reload", NULL, NULL, "crossbow_release"};

typedef struct BowSet {
    OskAnimSkeleton skel;
    OskAnimClip clip[BC_COUNT];
    void *mem[BC_COUNT + 1];
    u8 have[BC_COUNT], ok, cross;
} BowSet;

struct OskBowSkin {
    u64 key; /* of the skinned mesh */
    const BowSet *set;
    u32 entries, submesh_count;
    OskSkinSubmesh *subs;
    u16 *bone;
    OskAnimMat34 *inv;
};

static struct {
    u8 inited;
    OskPak *pak;
    BowSet set[BOW_SETS];
    OskBowSkin skin[BOW_MAX];
    u32 n;
    size_t bytes;
    OskAnimPose *pose; /* two */
} W;

static void *payload(u64 key, u32 *size) {
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(key, &pak);
    if (!e) return NULL;
    void *p = malloc(e->size + 16);
    if (!p || osk_pak_read_sync(pak, e, 0, p, e->size) != (s64)e->size) { free(p); return NULL; }
    W.bytes += e->size;
    *size = e->size;
    return p;
}

static void set_load(BowSet *s, int kind) {
    char path[160];
    u32 size = 0;
    snprintf(path, sizeof path, "%s/skeleton.hkx", kDir[kind].skel);
    s->cross = kind >= 2;
    const u64 key = osk_path_key(path);
    s->mem[BC_COUNT] = payload(key, &size);
    if (!s->mem[BC_COUNT] || osk_anim_skeleton_bind(&s->skel, s->mem[BC_COUNT], size, key) != OSK_OK || s->skel.bone_count > BOW_BONES) return;
    for (int c = 0; c < BC_COUNT; c++) {
        const char *name = s->cross ? kClipX[c] : kClip[c];
        if (!name) continue;
        snprintf(path, sizeof path, "%s/%s.hkx", kDir[kind].clips, name);
        s->mem[c] = payload(osk_path_key(path), &size);
        s->have[c] = s->mem[c] && osk_anim_clip_bind(&s->clip[c], s->mem[c], size) == OSK_OK && osk_anim_clip_matches(&s->clip[c], &s->skel, &s->skel);
    }
    s->ok = s->have[BC_DRAW] && s->have[s->cross ? BC_RELEASE : BC_REST];
}

static void skin_drop(OskBowSkin *s) {
    free(s->subs), free(s->bone), free(s->inv);
    memset(s, 0, sizeof *s);
}

/* The mesh's bones by name in its skeleton. */
static int skin_load(OskBowSkin *s, const OskPak *pak, const OskPakEntry *e) {
    OskMeshHeader h;
    memset(s, 0, sizeof *s);
    if (e->size < sizeof h || osk_pak_read_sync(pak, e, 0, &h, sizeof h) != (s64)sizeof h) return 0;
    const u32 base = h.reserved[0];
    if (h.magic != OSK_MESH_MAGIC || !(h.flags & OSK_MESH_F_SKINNED) || !base || base + sizeof(OskSkinHeader) > e->size) return 0;
    const u32 n = e->size - base;
    u8 *raw = (u8 *)malloc(n + 1);
    if (!raw || osk_pak_read_sync(pak, e, base, raw, n) != (s64)n) { free(raw); return 0; }
    raw[n] = 0;
    const OskSkinHeader *sh = (const OskSkinHeader *)raw;
#define FITS(off, bytes) ((off) >= base && (u64)((off) - base) + (u64)(bytes) <= n)
    int ok = sh->magic == OSK_SKIN_MAGIC && sh->submesh_count == h.submesh_count && FITS(sh->bone_name_offset, 4u * sh->bone_count) &&
             FITS(sh->inv_bind_offset, 48u * sh->bone_count) && FITS(sh->palette_offset, sizeof(OskSkinSubmesh) * sh->submesh_count) &&
             FITS(sh->palette_index_offset, 2ull * sh->palette_index_count) && sh->palette_index_count && sh->palette_index_count < 4096u;
    if (ok) {
        s->entries = sh->palette_index_count, s->submesh_count = sh->submesh_count;
        s->subs = (OskSkinSubmesh *)malloc(sizeof(OskSkinSubmesh) * s->submesh_count);
        s->bone = (u16 *)malloc(2u * s->entries);
        s->inv = (OskAnimMat34 *)malloc(sizeof(OskAnimMat34) * s->entries);
        ok = s->subs && s->bone && s->inv;
    }
    if (ok) {
        memcpy(s->subs, raw + (sh->palette_offset - base), sizeof(OskSkinSubmesh) * s->submesh_count);
        const OskLeU16 *mb = (const OskLeU16 *)(raw + (sh->palette_index_offset - base));
        const OskLeU32 *names = (const OskLeU32 *)(raw + (sh->bone_name_offset - base));
        const OskLeF32 *inv = (const OskLeF32 *)(raw + (sh->inv_bind_offset - base));
        /* the bound bow's skeleton is another than the rest's: the one that has all the bones */
        for (int k = 0; k < BOW_SETS && !s->set; k++) {
            if (!W.set[k].ok) continue;
            u32 found = 0;
            for (u32 j = 0; j < s->entries; j++) {
                const int b = mb[j].v < sh->bone_count && FITS(names[mb[j].v].v, 1)
                                  ? osk_anim_skeleton_find(&W.set[k].skel, osk_anim_name_hash((const char *)raw + (names[mb[j].v].v - base))) : -1;
                if (b < 0) break;
                s->bone[j] = (u16)b, found++;
                osk_le32_copy(s->inv[j], inv + mb[j].v * 12u, sizeof(OskAnimMat34));
            }
            if (found == s->entries) s->set = &W.set[k];
        }
        for (u32 i = 0; i < s->submesh_count; i++) ok = ok && s->subs[i].palette_first + s->subs[i].palette_count <= s->entries;
        ok = ok && s->set != NULL;
    }
#undef FITS
    s->key = e->key;
    free(raw);
    if (!ok) skin_drop(s);
    else W.bytes += (sizeof(OskAnimMat34) + 2u) * s->entries + sizeof(OskSkinSubmesh) * s->submesh_count;
    return ok;
}

void osk_bow_rig_init(const char *data_root) {
    if (W.inited) return;
    memset(&W, 0, sizeof W);
    W.inited = 1;
    char path[512];
    snprintf(path, sizeof path, "%sbows.osk", data_root ? data_root : "");
    W.pak = osk_pak_mount(path);
    if (!W.pak) return; /* data from before 1.1 */
    W.pose = (OskAnimPose *)malloc(2 * sizeof *W.pose);
    if (!W.pose) return;
    for (int k = 0; k < BOW_SETS; k++) set_load(&W.set[k], k);
    const OskPakEntry *e = osk_pak_entries(W.pak);
    for (u32 i = 0, c = osk_pak_entry_count(W.pak); i < c && W.n < BOW_MAX; i++)
        if (e[i].type == OSK_ASSET_MESH) W.n += (u32)skin_load(&W.skin[W.n], W.pak, &e[i]);
    W.bytes += 2 * sizeof *W.pose;
    osk_mem_track(OSK_MEM_ACTORS, (ptrdiff_t)W.bytes);
    OSK_LOGI("bows: %u bend (%u KB)", W.n, (unsigned)(W.bytes >> 10));
}

void osk_bow_rig_shutdown(void) {
    if (!W.inited) return;
    if (W.pose) osk_mem_track(OSK_MEM_ACTORS, -(ptrdiff_t)W.bytes);
    for (u32 i = 0; i < W.n; i++) skin_drop(&W.skin[i]);
    for (int k = 0; k < BOW_SETS; k++)
        for (int c = 0; c <= BC_COUNT; c++) free(W.set[k].mem[c]);
    free(W.pose);
    memset(&W, 0, sizeof W); /* (the pak stays: osk_pak_unmount_all is the app's) */
}

const OskBowSkin *osk_bow_skin(u64 rigid_key) {
    if (!rigid_key) return NULL;
    for (u32 i = 0; i < W.n; i++)
        if (W.skin[i].key == (rigid_key ^ OSK_BOW_SKIN_KEY)) return &W.skin[i];
    return NULL;
}
int osk_bow_kind(const OskBowSkin *s) { return s && s->set ? (int)(s->set - W.set) : 0; }
u64 osk_bow_skin_mesh(const OskBowSkin *s) { return s ? s->key : 0; }

static void pose(const BowSet *s, OskBowState st, f32 t, f32 ease, OskAnimMat34 *model) {
    OskAnimPose *p = &W.pose[0], *q = &W.pose[1];
    if (s->cross) {
        const OskAnimClip *k = &s->clip[st == OSK_BOW_RELEASE ? BC_RELEASE : BC_DRAW];
        osk_anim_pose_bind(&s->skel, p);
        osk_anim_sample(k, osk_anim_time(k, st == OSK_BOW_RELEASE || st == OSK_BOW_DRAW ? t : k->duration, 0), p);
        osk_anim_model_matrices(&s->skel, p, model);
        return;
    }
    int c = st == OSK_BOW_DRAW ? BC_DRAW : st == OSK_BOW_HOLD ? BC_HOLD : st == OSK_BOW_RELEASE ? BC_RELEASE : BC_REST;
    if (c == BC_REST) t = 0.f;
    if (!s->have[c]) { /* (no clip of holding: the end of the draw) */
        t = c == BC_HOLD ? s->clip[BC_DRAW].duration : 0.f;
        c = c == BC_HOLD ? BC_DRAW : BC_REST;
    }
    if (c == BC_RELEASE && t >= s->clip[c].duration) c = BC_REST, t = 0.f;
    osk_anim_pose_bind(&s->skel, p);
    osk_anim_sample(&s->clip[c], osk_anim_time(&s->clip[c], t, c == BC_HOLD), p);
    if (ease > 0.f && c != BC_REST) {
        osk_anim_pose_bind(&s->skel, q);
        osk_anim_sample(&s->clip[BC_REST], 0.f, q);
        osk_anim_blend(p, p, q, ease < 1.f ? ease : 1.f, s->skel.bone_count);
    }
    osk_anim_model_matrices(&s->skel, p, model);
}

const f32 *osk_bow_palette(const OskBowSkin *s, OskBowState st, f32 t, f32 ease) {
    if (!s || !s->set) return NULL;
    OskAnimMat34 model[BOW_BONES];
    OskAnimMat34 *out = (OskAnimMat34 *)osk_frame_alloc(sizeof(OskAnimMat34) * s->entries, 16);
    if (!out) return NULL;
    pose(s->set, st, t, ease, model);
    osk_anim_skin_matrices((const OskAnimMat34 *)model, s->bone, (const OskAnimMat34 *)s->inv, s->entries, out);
    return (const f32 *)out;
}

const f32 *osk_bow_submesh_bones(const OskBowSkin *s, const f32 *palette, u32 sm) {
    return s && palette && sm < s->submesh_count && s->subs[sm].palette_count ? palette + 12u * s->subs[sm].palette_first : NULL;
}

f32 osk_bow_string_pull(const OskBowSkin *s, OskBowState st, f32 t) {
    if (!s || !s->set) return 0.f;
    const int b = osk_anim_skeleton_find(&s->set->skel, osk_anim_name_hash("Bow_StringBone1"));
    if (b < 0) return 0.f;
    OskAnimMat34 m[BOW_BONES], r[BOW_BONES];
    pose(s->set, st, t, 0.f, m);
    pose(s->set, OSK_BOW_REST, 0.f, 0.f, r);
    const f32 x = m[b][3] - r[b][3], y = m[b][7] - r[b][7], z = m[b][11] - r[b][11];
    return sqrtf(x * x + y * y + z * z);
}
