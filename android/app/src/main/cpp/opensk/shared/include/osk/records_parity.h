/* Parity record tables in records.osk (records contract v1.7; ADDITIVE: new tables only, no existing row layout
 * changes). Same OSKR table layout as records.h (key = load-order form id unless noted, sorted key column, fixed rows,
 * u32 lists). Old paks simply lack them: every runtime lookup must treat a missing table as "no data".
 * All written by tools/oskc/records_convert.cpp. The layouts were checked against Skyrim.esm / Update.esm.
 *
 *   'RELA' relationships between two NPCs           OskRecRela
 *   'RELX' relationships by NPC (key = NPC_)        OskRecRelx
 *   'ASTP' association types (spouse, parent, ...)  OskRecAstp
 *   'LCRT' location reference types                 OskRecLcrt
 *   'AACT' actions                                  OskRecAact
 *   'BPTD' body part data                           OskRecBptd
 *   'DUAL' dual cast data                           OskRecDual
 *   'EFSH' effect shaders                           OskRecEfsh
 *   'RFCT' visual effects                           OskRecRfct
 *   'ANIO' animated objects                         OskRecAnio
 *   'CAMS' camera shots                             OskRecCams
 *   'CPTH' camera paths                             OskRecCpth
 *   'FSTP' footsteps                                OskRecFstp
 *   'FSTS' footstep sets                            OskRecFsts
 *   'EYES' eyes                                     OskRecEyes
 *   'FACX' factions: vendor, crime, jail, ranks     OskRecFacx (the 'FACT' rows of records.h are untouched)
 *   'DISE' diseases (SPEL of type 1), key = SPEL    OskRecDise
 *   'DOBJ' default objects                          records_dobj.h
 * Strings are 'STRP' offsets. */
#ifndef OSK_RECORDS_PARITY_H
#define OSK_RECORDS_PARITY_H

#include <osk/records.h>
#include <osk/records_dialogue.h>

/* ---------------- RELA / RELX / ASTP ---------------- */
enum { /* RELA DATA rank as stored; the rank the scripts and conditions use is 4 - stored (Lover 4 .. Archnemesis -4) */
    OSK_RELA_LOVER = 0, OSK_RELA_ALLY, OSK_RELA_CONFIDANT, OSK_RELA_FRIEND, OSK_RELA_ACQUAINTANCE, OSK_RELA_RIVAL,
    OSK_RELA_FOE, OSK_RELA_ENEMY, OSK_RELA_ARCHNEMESIS
};
#define OSK_RELA_F_SECRET 0x80u
typedef struct OskRecRela {
    u32 parent;            /* DATA @0 NPC_ */
    u32 child;             /* DATA @4 NPC_ */
    u16 rank;              /* DATA @8 OSK_RELA_* */
    u8 unknown;            /* DATA @10 */
    u8 flags;              /* DATA @11 OSK_RELA_F_* */
    u32 association;       /* DATA @12 ASTP, 0 = none */
} OskRecRela;              /* 16 B */

typedef struct OskRecRelxEntry {
    u32 other;             /* the other NPC_ */
    u32 rela;              /* RELA form id */
    u16 rank;              /* OSK_RELA_* */
    u8 flags;              /* OSK_RELA_F_* */
    u8 is_parent;          /* 1 = the key NPC is the parent of the relationship */
    u32 association;
} OskRecRelxEntry;         /* 4 u32 */
typedef struct OskRecRelx {
    OskRecList entries;    /* OskRecRelxEntry (4 u32), sorted by `other` */
} OskRecRelx;              /* 8 B */

#define OSK_ASTP_F_FAMILY 0x1u
typedef struct OskRecAstp {
    OskRecStr male_parent;   /* MPRT */
    OskRecStr female_parent; /* FPRT */
    OskRecStr male_child;    /* MCHT */
    OskRecStr female_child;  /* FCHT */
    u32 flags;               /* DATA OSK_ASTP_F_* */
} OskRecAstp;              /* 20 B */

