// Scenario 49: whoever is somewhere else stays there when a game is loaded or the player goes away (issue #250)
#include "ingame_harness.h"
#include <osk/records_ai.h>
#include <algorithm>

namespace {
constexpr u32 BARROW = 0x371DE, KEEP = 0x16DF2, MUSEUM_GUARD = 0x4733F, ARVEL = 0x39655;
constexpr IgV3 WEB = {3700.f, -3000.f, -1770.f}, DOOR = {-223.f, -1348.f, 6936.f};

bool back(const std::vector<u8> &img, int frames) {
    const u32 done = ig_frame()->transitions_done;
    if (osk_app_load_state(img.data(), (u32)img.size()) != OSK_OK || !ig_settle(done)) return false;
    ig_idle(frames);
    return true;
}
std::vector<u32> people() {
    std::vector<u32> r;
    for (const OskActorState &a : ig_actors()) if (a.loaded) r.push_back(a.ref_id);
    std::sort(r.begin(), r.end());
    return r;
}
// Of everybody placed in the game, each of their own packages: how many lead to wherever the player is, now or by a greeting
// A place of the package's is "near the player" (or him himself) by its record: Dawnguard and Dragonborn have such.
bool names_the_player(const OskQuestTables *t, const OskRecPkai *k) {
    const OskRecPkaiInput *in = k ? (const OskRecPkaiInput *)osk_rec_list(t->pkai, k->inputs, 4) : nullptr;
    for (u32 i = 0; in && i < k->inputs.count; i++)
        if ((in[i].kind == OSK_AIIN_LOCATION || in[i].kind == OSK_AIIN_SINGLE_REF) && !in[i].sub && in[i].a == 0x14u) return true;
    return false;
}
u32 days_after_the_player() {
    OskQuestSys *qs = ig_qs();
    const OskQuestTables *t = osk_quest_tables(qs);
    const OskRecTableHeader *h = (const OskRecTableHeader *)t->refl;
    const u32 *keys = (const u32 *)((const u8 *)t->refl + h->keys_offset);
    const OskRecRefLoc *rows = (const OskRecRefLoc *)((const u8 *)t->refl + h->rows_offset);
    const IgV3 me = ig_player();
    u32 n = 0, asked = 0;
    for (u32 i = 0; i < h->count; i++) {
        const OskRecList *l = (rows[i].flags & OSK_REFL_ACTOR) ? (const OskRecList *)osk_rec_find(t->npkg, rows[i].base) : nullptr;
        if (!l) continue;
        const u32 *e = osk_rec_list(t->npkg, *l, 1);
        for (u32 j = 0; j < l->count; j++) {
            u32 w = 0, c = 0;
            f32 p[3];
            asked++;
            if (!osk_quest_package_target(qs, e[j], keys[i], &w, &c, p) || c || w != IG_TAMRIEL || ig_dist({p[0], p[1], p[2]}, me) > 1.f) continue;
            const OskRecPkai *k = (const OskRecPkai *)osk_rec_find(t->pkai, e[j]);
            if (osk_quest_package_conditions(qs, e[j], keys[i]) != 1 && k && k->proc != OSK_AIPROC_FORCE_GREET) continue; // (Shavari, once he is in the Ratway)
            if (names_the_player(t, k)) continue; // (Haknir's crew, the guardians of the Aetherium Forge: their records send them to him)
            const char *name = osk_quest_ref_name(qs, keys[i]);
            ig_note("%08X's package %08X (%s) leads to the player", keys[i], e[j], name ? name : "?"), n++;
        }
    }
    IG_CHECK(asked > 5000, "%u packages asked", asked);
    return n;
}
bool in_the_keep() {
    f32 p[3] = {0};
    u32 w = 0, c = 0;
    return osk_quest_ref_position(ig_qs(), MUSEUM_GUARD, p, &w, &c) && c == KEEP;
}

// Whose crime it is (all of it in the barrow, which is Falkreath's): the wronged one's people's
u32 owed(OskHold h) { return ig_crime().holds[h].bounty; }
s32 owed_faction(u32 faction) {
    void *user = nullptr;
    const OskScriptNativeFn get = osk_script_native_fn(osk_quest_app_vm(), "Faction", "GetCrimeGold", &user);
    OskScriptCall c{};
    c.vm = osk_quest_app_vm(), c.self = osk_script_obj(faction, 0);
    return get && get(&c, user) == OSK_SCRIPT_DONE ? c.ret.v.i : -1;
}
void tell(u32 ref, const char *what, int on) { // a script's call with one yes or no
    void *user = nullptr;
    const OskScriptNativeFn fn = osk_script_native_fn(osk_quest_app_vm(), "Actor", what, &user);
    OskScriptValue v = osk_script_bool(on);
    OskScriptCall c{};
    c.vm = osk_quest_app_vm(), c.self = osk_script_obj(ref, 0), c.args = &v, c.argc = 1;
    if (fn) fn(&c, user);
}
IgFight strike(u32 ref, int blows, bool until_hit) {
    char t[64];
    for (const OskActorState &a : ig_actors()) // (nobody else has a part in it)
        if (a.ref_id != ref && a.ref_id != IG_PLAYER) std::snprintf(t, sizeof t, "%08x.disable", (unsigned)a.ref_id), ig_console(t);
    std::snprintf(t, sizeof t, "%08x.moveto player", (unsigned)ref);
    if (ref != ARVEL) ig_stand({4992.f, -1200.f, -760.f}, 0.f), ig_idle(20); // (away from the web)
    ig_console(t);
    OskActorState a{};
    const bool here = ig_until(300, [&] { return osk_actors_get_loaded(ref, &a) != 0; });
    ig_idle(30);
    IG_CHECK(here, "%08X is there", ref);
    if (ref != ARVEL) tell(ref, "SetDontMove", 1);
    ig_arm(IG_SWORD, 0x12EB7);
    IgFight f;
    const f32 whole = ig_health(ref);
    for (int i = 0; i < blows && !f.dead && !(until_hit && f.hit); i++) // (they walk on: near again before each)
        f = ig_fight(ref, IG_SWORD, 70.f, 1), ig_idle(5), f.after = ig_health(ref), f.before = whole, f.hit = f.after < whole, f.dead = osk_actors_is_dead(ref) != 0, f.blows = i + 1;
    ig_lower();
    return f;
}
void crimes(const std::vector<u8> &save) {
    constexpr u32 ALVOR = 0x13482, UGOR = 0x19E1B, LOD = 0x3A19F, ORCS = 0x28713;
    const auto none = [] { u32 n = 0; for (int h = 0; h < OSK_HOLD_COUNT; h++) n += owed((OskHold)h); return !n; };
    IG_CHECK(back(save, 60) && none(), "nothing is owed anywhere");
    IG_CHECK(osk_quest_owner_outlaw(ig_qs(), osk_quest_ref_base(ig_qs(), ARVEL)) && !osk_quest_owner_outlaw(ig_qs(), osk_quest_ref_base(ig_qs(), ALVOR)) && !osk_quest_owner_outlaw(ig_qs(), ORCS), "what is Arvel's can be taken, not what is Alvor's or a faction's");
    tell(ARVEL, "SetGhost", 0);
    IgFight f = strike(ARVEL, 120, false);
    IG_CHECK(f.hit && f.dead, "Arvel is struck down (%d blows, %.0f to %.0f)", f.blows, (double)f.before, (double)f.after);
    IG_CHECK(none(), "which is no crime (Falkreath: %u)", owed(OSK_HOLD_FALKREATH));
    f = strike(ALVOR, 15, true);
    IG_CHECK(f.hit && owed(OSK_HOLD_WHITERUN) == 40 && !owed(OSK_HOLD_FALKREATH), "Alvor, struck, tells Whiterun (%u there, %u in Falkreath)", owed(OSK_HOLD_WHITERUN), owed(OSK_HOLD_FALKREATH));
    IG_CHECK(back(save, 60) && none(), "again from before");
    f = strike(UGOR, 15, true);
    IG_CHECK(f.hit && owed_faction(ORCS) == 40 && none(), "Ugor tells the Orcs, no hold (%d)", owed_faction(ORCS));
    IG_CHECK(back(save, 60) && none(), "again from before");
    f = strike(LOD, 15, true);
    IG_CHECK(f.hit && owed(OSK_HOLD_FALKREATH) == 40, "Lod tells Falkreath (%u)", owed(OSK_HOLD_FALKREATH));
}
}

