/* The horse the player rides (directive kind 4). Included by actor.c.
 * engine/game/mount.c moves it and says which clips it plays (OskRidePose, the same as the rider's); here it is only put there
 * and posed. The clips are those of horses.osk beside the walk and run every horse has, read when somebody is about to get on. */
static struct { u32 ref; OskRidePose pose; } s_ride;

static int ride_keys(AnimSet *S) {
    const char *sk = S->desc ? S->desc->skeleton : NULL;
    if (S->ride || !sk || !strstr(sk, "actors/horse/")) return S->ride != NULL;
    S->ride = (FurnClip *)calloc(OSK_RIDE_CLIPS, sizeof *S->ride);
    if (!S->ride) return 0;
    track((ptrdiff_t)(OSK_RIDE_CLIPS * sizeof *S->ride));
    for (u32 c = 0; c < OSK_RIDE_CLIPS; c++) {
        char path[128];
        snprintf(path, sizeof path, "meshes/actors/horse/animations/%s.hkx", osk_ride_clip_name[c]);
        const u64 key = osk_path_key(path);
        if (osk_assets_find(key, NULL)) S->ride[c].key = key;
    }
    return 1;
}
/* A few reads a frame; 1 when every clip there is can be played. */
static int ride_load(AnimSet *S) {
    if (!ride_keys(S)) return 1;
    int left = 0, asked = 0;
    for (u32 c = 0; c < OSK_RIDE_CLIPS; c++) {
        FurnClip *fc = &S->ride[(c + OSK_RIDE_MOUNT) % OSK_RIDE_CLIPS]; /* getting on comes first */
        if (!fc->key || fc->ok || fc->pend_state == FP_FAILED) continue;
        if (fc->pend_state == FP_NONE && asked++ >= 4) { left++; continue; }
        if (!lazy_clip(S, fc) && fc->pend_state != FP_FAILED) left++;
    }
    return !left;
}
int osk_actors_ride_load(u32 ref) {
    Actor *a = find_actor(ref);
    return a && a->active && G.sets[a->set].ok ? ride_load(&G.sets[a->set]) : 0;
}

static void ridden_step(Actor *a, f32 dt) {
    AnimSet *S = &G.sets[a->set];
    if (a->furn_state) furn_cancel(a);
    if (a->nav_ticket) { osk_nav_cancel(a->nav_ticket); a->nav_ticket = 0; }
    (void)(a->q_dir == 5 ? beast_load(S) : ride_load(S));
    const f32 dx = a->q_goal[0] - a->pos[0], dy = a->q_goal[1] - a->pos[1], d = sqrtf(dx * dx + dy * dy);
    memcpy(a->pos, a->q_goal, sizeof a->pos);
    memcpy(a->target, a->pos, sizeof a->target);
    a->heading = a->q_heading;
    if (dt > 1e-4f) a->speed += ((d < 250.f ? d / dt : 0.f) - a->speed) * (dt * 8.f < 1.f ? dt * 8.f : 1.f);
    if (a->speed < 1.f) a->speed = 0.f;
    a->combat = 0, a->combat_reach = 0.f;
    a->walk_w = a->run_w = a->turn_w = 0.f; /* (once off it, it stands) */
    a->t_idle = osk_anim_time(&S->clip[CLIP_IDLE], a->t_idle + dt, 1);
    a->mode = MODE_IDLE;
    a->path_n = a->path_wait = 0;
    a->hidden_t = a->blocked_t = a->fall_v = 0.f;
    a->swimming = 0, a->swim_w = 0.f;
    a->look_w = approach(a->look_w, 0.f, dt * 4.f);
    a->on_terrain = !a->q_still; /* (q_still: it is off the ground or swims, its feet look for none) */
}

/* What it plays, into pa; 0 while not even one of its clips is there. */
static int ride_pose(const Actor *a, const AnimSet *S, OskAnimPose *pa, OskAnimPose *pb) {
    f32 sum = 0.f;
    if (s_ride.ref != a->ref_id || !S->ride) return 0;
    for (u32 i = 0; i < s_ride.pose.n; i++) {
        const OskRideLayer *l = &s_ride.pose.l[i];
        const FurnClip *fc = &S->ride[l->clip];
        if (!fc->ok || l->w <= 0.f) continue;
        OskAnimPose *to = sum > 0.f ? pb : pa;
        osk_anim_pose_bind(&S->skel, to);
        pose_sample(a, S, &fc->clip, osk_anim_time(&fc->clip, l->t, osk_ride_loops(l->clip)), to);
        sum += l->w;
        if (to == pb) osk_anim_blend(pa, pa, pb, l->w / sum, S->skel.bone_count);
    }
    return sum > 0.f;
}

/* A dragon's: "NPC Saddlebone" hangs on its neck (Dragonborn's actors/dragon/character assets/skeleton.nif; its animation skeleton has
 * none, so neither have our clips). */
static const f32 k_dragon_saddle[12] = {0.0099f, 0.9972f, -0.0735f, 36.634f, -0.0081f, -0.0735f, -0.9973f, -38.888f, -0.9999f, 0.0105f, 0.0073f, -2.33f};

/* The saddle as drawn this frame, where the horse stands and the way it faces taken off (rows x y z: right, ahead, up). */
int osk_actors_saddle(u32 ref, f32 out[12]) {
    const Actor *a = find_actor(ref);
    if (!a || !a->active || !a->model_valid) return 0;
    AnimSet *S = &G.sets[a->set];
    if (!S->saddle_bone) {
        int b = osk_anim_skeleton_find(&S->skel, osk_anim_name_hash("SaddleBone"));
        if (b < 0 && S->set_flags & OSK_ASET_DRAGON) b = osk_anim_skeleton_find(&S->skel, osk_anim_name_hash("NPC Neck4"));
        S->saddle_bone = (s16)(b < 0 ? -1 : b);
    }
    if (S->saddle_bone < 0) return 0;
    f32 on[12];
    if (S->set_flags & OSK_ASET_DRAGON) mat34_mul(a->model[S->saddle_bone], k_dragon_saddle, on);
    const f32 *m = S->set_flags & OSK_ASET_DRAGON ? on : a->model[S->saddle_bone], c = cosf(a->lean[0]), s = sinf(a->lean[0]);
    for (int k = 0; k < 4; k++) {
        const f32 z = k == 3 ? a->scale : 1.f;
        out[k] = z * m[k];
        out[4 + k] = z * (c * m[4 + k] - s * m[8 + k]);
        out[8 + k] = z * (s * m[4 + k] + c * m[8 + k]);
    }
    return 1;
}
