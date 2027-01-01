/* Part of actor.c. Steps to every side: who circles, or gives ground, keeps his eyes on whom he fights and steps sideways or
 * back, with the walks his behaviour graph has for that. A kind without one to the side turns and walks; without any it stays. */
enum { GS_LONG = 0, GS_LONGS, GS_SHORT, GS_LETTER, GS_BACK, GS_COUNT };
static const char *const kGaitWay[GS_COUNT][8] = { /* forward, then clockwise */
    {"forward", "forwardright", "right", "backwardright", "backward", "backwardleft", "left", "forwardleft"},
    {"forward", "forwardright", "right", "backwardsright", "backwards", "backwardsleft", "left", "forwardleft"},
    {"forward", "forwardr", "right", "backr", "back", "backl", "left", "forwardl"},
    {NULL, NULL, "r", NULL, "b", NULL, "l", NULL},
    {"forward", "forwardright", "right", "backright", "back", "backleft", "left", "forwardleft"},
};
/* by skeleton folder and what is in hand (AK_*, -1 whatever); ways NULL: right, back and left by name */
static const struct { const char *dir; s8 arm, way; const char *pre, *post, *side[3]; } kGaits[] = {
    {"character", AK_2H, GS_LONG, "2hm_walk", "", {0}}, {"character", AK_BOW, GS_LONG, "bow_walk", "", {0}},
    {"character", AK_XBOW, GS_LONG, "dlc01/crossbow_walk", "", {0}},
    {"character", -1, GS_LONG, "1hm_walk", "", {0}},
    {"draugr", AK_1H, GS_LONG, "1hm", "", {0}}, {"draugr", AK_2H, GS_LONG, "2hm", "", {0}}, {"draugr", AK_BOW, GS_LONG, "bow", "", {0}},
    {"draugr", -1, GS_LONG, "_h2h", "", {0}},
    {"falmer", AK_BOW, GS_LONGS, "bowwalk", "", {0}}, {"falmer", -1, GS_LONGS, "mtwalk", "", {0}},
    {"hagraven", -1, GS_LONGS, "walk", "", {0}}, {"giant", -1, GS_SHORT, "combatwalk", "", {0}}, {"troll", -1, GS_LONG, "mtwalk", "", {0}},
    {"spriggan", -1, GS_LONG, "walk", "combat", {0}}, {"werewolfbeast", -1, GS_LONG, "ww_walk", "", {0}},
    {"dwarvensteamcenturion", -1, GS_LONG, "mt", "", {0}}, {"dwarvenspherecenturion", -1, GS_LONG, "combat_", "", {0}},
    {"dragonpriest", -1, GS_LETTER, "mt_walk_", "", {0}}, {"atronachfrost", -1, GS_LETTER, "walk", "", {0}},
    {"wisp", -1, GS_LETTER, "combat_walk", "", {0}},
    {"mudcrab", -1, -1, "", "", {"right", "backward_walk", "left"}}, {"dwarvenspider", -1, -1, "", "", {"right", "backward_walk", "left"}},
    {"chaurus", -1, -1, "", "", {"strafewright", "backwardwalk", "strafewleft"}},
    {"frostbitespider", -1, -1, "", "", {NULL, "backward_walk", NULL}},
    {"bear", -1, -1, "", "", {NULL, "walkbackward", NULL}}, {"canine", -1, -1, "", "", {NULL, "walkbackward", NULL}},
    {"skeever", -1, -1, "", "", {NULL, "walkbackward", NULL}}, {"sabrecat", -1, -1, "", "", {NULL, "walkbackward", NULL}},
    {"mammoth", -1, -1, "", "", {NULL, "walkbackward", NULL}}, {"horker", -1, -1, "", "", {NULL, "walkbackward", NULL}},
    {"goat", -1, -1, "", "", {NULL, "walkbackward", NULL}}, {"deer", -1, -1, "", "", {NULL, "walkbackward", NULL}},
    {"cow", -1, -1, "", "", {NULL, "walkbackward", NULL}}, {"atronachflame", -1, -1, "", "", {NULL, "walkbackward", NULL}},
    {"vampirelord", -1, GS_LONG, "mt_walk", "", {0}}, {"dlc01/vampirebrute", -1, GS_BACK, "walk", "", {0}},
    {"dlc01/chaurusflyer", -1, -1, "", "", {NULL, "runb", "runl"}},
    {"dlc02/benthiclurker", -1, GS_SHORT, "combatwalk", "", {0}}, {"dlc02/dwarvenballistacenturion", -1, GS_LONG, "combat_", "", {0}},
    {"dlc02/hmdaedra", -1, GS_LONG, "mt_", "", {0}},
    {"dlc02/riekling", AK_2H, GS_LETTER, "spear_walk", "", {0}}, {"dlc02/riekling", AK_BOW, GS_LETTER, "crossbow_walk", "", {0}},
    {"dlc02/riekling", -1, GS_LETTER, "mt_walk", "", {0}},
    {"dlc02/boarriekling", -1, -1, "", "", {NULL, "walkbackward", NULL}}, {"dlc02/scrib", -1, -1, "", "", {NULL, "walkbackward", NULL}},
};
typedef struct GaitSet { FurnClip c[8]; f32 speed[8]; u8 keys; } GaitSet;

