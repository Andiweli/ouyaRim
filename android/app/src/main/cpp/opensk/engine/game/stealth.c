#include "game/stealth.h"

#include "game/num.h"
#include "game/rec_lookup.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define DEG (3.14159265f / 180.f)
static f32 st_clamp(f32 v, f32 lo, f32 hi) { return osk_f32_in(v, lo, hi); }
static f32 pos_or_0(f32 v) { return v > 0.f ? v : 0.f; }

/* Skyrim.esm's and Update.esm's values, TESV.exe's where they have none */
#define F(field) offsetof(OskStealthGmst, field)
static const struct { const char *name; size_t at; f32 def; } k_gmst[] = {
    {"fSneakBaseValue", F(base_value), -15.f}, {"fSneakSkillMult", F(skill_mult), 0.5f},
    {"fSneakMaxDistance", F(max_distance), 2500.f}, {"fSneakExteriorDistanceMult", F(exterior_dist_mult), 2.1f},
    {"fSneakFlyingDistanceMult", F(flying_dist_mult), 3.f}, {"fSneakDistanceAttenuationExponent", F(dist_exp), 2.f},
    {"fPlayerDetectionSneakBase", F(player_base), 10.f}, {"fPlayerDetectionSneakMult", F(player_mult), 0.4f},
    {"fSneakPerceptionSkillMin", F(perception_min), 0.f}, {"fSneakPerceptionSkillMax", F(perception_max), 100.f},
    {"fSneakAlertMod", F(alert_mod), 0.f}, {"fSneakSleepMod", F(sleep_mod), 0.f}, {"fSneakCombatMod", F(combat_mod), -0.4f},
    {"fSneakSleepBonus", F(sleep_bonus), 0.f}, {"fSneakSoundsMult", F(sounds_mult), 1.f}, {"fSneakSoundLosMult", F(sound_los_mult), 0.3f},
    {"fSneakActionMult", F(action_mult), 2.f}, {"fSneakRunningMult", F(running_mult), 2.f},
    {"fSneakEquippedWeightBase", F(weight_base), 12.f}, {"fSneakEquippedWeightMult", F(weight_mult), 0.5f},
    {"fSneakLightMult", F(light_mult), 0.33f}, {"fSneakLightExteriorMult", F(light_exterior_mult), 0.5f},
    {"fDetectionSneakLightMod", F(light_mod), 15.f}, {"fSneakLightMoveMult", F(light_move_mult), 0.01f},
    {"fSneakLightRunMult", F(light_run_mult), 0.2f}, {"iLightLevelMax", F(light_max), 300.f},
    {"iLightLevelInteriorMod", F(light_interior_mod), 25.f}, {"iLightLevelExteriorMod", F(light_exterior_mod), 0.f},
    {"fDetectionNightEyeBonus", F(night_eye), 3.f}, {"fSneakDetectionSizeSmall", F(size[0]), 0.5f},
    {"fSneakDetectionSizeNormal", F(size[1]), 1.f}, {"fSneakDetectionSizeLarge", F(size[2]), 1.5f},
    {"fSneakDetectionSizeVeryLarge", F(size[3]), 2.f}, {"fDetectionLargeActorSizeMult", F(size_mult), 1.f},
    {"fDetectionViewCone", F(view_cone), 190.f}, {"fDetectionLOSDistanceAngle", F(los_angle), 60.f},
    {"fDetectionLOSDistanceMultExterior", F(los_exterior), 0.5f}, {"fDetectionLOSDistanceMultInterior", F(los_interior), 0.75f},
    {"iSoundLevelLoud", F(sound_level[0]), 100.f}, {"iSoundLevelNormal", F(sound_level[1]), 50.f},
    {"iSoundLevelSilent", F(sound_level[2]), 10.f}, {"iSoundLevelVeryLoud", F(sound_level[3]), 200.f},
    {"fDetectionActionTimer", F(action_s), 1.2f}, {"fDetectionUpdateTimeMin", F(update_min), 1.f},
    {"fDetectionUpdateTimeMax", F(update_max), 2.f}, {"fCombatStealthPointMax", F(points), 100.f},
    {"fCombatStealthPointDrainMult", F(drain), 3.f}, {"fCombatStealthPointRegenMult", F(regen_mult), 0.2f},
    {"fCombatStealthPointRegenMin", F(regen_min), 5.f}, {"fCombatStealthPointRegenLostWaitTime", F(regen_wait), 10.f},
    {"fCombatStealthPointAttackedMaxValue", F(struck_points), 50.f}, {"fCombatStealthPointRegenAttackedWaitTime", F(struck_wait), 15.f},
    {"fCombatStealthPointDetectedEventMaxValue", F(event_points), 75.f}, {"fCombatStealthPointRegenDetectedEventWaitTime", F(event_wait), 10.f},
    {"fDetectionEventExpireTime", F(event_s), 5.f}, {"fDetectEventSneakDistanceVeryLoud", F(event_loud), 3072.f},
    {"iDetectEventLightLevelInterior", F(event_light[0]), 225.f}, {"iDetectEventLightLevelExterior", F(event_light[1]), 75.f},
    {"iCombatStealthPointSneakDetectionThreshold", F(found_sneaking), 70.f},
    {"iCombatStealthPointDetectionThreshold", F(found), 25.f},
};
#undef F
#define GMSTS (sizeof k_gmst / sizeof k_gmst[0])

