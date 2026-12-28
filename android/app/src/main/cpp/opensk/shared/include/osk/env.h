/* Environment payload v1 (weather, climate, region weather, imagespace, interior lighting).
 * Owner: Agent W (contract, moved to shared by lead). Notes: docs/env/WEATHER_NOTES.md.
 *
 * One payload per pak (env.osk), key = OSK_ENV_KEY, asset type OSK_ASSET_RAW. The runtime reads it
 * once and uses it in place: every reference is an offset from the payload start or an index into
 * one of its tables. Little-endian, 8-byte aligned. Form ids are load-order resolved.
 *
 * Tables weathers, climates, imagespaces, lightings, interiors and worlds are sorted by form_id
 * ascending (binary search).
 *
 * Colours are the record's bytes (gamma space, as Skyrim LE shades), RGB.
 */
#ifndef OSK_ENV_FORMAT_H
#define OSK_ENV_FORMAT_H

#include <osk/types.h>

#define OSK_ENV_MAGIC OSK_FOURCC('O', 'S', 'K', 'E')
#define OSK_ENV_VERSION 1
/* = osk_path_key("env/env.bin") */
#define OSK_ENV_KEY_PATH "env/env.bin"
#define OSK_ENV_ROOMS_KEY_PATH "env/rooms.bin"
#define OSK_ENV_NAME_LEN 32

/* Time-of-day key columns, in record order. */
enum { OSK_TOD_SUNRISE = 0, OSK_TOD_DAY = 1, OSK_TOD_SUNSET = 2, OSK_TOD_NIGHT = 3, OSK_TOD_COUNT = 4 };

/* WTHR NAM0 colour rows, in record order. */
enum {
    OSK_WC_SKY_UPPER = 0,
    OSK_WC_FOG_NEAR = 1,
    OSK_WC_UNKNOWN = 2,
    OSK_WC_AMBIENT = 3,
    OSK_WC_SUNLIGHT = 4,
    OSK_WC_SUN = 5,
    OSK_WC_STARS = 6,
    OSK_WC_SKY_LOWER = 7,
    OSK_WC_HORIZON = 8,
    OSK_WC_EFFECT_LIGHTING = 9,
    OSK_WC_CLOUD_LOD_DIFFUSE = 10,
    OSK_WC_CLOUD_LOD_AMBIENT = 11,
    OSK_WC_FOG_FAR = 12,
    OSK_WC_SKY_STATICS = 13,
    OSK_WC_WATER_MULT = 14,
    OSK_WC_SUN_GLARE = 15,
    OSK_WC_MOON_GLARE = 16,
    OSK_WC_COUNT = 17
};

/* Directional ambient axis order of DALC / XCLL. See WEATHER_NOTES.md: the colour stored under
 * axis "minus" lights surfaces whose normal points towards "plus". */
enum { OSK_AX_XP = 0, OSK_AX_XM, OSK_AX_YP, OSK_AX_YM, OSK_AX_ZP, OSK_AX_ZM, OSK_AX_COUNT };

/* WTHR DATA classification flags. */
enum {
    OSK_WEATHERF_PLEASANT = 1u << 0,
    OSK_WEATHERF_CLOUDY = 1u << 1,
    OSK_WEATHERF_RAINY = 1u << 2,
    OSK_WEATHERF_SNOW = 1u << 3
};

typedef struct OskEnvWeather {
    u32 form_id;
    char editor_id[OSK_ENV_NAME_LEN];
    u8 color[OSK_WC_COUNT][OSK_TOD_COUNT][3];
    u8 dalc[OSK_TOD_COUNT][OSK_AX_COUNT][3];
    u8 dalc_specular[OSK_TOD_COUNT][3];
    f32 dalc_fresnel[OSK_TOD_COUNT];
    /* FNAM */
    f32 fog_day_near, fog_day_far, fog_night_near, fog_night_far;
    f32 fog_day_power, fog_night_power, fog_day_max, fog_night_max;
    /* DATA (raw bytes) */
    u8 wind_speed, trans_delta, sun_glare, sun_damage;
    u8 precip_begin, precip_end, thunder_begin, thunder_end;
    u8 thunder_freq, flags /* OSK_WEATHERF_* */, wind_dir, wind_dir_range;
    u8 lightning_color[3];
    u8 pad0;
    u32 imagespace[OSK_TOD_COUNT]; /* IMSP form ids */
    u32 precipitation;             /* MNAM: SPGD form id, 0 = none */
    u32 visual_effect;             /* NNAM: RFCT form id, 0 = none */
    u32 cloud_first, cloud_count;  /* enabled layers with a texture, into clouds[] */
} OskEnvWeather;