void ig_strays(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {-84700.f, 8000.f, -4000.f}, 0.f, 12.f)) { IG_CHECK(false, "Rorikstead"); return; }
    ig_console("tgm"), ig_idle(30);
    const u32 after = days_after_the_player();
    IG_CHECK(!after, "nobody's day leads to wherever the player is (%u do)", after);
    { // most of the day's rounds are marked "run", but that counts only with the flag "Preferred Speed": home from the market they walk
        u32 walk = 0, run = 0;
        IG_CHECK(ig_travel(0x1A26F, 0, {24147.f, -5097.f, -2965.f}, 0.f), "Whiterun");
        ig_console("set gamehour to 19.9"), ig_idle(240);
        for (int i = 0; i < 450; i++) { u32 w, r; ig_idle(1), osk_actors_gaits(&w, &r), walk += w, run += r; }
        IG_CHECK(walk > 900 && !run, "its people walk home in the evening (%.1f walk, %.1f run)", (double)walk / 450., (double)run / 450.);
        ig_console("set gamehour to 12");
    }
    IG_CHECK(ig_travel(0, BARROW, WEB, 0.f), "to the barrow");
    ig_idle(300);
    const std::vector<u32> there = people();
    const std::vector<u8> save = ig_save();
    if (std::getenv("IG_ONLY")) { crimes(save), ig_shutdown(); return; }
    for (int k = 0; k < 4; k++) { // seen from afar, about to be spoken to, spoken to
        const f32 far = k < 2 ? 900.f : 200.f;
        IG_CHECK(ig_travel(0, KEEP, {DOOR.x + far, DOOR.y, DOOR.z}, 0.f), "to the keep");
        IG_CHECK(ig_until(60, in_the_keep), "the museum's guard is there");
        ig_idle(k % 2 ? 400 : 5);
        const std::vector<u8> in_keep = ig_save();
        IG_CHECK(back(save, 300) && in_the_keep() && people() == there, "the barrow's game loaded: the same %u people, he is in the keep", (unsigned)people().size());
        ig_menus_close();
        IG_CHECK(back(in_keep, 200) && in_the_keep(), "the keep's game loaded: he is there");
        ig_menus_close();
        IG_CHECK(ig_travel(0, BARROW, WEB, 0.f), "and off to the barrow");
        ig_idle(300);
        IG_CHECK(in_the_keep() && people() == there, "he does not come along (%u people)", (unsigned)people().size());
        ig_menus_close();
    }
    { // a script had Arcadia in the keep; she belongs in her shop, where all her packages keep her, and is back there once nobody looks
        const u32 ARCADIA = 0x1A66D, SHOP = 0x165B6;
        const f32 p[3] = {DOOR.x, DOOR.y, DOOR.z};
        osk_quest_ref_place(ig_qs(), ARCADIA, p, 0.f, 0, KEEP);
        f32 at[3], rot[3];
        u32 w = 0, c = 0;
        IG_CHECK(osk_quest_ref_moved(ig_qs(), ARCADIA, at, rot, &w, &c) && c == KEEP, "Arcadia is put into the keep");
        IG_CHECK(ig_until(18000, [&] { return !osk_quest_ref_moved(ig_qs(), ARCADIA, at, rot, &w, &c) || c == SHOP; }), "and goes home from there");
        IG_CHECK(back(save, 300), "the barrow's game again");
    }
    crimes(save);
    ig_budget("strays");
    ig_shutdown();
}