void osk_stealth_gmst_defaults(OskStealthGmst *g) {
    if (!g) return;
    memset(g, 0, sizeof *g);
    for (u32 i = 0; i < GMSTS; i++) *(f32 *)((u8 *)g + k_gmst[i].at) = k_gmst[i].def;
}
const char *osk_stealth_gmst_name(u32 i) { return i < GMSTS ? k_gmst[i].name : NULL; }
int osk_stealth_gmst_set(OskStealthGmst *g, const char *name, f32 value) {
    for (u32 i = 0; g && name && isfinite(value) && i < GMSTS; i++)
        if (!strcmp(name, k_gmst[i].name)) { *(f32 *)((u8 *)g + k_gmst[i].at) = value; return 1; }
    return 0;
}

/* ---- the score */
f32 osk_stealth_range(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w) { /* 0x598910 */
    return g->max_distance * (h->exterior ? g->exterior_dist_mult : 1.f) * (h->flying || w->flying ? g->flying_dist_mult : 1.f);
}

int osk_stealth_line(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w, OskStealthLosFn fn, void *user, int *view) {
    const f32 dx = h->pos[0] - w->pos[0], dy = h->pos[1] - w->pos[1], dz = h->pos[2] - w->pos[2];
    const f32 flat = sqrtf(dx * dx + dy * dy), dist = sqrtf(dx * dx + dy * dy + dz * dz);
    f32 reach = osk_stealth_range(g, h, w), angle = 0.f;
    *view = 0;
    if (flat > 1.f) angle = acosf(st_clamp((sinf(w->heading) * dx + cosf(w->heading) * dy) / flat, -1.f, 1.f)) / DEG;
    if (angle > g->los_angle) /* what is off to the side or behind is made out from nearer only */
        reach *= 1.f + (angle - g->los_angle) / (180.f - g->los_angle) * ((h->exterior ? g->los_exterior : g->los_interior) - 1.f);
    if (!(dist < reach)) return 0;
    if (fn) { /* the head, then the middle */
        const int known = w->eye[0] != 0.f || w->eye[1] != 0.f || w->eye[2] != 0.f;
        const f32 eye[3] = {known ? w->eye[0] : w->pos[0], known ? w->eye[1] : w->pos[1], known ? w->eye[2] : w->pos[2] + 110.f}, head = h->eye_z > 0.f ? h->eye_z : 80.f;
        const f32 to[2][3] = {{h->pos[0], h->pos[1], h->pos[2] + head}, {h->pos[0], h->pos[1], h->pos[2] + 0.55f * head}};
        if (!fn(user, eye, to[0]) && !fn(user, eye, to[1])) return 0;
    }
    *view = angle < g->view_cone * 0.5f;
    return 1;
}

