// Sound conversion building blocks: RIFF/xWMA/FUZ parsing, resampling, IMA ADPCM encoding and OSND
// payload construction. Pure functions (no process or archive access); thread-safe.
#pragma once

#include "../../docs/audio/audio_format.h"

#include <string>
#include <vector>

namespace oskaud {

struct Pcm {
    u32 rate = 0;
    u32 channels = 0;
    std::vector<s16> samples;  // interleaved
    bool looped = false;
    u32 loop_start = 0, loop_end = 0;  // frames, end exclusive
    u32 frames() const { return channels ? (u32)(samples.size() / channels) : 0; }
};

// PCM16 WAV, including the smpl loop. Returns false (with err) for anything else.
bool parse_wav(const u8 *data, size_t size, Pcm &out, std::string *err);

struct XwmInfo {
    u32 rate = 0, channels = 0, format_tag = 0;
    u32 frames = 0;  // from the dpds table; 0 if absent
};
bool parse_xwm(const u8 *data, size_t size, XwmInfo &out, std::string *err);

// FUZ = "FUZE", u32 version, u32 lip_size, lip bytes, xWMA file.
bool split_fuz(const u8 *data, size_t size, const u8 **lip, size_t *lip_size, const u8 **xwm, size_t *xwm_size);

void downmix_mono(Pcm &p);
// Windowed-sinc rate conversion; never needed for equal rates. Loop points are scaled, and the
// filter reads across the loop seam so seamless loops stay seamless.
void resample(Pcm &p, u32 rate);

// Encodes one channel block of OSK_SOUND_BLOCK_BYTES. `samples` has `count` <= OSK_SOUND_BLOCK_FRAMES
// entries (the rest repeats the last one). `index` carries the step index between blocks (-1 for
// the first). `beam` = trellis width (1 = greedy).
void ima_encode_block(const s16 *samples, u32 count, u8 *block, int *index, int beam);

// Builds a complete OSND payload. `flags` adds OSK_SOUND_F_*; loop data comes from `p`.
std::vector<u8> build_sound(const Pcm &p, u8 flags, int beam);

// Decodes a payload back to interleaved PCM (verification/tests).
bool decode_sound(const u8 *payload, size_t size, Pcm &out);

// Signal and noise energies of `b` against reference `a` (same length).
void error_energy(const std::vector<s16> &a, const std::vector<s16> &b, double *signal, double *noise);

// Decodes xWMA with an external ffmpeg process (stdin -> stdout, not linked). Thread-safe.
bool ffmpeg_decode_xwm(const std::string &ffmpeg, const u8 *data, size_t size, Pcm &out, std::string *err);

}  // namespace oskaud
