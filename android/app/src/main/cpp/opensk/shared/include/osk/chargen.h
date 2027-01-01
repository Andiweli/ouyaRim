/* OSKG character-creation data (T-CHARGEN, contract v1). Written by `osk-chargen` from the user's own Skyrim.esm +
 * Meshes BSA (never committed); read by engine/chargen.
 *
 * chargen.osk is an OSKP pak:
 *   OSK_CG_KEY_INDEX        RECORDS  OskCgIndex: races, head parts, presets, colours, tint layers, labels (loaded whole)
 *   osk_cg_mesh_key(model_id)  MESH  skinned OSKM of a head part model (osk-skin conversion, same skeleton binding);
 *                                    model_id = low 32 bits of osk_path_key(model path), shared by the HDPTs using it
 *   osk_cg_morph_key(model_id) RECORDS OskCgMorphHeader: the model's FaceGen morphs mapped onto that OSKM's vertices
 *   osk_cg_tint_key(race, sex) RECORDS OskCgTintSamples: the race's tint masks sampled at the face part's vertices
 * Race skin meshes (bodies, hands, feet, tails of the 10 races, _0 and _1) are stored under their normal path keys.
 * chargen_tex.osk holds the textures the head parts and skins use (normal OSKT, path keys).
 *
 * Morphs: the runtime builds a part's final positions on the CPU once per change ("upload once"):
 *   p[o] = oskm_pos[o] + sum_m w_m * scale_m * delta_m[remap[o]]   (o = OSKM vertex, remap = .tri vertex)
 * with the race morph ("NordRace", w = 1), the chargen sliders (two morphs per slider, see OSK_CG_SLIDER_MORPHS) and
 * the type presets ("NoseType3", w = 1). Expression/phoneme morphs are not stored.
 *
 * Strings are bytes in the game's code page (the HUD fonts are indexed by Latin-1 codes); offsets into the index's
 * string pool, 0 = empty. Little endian, 4-byte aligned tables. */
#ifndef OSK_SHARED_CHARGEN_H
#define OSK_SHARED_CHARGEN_H

#include "hash.h"
#include "pak.h"
#include "types.h"
#include <osk/le_begin.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_CG_MAGIC OSK_FOURCC('O', 'S', 'K', 'G')
#define OSK_CG_MORPH_MAGIC OSK_FOURCC('O', 'S', 'K', 'F')
#define OSK_CG_TINTS_MAGIC OSK_FOURCC('O', 'S', 'K', 'T')
#define OSK_CG_VERSION 1
#define OSK_CG_MORPH_NAME 24
#define OSK_CG_FACE_MORPHS 19 /* NPC_ NAM9 */

static inline u64 osk_cg_index_key(void) {
    return osk_synth_key(OSK_ASSET_RECORDS, OSK_FOURCC('C', 'G', 'E', 'N'), OSK_FOURCC('I', 'N', 'D', 'X'), 0);
}
static inline u64 osk_cg_mesh_key(u32 model_id) {
    return osk_synth_key(OSK_ASSET_MESH, OSK_FOURCC('C', 'G', 'H', 'P'), model_id, 0);
}
static inline u64 osk_cg_morph_key(u32 model_id) {
    return osk_synth_key(OSK_ASSET_RECORDS, OSK_FOURCC('C', 'G', 'M', 'R'), model_id, 0);
}
static inline u64 osk_cg_tint_key(u32 race, u32 sex) {
    return osk_synth_key(OSK_ASSET_RECORDS, OSK_FOURCC('C', 'G', 'T', 'S'), race, sex);
}

/* HDPT PNAM */
enum { OSK_CG_HP_MISC = 0, OSK_CG_HP_FACE = 1, OSK_CG_HP_EYES = 2, OSK_CG_HP_HAIR = 3, OSK_CG_HP_FACIAL_HAIR = 4,
       OSK_CG_HP_SCAR = 5, OSK_CG_HP_BROWS = 6, OSK_CG_HP_TYPES = 7 };
/* HDPT DATA flags */
enum { OSK_CG_HPF_PLAYABLE = 0x1, OSK_CG_HPF_MALE = 0x2, OSK_CG_HPF_FEMALE = 0x4, OSK_CG_HPF_EXTRA = 0x8,
       OSK_CG_HPF_SOLID_TINT = 0x10, OSK_CG_HPF_HAS_MESH = 0x80 /* converter: mesh + morph payloads present */ };