/* ---------------- LCRT / AACT ---------------- */
typedef struct OskRecLcrt {
    OskRecStr edid;
    u32 color;             /* CNAM editor colour, bytes R G B A (0 = none) */
} OskRecLcrt;              /* 8 B */
typedef OskRecLcrt OskRecAact; /* the same two fields */

/* ---------------- BPTD ---------------- */
enum { /* BPND flags */
    OSK_BPND_F_SEVERABLE = 0x01, OSK_BPND_F_IK = 0x02, OSK_BPND_F_IK_BIPED = 0x04, OSK_BPND_F_EXPLODABLE = 0x08,
    OSK_BPND_F_IS_HEAD = 0x10, OSK_BPND_F_HEADTRACKING = 0x20, OSK_BPND_F_HIT_CHANCE_ABSOLUTE = 0x40
};
enum { /* BPND part type */
    OSK_BPART_TORSO = 0, OSK_BPART_HEAD, OSK_BPART_EYE, OSK_BPART_LOOK_AT, OSK_BPART_FLY_GRAB, OSK_BPART_SADDLE
};
typedef struct OskRecBodyPart {
    OskRecStr name;              /* BPTN (localized) */
    OskRecStr node;              /* BPNN bone of the part */
    OskRecStr target_node;       /* BPNT */
    OskRecStr ik_start_node;     /* BPNI */
    OskRecStr limb_model;        /* NAM1 limb replacement model, normalised "meshes/..." */
    OskRecStr gore_bone;         /* NAM4 */
    f32 damage_mult;             /* BPND @0 */
    u8 flags;                    /* BPND @4 OSK_BPND_F_* */
    u8 part_type;                /* BPND @5 OSK_BPART_* */
    u8 health_percent;           /* BPND @6 */
    s8 actor_value;              /* BPND @7 (-1 = none) */
    u8 hit_chance;               /* BPND @8 */
    u8 explodable_chance;        /* BPND @9 percent */
    u16 explodable_debris_count; /* BPND @10 */
    u32 explodable_debris;       /* BPND @12 DEBR */
    u32 explodable_explosion;    /* BPND @16 EXPL */
    f32 tracking_max_angle;      /* BPND @20 */
    f32 explodable_debris_scale; /* BPND @24 */
    s32 severable_debris_count;  /* BPND @28 */
    u32 severable_debris;        /* BPND @32 DEBR */
    u32 severable_explosion;     /* BPND @36 EXPL */
    f32 severable_debris_scale;  /* BPND @40 */
    f32 gore_pos[3];             /* BPND @44 */
    f32 gore_rot[3];             /* BPND @56 */
    u32 severable_impact;        /* BPND @68 IPDS */
    u32 explodable_impact;       /* BPND @72 IPDS */
    u8 severable_decals;         /* BPND @76 */
    u8 explodable_decals;        /* BPND @77 */
    u16 pad0;
    f32 limb_scale;              /* BPND @80 */
} OskRecBodyPart;          /* 27 u32 */
typedef struct OskRecBptd {
    u64 model_key;         /* osk_path_key(model) or 0 */
    OskRecStr model;       /* MODL skeleton */
    u32 pad0;
    OskRecList parts;      /* OskRecBodyPart (27 u32), as stored */
} OskRecBptd;              /* 24 B */

/* ---------------- DUAL ---------------- */
enum { OSK_DUAL_INHERIT_HIT_ART_SCALE = 0x1, OSK_DUAL_INHERIT_PROJECTILE_SCALE = 0x2, OSK_DUAL_INHERIT_EXPLOSION_SCALE = 0x4 };
typedef struct OskRecDual {
    u32 projectile;        /* DATA @0 PROJ */
    u32 explosion;         /* DATA @4 EXPL */
    u32 effect_shader;     /* DATA @8 EFSH */
    u32 hit_effect_art;    /* DATA @12 ARTO */
    u32 impact_set;        /* DATA @16 IPDS */
    u32 inherit_scale;     /* DATA @20 OSK_DUAL_INHERIT_* */
} OskRecDual;              /* 24 B */

