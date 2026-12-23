#include "audio_encode.h"

#include "../../engine/audio/adpcm.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace oskaud {
namespace {

u32 rd32(const u8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
u16 rd16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }

bool fail(std::string *err, const char *m) {
    if (err) *err = m;
    return false;
}

// Calls fn(id, payload, size) for each chunk of a RIFF file of the given form type.
template <typename F> bool walk_riff(const u8 *d, size_t n, const char *form, F fn) {
    if (n < 12 || std::memcmp(d, "RIFF", 4) || std::memcmp(d + 8, form, 4)) return false;
    size_t o = 12;
    while (o + 8 <= n) {
        size_t len = rd32(d + o + 4);
        size_t avail = std::min(len, n - o - 8);
        fn(d + o, d + o + 8, avail);
        o += 8 + len + (len & 1);
    }
    return true;
}

}  // namespace

bool parse_wav(const u8 *data, size_t size, Pcm &out, std::string *err) {
    const u8 *fmt = nullptr, *pcm = nullptr, *smpl = nullptr;
    size_t fmt_n = 0, pcm_n = 0, smpl_n = 0;
    if (!walk_riff(data, size, "WAVE", [&](const u8 *id, const u8 *p, size_t n) {
            if (!std::memcmp(id, "fmt ", 4)) { fmt = p; fmt_n = n; }
            else if (!std::memcmp(id, "data", 4)) { pcm = p; pcm_n = n; }
            else if (!std::memcmp(id, "smpl", 4)) { smpl = p; smpl_n = n; }
        }))
        return fail(err, "not a RIFF WAVE file");
    if (!fmt || fmt_n < 16 || !pcm) return fail(err, "missing fmt/data chunk");
    u16 tag = rd16(fmt), ch = rd16(fmt + 2), bits = rd16(fmt + 14);
    if ((tag != 1 && tag != 0xFFFE) || bits != 16 || ch < 1 || ch > 2) return fail(err, "not mono/stereo PCM16");
    out = Pcm();
    out.rate = rd32(fmt + 4);
    out.channels = ch;
    out.samples.resize(pcm_n / (2 * ch) * ch);
    if (out.samples.empty() || out.rate < 4000 || out.rate > 192000) return fail(err, "empty or odd rate");
    std::memcpy(out.samples.data(), pcm, out.samples.size() * 2);
    if (smpl && smpl_n >= 60 && rd32(smpl + 28) >= 1) {
        u32 start = rd32(smpl + 44), end = rd32(smpl + 48) + 1;
        end = std::min(end, out.frames());
        if (start < end) {
            out.looped = true;
            out.loop_start = start;
            out.loop_end = end;
        }
    }
    return true;
}

namespace {
const u32 kXwmRates[] = {20000, 32000, 48000, 64000, 96000, 160000, 192000};  // what xWMAEncode can write
}

bool parse_xwm(const u8 *data, size_t size, XwmInfo &out, std::string *err) {
    out = XwmInfo();
    u32 decoded_bytes = 0;
    bool have_fmt = false;
    const u8 *dpds = nullptr;
    if (!walk_riff(data, size, "XWMA", [&](const u8 *id, const u8 *p, size_t n) {
            if (!std::memcmp(id, "fmt ", 4) && n >= 16) {
                out.format_tag = rd16(p);
                out.channels = rd16(p + 2);
                out.rate = rd32(p + 4);
                out.avg_bytes = rd32(p + 8);
                out.block_align = rd16(p + 12);
                have_fmt = true;
            } else if (!std::memcmp(id, "dpds", 4) && n >= 4) {
                dpds = p;
                out.packets = (u32)(n / 4);
                decoded_bytes = rd32(p + (n / 4 - 1) * 4);
            } else if (!std::memcmp(id, "data", 4) && !out.payload) {
                out.payload = p;
                out.payload_size = n;
            }
        }))
        return fail(err, "not a RIFF XWMA file");
    if (!have_fmt || out.channels < 1 || out.channels > 8 || !out.rate) return fail(err, "bad xWMA fmt chunk");
    out.frames = decoded_bytes / (2 * out.channels);
    if (dpds && out.frames && out.payload_size) {
        // The last packet is padded, so it is left out when there are others.
        u64 bytes = out.payload_size, pcm = decoded_bytes;
        if (out.packets > 1 && rd32(dpds + (out.packets - 2) * 4) > 0) {
            pcm = rd32(dpds + (out.packets - 2) * 4);
            bytes = bytes / out.packets * (out.packets - 1);
        }
        const double bps = (double)bytes * 8 * out.rate * 2 * out.channels / (double)pcm;
        u32 best = kXwmRates[0];
        for (u32 r : kXwmRates)
            if (std::fabs(std::log(bps / r)) < std::fabs(std::log(bps / best))) best = r;
        out.measured_bps = best;
    }
    return true;
}