f32 osk_stealth_score(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w, f32 dist, int line, int view, f32 parts[3]) { /* 0x598970 */
    const f32 range = osk_stealth_range(g, h, w), near = (range - dist) / range;
    if (parts) parts[0] = parts[1] = parts[2] = 0.f;
    if (!(near > 0.f)) return OSK_STEALTH_FAR;
    const f32 fall = powf(near, g->dist_exp);
    int moving = h->moving || h->running, running = h->running;
    if (h->perks && osk_perk_value1(h->perks, OSK_EP_IGNORE_RUNNING_DURING_DETECTION, 0.f) != 0.f) {
        running = 0;
        if (h->sneaking) moving = 0;
    }
    /* heard */
    const f32 steps = moving ? pos_or_0(h->noise) * (g->weight_base + g->weight_mult * h->weight) * (running ? g->running_mult : 1.f) : 0.f;
    const f32 noise = pos_or_0(g->sounds_mult * fall * (line ? 1.f : g->sound_los_mult) * (g->action_mult * h->action + steps) *
                               (1.f + (w->sleeping ? g->sleep_bonus : 0.f)));
    /* seen: in the light, on the move, by eyes that are open */
    f32 light = h->light * (w->night_eye ? g->night_eye : 1.f), shows = 1.f + (moving ? g->light_move_mult : 0.f) + (running ? g->light_run_mult : 0.f);
    light = st_clamp(light - (h->exterior ? g->light_exterior_mod : fminf(h->ambient, g->light_interior_mod)), 0.f, g->light_max);
    if (h->perks) {
        light = osk_perk_value2(h->perks, OSK_EP_MOD_DETECTION_LIGHT, w->ref, light);
        shows = osk_perk_value2(h->perks, OSK_EP_MOD_DETECTION_MOVEMENT, w->ref, shows);
    }
    const f32 eyes = !view || h->invisible || w->sleeping ? 0.f : (100.f - w->blindness) * 0.01f;
    const f32 seen = pos_or_0((light * (h->exterior ? g->light_exterior_mult : g->light_mult) + g->light_mod) * eyes *
                              g->size[h->size < 4 ? h->size : 3] * g->size_mult * shows * fall);
    /* one's skill against the other's */
    const f32 skill = w->player ? g->player_mult * w->skill + g->player_base : w->skill;
    f32 hide = h->player ? g->player_mult * h->skill + g->player_base : h->skill;
    if (h->perks) hide = osk_perk_value2(h->perks, OSK_EP_MODIFY_DETECTION_SNEAK_SKILL, w->ref, hide);
    const f32 state = 1.f + (w->alert ? g->alert_mod : 0.f) + (w->sleeping ? g->sleep_mod : 0.f) + (w->other_fight ? g->combat_mod : 0.f);
    const f32 match = ((g->perception_min + skill * 0.01f * (g->perception_max - g->perception_min)) * state * fall - (h->sneaking ? hide : 0.f)) * g->skill_mult;
    if (parts) parts[0] = noise, parts[1] = seen, parts[2] = match;
    const f32 sum = g->base_value + noise + seen + match;
    if (!isfinite(sum)) return OSK_STEALTH_FAR;
    return sum > 0.f && sum < 1.f ? 1.f : truncf(sum);
}
f32 osk_stealth_event_score(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w, f32 level, f32 dist, int line, int view) { /* 0x5985d0 */
    const f32 range = (level < g->sound_level[3] ? g->max_distance : g->event_loud) * (h->exterior ? g->exterior_dist_mult : 1.f), near = (range - dist) / range;
    if (!(near > 0.f)) return OSK_STEALTH_FAR;
    const f32 fall = powf(near, g->dist_exp), light = g->event_light[h->exterior ? 1 : 0] * (h->exterior ? g->light_exterior_mult : g->light_mult) + g->light_mod;
    const f32 heard = pos_or_0(g->sounds_mult * fall * (line ? 1.f : g->sound_los_mult) * g->action_mult * level), seen = view && !w->sleeping ? pos_or_0(fall * light) : 0.f;
    const f32 sum = g->base_value + heard + seen;
    return isfinite(sum) ? sum : OSK_STEALTH_FAR;
}

f32 osk_stealth_light(const f32 pos[3], const f32 ambient[3], const f32 sun[3], const f32 *lamps, u32 stride, u32 count) {
    f32 sum = 0.f;
    if (ambient) sum += ambient[0] + ambient[1] + ambient[2];
    if (sun) sum += sun[0] + sun[1] + sun[2];
    for (u32 i = 0; lamps && i < count; i++, lamps += stride) { /* 0xcc55c0 */
        const f32 dx = pos[0] - lamps[0], dy = pos[1] - lamps[1], dz = pos[2] - lamps[2], r2 = lamps[3] * lamps[3];
        const f32 d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < r2) sum += (lamps[4] + lamps[5] + lamps[6]) * (1.f - d2 / r2);
    }
    return isfinite(sum) ? pos_or_0(sum) * (100.f / 3.f) : 0.f;
}