/* ---------------- EFSH ---------------- */
enum { /* DATA @384 */
    OSK_EFSH_F_NO_MEMBRANE = 0x1, OSK_EFSH_F_MEMBRANE_GRAY_COLOR = 0x2, OSK_EFSH_F_MEMBRANE_GRAY_ALPHA = 0x4,
    OSK_EFSH_F_NO_PARTICLES = 0x8, OSK_EFSH_F_EDGE_INVERSE = 0x10, OSK_EFSH_F_SKIN_ONLY = 0x20,
    OSK_EFSH_F_IGNORE_ALPHA = 0x40, OSK_EFSH_F_PROJECT_UVS = 0x80, OSK_EFSH_F_IGNORE_BASE_ALPHA = 0x100,
    OSK_EFSH_F_LIGHTING = 0x200, OSK_EFSH_F_NO_WEAPONS = 0x400, OSK_EFSH_F_PARTICLE_ANIMATED = 0x8000,
    OSK_EFSH_F_PARTICLE_GRAY_COLOR = 0x10000, OSK_EFSH_F_PARTICLE_GRAY_ALPHA = 0x20000, OSK_EFSH_F_BLOOD_GEOMETRY = 0x1000000
};
typedef struct OskRecEfshData { /* the DATA subrecord, same offsets; short (older) records are zero-filled at the end */
    u32 unknown0;                  /* @0 */
    u32 membrane_src_blend;        /* @4 D3DBLEND */
    u32 membrane_blend_op;         /* @8 D3DBLENDOP */
    u32 membrane_z_func;           /* @12 D3DCMPFUNC */
    u8 fill_color[4];              /* @16 key 1, R G B pad */
    f32 fill_alpha_fade_in;        /* @20 seconds */
    f32 fill_full_alpha_time;      /* @24 */
    f32 fill_alpha_fade_out;       /* @28 */
    f32 fill_persistent_alpha;     /* @32 ratio */
    f32 fill_alpha_pulse_amp;      /* @36 */
    f32 fill_alpha_pulse_freq;     /* @40 */
    f32 fill_anim_speed_u;         /* @44 */
    f32 fill_anim_speed_v;         /* @48 */
    f32 edge_falloff;              /* @52 */
    u8 edge_color[4];              /* @56 */
    f32 edge_alpha_fade_in;        /* @60 */
    f32 edge_full_alpha_time;      /* @64 */
    f32 edge_alpha_fade_out;       /* @68 */
    f32 edge_persistent_alpha;     /* @72 */
    f32 edge_alpha_pulse_amp;      /* @76 */
    f32 edge_alpha_pulse_freq;     /* @80 */
    f32 fill_full_alpha;           /* @84 ratio */
    f32 edge_full_alpha;           /* @88 ratio */
    u32 membrane_dst_blend;        /* @92 */
    u32 particle_src_blend;        /* @96 */
    u32 particle_blend_op;         /* @100 */
    u32 particle_z_func;           /* @104 */
    u32 particle_dst_blend;        /* @108 */
    f32 birth_ramp_up;             /* @112 seconds */
    f32 birth_full;                /* @116 */
    f32 birth_ramp_down;           /* @120 */
    f32 birth_full_count;          /* @124 */
    f32 birth_persistent_count;    /* @128 */
    f32 lifetime;                  /* @132 */
    f32 lifetime_var;              /* @136 */
    f32 speed_normal;              /* @140 */
    f32 accel_normal;              /* @144 */
    f32 velocity[3];               /* @148 */
    f32 accel[3];                  /* @160 */
    f32 scale_key1;                /* @172 */
    f32 scale_key2;                /* @176 */
    f32 scale_key1_time;           /* @180 */
    f32 scale_key2_time;           /* @184 */
    u8 particle_color[3][4];       /* @188 keys 1..3 */
    f32 particle_alpha[3];         /* @200 */
    f32 particle_color_time[3];    /* @212 */
    f32 speed_normal_var;          /* @224 */
    f32 rotation;                  /* @228 degrees */
    f32 rotation_var;              /* @232 */
    f32 rotation_speed;            /* @236 */
    f32 rotation_speed_var;        /* @240 */
    u32 addon_models;              /* @244 DEBR */
    f32 holes_start_time;          /* @248 */
    f32 holes_end_time;            /* @252 */
    f32 holes_start_value;         /* @256 */
    f32 holes_end_value;           /* @260 */
    f32 edge_width;                /* @264 (alpha units) */
    u8 edge_width_color[4];        /* @268 */
    f32 explosion_wind_speed;      /* @272 */
    u32 tex_count_u;               /* @276 */
    u32 tex_count_v;               /* @280 */
    f32 addon_fade_in;             /* @284 */
    f32 addon_fade_out;            /* @288 */
    f32 addon_scale_start;         /* @292 */
    f32 addon_scale_end;           /* @296 */
    f32 addon_scale_in;            /* @300 */
    f32 addon_scale_out;           /* @304 */
    u32 ambient_sound;             /* @308 SNDR */
    u8 fill_color2[4];             /* @312 */
    u8 fill_color3[4];             /* @316 */
    f32 fill_color_scale[3];       /* @320 */
    f32 fill_color_time[3];        /* @332 */
    f32 color_scale;               /* @344 */
    f32 birth_offset;              /* @348 */
    f32 birth_offset_range;        /* @352 */
    u32 anim_start_frame;          /* @356 */
    u32 anim_start_frame_var;      /* @360 */
    u32 anim_end_frame;            /* @364 */
    u32 anim_loop_start;           /* @368 */
    u32 anim_loop_start_var;       /* @372 */
    u32 anim_frame_count;          /* @376 */
    u32 anim_frame_count_var;      /* @380 */
    u32 flags;                     /* @384 OSK_EFSH_F_* */
    f32 fill_tex_scale_u;          /* @388 */
    f32 fill_tex_scale_v;          /* @392 */
    u16 scene_depth_limit;         /* @396 */
    u16 unknown398;                /* @398 */
} OskRecEfshData;          /* 400 B */
enum { OSK_EFSH_TEX_FILL = 0 /* ICON */, OSK_EFSH_TEX_PARTICLE /* ICO2 */, OSK_EFSH_TEX_HOLES /* NAM7 */,
       OSK_EFSH_TEX_MEMBRANE_PALETTE /* NAM8 */, OSK_EFSH_TEX_PARTICLE_PALETTE /* NAM9 */, OSK_EFSH_TEX_COUNT };