typedef struct OskEnvCloud {
    u64 texture_key;               /* osk_path_key("textures/...") */
    u8 layer;                      /* 0..31, Skyrim draw order */
    u8 pad0;
    s8 speed_x, speed_y;           /* raw QNAM/RNAM byte - 127 */
    u8 color[OSK_TOD_COUNT][3];    /* PNAM */
    f32 alpha[OSK_TOD_COUNT];      /* JNAM */
    u32 pad1;
} OskEnvCloud;

typedef struct OskEnvChance {
    u32 weather;                   /* index into weathers[] */
    s32 chance;
    u32 global;                    /* GLOB form id gating the entry, 0 = none */
} OskEnvChance;

typedef struct OskEnvClimate {
    u32 form_id;
    char editor_id[OSK_ENV_NAME_LEN];
    u32 chance_first, chance_count;
    /* TNAM, converted to hours */
    f32 sunrise_begin, sunrise_end, sunset_begin, sunset_end;
    u8 volatility;
    u8 moon_phase_days;            /* 0..63 */
    u8 moons;                      /* bit0 Masser, bit1 Secunda */
    u8 pad0;
    u64 sun_texture, glare_texture, stars_model;
} OskEnvClimate;

typedef struct OskEnvRegion {      /* only regions with weather data */
    u32 form_id;
    char editor_id[OSK_ENV_NAME_LEN];
    u32 world_form_id;
    u8 priority, override_flag, pad0[2];
    u32 chance_first, chance_count;
    u32 poly_first, poly_count;    /* into polys[] */
} OskEnvRegion;

typedef struct OskEnvPoly { u32 point_first, point_count; } OskEnvPoly;
typedef struct OskEnvPoint { f32 x, y; } OskEnvPoint;

typedef struct OskEnvImagespace {
    u32 form_id;
    char editor_id[OSK_ENV_NAME_LEN];
    /* HNAM */
    f32 eye_adapt_speed, bloom_blur_radius, bloom_threshold, bloom_scale;
    f32 receive_bloom_threshold, white, sunlight_scale, sky_scale, eye_adapt_strength;
    /* CNAM */
    f32 saturation, brightness, contrast;
    /* TNAM */
    f32 tint_amount, tint[3];
} OskEnvImagespace;

/* Interior lighting block (CELL XCLL / LGTM DATA). */
typedef struct OskEnvLighting {
    u8 ambient[3], pad0;
    u8 directional[3], pad1;
    u8 fog_near_color[3], pad2;
    u8 fog_far_color[3], pad3;
    f32 fog_near, fog_far, fog_power, fog_max;
    f32 clip_distance;
    s32 dir_rot_xy, dir_rot_z;     /* degrees */
    f32 dir_fade;
    f32 light_fade_begin, light_fade_end;
    u8 dalc[OSK_AX_COUNT][3];
    u8 specular[3];
    u8 pad4[3];
    f32 fresnel;
} OskEnvLighting;

typedef struct OskEnvTemplate {    /* LGTM */
    u32 form_id;
    char editor_id[OSK_ENV_NAME_LEN];
    OskEnvLighting light;
} OskEnvTemplate;

enum { OSK_ENV_INTERIORF_SHOW_SKY = 1u << 0, OSK_ENV_INTERIORF_SKY_LIGHTING = 1u << 1 };

typedef struct OskEnvInterior {    /* CELL, with LTMP inheritance already applied */
    u32 form_id;
    u32 lighting_template;
    u32 imagespace;                /* XCIM, 0 = none */
    u32 sky_region;                /* XCCM: REGN supplying sky/weather, 0 = none */
    u32 flags;                     /* OSK_ENV_INTERIORF_* */
    OskEnvLighting light;
} OskEnvInterior;

typedef struct OskEnvWorld {
    u32 form_id;
    u32 climate;                   /* resolved through the parent worldspace; 0 = none */
    u32 parent;                    /* WNAM parent worldspace (shares its weather regions), 0 = none */
} OskEnvWorld;

