// Scenario 34: animals at the idle markers put down for them (actor.c kBeastSpots), as in the original:
//   - the bear in the cave below Helgen's keep lies asleep when the player comes, and stays so; it gets up for a fight
//   - cows graze and get up again
// An install from before 1.3.1 has none of their clips: there they stand about, and that is all right.
#include "ingame_harness.h"

#include "actor/nav.h"
#include "osk/navmesh.h"

#include <array>
#include <cmath>
#include <map>
#include <set>
#include <vector>

namespace {
constexpr u32 KEEP = 0x5DE24, BEAR = 0xB301C, BEAR_SPOT = 0x10DE3B, COW = 0x9DA4C, FIREBOLT = 0x12FD0;
enum { AT_IT = 4 }; // OskActorInfo.furn_state: the loop
bool info(u32 ref, OskActorInfo *ai) {
    for (u32 i = 0; i < 64; i++)
        if (osk_actors_debug_info(i, ai) && ai->ref_id == ref) return true;
    return false;
}
std::array<f32, 3> at_player() { const IgV3 p = ig_player(); return {p.x, p.y, p.z}; }
f32 back(u32 ref) { // how high the chest is above the feet
    OskActorState s;
    if (!osk_actors_get_loaded(ref, &s)) return -1.f;
    for (const char *bone : {"NPC Spine2 [Spn2]", "NPC Spine2", "NPC Pelvis [Pelv]", "NPC Pelvis", "NPC COM [COM ]"}) {
        f32 m[12];
        if (osk_actors_node_xform(ref, osk_anim_name_hash(bone), m)) return m[11] - s.pos[2];
    }
    return -1.f;
}
} // namespace

void ig_rest(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {-84700.f, 8000.f, -4000.f}, 0.f, 12.f)) { IG_CHECK(false, "Rorikstead"); return; }
    const bool clips = osk_assets_find(osk_path_key("meshes/actors/bear/animations/layloop.hkx"), nullptr) != nullptr;
    OskActorInfo ai{};
    if (!clips) ig_note("no clips for it in this data");
    ig_until(600, [&] { return info(COW, &ai); });
    bool ate = false, up = false;
    ig_until(120 * 60, [&] { if (info(COW, &ai)) ate |= ai.furn_state == AT_IT, up |= ate && !ai.furn_state; return !clips || up; });
    if (clips) IG_CHECK(ate && up, "a cow grazes (%d), and walks on (%d)", ate, up);
    IG_CHECK(ig_travel(0, KEEP, {-5400.f, -15300.f, -2600.f}, 2.6f), "to the cave");
    ig_until(600, [&] { return info(BEAR, &ai) && (!clips || ai.furn_state == AT_IT); });
    IG_CHECK(info(BEAR, &ai), "the bear is there");
    if (clips) {
        IG_CHECK(ai.furn_state == AT_IT && ai.furn_ref == BEAR_SPOT, "asleep where the original has it (%08x, state %u)", ai.furn_ref, (unsigned)ai.furn_state);
        const f32 lies = back(BEAR);
        ig_idle(90 * 60);
        IG_CHECK(info(BEAR, &ai) && ai.furn_state == AT_IT, "and a minute and a half later (state %u)", (unsigned)ai.furn_state);
        OskActorState s{};
        if (osk_actors_get_loaded(BEAR, &s)) {
            ig_console("000b301c.setav health 500");
            const f32 from[3] = {s.pos[0] - 160.f, s.pos[1], s.pos[2] + 40.f}, dir[3] = {1.f, 0.f, -0.05f};
            app_magic_thing_cast(0x14u, 0x14u, FIREBOLT, from, dir, 1);
        }
        ig_until(600, [&] { return info(BEAR, &ai) && !ai.furn_state; });
        f32 now = -1.f;
        for (int i = 0; i < 40; i++) { // (only who is seen is posed)
            if (osk_actors_get_loaded(BEAR, &s)) ig_aim({s.pos[0], s.pos[1], s.pos[2] + 40.f}, 10);
            now = std::fmax(now, back(BEAR));
        }
        IG_CHECK(info(BEAR, &ai) && !ai.furn_state, "struck, it gets up (state %u)", (unsigned)ai.furn_state);
        IG_CHECK(lies > 0.f && now > lies + 15.f, "it was %.0f up from the ground, now %.0f (health %.0f, dead %d)", (double)lies, (double)now, (double)ig_health(BEAR), osk_actors_is_dead(BEAR));
    }
    ig_budget("animals at rest");
    ig_shutdown();
}

// Scenario 54: people at the idle markers put down for them (kFurnBase): the field hands of Pelagia Farm work in the field with a
// hoe, do something else after a while, and who is spoken to stops and turns to him.
void ig_markers(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {18200.f, -10900.f, -4550.f}, 3.1f, 10.f)) { IG_CHECK(false, "Pelagia Farm"); return; }
    std::vector<OskNavFurnView> about(256);
    ig_until(600, [&] { return osk_nav_furniture(at_player().data(), 3000.f, 1u << OSK_FURN_MARKER, about.data(), 256) > 8; });
    if (!osk_nav_furniture(at_player().data(), 3000.f, 1u << OSK_FURN_MARKER, about.data(), 256)) { ig_note("no idle markers in this data"); ig_shutdown(); return; }
    std::map<u32, std::set<u32>> at; // who -> where
    std::set<u32> tools;
    auto look = [&] {
        OskActorInfo ai{};
        for (u32 i = 0; i < 64; i++)
            if (osk_actors_debug_info(i, &ai) && ai.furn_kind == OSK_FURN_MARKER && ai.furn_state == AT_IT) {
                at[ai.ref_id].insert(ai.furn_ref);
                if (ai.props) tools.insert(ai.ref_id);
            }
        return false;
    };
    ig_until(240 * 60, look);
    size_t most = 0;
    for (const auto &w : at) most = std::max(most, w.second.size());
    IG_CHECK(at.size() >= 2, "people use the idle markers (%zu)", at.size());
    IG_CHECK(!tools.empty(), "with what belongs to it in hand (%zu)", tools.size());
    IG_CHECK(most >= 2, "and not always the same one (%zu)", most);
    OskActorInfo who{};
    auto busy = [&] {
        for (u32 i = 0; i < 64; i++)
            if (osk_actors_debug_info(i, &who) && who.furn_kind == OSK_FURN_MARKER && who.furn_state == AT_IT) return true;
        return false;
    };
    if (!ig_until(60 * 60, busy)) { IG_CHECK(false, "somebody is at one"); ig_shutdown(); return; }
    const f32 listener[3] = {who.pos[0] + 150.f, who.pos[1], who.pos[2] + 100.f};
    for (int i = 0; i < 240; i++) osk_actors_set_talking(who.ref_id, listener), ig_idle(1); // (the game's own dialogue says each frame who talks)
    OskActorInfo now{};
    OskActorState s{};
    const bool seen = info(who.ref_id, &now) && osk_actors_get_loaded(who.ref_id, &s);
    const f32 off = std::fabs(std::remainder(s.heading - 1.5707963f, 6.2831853f));
    IG_CHECK(seen && !now.furn_state && off < 0.5f, "%08x leaves it to talk (state %u) and turns to him (%.2f off)", who.ref_id, (unsigned)now.furn_state, (double)off);
    osk_actors_set_talking(0, nullptr);
    ig_shutdown();
}
