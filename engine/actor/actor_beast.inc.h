/* The werewolf the player is (directive kind 5). Included by actor.c.
 * engine/game/beast.c says which clips it plays (OskBeastPose) and app_beast.inc.h where it is; here it is only put there and
 * posed, as the horse under a rider is (actor_ride.inc.h). It is the player: nobody finds it among the actors (osk_actors_list,
 * osk_actors_pick), nothing pushes it. Its clips (werewolf.osk) are read while the player changes and dropped with the form. */
static struct { u32 ref; OskBeastPose pose; } s_beast;

static int is_beast(const Actor *a) { return s_beast.ref && a->ref_id == s_beast.ref; }
void osk_actors_beast(u32 ref) {
    s_beast.ref = ref;
    s_beast.pose.n = 0;
    if (ref) return;
    for (u32 i = 0; i < G.set_count; i++) { /* the clips go */
        AnimSet *S = &G.sets[i];
        for (int c = 0; S->beast && c < OSK_BEAST_CLIPS; c++) lazy_drop(&S->beast[c]);
    }
}

static int beast_keys(AnimSet *S) {
    if (S->beast || !S->desc || !S->desc->skeleton || !strstr(S->desc->skeleton, "actors/werewolfbeast/")) return S->beast != NULL;
    S->beast = (FurnClip *)calloc(OSK_BEAST_CLIPS, sizeof *S->beast);
    if (!S->beast) return 0;
    track((ptrdiff_t)(OSK_BEAST_CLIPS * sizeof *S->beast));
    for (u32 c = 0; c < OSK_BEAST_CLIPS; c++) {
        char path[128];
        snprintf(path, sizeof path, "meshes/actors/werewolfbeast/animations/%s.hkx", osk_beast_clip_name[c]);
        const u64 key = osk_path_key(path);
        if (osk_assets_find(key, NULL)) S->beast[c].key = key;
    }
    return 1;
}
/* A few reads a frame; 1 when every clip there is can be played. */
static int beast_load(AnimSet *S) {
    if (!beast_keys(S)) return 1;
    int left = 0, asked = 0;
    for (u32 c = 0; c < OSK_BEAST_CLIPS; c++) {
        FurnClip *fc = &S->beast[c];
        if (!fc->key || fc->ok || fc->pend_state == FP_FAILED) continue;
        if (fc->pend_state == FP_NONE && asked++ >= 4) { left++; continue; }
        if (!lazy_clip(S, fc) && fc->pend_state != FP_FAILED) left++;
    }
    S->unused_t = 0.f;
    return !left;
}
int osk_actors_beast_load(void) {
    const u64 key = osk_path_key("meshes/actors/werewolfbeast/character assets/skeleton.hkx");
    const int set = set_for(key, 0);
    if (set < 0 || !G.sets[set].ok) { set_want(key); return 0; }
    return beast_load(&G.sets[set]);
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
            if (l->upper != pass || !fc->ok || l->w <= 0.f || (pass && sum <= 0.f)) continue;
            OskAnimPose *to = sum > 0.f ? pb : pa;
            osk_anim_pose_bind(&S->skel, to);
            pose_sample(a, S, &fc->clip, osk_anim_time(&fc->clip, l->t, osk_beast_loops(l->clip)), to);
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
