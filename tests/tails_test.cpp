// The beast races' tails: which tail clip goes with a body clip (tools/oskc/tails_build), and engine/game/tails: the clip under the
// body's own name, the idle one for what has none, a seated tail held, the hang without the file, broken files refused. With the
// game's data ($OSK_TAILS_DATA or ~/OpenSK-Vita-data) also that no tail there sticks straight out.
#include "tails_build.h"

#include "anim/anim.h"
#include "game/tails.h"

#include <osk/hash.h>
#include <osk/tails.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const u32 FIRST = 3; // three bones of the body before the tail
// an OSKA that turns TailBone01 about x from angle a to b over its two keys
static std::vector<u8> turn(f32 a, f32 b, f32 seconds) {
    std::vector<u8> v(sizeof(OskAnimHeader) + 16 + 64, 0);
    OskAnimHeader h{};
    h.magic = OSK_ANIM_MAGIC, h.version = OSK_ANIM_VERSION, h.duration = seconds, h.fps = 1.f / seconds, h.frame_count = 2, h.frame_stride = 32;
    h.skeleton_bones = FIRST + 5, h.rot_groups = 1;
    const u32 bones = sizeof h, frames = sizeof h + 16;
    h.rot_static_offset = h.rot_static_data = h.trans_static_offset = h.trans_static_data = h.scale_static_offset = h.scale_static_data = bones;
    h.rot_dyn_offset = h.trans_dyn_offset = h.trans_dequant_offset = h.scale_dyn_offset = h.scale_dequant_offset = bones;
    h.frames_offset = frames, h.events_offset = h.events_text_offset = h.root_key_offset = frames, h.total_size = (u32)v.size();
    std::memcpy(v.data(), &h, sizeof h);
    const u16 b4[4] = {(u16)FIRST, OSK_ANIM_NO_BONE, OSK_ANIM_NO_BONE, OSK_ANIM_NO_BONE};
    std::memcpy(v.data() + bones, b4, sizeof b4);
    for (int k = 0; k < 2; k++) {
        const f32 w = (k ? b : a) * 0.5f;
        s16 q[16] = {};
        q[0] = (s16)std::lround(std::sin(w) * 32767.f), q[12] = (s16)std::lround(std::cos(w) * 32767.f);
        std::memcpy(v.data() + frames + 32 * k, q, sizeof q);
    }
    return v;
}
static std::vector<u8> file(std::vector<OskTailsRow> rows, const std::vector<std::vector<u8>> &clips) {
    OskTailsHeader h{};
    h.magic = OSK_TAILS_MAGIC, h.version = OSK_TAILS_VERSION, h.row_count = (u32)rows.size(), h.clip_count = (u32)clips.size(), h.first_bone = FIRST;
    std::vector<OskTailsClip> t;
    size_t at = sizeof h + rows.size() * sizeof(OskTailsRow) + clips.size() * sizeof(OskTailsClip);
    for (auto &c : clips) at = (at + 15) & ~(size_t)15, t.push_back({(u32)at, (u32)c.size()}), at += c.size();
    h.total_size = (u32)at;
    std::vector<u8> b(at, 0);
    std::memcpy(b.data(), &h, sizeof h);
    std::memcpy(b.data() + sizeof h, rows.data(), rows.size() * sizeof(OskTailsRow));
    std::memcpy(b.data() + sizeof h + rows.size() * sizeof(OskTailsRow), t.data(), t.size() * sizeof(OskTailsClip));
    for (size_t i = 0; i < clips.size(); i++) std::memcpy(b.data() + t[i].offset, clips[i].data(), clips[i].size());
    return b;
}
static OskAnimPose P;
static f32 angle(const OskAnimClip &body, f32 t, f32 clock) { // TailBone01's after a sample
    std::memset(&P, 0, sizeof P);
    for (u32 i = 0; i < FIRST + 5; i++) P.qw[i] = P.s[i] = 1.f, P.qz[i] = i < FIRST ? 0.25f : 0.f;
    osk_tails_sample(&body, t, clock, &P);
    for (u32 i = 0; i < FIRST; i++) CHECK(P.qz[i] == 0.25f && P.qw[i] == 1.f && P.qx[i] == 0.f); // the body is not touched
    return 2.f * std::atan2(P.qx[FIRST], P.qw[FIRST]);
}
static bool near(f32 a, f32 b) { return std::fabs(a - b) < 0.01f; }