typedef struct OskRecEfsh {
    u64 texture_key[OSK_EFSH_TEX_COUNT];   /* osk_path_key(texture) or 0 */
    OskRecStr texture[OSK_EFSH_TEX_COUNT]; /* normalised "textures/..." */
    u32 data_size;         /* stored DATA size (308..400) */
    OskRecEfshData d;
} OskRecEfsh;              /* 464 B */

/* ---------------- RFCT ---------------- */
enum { OSK_RFCT_F_ROTATE_TO_TARGET = 0x1, OSK_RFCT_F_ATTACH_TO_CAMERA = 0x2, OSK_RFCT_F_INHERIT_ROTATION = 0x4 };
typedef struct OskRecRfct {
    u32 art;               /* DATA @0 ARTO */
    u32 shader;            /* DATA @4 EFSH */
    u32 flags;             /* DATA @8 OSK_RFCT_F_* */
} OskRecRfct;              /* 12 B */

/* ---------------- ANIO ---------------- */
typedef struct OskRecAnio {
    u64 model_key;         /* osk_path_key(model) or 0 */
    OskRecStr model;       /* MODL */
    OskRecStr unload_event;/* BNAM animation event that takes the object away */
} OskRecAnio;              /* 16 B */

/* ---------------- CAMS / CPTH ---------------- */
enum { OSK_CAMS_ACT_SHOOT = 0, OSK_CAMS_ACT_FLY, OSK_CAMS_ACT_HIT, OSK_CAMS_ACT_ZOOM };
enum { OSK_CAMS_AT_ATTACKER = 0, OSK_CAMS_AT_PROJECTILE, OSK_CAMS_AT_TARGET, OSK_CAMS_AT_LEAD_ACTOR };
enum { /* DATA @12 */
    OSK_CAMS_F_POSITION_FOLLOWS = 0x1, OSK_CAMS_F_ROTATION_FOLLOWS = 0x2, OSK_CAMS_F_DONT_FOLLOW_BONE = 0x4,
    OSK_CAMS_F_FIRST_PERSON = 0x8, OSK_CAMS_F_NO_TRACER = 0x10, OSK_CAMS_F_START_AT_ZERO = 0x20
};
typedef struct OskRecCams {
    u64 model_key;         /* osk_path_key(model) or 0 (the camera animation) */
    OskRecStr model;       /* MODL */
    u32 image_space;       /* MNAM IMAD */
    u32 action;            /* DATA @0 OSK_CAMS_ACT_* */
    u32 location;          /* DATA @4 OSK_CAMS_AT_* */
    u32 target;            /* DATA @8 OSK_CAMS_AT_* */
    u32 flags;             /* DATA @12 OSK_CAMS_F_* */
    f32 player_time_mult;  /* DATA @16 */
    f32 target_time_mult;  /* DATA @20 */
    f32 global_time_mult;  /* DATA @24 */
    f32 max_time;          /* DATA @28 seconds */
    f32 min_time;          /* DATA @32 seconds */
    f32 target_percent;    /* DATA @36 between the actors */
    f32 near_distance;     /* DATA @40 (Update.esm's 44-byte form; 0 otherwise) */
    u32 data_size;         /* 40 or 44 */
} OskRecCams;              /* 64 B */

