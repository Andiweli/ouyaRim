/* engine/magic (Agent M1): data-driven spells and shouts for the player. Pure C11 over engine/combat, no allocation,
 * no dependency on actor/gfx/audio: the app connects targets, world raycasts and sounds through OskMagicHooks, and
 * draws the visuals that engine/magic/magic_fx.h builds from this state.
 *
 * Model (docs/magic/README.md has sources and measurements):
 *  - OskMagicSpell / OskMagicShout are resolved from records.osk (SPEL, MGEF, PROJ, LIGH, SHOU, WOOP) by magic_data.c.
 *  - A spell sits in one hand (left or right; shouts in the voice slot). Holding the hand's button casts it:
 *      fire and forget: charge for SPIT charge time, release when charged -> cast (cost paid on release);
 *      concentration:   casts while held, cost drained per second, stops when magicka runs out.
 *  - Delivery: self (caster), aimed (by the MGEF's projectile: missile = travelling projectile, flame = short stream,
 *    beam = hitscan, cone = expanding wave), contact (treated as a short stream).
 *  - Effects (MGEF archetypes): value modifiers on health/magicka/stamina (detrimental = damage, reduced by the
 *    target's resistance; restore otherwise), dual value modifiers (second AV * weight), taper (lingering damage =
 *    magnitude * taper weight over taper duration: Skyrim's "burn"), Light (point light on the caster for the
 *    duration), Stagger (hit event with magnitude + push for the app). Others are skipped and counted. Effects whose
 *    MGEF carries conditions, or that the spell conditions (SPEL cond_mask), are skipped: in vanilla these are the
 *    perk-gated extras (Impact, Intense Flames, Disintegrate, Respite) and the slice has no perks.
 *  - Cost: SPIT base cost (CK-computed; the auto-calc formula osk_magic_effect_cost reproduces 216/300 stored costs) *
 *    (1 - (skill * fMagicCasterPCSkillCostBase) ^ fMagicPCSkillCostScale), GMSTs 0.0025 / 0.65 from Skyrim.esm.
 *  - Resistance: damage * (1 - min(resist, max)/100) * (1 - min(magic resist, max)/100), max = fPlayerMaxResistance
 *    [ENGINE 85, not in Skyrim.esm].
 *  - Shouts: voice slot, word level by hold time, SHOU recovery seconds per level as cooldown.
 * Budgets: fixed pools (OSK_MAGIC_MAX_*); one update is O(hands * targets + projectiles * targets + active effects). */
#ifndef OSK_MAGIC_H
#define OSK_MAGIC_H

#include "combat/combat.h"
#include <osk/records_magic.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_MAGIC_MAX_EFFECTS 4
#define OSK_MAGIC_MAX_ACTIVE 48
#define OSK_MAGIC_MAX_PROJ 16
#define OSK_MAGIC_MAX_TARGETS 64
#define OSK_MAGIC_WAVE_HITS 16

enum { OSK_MAGIC_HAND_LEFT = 0, OSK_MAGIC_HAND_RIGHT = 1, OSK_MAGIC_HANDS = 2 };
/* visual families (magic_fx palettes) */
enum { OSK_MAGIC_FX_NONE = 0, OSK_MAGIC_FX_FIRE, OSK_MAGIC_FX_FROST, OSK_MAGIC_FX_SHOCK, OSK_MAGIC_FX_HEAL,
       OSK_MAGIC_FX_LIGHT, OSK_MAGIC_FX_FORCE, OSK_MAGIC_FX_GENERIC, OSK_MAGIC_FX_COUNT };
/* resistances (Skyrim actor values 41 fire, 42 shock, 43 frost, 44 magic: the MGEF resist_av of the starter set) */
enum { OSK_MAGIC_RES_FIRE = 0, OSK_MAGIC_RES_SHOCK = 1, OSK_MAGIC_RES_FROST = 2, OSK_MAGIC_RES_MAGIC = 3, OSK_MAGIC_RES_COUNT = 4 };
#define OSK_AVI_HEALTH 24
#define OSK_AVI_MAGICKA 25
#define OSK_AVI_STAMINA 26
#define OSK_AVI_RESIST_FIRE 41
#define OSK_AVI_RESIST_MAGIC 44
#define OSK_AVI_ALTERATION 18
#define OSK_AVI_RESTORATION 22

