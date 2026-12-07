// Converter: ADPCM round-trip error, containers, resampling, payload and descriptor bank.
#include "audio_encode.h"
#include "sound_records.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace oskaud;

#define CHECK(c)                                                        \
    do {                                                                \
        if (!(c)) {                                                     \
            std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); \
            std::exit(1);                                               \
        }                                                               \
    } while (0)

static Pcm sine(u32 rate, u32 ch, u32 frames, double hz, double amp) {
    Pcm p;
    p.rate = rate;
    p.channels = ch;
    p.samples.resize((size_t)frames * ch);
    for (u32 i = 0; i < frames; i++)
        for (u32 c = 0; c < ch; c++)
            p.samples[i * ch + c] = (s16)std::lround(amp * std::sin(2 * M_PI * hz * (c + 1) * i / rate));
    return p;
}

static double snr_db(const Pcm &p, int beam) {
    std::vector<u8> s = build_sound(p, 0, beam);
    Pcm back;
    CHECK(decode_sound(s.data(), s.size(), back));
    CHECK(back.rate == p.rate && back.channels == p.channels && back.frames() == p.frames());
    double sig, noise;
    error_energy(p.samples, back.samples, &sig, &noise);
    return 10 * std::log10(sig / (noise + 1e-9));
}

static void put32(std::vector<u8> &v, u32 x) {
    for (int i = 0; i < 4; i++) v.push_back((u8)(x >> (8 * i)));
}
static void put16(std::vector<u8> &v, u16 x) {
    v.push_back((u8)x);
    v.push_back((u8)(x >> 8));
}
static void chunk(std::vector<u8> &v, const char *id, const std::vector<u8> &body) {
    v.insert(v.end(), id, id + 4);
    put32(v, (u32)body.size());
    v.insert(v.end(), body.begin(), body.end());
    if (body.size() & 1) v.push_back(0);
}