typedef struct OskEnvTable { u32 offset, count; } OskEnvTable;

typedef struct OskEnvHeader {
    u32 magic;
    u16 version;
    u16 header_size;
    u32 total_size;
    /* globals / game settings */
    f32 timescale;                 /* GLOB TimeScale */
    f32 start_hour;                /* GLOB GameHour */
    f32 start_days_passed;         /* GLOB GameDaysPassed */
    f32 sun_x_extreme, sun_y_extreme, sun_z_extreme, sun_dir_x_extreme; /* GMST fSun* */
    f32 weather_trans_accel;       /* GMST fWeatherTransAccel */
    u32 default_climate;           /* form id of "DefaultClimate" */
    OskEnvTable weathers;          /* OskEnvWeather */
    OskEnvTable clouds;            /* OskEnvCloud */
    OskEnvTable chances;           /* OskEnvChance */
    OskEnvTable climates;          /* OskEnvClimate */
    OskEnvTable regions;           /* OskEnvRegion */
    OskEnvTable polys;             /* OskEnvPoly */
    OskEnvTable points;            /* OskEnvPoint */
    OskEnvTable imagespaces;       /* OskEnvImagespace */
    OskEnvTable templates;         /* OskEnvTemplate */
    OskEnvTable interiors;         /* OskEnvInterior */
    OskEnvTable worlds;            /* OskEnvWorld */
} OskEnvHeader;

/* "env/rooms.bin": the room markers (REFR with XRMR) that have a lighting template (LNAM) or an imagespace (INAM) of
 * their own, which replace the cell's while the camera is in the room. u32 magic, u32 count, then the table sorted by
 * ref; the template and imagespace are looked up in env/env.bin. */
/* Weather clouds: the cloud banks placed around the mountains (STATs a WTHR names in its TNAM list). The game shows a
 * placed one only while the current weather lists it, faded over by the weather's transition (TESV.exe 0x592c40), and
 * gives it the sky's "sky statics" colour (NAM0 row 13) as external emittance (0x4d1f60). Entry of env.osk, optional:
 * OskEnvCloudHeader, OskEnvCloudBase[base_count] and OskEnvCloudWeather[weather_count], both sorted by form id, then
 * OskEnvCloudRef[ref_count] by worldspace: the placed ones (without those a script or an enable parent switches: they stay
 * in their cells), which are there at any distance. */
#define OSK_ENV_CLOUDS_KEY_PATH "env/clouds.bin"
#define OSK_ENV_CLOUDS_MAGIC OSK_FOURCC('O', 'S', 'K', 'C')
#define OSK_ENV_CLOUD_SETS 32u /* different TNAM lists (Skyrim.esm: 4, one of them empty) */
typedef struct OskEnvCloudHeader { u32 magic, base_count, weather_count, ref_count; } OskEnvCloudHeader; /* 16 B */
typedef struct OskEnvCloudBase { u32 form_id, sets; } OskEnvCloudBase;          /* STAT; bit k: list k names it */
typedef struct OskEnvCloudWeather { u32 form_id, set; } OskEnvCloudWeather;     /* WTHR; its list */

typedef struct OskEnvCloudRef { u64 mesh_key; u32 world_form_id, base; f32 world[12]; } OskEnvCloudRef; /* 64 B; base: index */

#define OSK_ENV_ROOMS_MAGIC OSK_FOURCC('O', 'S', 'K', 'N')
typedef struct OskEnvRoom {
    u32 ref;
    u32 lighting_template;         /* LGTM, 0 = the cell's lighting */
    u32 imagespace;                /* IMGS, 0 = the cell's */
} OskEnvRoom;

OSK_STATIC_ASSERT(sizeof(OskEnvCloud) == 48, "OskEnvCloud size");
OSK_STATIC_ASSERT(sizeof(OskEnvChance) == 12, "OskEnvChance size");
OSK_STATIC_ASSERT(sizeof(OskEnvLighting) == 84, "OskEnvLighting size");
OSK_STATIC_ASSERT(sizeof(OskEnvInterior) == 104, "OskEnvInterior size");
OSK_STATIC_ASSERT(sizeof(OskEnvWeather) % 4 == 0, "OskEnvWeather align");
OSK_STATIC_ASSERT(sizeof(OskEnvHeader) == 136, "OskEnvHeader size");

#endif