std::vector<u32> xwm_repair_rates(const XwmInfo &info) {
    std::vector<u32> rates(std::begin(kXwmRates), std::end(kXwmRates));
    if (info.measured_bps)
        std::stable_sort(rates.begin(), rates.end(), [&](u32 a, u32 b) {
            return std::fabs(std::log((double)a / info.measured_bps)) < std::fabs(std::log((double)b / info.measured_bps));
        });
    rates.erase(std::remove(rates.begin(), rates.end(), info.avg_bytes * 8), rates.end());
    return rates;
}

u16 xwm_flags2(const XwmInfo &info) {
    return info.format_tag == 0x161 && info.channels == 1 && info.rate == 32000 ? 0x17 : 0;
}

std::vector<u8> xwm_with_rate(const XwmInfo &info, u32 bits_per_second, u16 flags2) {
    std::vector<u8> v;
    auto p32 = [&](u32 x) { for (int i = 0; i < 4; i++) v.push_back((u8)(x >> (8 * i))); };
    auto p16 = [&](u32 x) { v.push_back((u8)x); v.push_back((u8)(x >> 8)); };
    auto id = [&](const char *t) { v.insert(v.end(), t, t + 4); };
    u32 block = info.block_align;
    if (info.packets && (!block || info.payload_size % block) && info.payload_size % info.packets == 0)
        block = (u32)(info.payload_size / info.packets);  // dpds has one entry per packet
    // ffmpeg replaces the rates it knows to be false for some formats; one byte per second more keeps the one meant here.
    u32 avg = bits_per_second / 8;
    const bool mono = info.channels == 1, low = info.rate == 22050 || info.rate == 32000;
    if ((bits_per_second == 192000) || (mono && low && bits_per_second == 48000) ||
        (mono && info.rate == 44100 && bits_per_second == 96000) ||
        (info.channels == 2 && info.rate == 22050 && bits_per_second == 48000))
        avg++;
    const u32 data = (u32)info.payload_size;
    id("RIFF");
    const u32 extra = flags2 ? 6 : 0;
    p32(4 + 8 + 18 + extra + 8 + data + (data & 1));
    id("XWMA");
    id("fmt ");
    p32(18 + extra);
    p16(info.format_tag);
    p16(info.channels);
    p32(info.rate);
    p32(avg);
    p16(block);
    p16(16);
    p16(extra);  // without extradata ffmpeg makes up the flags xWMA usually implies
    if (flags2) {
        p32(0);  // samples per block, unused by the decoder
        p16(flags2);
    }
    id("data");
    p32(data);
    v.insert(v.end(), info.payload, info.payload + info.payload_size);
    if (data & 1) v.push_back(0);
    return v;
}

