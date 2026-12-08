/* Soundscape table "OSSC" v1 (contract v1; owner Agent H2, adopted 2026-12-08). One payload in soundscape.osk:
 *   key  = OSK_SSC_KEY, type = OSK_ASSET_RECORDS
 * Built by tools/oskc osk-soundscape from MUSC/MUST (music), REGN RDAT type 7 (region sounds + music),
 * WTHR SNAM (weather sounds), CELL XCLR/XCMO (per-cell regions + music), REFR of SOUN/ACTI/MSTT/LIGH with a
 * sound (positional emitters), FSTS/FSTP/IPDS/IPCT/MATT (footsteps by Havok material CRC).
 *
 * Layout: OskSscHeader, then sections addressed by OskSscHeader.sec[OSK_SSC_SEC_*] {offset from payload start,
 * count}. Everything is u32/f32/u64 with natural alignment (the u64 fields are 8-aligned), no pointers.
 * Sound ids are SNDR or SOUN form ids; the runtime resolves them through the sounds.osk descriptor bank
 * (osk_audio_find_desc handles both). Music keys are osk_path_key("music/....xwm"), the music.osk keys.
 *
 * Time-of-day conditions (CTDA GetCurrentTime, function 18) are flattened offline into a 48-bit mask of
 * half-hours (bit h = condition holds at hour h/2 + 0.25). Other condition functions are not evaluated:
 * they count as true and set OSK_SSC_TRK_UNKNOWN_COND / OSK_SSC_RS_UNKNOWN_COND.
 */
#ifndef OSK_SOUNDSCAPE_FORMAT_H
#define OSK_SOUNDSCAPE_FORMAT_H

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/types.h>

#define OSK_SSC_MAGIC OSK_FOURCC('O', 'S', 'S', 'C')
#define OSK_SSC_VERSION 1
#define OSK_SSC_KEY osk_synth_key(OSK_ASSET_RECORDS, OSK_SSC_MAGIC, 0, 0)
#define OSK_SSC_NONE 0xFFFFFFFFu
#define OSK_SSC_ALL_HOURS 0xFFFFFFFFFFFFull /* 48 bits */

enum {
    OSK_SSC_SEC_MUSIC_TYPES = 0, /* OskSscMusicType[], sorted by form_id */
    OSK_SSC_SEC_TRACKS,          /* OskSscTrack[], sorted by form_id */
    OSK_SSC_SEC_REFS,            /* u32[]: track indices (music types, palettes), region indices (cells) */
    OSK_SSC_SEC_REGIONS,         /* OskSscRegion[], sorted by form_id */
    OSK_SSC_SEC_REGION_SOUNDS,   /* OskSscRegionSound[] */
    OSK_SSC_SEC_WEATHER_SOUNDS,  /* OskSscWeatherSound[], sorted by weather_form_id */
    OSK_SSC_SEC_CELLS,           /* OskSscCell[], sorted by (world, grid_y, grid_x); interiors: world 0, by form_id */
    OSK_SSC_SEC_EMITTERS,        /* OskSscEmitter[] grouped per cell */
    OSK_SSC_SEC_FOOTSTEPS,       /* OskSscFootstep[], sorted by material_crc (0 = default) */
    OSK_SSC_SEC_COUNT
};

typedef struct OskSscSection {
    u32 offset;
    u32 count;
} OskSscSection;

typedef struct OskSscHeader {
    u32 magic;
    u16 version;
    u16 header_size;
    OskSscSection sec[OSK_SSC_SEC_COUNT];
    u32 world_music_type[2]; /* world form id, music type index for exteriors without cell/region music */
    u32 reserved[4];
} OskSscHeader;
OSK_STATIC_ASSERT(sizeof(OskSscHeader) == 8 + 8 * OSK_SSC_SEC_COUNT + 24, "OskSscHeader size");

enum { /* OskSscMusicType.kind (classified from the editor id) */
    OSK_SSC_MUS_OTHER = 0,
    OSK_SSC_MUS_EXPLORE,
    OSK_SSC_MUS_TOWN,
    OSK_SSC_MUS_DUNGEON,
    OSK_SSC_MUS_COMBAT,
    OSK_SSC_MUS_TAVERN,
    OSK_SSC_MUS_SPECIAL, /* discovery, reward, stinger, death, level up: plays once */
    OSK_SSC_MUS_SILENT   /* _NONE */
};

enum { /* OskSscMusicType.flags = MUSC FNAM */
    OSK_SSC_MUSF_PLAYS_ONE = 0x01,
    OSK_SSC_MUSF_ABRUPT = 0x02,
    OSK_SSC_MUSF_CYCLE = 0x04,
    OSK_SSC_MUSF_KEEP_ORDER = 0x08,
    OSK_SSC_MUSF_DUCKS = 0x20
};

typedef struct OskSscMusicType {
    u32 form_id;
    u32 flags;        /* OSK_SSC_MUSF_* */
    u16 priority;     /* PNAM @0 (lower = more important in Skyrim; passed through) */
    u16 ducking_cdb;  /* PNAM @2, 1/100 dB */
    f32 fade;         /* WNAM seconds (0 = engine default) */
    u32 first_track;  /* into REFS: track indices in TNAM order */
    u32 track_count;
    u8 kind;          /* OSK_SSC_MUS_* */
    u8 pad[3];
    char name[28];    /* editor id, truncated, NUL-terminated */
} OskSscMusicType;    /* 56 B */
OSK_STATIC_ASSERT(sizeof(OskSscMusicType) == 56, "OskSscMusicType size");

