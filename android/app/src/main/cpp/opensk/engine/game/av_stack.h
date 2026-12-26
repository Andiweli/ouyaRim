/* Actor values with the original's modifier layers (osk/actor_values.h has the 164 indices and names).
 *
 *   base       what the record, the race or SetActorValue says
 *   permanent  ModActorValue / ForceActorValue, abilities
 *   temporary  magic effects while they last
 *   damage     what DamageActorValue took and nothing gave back yet (<= 0)
 *
 *   GetActorValue          = base + permanent + temporary + damage
 *   GetPermanentActorValue = base + permanent          ("maximum" of a bar)
 *   GetBaseActorValue      = the stored base (SetActorValue), else the value's built-in default (0, 1 or 100), else
 *                            what the source callback gives (record / race / derived)
 * Read off TESV.exe: GetActorValue 0x6df9c0, permanent 0x6dfa90, base 0x6df850, modify a layer 0x6e0760, the natives
 * Force 0x8dd5a0, Set 0x8e1490, Mod 0x8dd650, Damage 0x8dd370, Restore 0x8ddab0.
 *
 * Memory: OskAvStack is 80 bytes. Health, Magicka, Stamina and VoicePoints have their modifiers in it (as in the
 * original); any other value that has a modifier or a stored base takes one 20-byte node of a pool shared by all
 * actors, and gives it back when everything in it is 0 again. No allocation after osk_avpool_init. Game thread only
 * (one pool = one thread). */
#ifndef OSK_GAME_AV_STACK_H
#define OSK_GAME_AV_STACK_H

#include <osk/actor_values.h>
#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Value flags as TESV.exe registers them (only those with a known meaning are named). */
enum {
    OSK_AVF_SCHOOL = 0x2,             /* a school of magic */
    OSK_AVF_SKILL = 0x10,
    OSK_AVF_NO_OVERDAMAGE = 0x20,     /* damage stops at a current value of 0 */
    OSK_AVF_ADD_DERIVED = 0x40,       /* the derived value is added to the record's */
    OSK_AVF_ENUM = 0x100,             /* a choice: SetActorValue takes whole numbers 0 .. osk_av_enum_count - 1 */
    OSK_AVF_INVERTED = 0x200,         /* damage raises it, restoring lowers it (noise, shout recovery) */
    OSK_AVF_DERIVED = 0x800,          /* computed from the race / settings */
    OSK_AVF_NO_SCRIPT_MOD = 0x4000,   /* scripts may Set it, not Mod / Force / Damage / Restore it */
    OSK_AVF_DEFAULT_0 = 0x8000,
    OSK_AVF_DEFAULT_1 = 0x10000,
    OSK_AVF_DEFAULT_100 = 0x20000
};
enum { /* kinds */
    OSK_AVT_ATTRIBUTE = 0, OSK_AVT_SKILL = 1, OSK_AVT_AI = 2, OSK_AVT_RESIST = 3, OSK_AVT_CONDITION = 4, OSK_AVT_STATE = 5,
    OSK_AVT_MISC = 6
};
u32 osk_av_flags(int av);       /* OSK_AVF_* | unnamed bits, 0 = no such value */
int osk_av_type(int av);        /* OSK_AVT_*, -1 = no such value */
int osk_av_enum_count(int av);  /* choices of an OSK_AVF_ENUM value, 0 = a plain number */
/* 1 = SetActorValue accepts v for this value (a whole number in range for the AI choices). */
int osk_av_set_valid(int av, f32 v);

typedef enum OskAvLayer { OSK_AVL_PERMANENT = 0, OSK_AVL_TEMPORARY = 1, OSK_AVL_DAMAGE = 2, OSK_AVL_COUNT = 3 } OskAvLayer;

#define OSK_AVPOOL_NONE 0xFFFFu
typedef struct OskAvNode {
    u16 next;
    u8 av;
    u8 has_base;
    f32 base;
    f32 mod[OSK_AVL_COUNT];
} OskAvNode;                    /* 20 B */

typedef struct OskAvPool {
    OskAvNode *node;
    u16 cap, free_head, used, high;
    u32 refused;                /* modifiers lost because the pool was full */
} OskAvPool;
/* `storage` holds cap nodes (cap < 0xFFFF) and stays the caller's. Every stack of the pool must be re-initialised. */
void osk_avpool_init(OskAvPool *p, OskAvNode *storage, u32 cap);

/* Where the base of a value comes from when no SetActorValue stored one and it has no built-in default. Returns 1 and
 * the value, or 0 (= 0). `derived`: asked first for OSK_AVF_DERIVED values (race regeneration, unarmed damage, ...);
 * 0 falls through to `record`. Either may be NULL. */
typedef struct OskAvSource {
    int (*record)(void *user, u32 actor, int av, f32 *out);
    int (*derived)(void *user, u32 actor, int av, f32 *out);
    void *user;
} OskAvSource;

typedef struct OskAvStack {
    f32 vital[4][OSK_AVL_COUNT]; /* Health, Magicka, Stamina, VoicePoints */
    u32 has[6];                  /* bit av: it has a node */
    u32 actor;                   /* handed to the source */
    u16 head;                    /* nodes, ascending av */
    u16 count;
} OskAvStack;                    /* 80 B */

void osk_avs_init(OskAvStack *s, u32 actor);
void osk_avs_clear(OskAvStack *s, OskAvPool *p); /* gives every node back */

f32 osk_avs_get_base(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av);
f32 osk_avs_get_permanent(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av);
f32 osk_avs_get(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av);
/* GetActorValuePercentage: current / permanent, 1 when the permanent value is 0. */
f32 osk_avs_percent(const OskAvStack *s, const OskAvPool *p, const OskAvSource *src, int av);
f32 osk_avs_modifier(const OskAvStack *s, const OskAvPool *p, int av, OskAvLayer layer);

/* These return 1, or 0 for a bad index / a full pool. They do not test OSK_AVF_NO_SCRIPT_MOD (the natives do). */
int osk_avs_set(OskAvStack *s, OskAvPool *p, int av, f32 v);           /* SetActorValue: the base; modifiers stay */
int osk_avs_mod(OskAvStack *s, OskAvPool *p, int av, f32 amount);      /* ModActorValue: permanent += amount */
int osk_avs_force(OskAvStack *s, OskAvPool *p, const OskAvSource *src, int av, f32 v); /* permanent += v - current */
int osk_avs_damage(OskAvStack *s, OskAvPool *p, const OskAvSource *src, int av, f32 amount);  /* |amount| */
int osk_avs_restore(OskAvStack *s, OskAvPool *p, int av, f32 amount);  /* |amount|, never above what was lost */
/* Adds to one layer (magic effects: TEMPORARY +m when they start, -m when they end). The damage layer keeps its sign
 * and OSK_AVF_NO_OVERDAMAGE applies to it. */
int osk_avs_mod_layer(OskAvStack *s, OskAvPool *p, const OskAvSource *src, int av, OskAvLayer layer, f32 amount);

/* Save blob of one actor (all layers + stored bases). Returns the bytes written, 0 = does not fit. Load returns the
 * bytes read, 0 = malformed (the stack is empty then). */
u32 osk_avs_save(const OskAvStack *s, const OskAvPool *p, void *dst, u32 cap);
u32 osk_avs_load(OskAvStack *s, OskAvPool *p, const void *src, u32 size);

#ifdef __cplusplus
}
#endif

#endif