bool split_fuz(const u8 *data, size_t size, const u8 **lip, size_t *lip_size, const u8 **xwm, size_t *xwm_size) {
    auto riff = [&](size_t at) {
        return at <= size && size - at >= 12 && !std::memcmp(data + at, "RIFF", 4) &&
               (!std::memcmp(data + at + 8, "XWMA", 4) || !std::memcmp(data + at + 8, "WAVE", 4));
    };
    size_t lip_at = 0, lip_n = 0, at = 0;
    if (!riff(0)) {
        if (size < 12 || std::memcmp(data, "FUZE", 4)) return false;
        lip_at = 12;
        lip_n = rd32(data + 8);
        if (lip_n > size - 12 || !riff(12 + lip_n)) {
            for (at = 12; at < size && !riff(at); at++) {}
            if (at >= size) return false;
            lip_n = std::min(lip_n, at - 12);
        } else {
            at = 12 + lip_n;
        }
    }
    *lip = data + lip_at;
    *lip_size = lip_n;
    *xwm = data + at;
    *xwm_size = size - at;
    return true;
}

void downmix_mono(Pcm &p) {
    if (p.channels <= 1) return;
    u32 n = p.frames();
    for (u32 i = 0; i < n; i++) {
        s32 sum = 0;
        for (u32 c = 0; c < p.channels; c++) sum += p.samples[i * p.channels + c];
        p.samples[i] = (s16)(sum / (s32)p.channels);
    }
    p.samples.resize(n);
    p.channels = 1;
}

void resample(Pcm &p, u32 rate) {
    if (rate == p.rate || !p.frames()) return;
    const double ratio = (double)rate / p.rate;
    const double cutoff = std::min(1.0, ratio) * 0.94;
    const int half = (int)std::ceil(16.0 / std::min(1.0, ratio));
    constexpr int kPhases = 512;
    // One-sided Blackman-windowed sinc, sampled kPhases times per input sample.
    std::vector<float> table((size_t)half * kPhases + 2, 0.0f);
    for (size_t i = 0; i < (size_t)half * kPhases; i++) {
        double x = (double)i / kPhases;
        double s = x == 0 ? 1.0 : std::sin(M_PI * cutoff * x) / (M_PI * cutoff * x);
        double w = x / half;
        table[i] = (float)(cutoff * s * (0.42 + 0.5 * std::cos(M_PI * w) + 0.08 * std::cos(2 * M_PI * w)));
    }
    const s64 in_n = p.frames();
    const u32 out_n = std::max<u32>(1, (u32)std::llround(in_n * ratio));
    const u32 ch = p.channels;
    const s64 ls = p.loop_start, le = p.loop_end;
    std::vector<s16> out((size_t)out_n * ch);
    for (u32 i = 0; i < out_n; i++) {
        double t = i / ratio;
        s64 centre = (s64)t;
        double acc[2] = {0, 0}, norm = 0;
        for (s64 j = centre - half + 1; j <= centre + half; j++) {
            double d = std::fabs(t - (double)j) * kPhases;
            size_t k = (size_t)d;
            if (k >= (size_t)half * kPhases) continue;
            float w = table[k] + (table[k + 1] - table[k]) * (float)(d - k);
            s64 s = j;
            if (p.looped && s >= le) s = ls + (s - ls) % (le - ls);
            if (p.looped && ls == 0 && s < 0) s = le - 1 - ((-s - 1) % le);
            s = std::max<s64>(0, std::min(s, in_n - 1));
            for (u32 c = 0; c < ch; c++) acc[c] += w * p.samples[(size_t)s * ch + c];
            norm += w;
        }
        for (u32 c = 0; c < ch; c++) {
            double v = norm != 0 ? acc[c] / norm : 0;
            out[(size_t)i * ch + c] = (s16)std::max(-32768.0, std::min(32767.0, std::round(v)));
        }
    }
    p.samples.swap(out);
    if (p.looped) {
        p.loop_start = (u32)std::llround(p.loop_start * ratio);
        p.loop_end = std::min<u32>(out_n, (u32)std::llround(p.loop_end * ratio));
        if (p.loop_start >= p.loop_end) p.looped = false;
    }
    p.rate = rate;
}

