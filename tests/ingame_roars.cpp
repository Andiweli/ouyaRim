// Scenario 51: the shouts and roars of Alduin and of all dragons are the ones the original plays (issue #247): the long lines
// of their voices, which are the roars, and never the short ones, which are silent files or words nobody was to hear; in a
// fight the roar in flight, the burst of the breath and its stream, which ends with it; Unrelenting Force's thunder.
#include "ingame_harness.h"

#include <algorithm>
#include <string>
#include <vector>
#include <unistd.h>

namespace {
constexpr u32 FIRE = 0x1CA03, FROST = 0xF80FA;
constexpr u32 FIRE_BREATH = 0x252C0, FROST_BREATH = 0xF80FB, FORCE = 0x16CF0, HELGEN_FORCE = 0x107580, FIRE_BALL = 0x4DBA5;
constexpr IgV3 AT = {4000.f, -19000.f, -5000.f};
constexpr u32 cc(const char (&t)[5]) { return (u32)(u8)t[0] | (u32)(u8)t[1] << 8 | (u32)(u8)t[2] << 16 | (u32)(u8)t[3] << 24; }

u32 g_begun;
std::vector<u64> begun() { // the sounds that began since it was asked last
    u64 k[32];
    const u32 n = osk_audio_started(k, 32), more = std::min(n - g_begun, 32u);
    g_begun = n;
    return {k, k + more};
}
// The files of a VoicePowers topic in `speaker`'s voice
std::vector<u64> lines(u32 topic, u32 speaker) {
    const OskQuestTables *t = osk_quest_tables(ig_qs());
    const OskRecTableHeader *h = (const OskRecTableHeader *)t->dial;
    const OskRecDial *d = (const OskRecDial *)((const u8 *)t->dial + h->rows_offset);
    std::vector<u64> r;
    for (u32 i = 0; i < h->count; i++) {
        if (d[i].subtype != topic) continue;
        const u32 *in = osk_rec_list(t->dial, d[i].infos, 1);
        for (u32 j = 0; in && j < d[i].infos.count; j++)
            if (const u64 k = osk_dialogue_voice_key(in[j], 1, speaker, nullptr, 0)) r.push_back(k);
    }
    return r;
}
u64 one_of(const std::vector<u64> &heard, const std::vector<u64> &of) {
    for (u64 k : heard) if (std::find(of.begin(), of.end(), k) != of.end()) return k;
    return 0;
}
std::vector<u64> files(const char *name) {
    const OskSoundDesc *d = osk_audio_find_desc_by_name(name);
    std::vector<u64> r;
    for (u32 i = 0; d && i < d->file_count; i++) r.push_back(osk_audio_desc_key(d, i));
    return r;
}

void hush(u32 voices, u32 streams) { // played faster than time goes, what was heard before is still sounding: until there is room
    OskAudioStats st;
    for (int i = 0; i < 160 && (osk_audio_get_stats(&st), st.active_voices > voices || st.active_streams > streams); i++) usleep(50000);
}
void voices() {
    static const struct { u32 base; const char *name; bool whole; } kDragons[] = { // whole: a voice of its own, recorded to the end
        {0x32B94, "Alduin at Helgen", true}, {0x32D9D, "Alduin at Kynesgrove", true}, {0x4424A, "Alduin on the mountain", true}, {0x4E9BC, "Alduin in Sovngarde", true},
        {0x45920, "Odahviing", true}, {0x3C57C, "Paarthurnax", true}, {FIRE, "a dragon", false}, {FROST, "a frost dragon", false}};
    static const u32 kShouts[] = {FIRE_BREATH, FROST_BREATH, FORCE, HELGEN_FORCE, FIRE_BALL};
    ig_console("tai"), ig_console("tcai");
    for (const auto &w : kDragons) {
        const f32 p[3] = {AT.x, AT.y, ig_player().z};
        const u32 r = osk_quest_spawn(ig_qs(), w.base, p, 0.f, 0);
        OskActorState s;
        if (!ig_until(600, [&] { return osk_actors_get_loaded(r, &s) != 0; })) { IG_CHECK(false, "%s is there", w.name); continue; }
        const std::vector<u64> brief[2] = {lines(cc("VPSS"), r), lines(cc("VPES"), r)}, whole[2] = {lines(cc("VPSL"), r), lines(cc("VPEL"), r)};
        for (u32 shout : kShouts) {
            ig_idle(30 * 7), hush(12, 2), begun();
            osk_dialogue_shout_begin(r, shout);
            const std::vector<u64> first = begun();
            ig_idle(30 * 2); // the rest comes by itself
            const std::vector<u64> rest = begun();
            const u64 a = one_of(first, whole[0]), b = one_of(rest, whole[1]);
            const f32 la = a ? osk_audio_clip_duration(a) : 0.f, lb = b ? osk_audio_clip_duration(b) : 0.f;
            IG_CHECK(a && (b || !w.whole) && !one_of(first, brief[0]) && !one_of(rest, brief[1]), "%s, shout %08X: the roar (%.1f s) and the rest (%.1f s), not the short words", w.name, shout, (double)la, (double)lb);
        }
        osk_quest_ref_set_disabled(ig_qs(), r, 1), ig_idle(30);
    }
    ig_console("tai"), ig_console("tcai");
}
void fight() {
    const std::vector<u64> roar = files("NPCDragonFlightRoarSD"), burst = files("MAGFireboltFire2DSD"), stream = files("MAGFlamesDragonFireLPMSD");
    IG_CHECK(!roar.empty() && !burst.empty() && !stream.empty(), "the roar in flight, the burst and the stream of its fire are in the data");
    ig_console("tgm"), ig_stand(AT, 0.f), ig_idle(60);
    const IgV3 me = ig_player();
    const f32 p[3] = {me.x, me.y + 3000.f, me.z + 1200.f};
    const u32 d = osk_quest_spawn(ig_qs(), FIRE, p, 3.14f, 0);
    int roars = 0, bursts = 0, streams = 0;
    begun();
    for (int i = 0; i < 30 * 800 && !(roars >= 2 && bursts >= 1 && streams >= 2); i++) {
        if (i % 10 == 0) hush(20, 6);
        ig_step(OskInput{});
        if (OskCombatant *c = osk_combatant_get(d)) c->av.cur[0] = c->av.base[0];
        if (i % 900 == 300) osk_actors_dragon_rend(d, 20.f); // (down near him now and then: its burst is not heard from far off)
        const std::vector<u64> now = begun();
        roars += one_of(now, roar) != 0, bursts += one_of(now, burst) != 0, streams += one_of(now, stream) != 0;
    }
    IG_CHECK(roars >= 2, "it roars as it flies (%d times)", roars);
    IG_CHECK(bursts >= 1 && streams >= 2, "its breath bursts out (%d) and is heard as long as it comes, each time anew (%d)", bursts, streams);
    ig_console("tgm"), osk_quest_ref_set_disabled(ig_qs(), d, 1), ig_idle(60);
}
}

void ig_roars(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {AT.x, AT.y - 900.f, AT.z}, 0.f, 12.f)) { IG_CHECK(false, "Whiterun's plain"); return; }
    ig_idle(60);
    voices(), fight();
    ig_shutdown();
}