/* RACE TINP tint mask types */
enum { OSK_CG_TINT_NONE = 0, OSK_CG_TINT_LIP, OSK_CG_TINT_CHEEK, OSK_CG_TINT_EYELINER, OSK_CG_TINT_EYE_UPPER,
       OSK_CG_TINT_EYE_LOWER, OSK_CG_TINT_SKIN_TONE, OSK_CG_TINT_WAR_PAINT, OSK_CG_TINT_FROWN, OSK_CG_TINT_CHEEK_LOWER,
       OSK_CG_TINT_NOSE, OSK_CG_TINT_CHIN, OSK_CG_TINT_NECK, OSK_CG_TINT_FOREHEAD, OSK_CG_TINT_DIRT,
       OSK_CG_TINT_TYPES };

/* Menu categories (sRSMRace .. sRSMMouth) */
enum { OSK_CG_CAT_RACE = 0, OSK_CG_CAT_BODY, OSK_CG_CAT_HEAD, OSK_CG_CAT_FACE, OSK_CG_CAT_EYES, OSK_CG_CAT_BROW,
       OSK_CG_CAT_MOUTH, OSK_CG_CAT_COUNT };

/* Sliders, in the game's GMST order (sRSMSex .. sRSMForeheadColor). Labels: OskCgIndex labels[OSK_CG_LABEL_SLIDER + id]. */
enum {
    OSK_CG_S_SEX = 0, OSK_CG_S_WEIGHT, OSK_CG_S_AGE, OSK_CG_S_PRESETS, OSK_CG_S_SKIN_TONE, OSK_CG_S_NOSE_TYPE,
    OSK_CG_S_EYE_SHAPE, OSK_CG_S_EYE_COLOR, OSK_CG_S_BROW_TYPE, OSK_CG_S_MOUTH_SHAPE, OSK_CG_S_HAIR, OSK_CG_S_HAIR_COLOR,
    OSK_CG_S_FACIAL_HAIR, OSK_CG_S_FACIAL_HAIR_COLOR, OSK_CG_S_SCARS, OSK_CG_S_WAR_PAINT, OSK_CG_S_WAR_PAINT_COLOR,
    OSK_CG_S_COMPLEXION, OSK_CG_S_COMPLEXION_COLOR, OSK_CG_S_DIRT, OSK_CG_S_DIRT_COLOR,
    /* morph sliders (-1..1): OSK_CG_S_NOSE_LENGTH .. OSK_CG_S_EYE_DEPTH */
    OSK_CG_S_NOSE_LENGTH, OSK_CG_S_NOSE_HEIGHT, OSK_CG_S_JAW_WIDTH, OSK_CG_S_JAW_HEIGHT, OSK_CG_S_JAW_FORWARD,
    OSK_CG_S_CHEEK_HEIGHT, OSK_CG_S_CHEEK_WIDTH, OSK_CG_S_EYE_WIDTH, OSK_CG_S_EYE_HEIGHT, OSK_CG_S_BROW_HEIGHT,
    OSK_CG_S_BROW_WIDTH, OSK_CG_S_BROW_FORWARD, OSK_CG_S_MOUTH_HEIGHT, OSK_CG_S_MOUTH_FORWARD, OSK_CG_S_CHIN_WIDTH,
    OSK_CG_S_CHIN_LENGTH, OSK_CG_S_CHIN_FORWARD, OSK_CG_S_EYE_DEPTH,
    /* tint colour sliders (palette index, 0 = off) */
    OSK_CG_S_LIP_COLOR, OSK_CG_S_CHEEK_COLOR, OSK_CG_S_EYELINER_COLOR, OSK_CG_S_EYE_SHADOW, OSK_CG_S_EYE_TINT,
    OSK_CG_S_LAUGH_LINES, OSK_CG_S_CHEEK_COLOR_LOWER, OSK_CG_S_NOSE_COLOR, OSK_CG_S_CHIN_COLOR, OSK_CG_S_NECK_COLOR,
    OSK_CG_S_FOREHEAD_COLOR,
    OSK_CG_S_COUNT
};
#define OSK_CG_S_MORPH_FIRST OSK_CG_S_NOSE_LENGTH
#define OSK_CG_S_MORPH_COUNT (OSK_CG_S_EYE_DEPTH - OSK_CG_S_NOSE_LENGTH + 1)