enum { OSK_CPTH_ZOOM_DEFAULT = 0, OSK_CPTH_ZOOM_DISABLE = 1, OSK_CPTH_ZOOM_SHOT_LIST = 2, OSK_CPTH_F_MUST_HAVE_SHOTS = 0x80 };
typedef struct OskRecCpth {
    u32 parent;            /* ANAM @0 CPTH */
    u32 previous;          /* ANAM @4 CPTH sibling */
    u32 zoom;              /* DATA (u8) OSK_CPTH_ZOOM_* | OSK_CPTH_F_* */
    u32 pad0;
    OskRecList shots;      /* 1 u32: SNAM CAMS */
    OskRecList conds;      /* OskRecCond (8 u32) */
} OskRecCpth;              /* 32 B */

/* ---------------- FSTP / FSTS ---------------- */
typedef struct OskRecFstp {
    u32 impact_set;        /* DATA IPDS */
    OskRecStr tag;         /* ANAM animation event tag ("FootLeft", ...) */
} OskRecFstp;              /* 8 B */
enum { OSK_FSTS_WALK = 0, OSK_FSTS_RUN, OSK_FSTS_SPRINT, OSK_FSTS_SNEAK, OSK_FSTS_SWIM, OSK_FSTS_COUNT };
typedef struct OskRecFsts {
    OskRecList set[OSK_FSTS_COUNT]; /* 1 u32: FSTP (XCNT counts, DATA) */
} OskRecFsts;              /* 40 B */

