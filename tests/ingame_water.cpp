// Scenario 15: water. In Lake Ilinalta (surface at 600):
//   - the player who falls in floats with 0.7 of his height in the water, his weapon put away, and cannot draw it
//   - he dives, his breath runs out and then his health; he comes up with the jump button
//   - who can swim in Skyrim.esm (RACE DATA 0x40) swims: a wolf, a bear, a bandit; a draugr and a mudcrab walk on the bottom
//   - people do not strike in the water, a wolf does
//   - he walks out at the shore
// and in Ilinalta's Deep the placed water (an activator with a water type) counts, through no floor; that of Irkngthand
// only while its marker is enabled.
#include "ingame_harness.h"

static const f32 LAKE = 600.f;
static u32 swims(f32 *depth = nullptr) { return osk_app_test_swim(depth); }
static bool state(u32 ref, OskActorState *s) { return osk_actors_get_loaded(ref, s) != 0; }

void ig_water(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {-13900.f, -57500.f, 700.f}, 0.35f, 12.f)) { IG_CHECK(false, "the game starts over Lake Ilinalta"); return; }
    ig_read_boxes(true);
    ig_console("tcai");
    ig_console("player.additem 00012EB7 1");
    ig_arm(IG_SWORD, 0x00012EB7u);
    f32 depth = 0.f;
    const bool in = ig_until(300, [&] { return swims() == 1u; });
    ig_idle(60);
    IG_CHECK(in && swims(&depth) == 1u && std::fabs(depth - 89.6f) < 2.f, "he floats: %.1f of his 128 units in the water (0.7: 89.6)", (double)depth);
    const OskAppCombatInfo *c = osk_app_combat_info();
    IG_CHECK(c && !c->weapon_drawn, "his sword is put away");
    ig_press(OSK_BTN_SQUARE, 30);
    IG_CHECK(c && !osk_app_combat_info()->weapon_drawn, "and cannot be drawn");

    // dives and comes up
    ig_hold(OSK_BTN_DOWN, 60);
    IG_CHECK((swims(&depth) & 2u) && depth > 130.f, "he dives: %.0f deep", (double)depth);
    const f32 hp = c ? c->av[0] : 0.f;
    ig_idle(30 * 10);
    IG_CHECK(std::fabs(osk_app_combat_info()->av[0] - hp) < 1.f, "ten seconds under water harm nobody");
    ig_idle(30 * 13);
    IG_CHECK(osk_app_combat_info()->av[0] < hp - 1.f, "after 23 he drowns: health %.0f of %.0f", (double)osk_app_combat_info()->av[0], (double)hp);
    ig_until(300, [&] { return !(swims(&depth) & 2u) && depth < 91.f; }, [] { OskInput i{}; i.buttons = OSK_BTN_TRIANGLE; return i; }());
    ig_idle(60);
    IG_CHECK(swims(&depth) == 1u && std::fabs(depth - 89.6f) < 4.f, "the jump button brings him up: %.1f", (double)depth);
    ig_console("player.restoreav health 1000");
    ig_console("tgm");

    // who swims
    static const struct { u32 base; const char *name; bool swim; } k[] = {
        {0x0010FE05u, "a wolf", true}, {0x000C96C3u, "a bear", true}, {0x0001BCD8u, "a bandit", true}, {0x00055943u, "a draugr", false}, {0x00021875u, "a mudcrab", false}};
    const IgV3 me = ig_player();
    u32 ref[5];
    for (int i = 0; i < 5; i++) {
        const f32 h = 0.35f + (f32)i * 0.9f, p[3] = {me.x + 320.f * std::sin(h), me.y + 320.f * std::cos(h), me.z + 20.f};
        ref[i] = osk_quest_spawn(ig_qs(), k[i].base, p, h + 3.14159f, 0);
        ig_until(300, [&] { OskActorState s; return state(ref[i], &s) && osk_combatant_get(ref[i]); });
    }
    ig_idle(150);
    for (int i = 0; i < 5; i++) {
        OskActorState s{};
        const bool up = state(ref[i], &s);
        const f32 share = s.body_height > 0.f ? (LAKE - s.pos[2]) / s.body_height : 0.f;
        if (k[i].swim) IG_CHECK(up && s.swimming && share > 0.6f && share < 0.8f, "%s swims, %.2f of it in the water", k[i].name, (double)share);
        else IG_CHECK(up && !s.swimming && LAKE - s.pos[2] > 1.5f * s.body_height, "%s walks on the bottom, %.0f deep", k[i].name, (double)(LAKE - s.pos[2]));
    }

    // a fight in the water
    ig_console("tcai");
    bool wolf = false, man = false, armed = false;
    ig_until(30 * 20, [&] {
        OskActorState s;
        if (state(ref[0], &s)) wolf |= s.combat == 3;
        if (state(ref[2], &s) && s.swimming) man |= s.combat == 3;
        OskActorHeard h{};
        if (state(ref[2], &s) && s.swimming && osk_actors_heard(ref[2], &h)) armed |= h.armed != 0;
        return false;
    });
    IG_CHECK(wolf, "the wolf bites in the water");
    IG_CHECK(!man && !armed, "the bandit neither strikes nor holds his weapon there");
    ig_console("tcai");
    for (u32 r : ref) osk_actors_command(r, OSK_ACTOR_CMD_DIE);

    // out again
    ig_stand({-13415.f, -56420.f, 560.f}, 0.35f);
    ig_until(900, [&] { return ig_player().z > LAKE; }, [] { OskInput i{}; i.ly = 1.f; return i; }());
    IG_CHECK(!(swims(&depth) & 1u) && depth <= 0.f, "he walks out at the shore");

    // Ilinalta's Deep: water that is a placed activator
    const f32 at[3] = {-280.f, -737.f, -4700.f};
    if (ig_travel(0, 0x000151F2u, {at[0], at[1], at[2]}, 0.f)) {
        f32 s[8];
        u32 open = 0;
        const u32 n = osk_world_water_surfaces(nullptr, at[0], at[1], s, &open);
        bool there = false;
        for (u32 i = 0; i < n; i++) there |= std::fabs(s[i] + 4626.4f) < 1.f;
        IG_CHECK(there, "the placed water of cell 000151F2 is known (%u surfaces)", (unsigned)n);
    } else IG_CHECK(false, "into cell 000151F2");

    // Irkngthand: the water before Mercer's door is there only once the quest lets it in
    const f32 gate[3] = {11008.f, 13000.f, -6980.f};
    if (ig_travel(0, 0x000527F2u, {gate[0], gate[1], gate[2]}, 0.f)) {
        const auto wet = [&] { f32 s[8]; u32 open = 0; return osk_world_water_surfaces(nullptr, gate[0], gate[1], s, &open); };
        IG_CHECK(!wet(), "no water before the door yet");
        ig_console("8f1e7.enable");
        ig_idle(40);
        IG_CHECK(wet() == 1u, "the quest's marker lets it in");
    } else IG_CHECK(false, "into cell 000527F2");
}
