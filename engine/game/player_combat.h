/* Player combat state (Agent G1): actor values + regen, sprint stamina drain, fall damage, weapon draw/sheathe,
 * light/power attacks (tap/hold), block, stagger, death. Pure game logic over engine/combat; hit detection against
 * actors is done by the caller during the swing window (osk_pcombat_swing_window) so this file has no actor/asset
 * dependency and is host-testable with synthetic input.
 *
 * Controls (OskGameSettings): btn_attack tap = light attack (alternating right/left swings), hold >= power_hold_s =
 * power attack (stamina cost per fStaminaAttackWeapon*); btn_block held = block (weapon drawn, not attacking);
 * btn_ready = draw / sheathe. Attacking with the weapon sheathed draws it first. */
#ifndef OSK_GAME_PLAYER_COMBAT_H
#define OSK_GAME_PLAYER_COMBAT_H

#include "combat/combat.h"
#include "game/player.h"
#include "game/player_body.h"

typedef struct OskPlayerCombat {
    OskActorValues av;
    OskDefense def;          /* worn armour + block state */
    OskHit weapon;           /* equipped weapon damage + skill */
    f32 weapon_weight, weapon_reach;  /* WEAP weight / reach (reach units = reach * fCombatDistance) */
    f32 equip_weight;        /* total equipped weight (sprint drain) */
    f32 power_hold_s;        /* attack button hold time that triggers a power attack (default 0.35 s) */
    u32 action;              /* OskBodyAction */
    f32 action_t;
    f32 action_len;          /* duration of the current action */
    f32 hit_t;               /* hit frame of the current attack */
    u8 weapon_drawn, dead, swing_left, attack_held;
    u8 attack_queued, hit_resolved, in_combat;
    u8 ranged;               /* a bow is in hand */
    u8 has_ammo;             /* ... and arrows for it */
    u8 let_go;               /* the attack button was let go while the string was drawn */
    u8 shot, no_ammo;        /* events, for the caller to take (and clear): an arrow is loosed; there is none to nock */
    f32 shot_power;          /* 0.35..1: how far the string was drawn */
    f32 speed;               /* of the weapon's attacks (1 = as the clips; 0 counts as 1) */
    f32 rate;                /* of the action under way: seconds of its clip a second */
    f32 hold_t;
    f32 combat_t;            /* seconds since the last combat event */
    f32 dead_t;
    f32 last_fall_damage;
    u32 hits_dealt, hits_taken, attacks;
    /* Extended Skyrim LE combat, archery, bash & death/reload state (0 = safe defaults): */
    f32 death_cam_s;         /* ragdoll / death camera duration before reload_requested (default 3.5 s) */
    f32 zoom_fov_mult;       /* 1.0 normal, ~0.55 while Eagle Eye zoom is active */
    f32 time_scale;          /* 1.0 normal, 0.75 / 0.50 while Steady Hand slow-time is active */
    f32 eagle_stamina_dps;   /* stamina drain/s while holding Eagle Eye (default 15) */
    f32 bash_hold_t;
    u8 reload_requested;     /* 1 = death camera elapsed; app should reload last save */
    u8 debug_auto_revive;    /* 0 = Skyrim LE death/reload; 1 = debug auto-revive after 6 s */
    u8 power_dir;            /* OskPowerAttackDir of current/last power attack */
    u8 bash_event;           /* event for caller (clear after handling): 1=bash, 2=power bash, 3=shield charge */
    u8 bash_held;
    u8 shield_charging;      /* 1 = sprinting while blocking with Shield Charge perk */
    u8 eagle_zoom;           /* 1 = Eagle Eye active */
    u8 shot_power_shot;      /* 1 = arrow shot qualifies for Power Shot stagger */
    u8 shot_bullseye;        /* 1 = arrow shot qualifies for Bullseye paralyze check */
    u8 wearing_heavy_armor;  /* 1 = wearing Heavy Armor (for Cushioned fall perk) */
    /* Combat / Archery / Block perk hooks */
    u8 perk_eagle_eye;
    u8 perk_steady_hand;     /* 0, 1 (25% slow), 2 (50% slow) */
    u8 perk_quick_shot;      /* +30% bow draw speed */
    u8 perk_ranger;          /* full movement speed while drawing a bow */
    u8 perk_power_shot;      /* stagger on >= 50% draw arrows */
    u8 perk_bullseye;        /* 15% paralyze chance on arrows */
    u8 perk_power_bash;      /* hold attack while blocking for Power Bash */
    u8 perk_deadly_bash;     /* 5x shield bash damage */
    u8 perk_disarming_bash;  /* chance to disarm target on Power Bash */
    u8 perk_shield_charge;   /* sprint while blocking knocks down targets */
    u8 perk_cushioned;       /* halves fall damage when wearing Heavy Armor */
    u8 perk_power_stance;    /* Fighting Stance / Champion's Stance (-25% power attack stamina) */
    u8 perk_dual_flurry;     /* 0, 1 (+20% dual speed), 2 (+35% dual speed) */
    u8 perk_dual_savagery;   /* +50% dual power attack damage */
    u8 hostiles_engaged;     /* > 0 while hostile enemies remain engaged with the player */
    /* Dual-wielding state (es.offhand_weapon / es.dual_wield) */
    OskHit offhand_weapon;
    f32 offhand_weight, offhand_reach, offhand_speed;
    f32 offhand_hold_t;
    f32 power_stamina_mult;  /* per-attack stamina multiplier (0 => 1.0) */
    u8 dual_wield;           /* 1 = both right and left 1H weapons equipped */
    u8 offhand_swing;        /* 1 = active swing is from left hand (offhand_weapon) */
    u8 dual_power;           /* 1 = active power attack is a dual-wield power attack */
    u8 offhand_held;
} OskPlayerCombat;

