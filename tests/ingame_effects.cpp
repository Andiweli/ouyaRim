// Scenario 24: what a blow and a spell carry, and on whom (the conditions of magic effects, EFCD).
//   - Soul Trap takes: the wolf that dies of it fills a gem
//   - an enchantment that paralyses one blow in four does so, a sword of soul trapping traps
//   - a hammer of frost freezes the player, a spider's bite poisons him, an ice wraith's freezes
//   - Aura Whisper lights up who is near
//   - a blow blurs the screen, and with little health it pulses
#include "ingame_harness.h"
#include "app/imod.h"

namespace {
constexpr u32 WOLF = 0x23ABEu, BANDIT = 0x1BCD8u, SPIDER = 0x23AABu, ICE_WRAITH = 0x23AB3u;
constexpr u32 SOUL_TRAP = 0x4DBA4u, PETTY = 0x2E4E2u, PETTY_FULL = 0x2E4E3u, BLACK = 0x2E500u, BLACK_FULL = 0x2E504u, PARALYSIS = 0xACBBAu, TRAPS = 0x5B45Fu, AURA = 0x7097Bu, ALAIN = 0x1B074u;
constexpr u32 GET_HIT = 0x162u, LOW_HEALTH = 0x10C445u;
constexpr IgV3 AT = {4000.f, -20000.f, -5170.f};
u32 spawn(u32 npc, f32 away) {
    const IgV3 p = ig_player();
    const f32 pos[3] = {p.x, p.y + away, p.z + 10.f};
    const u32 ref = osk_quest_spawn(ig_qs(), npc, pos, 3.14f, 0);
    ig_until(600, [&] { OskActorState s; return osk_actors_get_loaded(ref, &s) && osk_combatant_get(ref); });
    return ref;
}
bool on_player(u32 spell) {
    const OskMagic *m = app_magic_state();
    for (const OskMagicActive &a : m->active)
        if (a.remaining > 0.f && !a.target && a.spell == spell) return true;
    return false;
}
}

// Storm Call: everybody hostile near the player is struck again and again (magicProjectileStormScript)
static void storm() {
    constexpr u32 STORM = 0x7097Du;
    ig_stand(AT, 0.f);
    const u32 foe[2] = {spawn(BANDIT, 500.f), spawn(BANDIT, 900.f)};
    for (u32 f : foe) { char t[48]; snprintf(t, sizeof t, "%08x.setav health 4000", f), ig_console(t); }
    for (u32 w : {0x6029Au, 0x6029Bu, 0x6029Cu}) osk_quest_set_word_state(ig_qs(), w, 3);
    osk_quest_add_spell(ig_qs(), IG_PLAYER, STORM, 1), ig_idle(40), app_magic_set_voice_recovery(0.f);
    ig_arm(IG_SHOUT, STORM), ig_hold(OSK_BTN_SQUARE, 50);
    int struck[2] = {0, 0};
    f32 hp[2] = {ig_health(foe[0]), ig_health(foe[1])};
    ig_until(1800, [&] {
        for (int i = 0; i < 2; i++) {
            const f32 h = ig_health(foe[i]);
            if (h < hp[i] - 20.f) struck[i]++;
            hp[i] = h;
        }
        return false;
    });
    IG_CHECK(struck[0] >= 4 && struck[1] >= 4, "a storm of a minute strikes both bandits again and again (%d and %d times)", struck[0], struck[1]);
    ig_console("killall"), app_magic_dispel(IG_PLAYER, 0), ig_idle(60);
}