static GaitSet *gait_set(AnimSet *S, int arm) {
    if (!S->gait) {
        if (!(S->gait = (GaitSet *)calloc(AK_COUNT, sizeof(GaitSet)))) return NULL;
        track((ptrdiff_t)(AK_COUNT * sizeof(GaitSet)));
    }
    GaitSet *g = &S->gait[arm];
    if (g->keys) return g;
    g->keys = 1;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kGaits); i++) {
        if (!set_of(S, kGaits[i].dir) || (kGaits[i].arm >= 0 && kGaits[i].arm != arm)) continue;
        for (int k = 0; k < 8; k++) {
            const char *way = kGaits[i].way >= 0 ? kGaitWay[kGaits[i].way][k] : k == 2 || k == 4 || k == 6 ? kGaits[i].side[k / 2 - 1] : NULL;
            char path[160];
            if (!way) continue;
            snprintf(path, sizeof path, "meshes/actors/%s/animations/%s%s%s.hkx", kGaits[i].dir, kGaits[i].pre, way, kGaits[i].post);
            const u64 key = osk_path_key(path);
            if (osk_assets_find(key, NULL)) g->c[k].key = key;
        }
        break;
    }
    return g;
}
static void gait_drop(AnimSet *S) {
    for (int a = 0; S->gait && a < AK_COUNT; a++)
        for (int k = 0; k < 8; k++) lazy_drop(&S->gait[a].c[k]);
}
static int gait_busy(const AnimSet *S) {
    for (int a = 0; S->gait && a < AK_COUNT; a++)
        for (int k = 0; k < 8; k++) if (S->gait[a].c[k].pend_state == FP_FLIGHT) return 1;
    return 0;
}
/* The clip for a way `rel` (radians clockwise from the way it faces): its number + 1; 0 it has none for that; -1 not read yet. */
static int gait_way(const Actor *a, AnimSet *S, f32 rel) {
    GaitSet *g = gait_set(S, a->arm_out ? a->arm_kind : AK_NONE);
    if (!g) return 0;
    int best = -1;
    f32 off = 0.96f; /* (55 degrees: no walking backwards to the side) */
    for (int k = 0; k < 8; k++) {
        if (!g->c[k].key || g->c[k].pend_state == FP_FAILED) continue;
        const f32 o = fabsf(wrap_pi(rel - (f32)k * 0.78539816f)) - (a->gait_was == k + 1 ? 0.15f : 0.f);
        if (o < off) off = o, best = k;
    }
    if (best < 0) return 0;
    if (!lazy_clip(S, &g->c[best])) return g->c[best].pend_state == FP_FAILED ? 0 : -1;
    if (!(g->speed[best] > 0.f)) {
        const FurnClip *c = &g->c[best];
        g->speed[best] = fmaxf(sqrtf(c->dpos[0] * c->dpos[0] + c->dpos[1] * c->dpos[1]) / fmaxf(c->clip.duration, 0.1f), 20.f);
    }
    return best + 1;
}
static const OskAnimClip *gait_clip(const Actor *a, const AnimSet *S) {
    return a->gait_on && S->gait && S->gait[a->gait_arm].c[a->gait_on - 1].ok ? &S->gait[a->gait_arm].c[a->gait_on - 1].clip : NULL;
}
/* One step along (ux, uy), its eyes on its target. 1 done, 0 something is in the way, -1 it has no clip for that. */
static int gait_go(Actor *a, AnimSet *S, const OskCollisionWorld *col, f32 ux, f32 uy, f32 dt) {
    cs_face(a, a->combat_target[0], a->combat_target[1], 5.f, dt);
    const int w = gait_way(a, S, wrap_pi(atan2f(ux, uy) - a->heading));
    if (!w) return -1;
    if (w < 0) { a->walk_w = approach(a->walk_w, 0.f, dt * 6.f); a->speed = 0.f; return 1; }
    a->gait_on = a->gait_was = (u8)w;
    a->gait_arm = a->arm_out ? a->arm_kind : AK_NONE;
    const GaitSet *g = &S->gait[a->gait_arm];
    a->walk_w = approach(a->walk_w, 1.f, dt * 4.f);
    a->run_w = approach(a->run_w, 0.f, dt * 4.f);
    a->phase += dt * speed_k(a) / fmaxf(g->c[w - 1].clip.duration, 0.1f);
    a->phase -= floorf(a->phase);
    a->t_walk = a->phase * S->clip[CLIP_WALK].duration;
    return cs_step(a, col, ux, uy, g->speed[w - 1] * a->walk_w * a->scale, dt);
}