void osk_pcombat_init(OskPlayerCombat *pc);
/* Exact Skyrim LE bow draw power curve:
 *   t = draw_time - 0.8; if t <= 0 => 0.35; else maxSpan = (1.6667 - 0.8) / bow_speed;
 *   return t >= maxSpan ? 1.0 : 0.35 + 0.65 * (t / maxSpan). */
f32 osk_pcombat_bow_power(f32 draw_time, f32 bow_speed);
/* Builds an OskHit for a bash / power bash (caller clears pc->bash_event after resolving). */
OskHit osk_pcombat_make_bash_hit(const OskPlayerCombat *pc, int power_bash);
/* Synchronizes combat movement flags (blocking, attacking, bow_drawn, perks) onto OskPlayer. */
void osk_pcombat_sync_player(const OskPlayerCombat *pc, OskPlayer *player);
/* Masks inputs the player controller must not see (sprint at 0 stamina, everything while dead/staggered). */
void osk_pcombat_filter_input(const OskPlayerCombat *pc, const OskGameSettings *s, OskInput *in);
/* After osk_player_update: actions, stamina, regen, fall damage. */
void osk_pcombat_update(OskPlayerCombat *pc, const OskInput *in, const OskGameSettings *s, const OskPlayer *player, f32 dt,
                        const OskCombatGmst *g);
/* 1 while the current attack's hit window is open ([hit_t - 0.1, hit_t + 0.12] of the clip). power is set for power attacks. */
int osk_pcombat_swing_window(const OskPlayerCombat *pc, int *power);
/* Marks the swing as resolved (one hit test outcome per swing; hits on several targets are allowed in the same frame). */
void osk_pcombat_swing_done(OskPlayerCombat *pc, u32 targets_hit);
/* Incoming hit from an attacker standing at `from`. Blocks when blocking and facing it (+-60 degrees). */
OskHitResult osk_pcombat_take_hit(OskPlayerCombat *pc, const OskHit *hit, const f32 from[3], const OskPlayer *player,
                                  const OskCombatGmst *g);
/* Melee reach in units. */
static inline f32 osk_pcombat_reach(const OskPlayerCombat *pc, const OskCombatGmst *g) {
    return (pc->weapon_reach > 0.f ? pc->weapon_reach : 1.f) * g->combat_distance;
}

/* Drawing a bow: the whole way in fBowDrawTime, at the weapon's speed; not let go before fArrowBowMinTime, and no
 * weaker than fArrowMinPower. (The game's own settings.) */
#define OSK_BOW_DRAW_S 1.6667f
#define OSK_BOW_MIN_S 0.8f
#define OSK_BOW_MIN_POWER 0.35f
static inline int osk_pcombat_drawing(const OskPlayerCombat *pc) {
    return pc->action == OSK_BODY_ACT_BOW_DRAW || pc->action == OSK_BODY_ACT_BOW_HOLD;
}

#endif