enum { OSK_SSC_TRK_SINGLE = 0, OSK_SSC_TRK_SILENT = 1, OSK_SSC_TRK_PALETTE = 2 };
enum { OSK_SSC_TRK_UNKNOWN_COND = 1u << 0, OSK_SSC_TRK_MISSING = 1u << 1 /* ANAM not in music.osk */ };

typedef struct OskSscTrack {
    u64 key;          /* music.osk key of ANAM (".wav" in the record -> ".xwm"), 0 for silent/palette */
    u64 hour_mask;    /* OSK_SSC_ALL_HOURS when unconditional */
    u32 form_id;
    u8 type;          /* OSK_SSC_TRK_* */
    u8 flags;         /* OSK_SSC_TRK_* flags */
    u16 pad;
    f32 duration;     /* FLTV: silent length / palette length, 0 = play to end */
    f32 fade_out;     /* DNAM */
    u32 first_child;  /* palettes: into REFS (SNAM order, null entries dropped) */
    u32 child_count;
    char name[24];
} OskSscTrack;        /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskSscTrack) == 64, "OskSscTrack size");

typedef struct OskSscRegion {
    u32 form_id;
    u32 world;
    u32 music_type;   /* RDMO as a music type index, OSK_SSC_NONE */
    u32 first_sound;  /* REGION_SOUNDS */
    u32 sound_count;
    u8 priority;      /* RDAT (type 7) priority */
    u8 pad[3];
} OskSscRegion;       /* 24 B */

enum { /* OskSscRegionSound.flags low bits = RDSA flags */
    OSK_SSC_RS_PLEASANT = 1u << 0,
    OSK_SSC_RS_CLOUDY = 1u << 1,
    OSK_SSC_RS_RAINY = 1u << 2,
    OSK_SSC_RS_SNOWY = 1u << 3,
    OSK_SSC_RS_UNKNOWN_COND = 1u << 16
};

typedef struct OskSscRegionSound {
    u64 hour_mask;    /* from the SNDR's GetCurrentTime conditions */
    u32 sound;        /* SNDR/SOUN form id */
    u32 flags;        /* OSK_SSC_RS_* */
    f32 chance;       /* RDSA chance: 1 = continuous bed, < 1 = random one-shot */
    u32 pad;
} OskSscRegionSound;  /* 24 B */

enum { OSK_SSC_WS_DEFAULT = 0, OSK_SSC_WS_PRECIP = 1, OSK_SSC_WS_WIND = 2, OSK_SSC_WS_THUNDER = 3 };

typedef struct OskSscWeatherSound {
    u32 weather_form_id;
    u32 sound;
    u32 type;         /* OSK_SSC_WS_* (WTHR SNAM @4) */
} OskSscWeatherSound; /* 12 B */

enum { /* OskSscCell.flags */
    OSK_SSC_CELL_TOWN = 1u << 0,          /* XLCN location has keyword LocTypeTown or LocTypeCity */
    OSK_SSC_CELL_MUSIC_INFERRED = 1u << 1 /* music_type is the engine's town policy, not the cell's XCMO */
};

typedef struct OskSscCell {
    u32 form_id;
    u32 world;        /* 0 = interior */
    s16 grid_x, grid_y;
    u32 music_type;   /* XCMO as an index (or the town music type, see flags), OSK_SSC_NONE */
    u32 location;     /* XLCN form id, 0 = none */
    u32 flags;        /* OSK_SSC_CELL_* */
    u32 first_region; /* into REFS (XCLR, only regions with sound data) */
    u32 region_count;
    u32 first_emitter;
    u32 emitter_count;
} OskSscCell;         /* 40 B */
OSK_STATIC_ASSERT(sizeof(OskSscCell) == 40, "OskSscCell size");

enum { /* OskSscEmitter.base_type */
    OSK_SSC_EMIT_SOUN = 0,
    OSK_SSC_EMIT_ACTI = 1,
    OSK_SSC_EMIT_MSTT = 2,
    OSK_SSC_EMIT_LIGH = 3
};

typedef struct OskSscEmitter {
    f32 pos[3];
    u32 sound;        /* SOUN form id (marker) or SNAM of the base */
    u32 ref_form_id;
    u16 base_type;    /* OSK_SSC_EMIT_* */
    u16 flags;        /* bit0 initially disabled */
} OskSscEmitter;      /* 24 B */

typedef struct OskSscFootstep {
    u32 material_crc; /* SkyrimHavokMaterial CRC as in OskColShapeExt material tables; 0 = default */
    u32 walk;         /* SNDR form ids, 0 = none */
    u32 run;
    u32 sneak;
} OskSscFootstep;     /* 16 B */

static inline const void *osk_ssc_section(const void *payload, u32 sec, u32 *count) {
    const OskSscHeader *h = (const OskSscHeader *)payload;
    if (count) *count = h->sec[sec].count;
    return (const u8 *)payload + h->sec[sec].offset;
}

/* Bit for an hour in [0, 24). */
static inline u64 osk_ssc_hour_bit(f32 hour) {
    int h = (int)(hour * 2.0f);
    if (h < 0) h = 0;
    if (h > 47) h = 47;
    return 1ull << h;
}

#endif
