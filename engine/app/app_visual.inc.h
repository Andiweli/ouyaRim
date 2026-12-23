/* Visual effects on bodies (VisualEffect.Play, RFCT), part of app.c: an art object on a bone of somebody, turned to somebody
 * else when the record says so (the streams from a dying dragon to the player and back), with the effect shader of the record.
 * What scripts have started is in the quest state and its save; here is what of it is near enough to be drawn. */
#define VISUAL_MAX 24u
#define VISUAL_FAR 6000.f
typedef struct Visual {
    u32 ref, rfct; /* 0 = free */
    u32 target;
    const OskRecRfct *rec;
    u64 model;
    u32 node;
    OskArtId art;
    f32 left;      /* seconds, < 0 until stopped */
    u8 asked;
} Visual;
static struct { Visual e[VISUAL_MAX]; u32 live; f32 look_in; OskRecLookup arto; u8 arto_open; } s_visual;

static void visual_free(Visual *v) {
    if (v->art) osk_art_stop(v->art);
    memset(v, 0, sizeof *v);
    s_visual.live--;
}
static void visual_reset(void) {
    for (u32 i = 0; i < VISUAL_MAX; i++) if (s_visual.e[i].rfct) visual_free(&s_visual.e[i]);
    s_visual.look_in = 0.f;
}
static u64 visual_model(u32 arto) {
    OskRecArto a;
    if (!s_visual.arto_open) s_visual.arto_open = 1, osk_rec_lookup_open(&s_visual.arto, OSK_FOURCC('A', 'R', 'T', 'O'));
    return arto && osk_rec_lookup_row(&s_visual.arto, arto, &a, sizeof a) ? a.model_key : 0;
}
/* The middle of somebody (or of a thing): what an effect turns to. */
static int visual_middle(u32 ref, f32 at[3]) {
    OskActorState s;
    if (ref == 0x14u) {
        memcpy(at, A.player.pos, 12), at[2] += 64.f;
        return 1;
    }
    if (osk_actors_get_loaded(ref, &s)) {
        memcpy(at, s.pos, 12), at[2] += 0.5f * (s.cap_height > 1.f ? s.cap_height : 128.f);
        return 1;
    }
    OskQuestSys *qs = osk_quest_app_sys();
    return qs && osk_quest_ref_position(qs, ref, at, NULL, NULL);
}
/* Where it hangs this frame. 0 = its body is not here. */
static int visual_place(const Visual *v, f32 m[12]) {
    int there = v->ref == 0x14u ? osk_body_node_xform(v->node, m) : osk_actors_node_xform(v->ref, v->node, m) || osk_actors_node_xform(v->ref, 0, m);
    if (!there) {
        f32 p[3];
        OskQuestSys *qs = osk_quest_app_sys();
        if (v->ref == 0x14u) memcpy(p, A.player.pos, 12);
        else if (osk_actors_position(v->ref, p, NULL) || !qs || !osk_quest_ref_position(qs, v->ref, p, NULL, NULL)) return 0;
        const f32 a = v->ref == 0x14u ? A.player.heading : 0.f, c = cosf(a), s = sinf(a);
        const f32 turned[12] = {c, s, 0.f, p[0], -s, c, 0.f, p[1], 0.f, 0.f, 1.f, p[2] + (v->ref == 0x14u && v->node ? 90.f : 0.f)};
        memcpy(m, turned, sizeof turned);
    }
    f32 to[3], l = 0.f;
    if (!(v->rec->flags & OSK_RFCT_F_ROTATE_TO_TARGET) || !v->target || !visual_middle(v->target, to)) return 1;
    const f32 at[3] = {m[3], m[7], m[11]};
    f32 own[3];
    if (!visual_middle(v->ref, own)) memcpy(own, at, sizeof own);
    for (int k = 0; k < 3; k++) to[k] -= own[k], l += to[k] * to[k]; /* (from middle to middle, wherever it hangs) */
    if (l < 1.f) return 1;
    for (int k = 0; k < 3; k++) to[k] /= sqrtf(l);
    osk_art_frame_at(m, at, to, 2);
    return 1;
}
static void visual_want(u32 ref, u32 rfct, u32 target, f32 left) {
    Visual *slot = NULL;
    for (u32 i = 0; i < VISUAL_MAX; i++) {
        Visual *v = &s_visual.e[i];
        if (!v->rfct) { if (!slot) slot = v; continue; }
        if (v->ref != ref || v->rfct != rfct) continue;
        v->asked = 1, v->left = left, v->target = target;
        return;
    }
    const OskRecRfct *r = slot ? osk_rec_rfct(rfct) : NULL;
    if (!r || r->flags & OSK_RFCT_F_ATTACH_TO_CAMERA) return;
    const u64 model = visual_model(r->art);
    const u32 node = model ? osk_body_clips_node(model) : 0;
    const int draws = node != OSK_BODYFX_NODE_NONE && osk_art_has(model);
    if (!draws && !r->shader) return;
    memset(slot, 0, sizeof *slot);
    slot->ref = ref, slot->rfct = rfct, slot->target = target, slot->rec = r, slot->left = left, slot->asked = 1;
    if (draws) slot->model = model, slot->node = node;
    s_visual.live++;
    OSK_LOGI("app: %08x has visual effect %08x%s", (unsigned)ref, (unsigned)rfct, draws ? "" : " (its shader only)");
}
/* Each frame, before the art moves on. */
static void visual_step(f32 dt) {
    OskQuestSys *qs = osk_quest_app_sys();
    if (qs && (s_visual.look_in -= dt) <= 0.f) {
        u32 ref[64], rfct[64], target[64];
        f32 left[64], at[3];
        const u32 n = osk_quest_visuals(qs, ref, rfct, target, left, 64);
        for (u32 i = 0; i < VISUAL_MAX; i++) s_visual.e[i].asked = 0;
        for (u32 i = 0; i < n; i++) {
            if (!visual_middle(ref[i], at)) continue;
            const f32 dx = at[0] - A.player.pos[0], dy = at[1] - A.player.pos[1];
            OskActorState as;
            if (dx * dx + dy * dy < VISUAL_FAR * VISUAL_FAR && (ref[i] == 0x14u || osk_actors_get_loaded(ref[i], &as) || !osk_actors_position(ref[i], at, NULL)))
                visual_want(ref[i], rfct[i], target[i], left[i]);
        }
        for (u32 i = 0; i < VISUAL_MAX; i++) if (s_visual.e[i].rfct && !s_visual.e[i].asked) visual_free(&s_visual.e[i]);
        s_visual.look_in = 0.4f;
    }
    for (u32 i = 0; s_visual.live && i < VISUAL_MAX; i++) {
        Visual *v = &s_visual.e[i];
        if (!v->rfct) continue;
        if (v->left >= 0.f && (v->left -= dt) <= 0.f) { visual_free(v); continue; }
        if (v->rec->shader) worn_want(v->ref, v->rec->shader, OSK_LAYER_BODY, 0.f, 0.f);
        f32 m[12];
        if (!v->model || !visual_place(v, m)) continue;
        if (v->art) { osk_art_move(v->art, m); continue; }
        static const char *const seq[] = {"SpecialIdle_HitEffect", "PlayAnim", "AutoPlay"}; /* what the game starts such a model with */
        v->art = osk_art_start(v->model, m, 0.f, NULL);
        for (u32 k = 0; v->art && k < OSK_ARRAY_COUNT(seq); k++)
            if (osk_particles_fx_has_clip(v->model, (u32)osk_path_key(seq[k]))) { osk_art_sequence(v->art, (u32)osk_path_key(seq[k])); break; }
    }
}