typedef struct OskMagicGmst {
    f32 skill_cost_base;     /* fMagicCasterPCSkillCostBase 0.0025 */
    f32 skill_cost_scale;    /* fMagicPCSkillCostScale 0.65 */
    f32 max_resist;          /* fPlayerMaxResistance [ENGINE 85] */
    f32 knockback_time;      /* fKnockbackTime 0.3 */
    f32 light_forward, light_side, light_height; /* fMagicLightForwardOffset 13, SideOffset -28, HeightOffset -60 */
    f32 magicka_regen_delay; /* fDamagedMagickaRegenDelay 0.5 (regen pause while casting) */
    u32 loaded;
} OskMagicGmst;
void osk_magic_gmst_defaults(OskMagicGmst *g);
int osk_magic_gmst_set(OskMagicGmst *g, const char *name, f32 value); /* 1 if used */
u32 osk_magic_gmst_count(void);
const char *osk_magic_gmst_name(u32 i);

typedef struct OskMagicLightDef {
    u32 form;
    f32 radius;
    f32 rgb[3];              /* linear 0..1 * fade */
} OskMagicLightDef;

typedef struct OskMagicProjDef {
    u32 form;
    u16 flags, type;         /* OSK_PROJ_* */
    f32 speed, range, gravity, radius, cone_spread, impact_force;
    u32 sound;               /* in-flight SNDR */
    OskMagicLightDef light;
} OskMagicProjDef;

typedef struct OskMagicEffect {
    u32 mgef, flags;         /* OSK_MGEF_F_* */
    u8 archetype, cast_type, delivery, skipped; /* skipped: conditioned (perk-gated) */
    s16 av, second_av, resist_av, skill;
    f32 magnitude, duration;
    u32 area;
    f32 base_cost, second_av_weight, taper_weight, taper_duration;
    u32 assoc, projectile, casting_light;
    u32 sounds[OSK_MGEF_SND_COUNT];
} OskMagicEffect;

typedef struct OskMagicSpell {
    u32 form_id;
    char name[32];
    u8 type, cast_type, delivery, fx;
    u32 equip;               /* ETYP form (OSK_EQUP_*) */
    u32 flags;
    f32 charge_time;
    f32 base_cost;           /* SPIT cost (concentration: per second); formula when SPIT is 0 */
    s16 skill;               /* governing skill actor value of the first applied effect (-1 none) */
    u16 effect_count;
    OskMagicEffect effects[OSK_MAGIC_MAX_EFFECTS];
    OskMagicProjDef proj;    /* first applied effect's projectile (form 0: none) */
    OskMagicLightDef hand_light;   /* casting light of the first applied effect */
    OskMagicLightDef effect_light; /* Light archetype: the LIGH placed on the caster */
    u32 sounds[OSK_MGEF_SND_COUNT];
    /* issue #4: the game's own art for the first applied effect, osk_path_key of the models (0 none): casting art in the
     * hand, the projectile's model, the impact set's model, the explosion's model. `art` (set by the app when it can
     * draw them) turns magic_fx's stand-in glow off for this spell. */
    u64 art_hand, art_proj, art_impact, art_expl;
    u8 art;                  /* OSK_MAGIC_ART_* */
} OskMagicSpell;
enum { OSK_MAGIC_ART_ON = 0x1, OSK_MAGIC_ART_CHECKED = 0x80 };

typedef struct OskMagicShout {
    u32 form_id;
    char name[32];
    char words[3][16];
    f32 recovery[3];
    OskMagicSpell spells[3];
    u32 word_count;          /* levels with a spell */
} OskMagicShout;

