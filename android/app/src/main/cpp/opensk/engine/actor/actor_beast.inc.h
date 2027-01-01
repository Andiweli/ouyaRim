/* The werewolf or vampire lord the player is (directive kind 5). Included by actor.c.
 * engine/game/beast.c or vlord.c says which clips it plays (OskBeastPose) and app_beast.inc.h where it is; here it is only put there and
 * posed, as the horse under a rider is (actor_ride.inc.h). It is the player: nobody finds it among the actors (osk_actors_list,
 * osk_actors_pick), nothing pushes it. Its clips (werewolf.osk) are read while the player changes and dropped with the form. */
static struct { u32 ref; u32 want; /* bits from the first late clip on */ OskBeastPose pose; u8 part[MAX_BONES]; } s_beast; /* part: OSK_VLORD_LEGS .. RIGHT of the vampire lord's bones */
static const struct { const char *folder; const char *const *name; u32 n, late; int (*loops)(u32 clip); } kBeasts[] = {
    [OSK_BEAST_WEREWOLF] = {"werewolfbeast", osk_beast_clip_name, OSK_BEAST_CLIPS, OSK_BEAST_LATE, osk_beast_loops},
    [OSK_BEAST_VLORD] = {"vampirelord", osk_vlord_clip_name, OSK_VLORD_CLIPS, OSK_VLORD_LATE, osk_vlord_loops},
};

static int is_beast(const Actor *a) { return s_beast.ref && a->ref_id == s_beast.ref; }
void osk_actors_beast(u32 ref) {
    s_beast.ref = ref;
    s_beast.pose.n = 0, s_beast.want = 0;
    if (ref) return;
    for (u32 i = 0; i < G.set_count; i++) { /* the clips go */
        AnimSet *S = &G.sets[i];
        for (u32 c = 0; S->beast && c < S->beast_n; c++) lazy_drop(&S->beast[c]);
    }
}

static int beast_keys(AnimSet *S) {
    if (S->beast || !S->desc || !S->desc->skeleton) return S->beast != NULL;
    u32 k = 0;
    char path[128];
    for (; k < OSK_ARRAY_COUNT(kBeasts); k++) {
        snprintf(path, sizeof path, "actors/%s/", kBeasts[k].folder);
        if (strstr(S->desc->skeleton, path)) break;
    }
    if (k == OSK_ARRAY_COUNT(kBeasts)) return 0;
    S->beast = (FurnClip *)calloc(kBeasts[k].n, sizeof *S->beast);
    if (!S->beast) return 0;
    track((ptrdiff_t)(kBeasts[k].n * sizeof *S->beast));
    S->beast_n = (u8)kBeasts[k].n, S->beast_kind = (u8)k;
    for (u32 c = 0; c < S->beast_n; c++) {
        snprintf(path, sizeof path, "meshes/actors/%s/animations/%s.hkx", kBeasts[k].folder, kBeasts[k].name[c]);
        const u64 key = osk_path_key(path);
        if (osk_assets_find(key, NULL)) S->beast[c].key = key;
    }
    if (k == OSK_BEAST_VLORD) {
        const int la = osk_anim_skeleton_find(&S->skel, osk_anim_name_hash("NPC L Clavicle [LClv]")), ra = osk_anim_skeleton_find(&S->skel, osk_anim_name_hash("NPC R Clavicle [RClv]"));
        const int up = osk_anim_skeleton_find(&S->skel, osk_anim_name_hash("NPC Spine [Spn0]"));
        for (u32 b = 0; b < S->skel.bone_count && b < MAX_BONES; b++) {
            const int on = S->skel.parent[b];
            s_beast.part[b] = (int)b == la ? OSK_VLORD_LEFT : (int)b == ra ? OSK_VLORD_RIGHT : (int)b == up ? OSK_VLORD_TRUNK : on >= 0 && on < (int)b ? s_beast.part[on] : OSK_VLORD_LEGS;
        }
    }
    return 1;
}
/* A few reads a frame; 1 when every clip there is can be played. */
static int beast_load(AnimSet *S) {
    if (!beast_keys(S)) return 1;
    int left = 0, asked = 0;
    for (u32 c = 0; c < S->beast_n; c++) {
        FurnClip *fc = &S->beast[c];
        if (!fc->key || fc->ok || fc->pend_state == FP_FAILED) continue;
        const u32 late = kBeasts[S->beast_kind].late;
        if (c >= late && !(s_beast.want >> (c - late) & 1u)) continue;
        if (fc->pend_state == FP_NONE && asked++ >= 4) { left++; continue; }
        if (!lazy_clip(S, fc) && fc->pend_state != FP_FAILED) left++;
    }
    S->unused_t = 0.f;
    return !left;
}
int osk_actors_beast_load(u32 kind) {
    char path[96];
    snprintf(path, sizeof path, "meshes/actors/%s/character assets/skeleton.hkx", kBeasts[kind < OSK_ARRAY_COUNT(kBeasts) ? kind : 0].folder);
    const u64 key = osk_path_key(path);
    const int set = set_for(key, 0);
    if (set < 0 || !G.sets[set].ok) { set_want(key); return 0; }
    return beast_load(&G.sets[set]);
}

