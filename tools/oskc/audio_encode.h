// Sound conversion building blocks: RIFF/xWMA/FUZ parsing, resampling, IMA ADPCM encoding and OSND
// payload construction. Pure functions (no process or archive access); thread-safe.
#pragma once

#include <osk/audio.h>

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
    u32 avg_bytes = 0, block_align = 0;  // the header's nAvgBytesPerSec (often false, see xwm_repairs) and block size
    u32 packets = 0;                     // dpds entries
    u32 measured_bps = 0;                // bit rate the dpds table proves, snapped to the encoder's rates; 0 if unknown
    const u8 *payload = nullptr;         // the data chunk (into the parsed buffer)
    size_t payload_size = 0;
    bool extra = false;                  // the format carries bytes of its own after the usual ones
};
bool parse_xwm(const u8 *data, size_t size, XwmInfo &out, std::string *err);

// xWMA files whose header ffmpeg cannot use as it stands. WMAv2's bit stream layout (VLC tables, noise coding, the width
// of the superframe's bit offset) follows from the encoder's bit rate, which xWMA keeps only in nAvgBytesPerSec, and the
// localized voice archives (German, Spanish, ...) carry a rate there that is not the one they were encoded at: the same
// frames decode with the right number and fail ("next_block_len_bits 6 out of range") with any other. Returns the other
// rates worth trying, likeliest (measured from the dpds table) first, never the header's own.
std::vector<u32> xwm_repair_rates(const XwmInfo &info);  // bits per second
// WMAv2 flags (extradata "flags2") for streams that differ from what ffmpeg assumes for xWMA, else 0. xWMA files store
// no extradata; ffmpeg makes up 0x1f, four block sizes. 32000 Hz mono (the German and Spanish voices) has three: 0x17.
u16 xwm_flags2(const XwmInfo &info);
// The same audio under a clean header (only fmt and data chunks) with the given bit rate; with extradata if flags2 != 0.
std::vector<u8> xwm_with_rate(const XwmInfo &info, u32 bits_per_second, u16 flags2 = 0);

// FUZ = "FUZE", u32 version, u32 lip_size, lip bytes, xWMA file. Also takes what voice mods and repacked archives hold
// under the .fuz name: a bare RIFF file (no lip data), and a lip_size that does not lead to the RIFF file (padding).
bool split_fuz(const u8 *data, size_t size, const u8 **lip, size_t *lip_size, const u8 **xwm, size_t *xwm_size);

void downmix_mono(Pcm &p);
// Windowed-sinc rate conversion; never needed for equal rates. Loop points are scaled, and the
// filter reads across the loop seam so seamless loops stay seamless.
void resample(Pcm &p, u32 rate);

// Encodes one channel block of OSK_SOUND_BLOCK_BYTES. `samples` has `count` <= OSK_SOUND_BLOCK_FRAMES
// entries (the rest repeats the last one). `index` carries the step index between blocks (-1 for
// the first). `beam` = trellis width (1 = greedy).
void ima_encode_block(const s16 *samples, u32 count, u8 *block, int *index, int beam);

// One channel of a sound: `frames` samples, `stride` apart; its blocks go to `blocks`, `block_step` bytes apart.
struct ImaStream {
    const s16 *samples;
    u32 frames, stride;
    u8 *blocks;
    u32 block_step;
};
// Encodes whole streams with a beam of 4, several at once where the processor can: what ima_encode_block makes block by block.
void ima_encode_streams(ImaStream *streams, size_t count);

// Builds a complete OSND payload. `flags` adds OSK_SOUND_F_*; loop data comes from `p`.
std::vector<u8> build_sound(const Pcm &p, u8 flags, int beam);
// The same for many sounds at once, `flags` one by one; much faster than one after the other.
std::vector<std::vector<u8>> build_sounds(const std::vector<const Pcm *> &pcm, const std::vector<u8> &flags, int beam);

// Decodes a payload back to interleaved PCM (verification/tests).
bool decode_sound(const u8 *payload, size_t size, Pcm &out);

// Signal and noise energies of `b` against reference `a` (same length).
void error_energy(const std::vector<s16> &a, const std::vector<s16> &b, double *signal, double *noise);

// Decodes xWMA with an external ffmpeg process (stdin -> stdout, not linked), repairing a false header bit rate (see
// xwm_repair_rates). Only a decode without ffmpeg errors counts as good. Thread-safe.
// `clean`: ffmpeg had nothing to complain about.
bool ffmpeg_decode_xwm(const std::string &ffmpeg, const u8 *data, size_t size, Pcm &out, std::string *err, bool *clean = nullptr);

struct XwmJob {
    const u8 *data;
    size_t size;
    Pcm out;
    std::string error;
    bool ok = false;
};
// The same for many files with one process: starting ffmpeg takes ten times as long as decoding a line of speech (and
// longer still under a virus scanner). They go in as the tracks of one stream, so each has its own decoder, as alone. When
// ffmpeg complains about anything, all of them are decoded one by one.
void ffmpeg_decode_xwms(const std::string &ffmpeg, std::vector<XwmJob> &jobs);

}  // namespace oskaud
