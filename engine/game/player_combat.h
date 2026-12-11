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
} OskPlayerCombat;

void osk_pcombat_init(OskPlayerCombat *pc);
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