/* ---- what each watcher knows */
void osk_detection_init(OskDetection *t) {
    memset(t, 0, sizeof *t);
    osk_stealth_gmst_defaults(&t->gmst);
    t->rnd = 0x2545F491u;
}
void osk_detection_begin(OskDetection *t) { t->stamp++; }
void osk_detection_end(OskDetection *t) {
    for (u32 i = 0; i < OSK_DETECT_MAX; i++) if (t->e[i].stamp != t->stamp) t->e[i].ref = 0;
}
const OskDetected *osk_detection_of(const OskDetection *t, u32 ref) {
    for (u32 i = 0; ref && i < OSK_DETECT_MAX; i++) if (t->e[i].ref == ref) return &t->e[i];
    return NULL;
}
OskDetected *osk_detection_step(OskDetection *t, u32 ref, int foe, int sneaking, f32 dt) { /* 0x7b4330 */
    const OskStealthGmst *g = &t->gmst;
    OskDetected *d = (OskDetected *)osk_detection_of(t, ref);
    if (!ref) return NULL;
    for (u32 i = 0; !d && i < OSK_DETECT_MAX; i++)
        if (!t->e[i].ref) {
            d = &t->e[i];
            memset(d, 0, sizeof *d);
            d->ref = ref, d->score = OSK_STEALTH_FAR, d->points = g->points - 1.f; /* 0x7b5000 */
        }
    if (!d) return NULL;
    d->stamp = t->stamp, d->foe = (u8)(foe != 0);
    if (!(dt > 0.f)) dt = 0.f;
    d->next_s = d->next_s > dt ? d->next_s - dt : 0.f;
    if (!foe) d->points = g->points - 1.f, d->wait_s = 0.f;
    else if (d->score > 0.f) {
        d->points = d->score > (sneaking ? g->found_sneaking : g->found) ? 0.f : pos_or_0(d->points - d->score * g->drain * dt);
        d->wait_s = g->regen_wait;
    } else if (d->points < g->points) {
        d->wait_s -= dt;
        if (d->wait_s <= 0.f) d->points = fminf(g->points, d->points + fmaxf(g->regen_mult * -d->score, g->regen_min) * dt), d->wait_s = 0.f;
    }
    return d;
}
void osk_detection_set(OskDetection *t, OskDetected *d, f32 score, int sneaking) {
    t->rnd = t->rnd * 1664525u + 1013904223u;
    d->score = isfinite(score) ? score : OSK_STEALTH_FAR;
    d->next_s = t->gmst.update_min + (t->gmst.update_max - t->gmst.update_min) * (f32)(t->rnd >> 16) / 65535.f;
    if (d->foe && d->score > (sneaking ? t->gmst.found_sneaking : t->gmst.found)) d->points = 0.f; /* 0x7b7960 */
}
void osk_detection_struck(OskDetection *t, u32 ref) { /* 0x7b7f50 */
    OskDetected *d = (OskDetected *)osk_detection_of(t, ref);
    if (d) d->foe = 1, d->points = fminf(d->points, t->gmst.struck_points), d->wait_s = t->gmst.struck_wait;
}
void osk_detection_heard(OskDetection *t, OskDetected *d) {
    if (d && d->foe) d->points = fminf(d->points, t->gmst.event_points), d->wait_s = t->gmst.event_wait;
}
int osk_detected_knows(const OskDetected *d) { return d && d->score > 0.f && (!d->foe || d->points <= 0.f); }
int osk_detected_foe_knows(const OskDetected *d) { return d && d->foe && osk_detected_knows(d); }
f32 osk_detection_eye(const OskDetection *t) { /* 0x739db0 */
    f32 eye = 0.f;
    for (u32 i = 0; i < OSK_DETECT_MAX; i++) {
        const OskDetected *d = &t->e[i];
        if (!d->ref) continue;
        const f32 v = d->foe ? 1.f - (d->points + 1.f) / t->gmst.points : d->score > 0.f ? 1.f : 0.f;
        if (v > eye) eye = v;
    }
    return eye > 0.985f ? 1.f : eye; /* (the 1 a fight starts without) */
}

/* ---- sneak attacks */
f32 osk_stealth_sneak_attack_mult(u32 weapon_anim, int is_arrow) {
    /* by WEAP animation type; Skyrim.esm's values, or the exe's where it has none (bow, crossbow, staff) */
    static const struct { const char *name; f32 def; } k[10] = {
        {"fCombatSneakHandMult", 2.f}, {"fCombatSneak1HSwordMult", 3.f}, {"fCombatSneak1HDaggerMult", 3.f}, {"fCombatSneak1HAxeMult", 3.f},
        {"fCombatSneak1HMaceMult", 3.f}, {"fCombatSneak2HSwordMult", 2.f}, {"fCombatSneak2HAxeMult", 2.f}, {"fCombatSneakBowMult", 2.f},
        {"fCombatSneakStaffMult", 1.f}, {"fCombatSneakCrossbowMult", 2.f}};
    static OskRecGmstCache c[10];
    const u32 a = is_arrow && weapon_anim != 9 ? 7u : weapon_anim < 10 ? weapon_anim : 0u;
    return osk_rec_gmst_f32_cached(&c[a], k[a].name, k[a].def);
}
f32 osk_stealth_sneak_attack_mult_perks(const OskPerkOwner *attacker, u32 weapon_form, u32 target_ref, u32 weapon_anim,
                                        int is_arrow) {
    const f32 base = osk_stealth_sneak_attack_mult(weapon_anim, is_arrow);
    return attacker ? osk_perk_value3(attacker, OSK_EP_MODIFY_SNEAK_ATTACK_MULT, weapon_form, target_ref, base) : base;
}

const char *osk_stealth_label(f32 eye, const char *before) { return eye <= 0.01f ? "[HIDDEN]" : eye >= 0.99f ? "[DETECTED]" : before ? before : ""; }