/* One of the late clips: 1 it is there, 0 it is being read, -1 there is none. */
int osk_actors_beast_want(u32 clip) {
    const Actor *a = s_beast.ref ? find_actor(s_beast.ref) : NULL;
    AnimSet *S = a ? &G.sets[a->set] : NULL;
    if (!S || !S->beast) return 0;
    if (clip >= S->beast_n || !S->beast[clip].key || S->beast[clip].pend_state == FP_FAILED) return -1;
    s_beast.want |= 1u << (clip - kBeasts[S->beast_kind].late);
    return S->beast[clip].ok;
}

static void bone_blend(OskAnimPose *to, const OskAnimPose *b, u32 k, f32 w) { /* one bone's turn: the rest of it stays */
    const f32 sg = to->qx[k] * b->qx[k] + to->qy[k] * b->qy[k] + to->qz[k] * b->qz[k] + to->qw[k] * b->qw[k] < 0.f ? -1.f : 1.f;
    const f32 x = to->qx[k] + (sg * b->qx[k] - to->qx[k]) * w, y = to->qy[k] + (sg * b->qy[k] - to->qy[k]) * w;
    const f32 z = to->qz[k] + (sg * b->qz[k] - to->qz[k]) * w, q = to->qw[k] + (sg * b->qw[k] - to->qw[k]) * w;
    const f32 l = sqrtf(x * x + y * y + z * z + q * q);
    if (l > 1e-4f) to->qx[k] = x / l, to->qy[k] = y / l, to->qz[k] = z / l, to->qw[k] = q / l;
}
/* What it plays, into pa; 0 while not even one of its clips is there. */
static int beast_pose(const Actor *a, const AnimSet *S, OskAnimPose *pa, OskAnimPose *pb) {
    f32 sum = 0.f;
    if (!is_beast(a) || !S->beast) return 0;
    for (u32 pass = 0; pass < 2; pass++)
        for (u32 i = 0; i < s_beast.pose.n; i++) {
            const OskBeastLayer *l = &s_beast.pose.l[i];
            const FurnClip *fc = &S->beast[l->clip];
            if (l->clip >= S->beast_n || (l->upper != 0) != (pass != 0) || !fc->ok || l->w <= 0.f || (pass && sum <= 0.f)) continue;
            OskAnimPose *to = sum > 0.f ? pb : pa;
            osk_anim_pose_bind(&S->skel, to);
            pose_sample(a, S, &fc->clip, osk_anim_time(&fc->clip, l->t, kBeasts[S->beast_kind].loops(l->clip)), to);
            if (pass && l->upper & 0x80u) {
                for (u32 k = 0; k < S->skel.bone_count && k < MAX_BONES; k++) if (s_beast.part[k] & l->upper & 0x7Fu) bone_blend(pa, pb, k, l->w);
                continue;
            }
            if (pass) {
                for (u32 k = OSK_BEAST_WAIST_BONE; k < S->skel.bone_count && k < MAX_BONES; k++)
                    if (k == OSK_BEAST_WAIST_BONE || k >= OSK_BEAST_UPPER_BONE) bone_blend(pa, pb, k, k == OSK_BEAST_WAIST_BONE ? 0.5f * l->w : l->w);
                continue;
            }
            sum += l->w;
            if (to == pb) osk_anim_blend(pa, pa, pb, l->w / sum, S->skel.bone_count);
        }
    return sum > 0.f;
}
