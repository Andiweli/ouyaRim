/* PROPOSED CONTRACT (Agent H): sound payload formats v1. Lead: move to shared/include/osk/audio.h and
 * repoint engine/audio/audio_format.h (the only include of this file by the runtime) and
 * tools/oskc/audio_encode.h.
 *
 * Packs: sounds.osk (SFX + ambience + descriptor bank), music.osk, voices.osk.
 *   OSK_ASSET_SOUND  key = osk_path_key(original path incl. extension: .wav / .xwm / .fuz)
 *   OSK_ASSET_RAW    key = osk_path_key(original .fuz path with ".fuz" replaced by ".lip"): lip data
 *                    copied verbatim from the .fuz (future lip sync)
 *   OSK_ASSET_RECORDS key = OSK_SOUND_BANK_KEY: sound descriptors from SNDR/SOPM/SOUN (sounds.osk)
 *
 * Sound payload: [OskSoundHeader 48 B][data]. Data is IMA ADPCM in fixed blocks so the runtime can
 * start decoding at any block (loops, streaming) without history:
 *   block group = channels * block_bytes, channel 0 first
 *   channel block = [s16 predictor][u8 step_index][u8 0][(block_bytes - 4) bytes of 4-bit codes]
 *   codes are consumed low nibble first; block_frames = (block_bytes - 4) * 2
 * The last block is padded; num_frames is authoritative.
 */
#ifndef OSK_AUDIO_FORMAT_H
#define OSK_AUDIO_FORMAT_H

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/types.h>

#define OSK_SOUND_MAGIC OSK_FOURCC('O', 'S', 'N', 'D')
#define OSK_SOUND_VERSION 1

#define OSK_SOUND_BLOCK_BYTES 256u /* per channel */
#define OSK_SOUND_BLOCK_FRAMES ((OSK_SOUND_BLOCK_BYTES - 4u) * 2u) /* 504 */
#define OSK_SOUND_MAX_CHANNELS 2u

enum { /* OskSoundHeader.codec */
    OSK_SOUND_IMA_ADPCM = 1,
    OSK_SOUND_MP3 = 2 /* reserved: sceAudiodec path, not produced or decoded in v1 */
};

enum { /* OskSoundHeader.flags */
    OSK_SOUND_F_LOOP = 1u << 0,   /* source had a smpl loop or its descriptor loops */
    OSK_SOUND_F_STREAM = 1u << 1  /* intended to be streamed rather than held resident */
};

typedef struct OskSoundHeader {
    u32 magic;
    u16 version;
    u16 header_size;
    u8 codec;
    u8 channels;
    u8 flags;
    u8 reserved0;
    u32 sample_rate;
    u32 num_frames;
    u32 loop_start;  /* frames; valid when OSK_SOUND_F_LOOP */
    u32 loop_end;    /* exclusive, <= num_frames */
    u16 block_bytes; /* per channel */
    u16 block_frames;
    u32 data_offset; /* from payload start */
    u32 data_size;
    u32 reserved1[2];
} OskSoundHeader;
OSK_STATIC_ASSERT(sizeof(OskSoundHeader) == 48, "OskSoundHeader size");

/* ---- descriptor bank ---- */
#define OSK_SOUND_BANK_MAGIC OSK_FOURCC('O', 'S', 'D', 'B')
#define OSK_SOUND_BANK_VERSION 1
#define OSK_SOUND_BANK_KEY osk_synth_key(OSK_ASSET_RECORDS, OSK_SOUND_BANK_MAGIC, 0, 0)

enum { /* mixer volume categories */
    OSK_SCAT_SFX = 0,
    OSK_SCAT_AMBIENT,
    OSK_SCAT_MUSIC,
    OSK_SCAT_VOICE,
    OSK_SCAT_UI,
    OSK_SCAT_COUNT
};

enum { /* OskSoundDesc.flags */
    OSK_SDESC_LOOP = 1u << 0,
    OSK_SDESC_3D = 1u << 1 /* SOPM attenuates with distance */
};

typedef struct OskSoundDesc { /* one per SNDR, sorted by form_id */
    u32 form_id;
    u32 edid_hash;  /* osk_sound_name_hash(editor id) */
    u32 first_file; /* index into the file key array */
    u16 file_count; /* random variants */
    u8 category;    /* OSK_SCAT_* */
    u8 flags;       /* OSK_SDESC_* */
    f32 min_distance, max_distance; /* Skyrim units (SOPM ANAM) */
    u8 curve[5];                    /* volume percent at 5 evenly spaced points min..max */
    u8 priority;                    /* SNDR BNAM byte, passed through */
    s8 freq_shift_pct;
    u8 freq_var_pct;
    u16 static_atten_cdb; /* 1/100 dB */
    u8 db_var;
    u8 reserved;
} OskSoundDesc;
OSK_STATIC_ASSERT(sizeof(OskSoundDesc) == 36, "OskSoundDesc size");

typedef struct OskSoundAlias { /* SOUN -> descriptor, sorted by soun_form_id */
    u32 soun_form_id;
    u32 desc_index;
} OskSoundAlias;

typedef struct OskSoundBankHeader {
    u32 magic;
    u16 version;
    u16 header_size;
    u32 desc_count;
    u32 desc_offset; /* OskSoundDesc[] */
    u32 file_count;
    u32 file_offset; /* u64 keys[], 8-byte aligned */
    u32 alias_count;
    u32 alias_offset; /* OskSoundAlias[] */
} OskSoundBankHeader;
OSK_STATIC_ASSERT(sizeof(OskSoundBankHeader) == 32, "OskSoundBankHeader size");

/* Case-insensitive FNV-1a 32 of an editor id, for lookup by name. */
static inline u32 osk_sound_name_hash(const char *s) {
    u32 h = 0x811c9dc5u;
    for (; *s; s++) {
        u8 c = (u8)*s;
        if (c >= 'A' && c <= 'Z') c = (u8)(c + 32);
        h = (h ^ c) * 0x01000193u;
    }
    return h;
}

#endif