/* Label ids: 0..OSK_CG_S_COUNT-1 sliders, then categories, then UI strings. */
enum {
    OSK_CG_LABEL_SLIDER = 0,
    OSK_CG_LABEL_CAT = OSK_CG_S_COUNT,
    OSK_CG_LABEL_NAME = OSK_CG_LABEL_CAT + OSK_CG_CAT_COUNT, /* "NAME" ($NAME, Translate_<lang>.txt) */
    OSK_CG_LABEL_RACE_CAPS,                                  /* "RACE" */
    OSK_CG_LABEL_DONE,                                       /* "Done" */
    OSK_CG_LABEL_BACK,                                       /* "Back" */
    OSK_CG_LABEL_MALE,                                       /* "Male" (GMST sMale) */
    OSK_CG_LABEL_FEMALE,                                     /* "Female" (GMST sFemale) */
    OSK_CG_LABEL_CONFIRM_PRESET,                             /* sRSMConfirmDestruction */
    OSK_CG_LABEL_NAME_WARNING,                               /* sRSMNameWarning ("Start game as %s?") */
    OSK_CG_LABEL_FINISHED,                                   /* sRSMConfirm ("Finish and name your character?") */
    OSK_CG_LABEL_YES,                                        /* sYes */
    OSK_CG_LABEL_NO,                                         /* sNo */
    OSK_CG_LABEL_COUNT
};

typedef struct OskCgIndex {
    u32 magic;   /* OSK_CG_MAGIC */
    u16 version; /* OSK_CG_VERSION */
    u16 race_count;
    u16 part_count;
    u16 preset_count;
    u16 color_count;
    u16 label_count;   /* OSK_CG_LABEL_COUNT */
    u32 races_off;     /* OskCgRace[race_count], playable races sorted by name */
    u32 parts_off;     /* OskCgPart[part_count], sorted by form id */
    u32 presets_off;   /* OskCgPreset[preset_count] */
    u32 colors_off;    /* OskCgColor[color_count], sorted by form id */
    u32 tints_off;     /* OskCgTint[tint_count] */
    u32 tint_count;
    u32 list_off;      /* u32 pool (lists) */
    u32 list_count;
    u32 labels_off;    /* u32 string offsets[label_count] */
    u32 strings_off;   /* NUL-terminated strings */
    u32 strings_size;
    u32 reserved[4];
} OskCgIndex;

typedef struct OskCgRaceSex {
    u32 parts_first, parts_count;       /* list: default head parts (RACE HEAD) */
    u32 presets_first, presets_count;   /* list: preset table indices (RPRM / RPRF) */
    u32 hair_first, hair_count;         /* list: colour table indices (AHCM / AHCF) */
    u32 tints_first, tints_count;       /* tint table range (TINI order) */
    u32 face_sets_first, face_sets_count; /* list: TXST form ids (FTSM / FTSF, "Complexion") */
    u32 skin_first, skin_count;         /* list: string offsets of the race skin ARMA models ("..._1.nif": the runtime
                                           picks _0 / _1 by weight), each with the race's own look after tabs: biped slots
                                           (hex), diffuse, normal and subsurface texture paths (empty = the model's) */
    u32 face_part;                      /* HDPT form of the default face part (morph + tint target) */
    f32 height;                         /* DATA height */
    u64 skeleton_key;                   /* osk_path_key of the skeleton .nif (anims.osk: .hkx) */
} OskCgRaceSex;                         /* 64 B */

typedef struct OskCgRace {
    u32 form;
    u32 flags;        /* RACE DATA flags (0x1 playable, 0x4 child ...) */
    u32 name;         /* FULL */
    u32 desc;         /* DESC */
    u32 edid;         /* EDID = the race morph name in <part>races.tri ("NordRace") */
    u32 vampire_eyes; /* list + 1: HDPT of the eyes its vampires have, male and female (0 = none) */
    OskCgRaceSex sex[2]; /* 0 male, 1 female */
} OskCgRace;          /* 152 B */