/* ---- formulas ---- */
/* MGEF base cost * max(mag,1)^1.1 * max(dur/10,1)^1.1 (concentration: per second, duration ignored) */
f32 osk_magic_effect_cost(f32 base_cost, f32 magnitude, f32 duration, int concentration);
/* Effective cost at a skill level (0..100): base * (1 - (skill * cost_base) ^ cost_scale), never negative. */
f32 osk_magic_skill_cost(f32 base_cost, f32 skill, const OskMagicGmst *g);
f32 osk_magic_resist_mult(const f32 resist[OSK_MAGIC_RES_COUNT], s32 resist_av, const OskMagicGmst *g);
int osk_magic_resist_index(s32 actor_value); /* AV 41..44 -> OSK_MAGIC_RES_*, else -1 */

/* ---- hooks ---- */
typedef struct OskMagicTargetInfo {
    OskActorValues *av;      /* live values (modified in place) */
    f32 resist[OSK_MAGIC_RES_COUNT]; /* percent */
    u8 dead, essential, pad[2];
} OskMagicTargetInfo;

typedef struct OskMagicHitEvent {
    u32 spell, mgef;
    u8 archetype, killed, hostile, first; /* first: first contact of this cast / projectile with the target */
    f32 damage;              /* health removed this event (after resistance) */
    f32 restored;            /* health/magicka/stamina added (restore effects) */
    f32 magnitude;           /* stagger: MGEF magnitude */
    f32 push[3];             /* stagger: knockback velocity (units/s, horizontal) for knockback_time */
    f32 pos[3];              /* impact point */
} OskMagicHitEvent;

typedef struct OskMagicHooks {
    void *user;
    /* id 0 = the caster (player), else an actor ref. Returns 0 when the target is unknown. */
    int (*target)(void *user, u32 id, OskMagicTargetInfo *out);
    /* after effects were applied to `id` (hostility, stagger, death, push, log are the app's job) */
    void (*hit)(void *user, u32 id, const OskMagicHitEvent *e);
    /* static world: 1 when the segment from + dir * [0, len] hits; *t = distance */
    int (*raycast)(void *user, const f32 from[3], const f32 dir[3], f32 len, f32 *t);
    /* SNDR playback: returns a voice handle (0 none). loop: keep until stop. */
    u32 (*sound)(void *user, u32 sndr, const f32 pos[3], int loop);
    void (*sound_stop)(void *user, u32 voice);
    /* T-SKILLS (optional, appended): the player used a spell of skill `skill_av` (actor value 18..22) worth `base_xp`
     * (the spell's base cost: fire and forget on release, concentration per second while it casts). Shouts train
     * nothing. */
    void (*skill_use)(void *user, s16 skill_av, f32 base_xp);
    /* T-QUEST5 (optional, appended): the caster cast `spell` (fire and forget on release, concentration when it starts,
     * shouts: the SPEL of the shouted level) -> Papyrus OnSpellCast */
    void (*cast)(void *user, u32 spell);
    /* T-QUEST5 (optional, appended): at the first contact of a cast with target `id` (0 = the caster), once per effect
     * of the spell that is not perk-gated, including archetypes the slice does not simulate (Whirlwind Sprint,
     * Dragonrend: scripts react to them) -> Papyrus OnMagicEffectApply */
    void (*effect)(void *user, u32 id, u32 spell, u32 mgef);
} OskMagicHooks;

/* ---- runtime state ---- */
enum { OSK_MAGIC_ST_IDLE = 0, OSK_MAGIC_ST_CHARGING, OSK_MAGIC_ST_READY, OSK_MAGIC_ST_CASTING, OSK_MAGIC_ST_RELEASE };

typedef struct OskMagicCaster {
    const OskMagicSpell *spell;
    u8 state, held, fizzled, want_cast; /* want_cast: latched press while hands raise or recover */
    f32 t;                   /* time in state */
    f32 cast_t;              /* concentration: seconds cast this hold */
    u32 loop_voice;
    u32 last_target;         /* stream/beam: target of the previous frame (first-contact detection) */
    f32 stream_len;          /* stream/beam visible length this frame */
    f32 origin[3], dir[3];   /* this frame's cast origin / aim */
    u32 casts;
} OskMagicCaster;

