/* Synthetic sound packs for the audio runtime test and benchmark (no game data). */
#ifndef OSK_TESTS_AUDIO_FIXTURE_H
#define OSK_TESTS_AUDIO_FIXTURE_H

#include "audio/adpcm.h"
#include "audio/audio_format.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct FixSound {
    u64 key;
    u8 *payload;
    u32 size;
} FixSound;

/* Greedy IMA encoder, enough for fixtures. `gen` returns the sample for (frame, channel). */
static FixSound fix_sound(u64 key, u32 rate, u32 channels, u32 frames, u32 loop_start, u32 loop_end,
                          s16 (*gen)(u32, u32))
{
    u32 blocks = (frames + OSK_SOUND_BLOCK_FRAMES - 1) / OSK_SOUND_BLOCK_FRAMES;
    u32 data = blocks * OSK_SOUND_BLOCK_BYTES * channels;
    FixSound f = { key, calloc(1, sizeof(OskSoundHeader) + data), (u32)sizeof(OskSoundHeader) + data };
    OskSoundHeader h = { 0 };
    h.magic = OSK_SOUND_MAGIC;
    h.version = OSK_SOUND_VERSION;
    h.header_size = sizeof h;
    h.codec = OSK_SOUND_IMA_ADPCM;
    h.channels = (u8)channels;
    h.flags = loop_end ? OSK_SOUND_F_LOOP : 0;
    h.sample_rate = rate;
    h.num_frames = frames;
    h.loop_start = loop_start;
    h.loop_end = loop_end;
    h.block_bytes = OSK_SOUND_BLOCK_BYTES;
    h.block_frames = OSK_SOUND_BLOCK_FRAMES;
    h.data_offset = sizeof h;
    h.data_size = data;
    memcpy(f.payload, &h, sizeof h);
    for (u32 c = 0; c < channels; c++) {
        int index = 40;
        for (u32 b = 0; b < blocks; b++) {
            u8 *blk = f.payload + sizeof h + (size_t)(b * channels + c) * OSK_SOUND_BLOCK_BYTES;
            u32 first = b * OSK_SOUND_BLOCK_FRAMES;
            OskImaState s = { gen(first, c), index };
            blk[0] = (u8)(s.predictor & 0xff);
            blk[1] = (u8)((s.predictor >> 8) & 0xff);
            blk[2] = (u8)index;
            for (u32 i = 0; i < OSK_SOUND_BLOCK_FRAMES; i++) {
                u32 n = first + i < frames ? first + i : frames - 1;
                s32 diff = gen(n, c) - s.predictor;
                u32 code = 0;
                if (diff < 0) {
                    code = 8;
                    diff = -diff;
                }
                s32 mag = diff * 4 / osk_ima_steps[s.index];
                code |= (u32)(mag > 7 ? 7 : mag);
                osk_ima_step(&s, code);
                blk[4 + i / 2] |= (u8)(code << ((i & 1) * 4));
            }
            index = s.index;
        }
    }
    return f;
}

static int fix_cmp(const void *a, const void *b)
{
    u64 x = ((const FixSound *)a)->key, y = ((const FixSound *)b)->key;
    return x < y ? -1 : x > y;
}

/* Writes an OSKP pack; the descriptor bank (optional) is stored as given. */
static int fix_write_pak(const char *path, FixSound *s, u32 n)
{
    qsort(s, n, sizeof *s, fix_cmp);
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    OskPakHeader h = { 0 };
    OskPakEntry *toc = calloc(n, sizeof *toc);
    static const u8 zero[OSK_PAK_DATA_ALIGN];
    u64 pos = sizeof h;
    fwrite(&h, sizeof h, 1, f);
    for (u32 i = 0; i < n; i++) {
        u64 at = OSK_ALIGN_UP(pos, (u64)OSK_PAK_DATA_ALIGN);
        fwrite(zero, 1, (size_t)(at - pos), f);
        fwrite(s[i].payload, 1, s[i].size, f);
        toc[i].key = s[i].key;
        toc[i].offset = at;
        toc[i].size = toc[i].raw_size = s[i].size;
        toc[i].type = s[i].key == OSK_SOUND_BANK_KEY ? OSK_ASSET_RECORDS : OSK_ASSET_SOUND;
        toc[i].name_offset = 0xffffffffu;
        pos = at + s[i].size;
    }
    h.magic = OSK_PAK_MAGIC;
    h.version = OSK_PAK_VERSION;
    h.header_size = sizeof h;
    h.entry_count = n;
    h.toc_offset = pos;
    fwrite(toc, sizeof *toc, n, f);
    fseek(f, 0, SEEK_SET);
    fwrite(&h, sizeof h, 1, f);
    free(toc);
    return fclose(f) == 0;
}

#endif