typedef struct OskCgPart {
    u32 form;
    u32 name;         /* FULL (may be empty) */
    u32 edid;
    u32 model;        /* normalised mesh path */
    u8 type;          /* OSK_CG_HP_* */
    u8 flags;         /* OSK_CG_HPF_* */
    u16 extra_count;  /* HNAM extra parts */
    u32 extra_first;  /* list: HDPT form ids */
    u32 races_first, races_count; /* list: race forms the part is valid for (RNAM form list) */
    u32 texture_set;  /* TNAM TXST form (0 = the NIF's own textures) */
    u32 color;        /* CNAM colour form (0 = none) */
    u32 vertex_count; /* OSKM vertices (0 when no mesh) */
    u32 model_id;     /* osk_cg_mesh_key / osk_cg_morph_key */
    u32 pad;
    u64 diffuse_key;  /* TNAM TX00 (osk_path_key), 0 = keep the NIF material's */
    u64 normal_key;   /* TNAM TX01 */
} OskCgPart;          /* 72 B */

typedef struct OskCgColor {
    u32 form;
    u32 rgba;         /* CNAM, R in byte 0 */
    u32 name;         /* FULL */
    u32 flags;        /* FNAM (0x1 playable / remappable) */
} OskCgColor;

typedef struct OskCgTint {
    u32 mask;         /* tint mask texture path */
    u16 index;        /* TINI */
    u8 type;          /* OSK_CG_TINT_* */
    u8 pad;
    u32 presets_first, presets_count; /* list: triples (colour table index, f32 bits default value, TIRS index) */
    u32 default_preset; /* TIND (index into the presets, 0xFFFF = none) */
} OskCgTint;          /* 20 B */

typedef struct OskCgPreset {
    u32 form;
    u32 race;
    u32 name;
    u8 female;
    u8 pad[3];
    f32 weight;       /* NAM7 0..100 */
    f32 height;       /* NAM6 */
    u32 hair_color;   /* colour table index + 1 (0 = race default) */
    u32 parts_first, parts_count; /* list: HDPT forms (PNAM) */
    f32 morph[OSK_CG_FACE_MORPHS]; /* NAM9 */
    u32 face_parts[4];             /* NAMA: nose, unknown, eyes, mouth */
    f32 skin_tone[3];              /* QNAM rgb 0..1 */
    u32 tints_first, tints_count;  /* list: quads (TINI, colour rgba, f32 bits value, TIAS) */
    u32 face_set;                  /* FTST */
} OskCgPreset;

/* ---- per head part morph payload ---- */
typedef struct OskCgMorphHeader {
    u32 magic;          /* OSK_CG_MORPH_MAGIC */
    u16 version;
    u16 morph_count;
    u32 src_vertex_count;  /* .tri vertices */
    u32 out_vertex_count;  /* OSKM vertices (osk_cg_mesh_key) */
    u32 remap_off;      /* u16 src vertex per OSKM vertex (0xFFFF = not morphed) */
    u32 base_off;       /* 0 (reserved: the OSKM positions are the base) */
    u32 morphs_off;     /* OskCgMorph[morph_count], sorted by name */
    u32 deltas_off;     /* OskCgDelta pool */
    u32 delta_count;
    f32 match_max_err;  /* largest OSKM vertex -> .tri vertex match distance (units) */
    u32 reserved[2];
} OskCgMorphHeader;

enum { OSK_CG_MK_RACE = 0, OSK_CG_MK_CHARGEN = 2 };

typedef struct OskCgMorph {
    char name[OSK_CG_MORPH_NAME];
    u8 kind;            /* OSK_CG_MK_* */
    u8 pad[3];
    f32 scale;
    u32 first_delta, delta_count; /* sparse non-zero deltas */
} OskCgMorph;           /* 40 B */

typedef struct OskCgDelta {
    u16 vertex;         /* source vertex */
    s16 d[3];           /* position += d * scale */
} OskCgDelta;

/* ---- tint masks sampled per face vertex (per race and sex) ---- */
typedef struct OskCgTintSamples {
    u32 magic;          /* OSK_CG_TINTS_MAGIC */
    u16 version;
    u16 tint_count;     /* == race tints_count (same order) */
    u32 face_part;      /* HDPT the samples belong to */
    u32 vertex_count;   /* OSKM vertices of that part */
    /* u8 mask[tint_count][vertex_count] follows (0..255 coverage at the vertex UV, bilinear, mip of ~64 texels) */
} OskCgTintSamples;

#ifdef __cplusplus
}
#endif

#include <osk/le_end.h>

#endif