int main() {
    // round trip
    Pcm tone = sine(32000, 1, 20000, 440, 12000);
    double greedy = snr_db(tone, 1), trellis = snr_db(tone, 4);
    CHECK(greedy > 30 && trellis >= greedy);
    CHECK(snr_db(sine(22050, 2, 5000, 700, 20000), 4) > 28);
    Pcm noise = sine(32000, 1, 8000, 100, 0);
    u32 seed = 1;
    for (auto &s : noise.samples) s = (s16)(((seed = seed * 1664525 + 1013904223) >> 16) - 32768) / 4;
    double n1 = snr_db(noise, 1), n4 = snr_db(noise, 4);
    CHECK(n1 > 10 && n4 > n1);
    std::printf("ADPCM SNR: sine greedy %.1f dB, trellis %.1f dB; white noise %.1f -> %.1f dB\n", greedy, trellis, n1, n4);
    // full-scale square wave must not wrap around
    Pcm sq = tone;
    for (u32 i = 0; i < sq.frames(); i++) sq.samples[i] = (i / 50) & 1 ? 32767 : -32768;
    // (IMA needs several samples to slew across a full-scale edge, so judge the settled halves)
    std::vector<u8> sqs = build_sound(sq, 0, 4);
    Pcm sqb;
    CHECK(decode_sound(sqs.data(), sqs.size(), sqb));
    for (u32 i = 0; i < sq.frames(); i++)
        if (i % 50 >= 20) CHECK(std::abs(sqb.samples[i] - sq.samples[i]) < 4000);
    // single-sample sound
    Pcm one = sine(8000, 1, 1, 100, 100);
    std::vector<u8> s1 = build_sound(one, 0, 4);
    CHECK(s1.size() == sizeof(OskSoundHeader) + OSK_SOUND_BLOCK_BYTES);

    // WAV with smpl loop
    std::vector<u8> fmt, data, smpl, wav = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E'};
    put16(fmt, 1);
    put16(fmt, 1);
    put32(fmt, 32000);
    put32(fmt, 64000);
    put16(fmt, 2);
    put16(fmt, 16);
    for (int i = 0; i < 1000; i++) put16(data, (u16)i);
    for (int i = 0; i < 7; i++) put32(smpl, 0);
    put32(smpl, 1);  // one loop
    put32(smpl, 0);
    put32(smpl, 0);
    put32(smpl, 0);
    put32(smpl, 100);  // start
    put32(smpl, 899);  // end (inclusive)
    put32(smpl, 0);
    put32(smpl, 0);
    chunk(wav, "fmt ", fmt);
    chunk(wav, "data", data);
    chunk(wav, "smpl", smpl);
    Pcm w;
    std::string err;
    CHECK(parse_wav(wav.data(), wav.size(), w, &err));
    CHECK(w.rate == 32000 && w.frames() == 1000 && w.looped && w.loop_start == 100 && w.loop_end == 900);
    CHECK(!parse_wav(wav.data(), 20, w, &err));
    CHECK(parse_wav(wav.data(), wav.size(), w, &err));
    resample(w, 16000);
    CHECK(w.rate == 16000 && w.frames() == 500 && w.loop_start == 50 && w.loop_end == 450);

    // resampling keeps an in-band tone and removes an out-of-band one
    auto rms = [](const Pcm &p) {
        double e = 0;
        for (size_t i = 200; i + 200 < p.samples.size(); i++) e += (double)p.samples[i] * p.samples[i];
        return std::sqrt(e / (p.samples.size() - 400));
    };
    Pcm low = sine(44100, 1, 44100, 1000, 10000), high = sine(44100, 1, 44100, 15000, 10000);
    resample(low, 22050);
    resample(high, 22050);
    CHECK(std::fabs(rms(low) - 7071) < 100 && rms(high) < 200);
    Pcm st = sine(8000, 2, 100, 100, 1000);
    downmix_mono(st);
    CHECK(st.channels == 1 && st.frames() == 100);

    // FUZ split and xWMA header
    std::vector<u8> xwm = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'X', 'W', 'M', 'A'}, xfmt, dpds;
    put16(xfmt, 0x161);
    put16(xfmt, 1);
    put32(xfmt, 44100);
    put32(xfmt, 4000);
    put16(xfmt, 1000);
    put16(xfmt, 16);
    put32(dpds, 4096);
    put32(dpds, 10000);
    chunk(xwm, "fmt ", xfmt);
    chunk(xwm, "dpds", dpds);
    std::vector<u8> fuz = {'F', 'U', 'Z', 'E'};
    put32(fuz, 1);
    put32(fuz, 3);
    fuz.insert(fuz.end(), {7, 8, 9});
    fuz.insert(fuz.end(), xwm.begin(), xwm.end());
    const u8 *lip, *x;
    size_t ln, xn;
    CHECK(split_fuz(fuz.data(), fuz.size(), &lip, &ln, &x, &xn));
    CHECK(ln == 3 && lip[0] == 7 && xn == xwm.size());
    XwmInfo info;
    CHECK(parse_xwm(x, xn, info, &err) && info.rate == 44100 && info.channels == 1 && info.frames == 5000);
    fuz[8] = 200;
    CHECK(!split_fuz(fuz.data(), 20, &lip, &ln, &x, &xn));

    // descriptor bank
    CHECK(normalize_sound_path("Data\\Sound\\FX\\A.wav") == "sound/fx/a.wav");
    CHECK(normalize_sound_path("fx\\A.wav") == "sound/fx/a.wav");
    SoundRecords rec;
    SoundDescriptor d;
    d.d.form_id = 5;
    d.files = {"sound/a.wav", "sound/missing.wav", "sound/b.wav"};
    rec.descriptors.push_back(d);
    rec.aliases = {{900, 5}, {100, 5}, {101, 77}};
    size_t missing = 0;
    std::vector<u8> bank = build_sound_bank(
        rec, [](void *, const std::string &p) { return p != "sound/missing.wav"; }, nullptr, &missing);
    const auto *bh = (const OskSoundBankHeader *)bank.data();
    CHECK(missing == 1 && bh->desc_count == 1 && bh->file_count == 2 && bh->alias_count == 2);
    const auto *od = (const OskSoundDesc *)(bank.data() + bh->desc_offset);
    const auto *al = (const OskSoundAlias *)(bank.data() + bh->alias_offset);
    CHECK(od->file_count == 2 && al[0].soun_form_id == 100 && al[1].soun_form_id == 900);
    std::printf("audio convert: ok\n");
    return 0;
}
