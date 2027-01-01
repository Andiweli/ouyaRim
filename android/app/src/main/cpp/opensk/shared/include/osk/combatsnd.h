/* OCSN v1: which sound a blow, a weapon and a footstep make. CONTRACT FILE (a side table; no other payload changes).
 *
 * Skyrim's chain: a thing that strikes (WEAP INAM, AMMO's bow, RACE NAM5, a foot: FSTP DATA) has an impact data set
 * (IPDS): per material (MATT) the impact (IPCT) and its sound (SNAM). What is struck has the material: the one of a
 * character's race (RACE NAM4), of the shield or weapon that stops the blow (BAMT), of the ground (the collision's Havok
 * material, the land texture's MNAM). Here every set is one row of a matrix over all materials, with the materials' parents
 * (MATT PNAM) already followed, and every sound is an index into one list of SNDR / SOUN form ids.
 *
 * File: combatsnd.osk (OSKP pak), one entry, key osk_path_key(OSK_CSND_KEY_PATH), type OSK_ASSET_RAW.
 * Payload: OskCsndHeader, then the sections at its byte offsets. Built by osk-combatsnd (tools/oskc/main_combatsnd.cpp). */
#ifndef OSK_COMBATSND_H
#define OSK_COMBATSND_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_CSND_KEY_PATH "combat/sounds.bin"
#define OSK_CSND_MAGIC OSK_FOURCC('O', 'C', 'S', 'N')
#define OSK_CSND_VERSION 6u /* v2: havok_offset; v3: impacts; v4: spells' sets; v5: looks of marks; v6: hazards (older paks still read, without them) */
#define OSK_CSND_NONE 0xffffu

typedef struct OskCsndHeader {
    u32 magic, version;
    u32 set_count, mat_count;
    u32 matrix_offset;                /* u16 sound[set_count][mat_count]: index into the sounds, 0 = none */
    u32 sound_offset, sound_count;    /* u32 form id; [0] = 0 */
    u32 weapon_offset, weapon_count;  /* OskCsndWeapon, by form */
    u32 armor_offset, armor_count;    /* OskCsndArmor, by form: what stops blows */
    u32 race_offset, race_count;      /* OskCsndRace, by form */
    u32 ground_offset, ground_count;  /* OskCsndGround, by crc */
    u32 land_offset, land_count;      /* OskCsndLand, by key */
    u32 step_offset, step_count;      /* OskCsndStep, by feet, gait, tag */
    u16 arrow_set;                    /* what arrows do to things */
    u16 mat_dirt, mat_wood, mat_stone; /* ground with no material of its own */
    u16 feet_default, feet_light, feet_bare, pad;
    u32 havok_offset;                 /* v2: u16 set[mat_count]: what a loose thing of that material does to what it
                                       * falls on (MATT HNAM, the Havok impact data set; OSK_CSND_NONE) */
    u32 impact_matrix_offset;         /* v3: u16 impact[set_count][mat_count]: index into the impacts, 0 = nothing to see */
    u32 impact_offset, impact_count;  /* OskCsndImpact; [0] = nothing */
    u16 blood_set, pad2;              /* v3: what flesh that is cut sprays about it (BloodSprayImpactSetRed) */
    u32 spell_offset, spell_count;    /* v4: OskCsndSpell, by form: what magic effects and explosions do to what they strike */
    u32 look_offset, look_count;      /* v5: OskCsndLook */
} OskCsndHeader;
#define OSK_CSND_HEADER_V2 96u        /* bytes of the header before v3 */
OSK_STATIC_ASSERT(sizeof(OskCsndHeader) == 128, "OskCsndHeader size");
typedef struct OskCsndSpell { u32 form; u16 set, pad; } OskCsndSpell; /* form: the IPDS */
OSK_STATIC_ASSERT(sizeof(OskCsndSpell) == 8, "OskCsndSpell size");

/* How a mark takes the light (its TXST, the IPCT's DODT), as TESV.exe 0x5f1fd0 sets its shader up: textures by osk_path_key, 0 none. */
typedef struct OskCsndLook {
    u64 texture, normal, glow; /* what the glow picture shows shines by itself, at full strength */
    f32 gloss;                 /* the specular light's power; 0 none */
    u32 pad;
} OskCsndLook;
OSK_STATIC_ASSERT(sizeof(OskCsndLook) == 32, "OskCsndLook size");

/* What is seen where a blow lands (IPCT): the model that plays there and the picture it leaves (its TXST). */
enum { OSK_CSND_IMPACT_BLOOD = 1 }; /* flesh: it bleeds, and what cut it is bloody */
typedef struct OskCsndImpact {
    u64 model, mark;                  /* osk_path_key, 0 none */
    f32 mark_w[2];                    /* least, greatest; the game never reads the heights: a mark is as high as it is wide */
    u32 hazard, pad;                  /* v6: HAZD it leaves there, 0 none (before, the heights) */
    u8 mark_color[3], mark_flags;     /* as OskRecIpds */
    u8 flags, orient;                 /* orient: 0 along the surface's normal, 1 the blow's way (a spell's: back where it came from), 2 its reflection */
    u16 look;                         /* v5: 1 + its mark's OskCsndLook, 0 none */
    f32 duration;
    f32 mark_near;                    /* v5: how near another mark it may lie (IPCT DATA placement radius), 0 anywhere */
} OskCsndImpact;
OSK_STATIC_ASSERT(sizeof(OskCsndImpact) == 48, "OskCsndImpact size");

typedef struct OskCsndWeapon {
    u32 form;
    u16 swing, draw, sheathe; /* sounds */
    u16 set;                  /* what it does to what it strikes (OSK_CSND_NONE) */
    u16 block_mat;            /* the material it is when it stops a blow */
    u16 pad;
} OskCsndWeapon; /* 16 B */

typedef struct OskCsndArmor { u32 form; u16 mat, set; } OskCsndArmor;
typedef struct OskCsndRace { u32 form; u16 mat, set, feet, pad; } OskCsndRace; /* 12 B; feet = footstep set */
typedef struct OskCsndGround { u32 crc; u32 mat; } OskCsndGround;
typedef struct OskCsndLand { u64 key; u32 mat; u32 pad; } OskCsndLand;         /* a land texture */
typedef struct OskCsndStep { u16 feet; u8 gait, pad; u16 set, pad2; u32 tag; } OskCsndStep;
/* gait: 0 walk, 1 run, 2 sprint, 3 sneak, 4 swim.
 * tag: osk_csnd_tag of the clips' event ("FootLeft") */

static inline u32 osk_csnd_tag(const char *s) {
    u32 h = 2166136261u;
    for (; *s; s++) {
        u8 c = (u8)*s;
        if (c >= 'A' && c <= 'Z') c = (u8)(c + 32);
        h = (h ^ c) * 16777619u;
    }
    return h;
}

OSK_STATIC_ASSERT(sizeof(OskCsndWeapon) == 16, "OskCsndWeapon size");
OSK_STATIC_ASSERT(sizeof(OskCsndRace) == 12, "OskCsndRace size");
OSK_STATIC_ASSERT(sizeof(OskCsndStep) == 12, "OskCsndStep size");

#include <osk/le_end.h>

#endif
