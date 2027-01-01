/* The player as a vampire lord (Dawnguard): what the body does and the blows it strikes, as beast.h has it for the werewolf.
 *
 * After actors/vampirelord/behaviors/vampirelord.hkx and the attack data of RACE DLC1VampireBeastRace. It walks, or it hovers a
 * little over the ground (Sneak changes between them): claws below, spells from both hands above. */
#ifndef OSK_GAME_VLORD_H
#define OSK_GAME_VLORD_H

#include "game/beast.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum OskVlordClip {
#define OSK_VLORD_CLIP(id, file, len) OSK_VLORD_##id,
#include "game/vlord_clips.inc.h"
#undef OSK_VLORD_CLIP
    OSK_VLORD_CLIPS
} OskVlordClip;
extern const char *const osk_vlord_clip_name[OSK_VLORD_CLIPS]; /* below actors/vampirelord/animations, without .hkx */
extern const f32 osk_vlord_clip_len[OSK_VLORD_CLIPS];
#define OSK_VLORD_LATE OSK_VLORD_BITE_FRONT /* as OSK_BEAST_LATE */
int osk_vlord_loops(u32 clip);

/* OskBeastLayer.upper of its pose: the parts of the body a layer is laid over (0: the whole, shared by weight) */
#define OSK_VLORD_LEGS 0x81u
#define OSK_VLORD_TRUNK 0x82u
#define OSK_VLORD_LEFT 0x84u
#define OSK_VLORD_RIGHT 0x88u

/* states of its own, after OskBeastState's */
enum { OSK_VLORD_ST_CHANGE = 32, OSK_VLORD_ST_LIFT, OSK_VLORD_ST_DROP, OSK_VLORD_ST_BATS };

/* what a hand does with its spell */
typedef enum OskVlordHand { OSK_VLORD_H_NONE = 0, OSK_VLORD_H_CHARGE, OSK_VLORD_H_STREAM /* goes on */, OSK_VLORD_H_LOOSE /* once */ } OskVlordHand;

/* DLC1VampireBeastRace's ATKD: the blows are OSK_BEAST_ATK_LEFT .. RIGHT_POWER */
const OskBeastBlow *osk_vlord_blow(u32 attack);

typedef struct OskVlordIn {
    OskBeastIn b;     /* howl and feed: nothing here */
    u8 toggle;        /* this frame: up, or down again */
    u8 bats;          /* this frame */
    u8 hand[2];       /* OskVlordHand, left and right */
} OskVlordIn;

typedef struct OskVlord {
    OskBeast b;
    OskBeastPose shown;  /* b.pose with what the hands do over it */
    u8 air;              /* it hovers */
    u8 lifts;            /* LIFT's clip goes on over the legs that already glide */
    f32 lift_t;
    struct { u8 clip, does; f32 t, w; } hand[2];
} OskVlord;

/* What the clips and states say, besides OskBeastEventKind: the animation events the game's scripts wait for. */
#define OSK_VLORD_EV_SCRIPT 32u

/* MOVT VampireLordDefault_MT, VampireLordSprint_MT */
#define OSK_VLORD_WALK 70.f
#define OSK_VLORD_RUN 400.f
#define OSK_VLORD_SPRINT_V 600.f

/* change: it has only just become one, and rises to its height; else it is found as it was (air: hovering). */
void osk_vlord_begin(OskVlord *v, u32 seed, int change, int air);
void osk_vlord_step(OskVlord *v, const OskVlordIn *in, f32 dt, OskBeastEventFn fn, void *user);
/* Its own clip moves it, not the stick: v right and ahead, units/s. */
int osk_vlord_driven(const OskVlord *v, f32 vel[2]);
int osk_vlord_can(const OskVlord *v, u32 wish);
/* It may go up or down, turn to bats. */
int osk_vlord_free(const OskVlord *v);

#ifdef __cplusplus
}
#endif
#endif