enum { OSK_MAGIC_ACT_VALUE = 0, OSK_MAGIC_ACT_TAPER = 1, OSK_MAGIC_ACT_LIGHT = 2 };

typedef struct OskMagicActive {
    u32 target;              /* 0 = player */
    u32 spell, mgef;
    u8 kind, av, second_av, hostile; /* av: OSK_AV_* index (255 none) */
    f32 rate;                /* VALUE: per second (signed); TAPER: amount left */
    f32 second_w;
    f32 remaining;           /* seconds */
    OskMagicLightDef light;  /* LIGHT */
} OskMagicActive;

typedef struct OskMagicProjectile {
    const OskMagicSpell *spell;
    u8 live, kind, fx, struck; /* kind: 0 missile, 1 cone wave; struck: ended on an actor or the world (pos = there) */
    f32 pos[3], vel[3], dir[3], origin[3];
    f32 travelled, range, age;
    u32 hit_ids[OSK_MAGIC_WAVE_HITS];
    u32 hit_n;
} OskMagicProjectile;

typedef struct OskMagicStats {
    u32 casts, fizzles, projectiles_fired, projectile_hits, wave_hits, effects_applied, effects_skipped;
    u32 unsupported;         /* effects of an archetype this runtime does not implement */
    u32 active, live_projectiles;
    f32 damage_dealt, healed;
    u32 update_us;
} OskMagicStats;

typedef struct OskMagicFrameIn {
    f32 dt;
    u8 held[OSK_MAGIC_HANDS]; /* cast buttons held */
    u8 shout_held;           /* shout input held (level grows with hold time) */
    u8 ready;                /* hands raised (weapon / magic drawn); casting while not ready only charges */
    f32 hand[OSK_MAGIC_HANDS][3]; /* cast origins (world) */
    f32 aim_origin[3], aim_dir[3]; /* camera aim (dir normalised) */
    f32 caster_pos[3];       /* feet */
    f32 caster_heading;      /* radians, 0 = +Y, clockwise */
    f32 caster_height;       /* eye height above the feet (Candlelight orb placement) */
    f32 skill[5];            /* alteration, conjuration, destruction, illusion, restoration (AV 18..22) */
    OskActorValues *caster_av;
} OskMagicFrameIn;

/* A held shout has its second word after this long held, its third after OSK_MAGIC_SHOUT_WORD3_S (the player's "Fus..."
 * is said as the hold passes the second word, issue #4). */
#define OSK_MAGIC_SHOUT_WORD2_S 0.45f
#define OSK_MAGIC_SHOUT_WORD3_S 0.9f

typedef struct OskMagic {
    OskMagicGmst gmst;
    OskMagicHooks hooks;
    OskMagicCaster hand[OSK_MAGIC_HANDS];
    const OskMagicShout *shout;
    u32 words_known;         /* 0..3 (T-QUEST5: 0 = no word unlocked yet) */
    f32 shout_cooldown;      /* seconds left */
    f32 shout_hold;          /* seconds the shout input has been held */
    u8 shout_level_last, ready, pad[2];
    u32 shouts;
    OskMagicActive active[OSK_MAGIC_MAX_ACTIVE];
    OskMagicProjectile proj[OSK_MAGIC_MAX_PROJ];
    /* targets for this frame (actor capsules) */
    OskCombatCapsule caps[OSK_MAGIC_MAX_TARGETS];
    u32 cap_ids[OSK_MAGIC_MAX_TARGETS], cap_n;
    f32 light_pos[3];        /* Candlelight orb position (valid while a LIGHT effect is active on the player) */
    OskMagicStats st;
    u8 flash[OSK_MAGIC_FX_COUNT]; /* impacts this frame per fx family (magic_fx bursts) */
    f32 flash_pos[OSK_MAGIC_FX_COUNT][3];
} OskMagic;