namespace {

constexpr int kMaxBeam = 16;

// The code the textbook encoder would pick.
u32 nearest_code(const OskImaState &s, s32 target) {
    s32 diff = target - s.predictor;
    u32 sign = 0;
    if (diff < 0) { sign = 8; diff = -diff; }
    s32 step = osk_ima_steps[s.index];
    u32 mag = (u32)std::min(7, (diff * 4) / step);
    return sign | mag;
}

double greedy_error(OskImaState s, const s16 *x, u32 n) {
    double e = 0;
    for (u32 i = 0; i < n; i++) {
        double d = (double)x[i] - osk_ima_step(&s, nearest_code(s, x[i]));
        e += d * d;
    }
    return e;
}

}  // namespace

void ima_encode_block(const s16 *samples, u32 count, u8 *block, int *index, int beam) {
    s16 x[OSK_SOUND_BLOCK_FRAMES];
    for (u32 i = 0; i < OSK_SOUND_BLOCK_FRAMES; i++) x[i] = count ? samples[std::min(i, count - 1)] : 0;
    beam = std::max(1, std::min(beam, kMaxBeam));

    // Each block restarts from the true first sample, so error never carries across blocks.
    int start_index = *index;
    if (start_index < 0) {
        double best = 1e300;
        for (int i = 0; i < 89; i++) {
            OskImaState s{x[0], i};
            double e = greedy_error(s, x, 64);
            if (e < best) { best = e; start_index = i; }
        }
    }

    struct Node { OskImaState s; double err; };
    struct Back { u8 code, parent; };
    Node cur[kMaxBeam], next[kMaxBeam];
    Back back[OSK_SOUND_BLOCK_FRAMES][kMaxBeam];
    int n_cur = 1;
    cur[0] = Node{{x[0], start_index}, 0};
    for (u32 i = 0; i < OSK_SOUND_BLOCK_FRAMES; i++) {
        int n_next = 0;
        for (int b = 0; b < n_cur; b++) {
            u32 c0 = nearest_code(cur[b].s, x[i]);
            int mag = (int)(c0 & 7), lo = beam == 1 ? mag : mag - 1, hi = beam == 1 ? mag : mag + 2;
            for (int m = std::max(0, lo); m <= std::min(7, hi); m++) {
                u32 code = (c0 & 8) | (u32)m;
                OskImaState s = cur[b].s;
                double d = (double)x[i] - osk_ima_step(&s, code);
                double err = cur[b].err + d * d;
                if (n_next == beam && err >= next[n_next - 1].err) continue;
                bool merged = false;
                for (int k = 0; k < n_next; k++)  // keep only the cheaper path to an identical state
                    if (next[k].s.predictor == s.predictor && next[k].s.index == s.index) {
                        if (next[k].err <= err) merged = true;
                        else {
                            for (int j = k; j + 1 < n_next; j++) { next[j] = next[j + 1]; back[i][j] = back[i][j + 1]; }
                            n_next--;
                        }
                        break;
                    }
                if (merged) continue;
                if (n_next < beam) n_next++;
                int pos = n_next - 1;
                while (pos > 0 && next[pos - 1].err > err) {
                    next[pos] = next[pos - 1];
                    back[i][pos] = back[i][pos - 1];
                    pos--;
                }
                next[pos] = Node{s, err};
                back[i][pos] = Back{(u8)code, (u8)b};
            }
        }
        n_cur = n_next;
        std::copy(next, next + n_next, cur);
    }

    u8 codes[OSK_SOUND_BLOCK_FRAMES];
    int node = 0;
    for (u32 i = OSK_SOUND_BLOCK_FRAMES; i-- > 0;) {
        codes[i] = back[i][node].code;
        node = back[i][node].parent;
    }
    block[0] = (u8)(x[0] & 0xff);
    block[1] = (u8)((x[0] >> 8) & 0xff);
    block[2] = (u8)start_index;
    block[3] = 0;
    for (u32 i = 0; i < OSK_SOUND_BLOCK_FRAMES; i += 2) block[4 + i / 2] = (u8)(codes[i] | (codes[i + 1] << 4));
    *index = cur[0].s.index;
}