static void names() {
    std::set<std::string> have = {"mt_idle", "mt_runforward", "1hm_idle", "2hm_idle", "1hm_walkforward", "chair_frontentervar1", "sneakmtidle", "sneakrun_forward"};
    auto of = [&](const char *body, bool *hold) {
        return oskanim::tail_clip_for(body, [](void *u, const std::string &n) { return ((std::set<std::string> *)u)->count(n) != 0; }, &have, hold);
    };
    bool hold = true;
    CHECK(of("mt_runforward", &hold) == "mt_runforward" && !hold);
    CHECK(of("2hw_walkforward", &hold) == "1hm_walkforward" && of("h2h_runforward", &hold) == "mt_runforward");
    CHECK(of("2hw_idle", &hold) == "2hm_idle" && of("h2h_attackright", &hold) == "1hm_idle" && !hold);
    CHECK(of("sneak1hm_idle", &hold) == "sneakmtidle" && of("sneakrun_forwardroll", &hold) == "sneakrun_forward");
    CHECK(of("chair_idlebasevar2", &hold) == "chair_frontentervar1" && hold);
    CHECK(of("chair_frontentervar1", &hold) == "chair_frontentervar1" && !hold); // sitting down itself plays
    CHECK(of("npc_applaud2", &hold).empty() && !hold);
}
static void played() {
    // rows in ascending keys: 10 its own clip, 20 a held one, 30 one of another length
    const std::vector<u8> f = file({{10, 1, 0}, {20, 2, OSK_TAIL_HOLD}, {30, 1, 0}}, {turn(0.f, 1.f, 4.f), turn(1.f, 2.f, 2.f), turn(0.f, -1.f, 2.f)});
    OskAnimClip body{};
    body.duration = 2.f;
    CHECK(osk_tails_load_memory(nullptr, 0) == OSK_OK && !osk_tails_ready());
    CHECK(angle(body, 1.f, 1.f) == 0.f); // no file: nothing
    CHECK(osk_tails_load_memory(f.data(), (u32)f.size()) == OSK_OK && osk_tails_ready());
    body.key = 10;
    CHECK(near(angle(body, 0.f, 9.f), 1.f) && near(angle(body, 1.f, 9.f), 1.5f));
    body.duration = 2.2f; // a little longer: it keeps step with the body
    CHECK(near(angle(body, 1.1f, 9.f), 1.5f));
    body.duration = 2.f, body.key = 20;
    CHECK(near(angle(body, 0.f, 9.f), -1.f) && near(angle(body, 1.f, 0.f), -1.f));
    body.key = 30, body.duration = 9.f; // much longer: round again
    CHECK(near(angle(body, 5.f, 0.f), 1.5f));
    body.key = 25; // none of its own: the idle one, by the clock that goes on, whatever the body's clip is at
    CHECK(near(angle(body, 0.f, 2.f), 0.5f) && near(angle(body, 1.7f, 2.f), 0.5f) && near(angle(body, 0.f, 6.f), 0.5f));
    // broken ones are refused, and what they are read from is not used
    std::vector<u8> bad = f;
    ((OskTailsHeader *)bad.data())->idle = 3;
    CHECK(osk_tails_load_memory(bad.data(), (u32)bad.size()) != OSK_OK && !osk_tails_ready());
    CHECK(osk_tails_load_memory(f.data(), (u32)f.size() - 1) != OSK_OK && !osk_tails_ready());
    bad = f;
    ((OskTailsRow *)(bad.data() + sizeof(OskTailsHeader)))[1].clip = 9;
    CHECK(osk_tails_load_memory(bad.data(), (u32)bad.size()) != OSK_OK && !osk_tails_ready());
    osk_tails_load_memory(nullptr, 0);
}
// How far down the tail's tip is from its root, in a chain of bones 14.25 long along their z (as the game's: at rest TailBone01's
// turn of 90 degrees about x has that point straight back).
static f32 drop(u32 first) {
    f32 q[4] = {0, 0, 0, 1}, z = 0.f;
    for (u32 b = first; b < first + 5; b++) {
        const f32 x = P.qx[b], y = P.qy[b], w3 = P.qz[b], w = P.qw[b];
        const f32 r[4] = {q[3] * x + q[0] * w + q[1] * w3 - q[2] * y, q[3] * y - q[0] * w3 + q[1] * w + q[2] * x, q[3] * w3 + q[0] * y - q[1] * x + q[2] * w,
                          q[3] * w - q[0] * x - q[1] * y - q[2] * w3};
        std::memcpy(q, r, sizeof q);
        z += 14.25f * (1.f - 2.f * (q[0] * q[0] + q[1] * q[1]));
    }
    return -z;
}
static void rest(u32 first) {
    std::memset(&P, 0, sizeof P);
    for (u32 i = 0; i < first + 5; i++) P.qw[i] = P.s[i] = 1.f;
    P.qx[first] = P.qw[first] = 0.70710678f;
}
static void hangs() {
    rest(FIRST);
    CHECK(std::fabs(drop(FIRST)) < 0.1f); // the skeleton's own pose: straight out
    for (int k = 0; k < 12; k++) {
        rest(FIRST);
        osk_tail_hang(&P, (int)FIRST, (f32)k * 0.5f, 0.f, 0.f);
        CHECK(drop(FIRST) > 45.f);
        for (u32 i = 0; i < FIRST; i++) CHECK(P.qw[i] == 1.f && P.qx[i] == 0.f);
    }
}
static void real() {
    const char *d = std::getenv("OSK_TAILS_DATA"), *home = std::getenv("HOME");
    std::ifstream in((d ? std::string(d) : std::string(home ? home : ".") + "/OpenSK-Vita-data") + "/tails.osk", std::ios::binary);
    std::vector<u8> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t at = 0;
    while (at + 4 < b.size() && std::memcmp(b.data() + at, "OSTL", 4)) at += 16;
    if (at + sizeof(OskTailsHeader) > b.size()) { std::puts("tails: no tails.osk, the game's own clips not looked at"); return; }
    const OskTailsHeader *h = (const OskTailsHeader *)(b.data() + at);
    std::vector<u8> own(b.begin() + (long)at, b.begin() + (long)(at + h->total_size));
    CHECK(osk_tails_load_memory(own.data(), (u32)own.size()) == OSK_OK);
    for (const char *n : {"male/mt_idle", "male/mt_walkforward", "male/mt_runforward", "1hm_idle", "1hm_attackright", "sneakmtidle", "male/chair_idlebasevar2", "npc_applaud2"}) {
        OskAnimClip body{};
        body.key = osk_path_key((std::string("meshes/actors/character/animations/") + n + ".hkx").c_str()), body.duration = 1.f;
        f32 least = 1e9f, most = -1e9f;
        for (int k = 0; k < 20; k++) {
            rest(h->first_bone);
            osk_tails_sample(&body, 0.05f * (f32)k, 0.4f * (f32)k, &P);
            const f32 z = drop(h->first_bone);
            least = std::fmin(least, z), most = std::fmax(most, z);
        }
        std::printf("tails: %-22s tip %5.1f to %5.1f under the root (of 71)\n", n, (double)least, (double)most);
        CHECK(std::strstr(n, "chair") || most > 20.f);
    }
    osk_tails_load_memory(nullptr, 0);
}
int main() {
    names();
    played();
    hangs();
    real();
    std::puts(g_fail ? "tails: FAILED" : "tails: ok");
    return g_fail != 0;
}