/* ---------------- EYES ---------------- */
enum { OSK_EYES_F_PLAYABLE = 0x1, OSK_EYES_F_NOT_MALE = 0x2, OSK_EYES_F_NOT_FEMALE = 0x4 };
typedef struct OskRecEyes {
    u64 texture_key;       /* osk_path_key(texture) or 0 */
    OskRecStr name;        /* FULL */
    OskRecStr texture;     /* ICON, normalised "textures/..." */
    u32 flags;             /* DATA (u8) OSK_EYES_F_* */
    u32 pad0;
} OskRecEyes;              /* 24 B */

/* ---------------- FACX ---------------- */
enum { /* FACT DATA flags (OskRecFact.flags holds the same value) */
    OSK_FACT_F_HIDDEN_FROM_PC = 0x1, OSK_FACT_F_SPECIAL_COMBAT = 0x2, OSK_FACT_F_TRACK_CRIME = 0x40,
    OSK_FACT_F_IGNORE_MURDER = 0x80, OSK_FACT_F_IGNORE_ASSAULT = 0x100, OSK_FACT_F_IGNORE_STEALING = 0x200,
    OSK_FACT_F_IGNORE_TRESPASS = 0x400, OSK_FACT_F_NO_REPORT_MEMBERS = 0x800, OSK_FACT_F_CRIME_DEFAULTS = 0x1000,
    OSK_FACT_F_IGNORE_PICKPOCKET = 0x2000, OSK_FACT_F_VENDOR = 0x4000, OSK_FACT_F_CAN_BE_OWNER = 0x8000,
    OSK_FACT_F_IGNORE_WEREWOLF = 0x10000
};
enum { /* PLVD location type */
    OSK_PLVD_NEAR_REF = 0, OSK_PLVD_IN_CELL = 1, OSK_PLVD_NEAR_PACKAGE_START = 2, OSK_PLVD_NEAR_EDITOR_LOC = 3,
    OSK_PLVD_OBJECT_ID = 4, OSK_PLVD_OBJECT_TYPE = 5, OSK_PLVD_NEAR_LINKED_REF = 6, OSK_PLVD_AT_PACKAGE_LOC = 7,
    OSK_PLVD_NEAR_SELF = 12
};
typedef struct OskRecFacxRank {
    u32 rank;              /* RNAM */
    OskRecStr male_title;  /* MNAM */
    OskRecStr female_title;/* FNAM */
    u32 pad0;
} OskRecFacxRank;          /* 4 u32 */
typedef struct OskRecFacx {
    u32 flags;             /* DATA OSK_FACT_F_* */
    /* vendor */
    u32 merchant_chest;    /* VENC REFR of the merchant's container */
    u32 merchant_base;     /* the CONT that ref places (0 = not resolved) */
    u32 vendor_list;       /* VEND FLST of VendorItem keywords, 0 = trades in everything */
    u16 start_hour;        /* VENV @0 */
    u16 end_hour;          /* VENV @2 */
    u16 radius;            /* VENV @4 */
    u16 unused6;           /* VENV @6 */
    u8 buys_stolen;        /* VENV @8: takes stolen goods (and every other; TESV 0x842830) */
    u8 not_sell_buy;       /* VENV @9: vendor_list names what they do NOT trade in */
    u8 unused10;           /* VENV @10 */
    u8 has_venv;           /* 1 = VENV present */
    u32 loc_type;          /* PLVD @0 OSK_PLVD_* */
    u32 loc_form;          /* PLVD @4 (a form for types 0, 1, 4, 6; raw otherwise) */
    u32 loc_radius;        /* PLVD @8 */
    /* crime */
    u32 jail_marker;       /* JAIL REFR */
    u32 wait_marker;       /* WAIT REFR follower wait marker */
    u32 stolen_chest;      /* STOL REFR evidence chest */
    u32 player_chest;      /* PLCN REFR player inventory container */
    u32 crime_group;       /* CRGR FLST shared crime faction list */
    u32 jail_outfit;       /* JOUT OTFT */
    u8 arrest;             /* CRVA @0 */
    u8 attack_on_sight;    /* CRVA @1 */
    u16 murder;            /* CRVA @2 gold */
    u16 assault;           /* CRVA @4 */
    u16 trespass;          /* CRVA @6 */
    u16 pickpocket;        /* CRVA @8 */
    u16 crva_unknown;      /* CRVA @10 */
    f32 steal_mult;        /* CRVA @12 (0 when the record is the 12-byte form) */
    u16 escape;            /* CRVA @16 */
    u16 werewolf;          /* CRVA @18 */
    u32 crva_size;         /* 0 = no CRVA, else 12 / 16 / 20 */
    OskRecList ranks;      /* OskRecFacxRank (4 u32) */
    OskRecList conds;      /* OskRecCond (8 u32): vendor conditions (CITC / CTDA) */
} OskRecFacx;              /* 104 B */