void ig_effects(const std::string &data) { // 24
    if (!ig_boot(data, IG_TAMRIEL, AT, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(60);
    ig_console("tgm"), ig_console("killall"), ig_read_boxes(true);
    const char *only = std::getenv("OSK_INGAME_ONLY");
    if (only && !strcmp(only, "storm")) { storm(); return; }
    OskInventory *inv = osk_inv_player();

    // ---- a soul
    ig_console("player.additem 2e4e2 1");
    const s32 full = osk_inv_count(inv, PETTY_FULL);
    u32 foe = spawn(WOLF, 300.f);
    IG_CHECK(app_magic_spell_reaches(IG_PLAYER, SOUL_TRAP, foe, nullptr) > 0, "Soul Trap is on the wolf");
    ig_idle(5);
    IG_CHECK(app_magic_is_soul_trapped(foe), "and holds its soul");
    IG_CHECK(ig_fight(foe, IG_SWORD, 90.f, 12).dead || ig_health(foe) <= 0.f, "it dies of the sword");
    ig_until(120, [&] { return osk_inv_count(inv, PETTY_FULL) > full; });
    IG_CHECK(osk_inv_count(inv, PETTY_FULL) == full + 1 && !osk_inv_count(inv, PETTY), "a petty gem is full");
    ig_console("killall");

    // ---- chances
    foe = spawn(BANDIT, 600.f);
    int n = 0;
    for (int i = 0; i < 400; i++) {
        app_magic_enchant_strike(IG_PLAYER, PARALYSIS, foe, nullptr);
        n += app_magic_has_status(foe, OSK_MGEF_ARCH_PARALYSIS) != 0;
        app_magic_dispel(foe, 0), ig_idle(i % 8 == 7);
    }
    IG_CHECK(n > 0 && n < 400, "a paralysing sword does so now and then: %d of 400", n);
    app_magic_enchant_strike(IG_PLAYER, TRAPS, foe, nullptr), ig_idle(3);
    IG_CHECK(app_magic_is_soul_trapped(foe), "a sword of soul trapping traps");
    ig_console("player.additem 2e500 1"); // a black soul gem
    ig_until(400, [&] { return !app_magic_is_soul_trapped(foe); }), ig_idle(60);
    IG_CHECK(osk_inv_count(inv, BLACK) == 1 && !osk_actors_is_dead(foe), "it lets go of who lives, and the gem stays empty");
    app_magic_spell_reaches(IG_PLAYER, SOUL_TRAP, foe, nullptr), ig_idle(5);
    char kill[32];
    snprintf(kill, sizeof kill, "%08x.kill", foe), ig_console(kill);
    IG_CHECK(ig_until(120, [&] { return osk_inv_count(inv, BLACK_FULL) == 1 && !osk_inv_count(inv, BLACK); }), "however it dies, its soul is caught");
    foe = spawn(BANDIT, 600.f), ig_idle(5);

    // ---- who shows how
    app_magic_dispel(foe, 0);
    for (u32 w : {0x60294u, 0x60295u, 0x60296u}) osk_quest_set_word_state(ig_qs(), w, 3);
    osk_quest_add_spell(ig_qs(), IG_PLAYER, AURA, 1), ig_idle(40), app_magic_set_voice_recovery(0.f);
    ig_arm(IG_SHOUT, AURA), ig_hold(OSK_BTN_SQUARE, 50);
    IG_CHECK(ig_until(200, [&] { return app_magic_actor_shader(foe, nullptr) == 0xDC209u; }), "Aura Whisper lights up the bandit: %x", app_magic_actor_shader(foe, nullptr));
    ig_console("killall"), ig_idle(30);

    // ---- what theirs do
    static const struct { u32 npc, spell; const char *what; } k[] = {{SPIDER, 0x53476u, "a giant spider's bite"}, {ICE_WRAITH, 0xA26F4u, "an ice wraith's bite"}, {ALAIN, 0x435A3u, "Alain Dufont's freezing hammer"}};
    for (const auto &c : k) {
        app_magic_dispel(IG_PLAYER, 0);
        ig_stand(AT, 0.f);
        const u32 it = spawn(c.npc, 250.f);
        if (c.npc == ALAIN) ig_fight(it, IG_SWORD, 90.f, 4, true); // (he has nothing against anybody yet)
        IG_CHECK(ig_until(2400, [&] { return c.npc == ALAIN ? app_magic_actor_shader(IG_PLAYER, nullptr) == c.spell : on_player(c.spell); }), "%s leaves more than a wound", c.what);
        ig_console("killall"), ig_idle(60);
    }

    // ---- what the screen does by itself (app_flash.inc.h)
    app_magic_dispel(IG_PLAYER, 0);
    ig_console("player.restoreav health 1000"), ig_idle(120);
    IG_CHECK(!osk_imod_live(GET_HIT) && !osk_imod_live(LOW_HEALTH), "nothing on the screen");
    ig_stand(AT, 0.f);
    spawn(BANDIT, 200.f);
    IG_CHECK(ig_until(2400, [] { return osk_imod_live(GET_HIT) > 0; }), "a blow blurs it");
    ig_console("killall"), ig_idle(60);
    IG_CHECK(!osk_imod_live(GET_HIT), "for a moment");
    ig_console("tgm"), ig_console("player.damageav health 85");
    IG_CHECK(ig_until(10, [] { return osk_imod_live(LOW_HEALTH) == 1; }), "with little health it pulses");
    ig_idle(40);
    IG_CHECK(!osk_imod_live(LOW_HEALTH), "a second");
    IG_CHECK(ig_until(65, [] { return osk_imod_live(LOW_HEALTH) == 1; }), "every two");
    ig_console("player.restoreav health 1000"), ig_idle(75);
    IG_CHECK(!ig_until(150, [] { return osk_imod_live(LOW_HEALTH) > 0; }), "healed: no more");
    storm();
}