void osk_magic_init(OskMagic *m, const OskMagicHooks *hooks, const OskMagicGmst *g);
/* hand: OSK_MAGIC_HAND_*; spell NULL unequips. Returns 0 when the spell cannot go in that hand (ETYP). */
int osk_magic_equip(OskMagic *m, int hand, const OskMagicSpell *spell);
void osk_magic_set_shout(OskMagic *m, const OskMagicShout *shout, u32 words_known);
void osk_magic_set_targets(OskMagic *m, const OskCombatCapsule *caps, const u32 *ids, u32 n);
void osk_magic_update(OskMagic *m, const OskMagicFrameIn *in);
/* Stops loops and casting (menus, death, unequip). */
void osk_magic_cancel(OskMagic *m);
/* Applies a spell to target `id` directly (tests, scripts): scale = 1 for fire and forget, dt for a concentration
 * frame. Returns the number of effects applied. */
u32 osk_magic_apply_spell(OskMagic *m, const OskMagicSpell *s, u32 id, f32 scale, const f32 pos[3], const f32 dir[3],
                          int first);
/* Point lights from magic (Candlelight, projectiles, hands while casting), most important first: x y z radius r g b 0.
 * Returns the count (<= cap). */
u32 osk_magic_lights(const OskMagic *m, f32 (*out)[8], u32 cap);
/* Seconds of a Light effect left on the player (0 none). */
f32 osk_magic_light_remaining(const OskMagic *m, u32 *spell);
/* Restores a Light effect (save/load). */
void osk_magic_restore_light(OskMagic *m, const OskMagicSpell *s, f32 remaining);
static inline int osk_magic_hand_busy(const OskMagic *m, int hand) {
    return m->hand[hand].state != OSK_MAGIC_ST_IDLE;
}
static inline f32 osk_magic_shout_progress(const OskMagic *m) {
    return m->shout && m->shout_cooldown > 0.f && m->shout_level_last
               ? m->shout_cooldown / m->shout->recovery[m->shout_level_last - 1] : 0.f;
}

/* ---- save blob (chunk 'MAGC', docs/save/SAVE_FORMAT.md) ---- */
#define OSK_MAGIC_SAVE_KNOWN 16
typedef struct OskMagicSave {
    u32 version;             /* 1 */
    u32 equipped[OSK_MAGIC_HANDS]; /* SPEL forms (0 empty) */
    u32 shout;               /* SHOU form */
    u32 words_known;
    f32 shout_cooldown;
    u32 shout_level_last;
    u32 light_spell;         /* SPEL of an active Light effect on the player */
    f32 light_remaining;
    u32 known_count;
    u32 known[OSK_MAGIC_SAVE_KNOWN]; /* SPEL forms known */
} OskMagicSave;              /* 104 B */
#define OSK_MAGIC_SAVE_VERSION 1
#ifndef __cplusplus
_Static_assert(sizeof(OskMagicSave) == 104, "MAGC layout (docs/save/SAVE_FORMAT.md)");
#endif
/* Snapshot of the runtime part (hands, shout, cooldown, Light) + the caller's known-spell list (truncated to 16). */
void osk_magic_save_fill(const OskMagic *m, const u32 *known, u32 known_n, OskMagicSave *out);
/* Validates a chunk payload (size, version, known_count, finite cooldown/remaining). Returns 1 and fills `out`. */
int osk_magic_save_parse(const void *data, u32 size, OskMagicSave *out);
/* Restores cooldown / last level (clamped to the shout's recovery) and the Light effect (light_spell = the SPEL named
 * by s->light_spell, NULL = none). Equipping s->equipped / s->shout is the caller's job (it owns the spells). */
void osk_magic_save_apply(OskMagic *m, const OskMagicSave *s, const OskMagicSpell *light_spell);

#ifdef __cplusplus
}
#endif

#endif