/* ---------------- DISE ---------------- */
typedef struct OskRecDiseEffect {
    u32 mgef;              /* EFID */
    f32 magnitude;         /* EFIT @0 */
    u32 area;              /* EFIT @4 */
    u32 duration;          /* EFIT @8 (0 = until cured) */
    u32 archetype;         /* MGEF DATA @64 (OSK_MGEF_ARCH_*) */
    s32 actor_value;       /* MGEF DATA @68 */
    s32 second_av;         /* MGEF DATA @88 (-1 = none) */
    f32 second_av_weight;  /* MGEF DATA @60 */
    u32 mgef_flags;        /* MGEF DATA @0 (OSK_MGEF_F_*) */
    u32 cond_first;        /* into OskRecDise.conds, relative to this disease */
    u32 cond_count;
    u32 pad0;
} OskRecDiseEffect;        /* 12 u32 */
typedef struct OskRecDise {
    OskRecStr name;        /* FULL */
    OskRecStr desc;        /* DESC */
    u32 base_cost;         /* SPIT @0 */
    u32 flags;             /* SPIT @4 */
    u8 cast_type;          /* SPIT @16 (0 = constant effect) */
    u8 delivery;           /* SPIT @20 */
    u16 pad0;
    f32 charge_time;       /* SPIT @12 */
    OskRecList effects;    /* OskRecDiseEffect (12 u32) */
    OskRecList conds;      /* OskRecCond (8 u32) of all effects, in order */
} OskRecDise;              /* 40 B */

#if defined(__cplusplus)
#define OSK_PARITY_ASSERT_(T, n) static_assert(sizeof(T) == (n), #T)
#else
#define OSK_PARITY_ASSERT_(T, n) OSK_STATIC_ASSERT(sizeof(T) == (n), #T)
#endif
OSK_PARITY_ASSERT_(OskRecRela, 16);
OSK_PARITY_ASSERT_(OskRecRelxEntry, 16);
OSK_PARITY_ASSERT_(OskRecAstp, 20);
OSK_PARITY_ASSERT_(OskRecLcrt, 8);
OSK_PARITY_ASSERT_(OskRecBodyPart, 108);
OSK_PARITY_ASSERT_(OskRecBptd, 24);
OSK_PARITY_ASSERT_(OskRecDual, 24);
OSK_PARITY_ASSERT_(OskRecEfshData, 400);
OSK_PARITY_ASSERT_(OskRecEfsh, 464);
OSK_PARITY_ASSERT_(OskRecRfct, 12);
OSK_PARITY_ASSERT_(OskRecAnio, 16);
OSK_PARITY_ASSERT_(OskRecCams, 64);
OSK_PARITY_ASSERT_(OskRecCpth, 32);
OSK_PARITY_ASSERT_(OskRecFstp, 8);
OSK_PARITY_ASSERT_(OskRecFsts, 40);
OSK_PARITY_ASSERT_(OskRecEyes, 24);
OSK_PARITY_ASSERT_(OskRecFacx, 104);
OSK_PARITY_ASSERT_(OskRecDiseEffect, 48);
OSK_PARITY_ASSERT_(OskRecDise, 40);
#undef OSK_PARITY_ASSERT_

#endif