std::vector<u8> build_sound(const Pcm &p, u8 flags, int beam) {
    const u32 frames = p.frames(), ch = p.channels;
    const u32 blocks = (frames + OSK_SOUND_BLOCK_FRAMES - 1) / OSK_SOUND_BLOCK_FRAMES;
    OskSoundHeader h{};
    h.magic = OSK_SOUND_MAGIC;
    h.version = OSK_SOUND_VERSION;
    h.header_size = sizeof h;
    h.codec = OSK_SOUND_IMA_ADPCM;
    h.channels = (u8)ch;
    h.flags = (u8)(flags | (p.looped ? OSK_SOUND_F_LOOP : 0));
    h.sample_rate = p.rate;
    h.num_frames = frames;
    if (h.flags & OSK_SOUND_F_LOOP) {
        h.loop_start = p.looped ? p.loop_start : 0;
        h.loop_end = p.looped ? p.loop_end : frames;
    }
    h.block_bytes = OSK_SOUND_BLOCK_BYTES;
    h.block_frames = OSK_SOUND_BLOCK_FRAMES;
    h.data_offset = sizeof h;
    h.data_size = blocks * OSK_SOUND_BLOCK_BYTES * ch;
    std::vector<u8> out(sizeof h + h.data_size);
    std::memcpy(out.data(), &h, sizeof h);
    for (u32 c = 0; c < ch; c++) {
        int index = -1;
        s16 tmp[OSK_SOUND_BLOCK_FRAMES];
        for (u32 b = 0; b < blocks; b++) {
            u32 first = b * OSK_SOUND_BLOCK_FRAMES;
            u32 n = std::min<u32>(OSK_SOUND_BLOCK_FRAMES, frames - first);
            for (u32 i = 0; i < n; i++) tmp[i] = p.samples[(size_t)(first + i) * ch + c];
            ima_encode_block(tmp, n, out.data() + sizeof h + (size_t)(b * ch + c) * OSK_SOUND_BLOCK_BYTES, &index, beam);
        }
    }
    return out;
}

bool decode_sound(const u8 *payload, size_t size, Pcm &out) {
    OskSoundHeader h;
    if (size < sizeof h) return false;
    std::memcpy(&h, payload, sizeof h);
    if (h.magic != OSK_SOUND_MAGIC || h.codec != OSK_SOUND_IMA_ADPCM || !h.channels || h.channels > 2 ||
        h.block_bytes < 8 || h.block_bytes > OSK_SOUND_BLOCK_BYTES || (size_t)h.data_offset + h.data_size > size)
        return false;
    const u32 bf = (h.block_bytes - 4) * 2, ch = h.channels;
    const u32 blocks = (h.num_frames + bf - 1) / bf;
    if ((u64)blocks * h.block_bytes * ch > h.data_size) return false;
    out = Pcm();
    out.rate = h.sample_rate;
    out.channels = ch;
    out.samples.resize((size_t)h.num_frames * ch);
    out.looped = (h.flags & OSK_SOUND_F_LOOP) != 0;
    out.loop_start = h.loop_start;
    out.loop_end = h.loop_end;
    s16 tmp[OSK_SOUND_BLOCK_FRAMES];
    for (u32 b = 0; b < blocks; b++)
        for (u32 c = 0; c < ch; c++) {
            osk_ima_decode_block(payload + h.data_offset + (size_t)(b * ch + c) * h.block_bytes, h.block_bytes, tmp);
            for (u32 i = 0; i < bf && b * bf + i < h.num_frames; i++)
                out.samples[(size_t)(b * bf + i) * ch + c] = tmp[i];
        }
    return true;
}

void error_energy(const std::vector<s16> &a, const std::vector<s16> &b, double *signal, double *noise) {
    double s = 0, n = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); i++) {
        double d = (double)a[i] - b[i];
        s += (double)a[i] * a[i];
        n += d * d;
    }
    *signal = s;
    *noise = n;
}

}  // namespace oskaud
