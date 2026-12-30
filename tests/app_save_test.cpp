// App-level save/load round trip on the R1 synthetic paks (owner U1): exterior and interior saves restore the
// location and the exact player position through the loading state; pause freezes the simulation; a corrupt image
// is rejected without touching the game. (No env/quest paks here: clock/weather/quests are covered on real data by
// `osk-sim --save-test`, ctest save_roundtrip_real.)
#define main app_world_test_main
#include "app_world_test.cpp"
#undef main
#include "actor/actor.h"
extern "C" {
#include "app/app_skills.h"
#include "combat/combat.h"
#include "ui/ui_console.h"
}
#include "inventory/inventory.h"
#include "save/save.h"

static const OskAppFrame *finish_load(OskInput *in) {
    const OskAppFrame *F = nullptr;
    for (int i = 0; i < 3000; i++) {
        F = run(in, 1);
        if (i > 0 && (F->transition == OSK_APP_TRANSITION_FADE_IN || F->transition == OSK_APP_TRANSITION_NONE)) break;
    }
    return F;
}

int main() {
    std::string dir = test_tmp_path("u1save/");
    mkdir(dir.c_str(), 0755);
    build_paks(dir);
    OskGpuApi api{};
    api.mesh_alloc = m_alloc, api.mesh_alloc_cancel = m_cancel, api.mesh_create = m_mesh, api.mesh_destroy = m_destroy;
    api.texture_alloc = m_alloc, api.texture_alloc_cancel = m_cancel, api.texture_create = m_tex, api.texture_destroy = m_destroy;
    api.terrain_alloc = m_alloc, api.terrain_alloc_cancel = m_cancel, api.terrain_create = m_terr, api.terrain_destroy = m_destroy;
    api.mesh_set_textures = m_mset, api.terrain_set_textures = m_tset;
    OskAppConfig cfg;
    osk_app_default_config(&cfg);
    cfg.gpu = &api;
    cfg.data_root = dir.c_str();
    cfg.no_audio = 1;
    cfg.spawn[0] = 5700.f, cfg.spawn[1] = MID, cfg.spawn[2] = -1e10f;
    cfg.spawn_heading = 1.5708f;
    CHECK_EQ(osk_app_init(&cfg), OSK_OK);
    OskInput in{};
    const OskAppFrame *F = until_idle(&in, 0);
    in.ly = 1.f;
    F = run(&in, 60);
    in.ly = 0.f;
    F = run(&in, 20);
    // pause: input and time do nothing
    osk_app_pause(1);
    f32 p0[3] = {F->player_pos[0], F->player_pos[1], F->player_pos[2]};
    f32 t0 = F->view.time_seconds;
    in.ly = 1.f;
    F = run(&in, 30);
    in.ly = 0.f;
    CHECK(F->player_pos[0] == p0[0] && F->player_pos[1] == p0[1] && F->player_pos[2] == p0[2]);
    CHECK(F->view.time_seconds == t0);
    CHECK(osk_app_playtime_ms() > 0);
    u64 play_ms = osk_app_playtime_ms();
    // A1: actor state (killed refs work without actor data) goes into the ACTR chunk
    const u32 kDeadA = 0x00ABC001u, kDeadB = 0x00ABC002u;
    osk_actors_revive_all();
    osk_actors_command(kDeadA, OSK_ACTOR_CMD_DIE);
    CHECK(osk_actors_is_dead(kDeadA));
    // I1: inventory, taken refs and a modified container go into INVT / WITM / LOOT
    const u32 kItem = 0x00ABD001u, kTakenRef = 0x00ABD100u, kChestRef = 0x00ABD200u;
    OskInventory *pinv = osk_inv_player();
    CHECK_EQ(osk_inv_add(pinv, kItem, 3, OSK_INVF_STOLEN), 3);
    osk_witems_set_taken(kTakenRef, 1);
    OskInventory *chest = osk_loot_open(kChestRef, 0x00ABD201u, OSK_CONT_KIND_CONTAINER);
    CHECK(chest != nullptr);
    if (chest) CHECK_EQ(osk_inv_add(chest, kItem, 7, 0), 7);
    osk_loot_touch(kChestRef);
    // CMBT v2: who fought keeps their wounds; SKIL v4: the dragon souls
    const u32 kFoe = 0x00ABE001u;
    auto foe = [&](f32 hp, f32 mp, f32 sp) {
        OskCombatant *c = osk_combatant_add(kFoe);
        CHECK(c != nullptr);
        if (!c) return;
        osk_av_init(&c->av, 250.f, 120.f, 80.f);
        c->av.cur[0] = hp, c->av.cur[1] = mp, c->av.cur[2] = sp;
        c->flags = OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT, c->reach = 141.f;
        for (int k = 0; k < 3; k++) c->av.rate[k] = 0.f; /* no healing in between: exact numbers */
    };
    osk_combatants_reset();
    foe(17.f, 18.f, 19.f);
    CHECK(app_skills() != nullptr);
    if (app_skills()) app_skills()->dragon_souls = 4;
    CHECK_EQ(osk_app_dragon_souls(), 4);
    osk_console_exec("player.modav health 30");
    CHECK_EQ(osk_app_combat_info()->av_max[0], 130.f);
    // exterior save
    std::vector<u8> a(4u << 20), b(4u << 20);
    OskSaveMeta m{};
    m.label = "EXTERIOR";
    u32 na = osk_app_save_state(a.data(), (u32)a.size(), &m, nullptr, nullptr);
    CHECK(na > 0);
    CHECK_EQ(osk_app_save_state(a.data(), 64, &m, nullptr, nullptr), 0); // too small
    na = osk_app_save_state(a.data(), (u32)a.size(), &m, nullptr, nullptr);
    {
        OskSaveImage ia;
        CHECK_EQ(osk_save_parse(a.data(), na, &ia), OSK_OK);
        u32 asz = 0, csz = 0;
        CHECK(osk_save_find(&ia, OSK_SAVE_CHUNK_ACTORS, &asz, nullptr) != nullptr && asz >= 16 + 4);
        CHECK(osk_save_find(&ia, OSK_SAVE_CHUNK_COMBAT, &csz, nullptr) != nullptr);
        std::printf("A1 chunks: ACTR %u bytes, CMBT %u bytes\n", asz, csz);
        u32 ver = 0;
        CHECK(osk_save_find(&ia, OSK_SAVE_CHUNK_COMBAT, &csz, &ver) != nullptr && ver == 3);
        CHECK(osk_save_find(&ia, OSK_SAVE_CHUNK_WSTA, &csz, &ver) != nullptr && csz == 32); // nothing moved: the header alone
        // its picture, if there is one, is the first thing in the file
        std::vector<u16> pic((size_t)OSK_SAVE_PICTURE_W * OSK_SAVE_PICTURE_H);
        for (size_t i = 0; i < pic.size(); i++) pic[i] = (u16)(i * 31u);
        OskSaveMeta mp = m;
        mp.picture = pic.data(), mp.picture_w = OSK_SAVE_PICTURE_W, mp.picture_h = OSK_SAVE_PICTURE_H;
        const u32 np = osk_app_save_state(b.data(), (u32)b.size(), &mp, nullptr, nullptr), psz = OSK_SAVE_PICTURE_W * OSK_SAVE_PICTURE_H * 2u;
        OskSaveImage ip;
        OskSaveThumbHeader th;
        const void *px = nullptr;
        u32 got = 0;
        CHECK_EQ(osk_save_parse(b.data(), np, &ip), OSK_OK);
        CHECK(np > na + psz && np < na + psz + 64u);
        CHECK(osk_save_read_thumb(&ip, &th, &px, &got) == 1 && got == psz && th.width == OSK_SAVE_PICTURE_W && !memcmp(px, pic.data(), psz));
        CHECK((const u8 *)px - b.data() < 1024);
        CHECK(osk_save_read_thumb(&ia, &th, &px, &got) == 0);
        u32 isz = 0, wsz = 0, lsz = 0;
        CHECK(osk_save_find(&ia, OSK_SAVE_CHUNK_INVENTORY, &isz, nullptr) != nullptr);
        CHECK(osk_save_find(&ia, OSK_SAVE_CHUNK_WORLD_ITEMS, &wsz, nullptr) != nullptr);
        CHECK(osk_save_find(&ia, OSK_SAVE_CHUNK_LOOT, &lsz, nullptr) != nullptr);
        std::printf("I1 chunks: INVT %u bytes, WITM %u bytes, LOOT %u bytes\n", isz, wsz, lsz);
        // malformed blob: rejected, state unchanged
        u8 junk[20] = {1, 2, 3};
        CHECK_EQ(osk_actors_load(junk, sizeof junk), OSK_ERR_FORMAT);
        CHECK(osk_actors_is_dead(kDeadA));
    }
    foe(200.f, 100.f, 60.f);
    if (app_skills()) app_skills()->dragon_souls = 9;
    osk_inv_remove(pinv, kItem, 3); // I1: changes after the exterior save must not survive loading it
    osk_witems_set_taken(kTakenRef, 0);
    if (chest) osk_inv_clear(chest);
    osk_actors_command(kDeadB, OSK_ACTOR_CMD_DIE); // after the exterior save: must not survive loading it
    osk_actors_revive_all();
    osk_actors_command(kDeadB, OSK_ACTOR_CMD_DIE);
    osk_app_pause(0);
    // through the door, interior save
    F = run(&in, 2);
    u32 done = F->transitions_done;
    in.pressed = OSK_BTN_CROSS;
    F = run(&in, 1);
    in.pressed = 0;
    F = until_idle(&in, done);
    CHECK_EQ(F->interior, 1);
    F = run(&in, 10);
    f32 pi[3] = {F->player_pos[0], F->player_pos[1], F->player_pos[2]};
    u32 nb = osk_app_save_state(b.data(), (u32)b.size(), nullptr, nullptr, nullptr);
    CHECK(nb > 0);
    OskSaveImage im;
    CHECK_EQ(osk_save_parse(b.data(), nb, &im), OSK_OK);
    CHECK_EQ(im.hdr->interior_cell, INTERIOR);
    // load the exterior save from inside
    osk_app_pause(1);
    CHECK_EQ(osk_app_load_state(a.data(), na), OSK_OK);
    F = finish_load(&in);
    CHECK_EQ(F->interior, 0);
    CHECK_EQ(F->location_form, WORLD);
    CHECK_EQ(osk_app_combat_info()->av_max[0], 130.f); // a change for good is in the save (and once only)
    CHECK_EQ(osk_app_combat_info()->av[0], 130.f);
    for (int k = 0; k < 3; k++) CHECK(std::fabs(F->player_pos[k] - p0[k]) < 0.01f);
    CHECK_EQ(osk_app_playtime_ms(), play_ms); // restored from the header
    {
        const OskCombatant *c = osk_combatant_get(kFoe);
        CHECK(c && c->av.cur[0] == 17.f && c->av.cur[1] == 18.f && c->av.cur[2] == 19.f && c->av.base[0] == 250.f);
        CHECK(c && c->flags == OSK_CBT_F_HOSTILE && c->reach == 141.f); // fights do not resume across a load
        CHECK_EQ(osk_app_dragon_souls(), 4);
    }
    CHECK(osk_actors_is_dead(kDeadA));          // A1: killed before the save
    CHECK(!osk_actors_is_dead(kDeadB));         // killed after it
    CHECK_EQ(osk_inv_count(osk_inv_player(), kItem), 3); // I1
    {
        int si = osk_inv_find(osk_inv_player(), kItem);
        CHECK(si >= 0 && (osk_inv_player()->s[si].flags & OSK_INVF_STOLEN));
    }
    CHECK(osk_witems_is_taken(kTakenRef));
    CHECK_EQ(osk_loot_stored(), 1);
    {
        OskInventory *c2 = osk_loot_open(kChestRef, 0x00ABD201u, OSK_CONT_KIND_CONTAINER);
        CHECK(c2 && osk_inv_count(c2, kItem) == 7);
    }
    std::printf("load exterior: pos %.2f %.2f %.2f (saved %.2f %.2f %.2f)\n", F->player_pos[0], F->player_pos[1],
                F->player_pos[2], p0[0], p0[1], p0[2]);
    osk_app_pause(0);
    F = run(&in, 30);
    // load the interior save from outside
    osk_app_pause(1);
    CHECK_EQ(osk_app_load_state(b.data(), nb), OSK_OK);
    F = finish_load(&in);
    CHECK_EQ(F->interior, 1);
    CHECK_EQ(F->location_form, INTERIOR);
    for (int k = 0; k < 3; k++) CHECK(std::fabs(F->player_pos[k] - pi[k]) < 0.01f);
    CHECK_EQ(osk_inv_count(osk_inv_player(), kItem), 0); // I1: saved after the perturbation
    CHECK(!osk_witems_is_taken(kTakenRef));
    CHECK(osk_combatant_get(kFoe) && osk_combatant_get(kFoe)->av.cur[0] == 200.f);
    CHECK_EQ(osk_app_dragon_souls(), 9);
    {
        OskInventory *c3 = osk_loot_open(kChestRef, 0x00ABD201u, OSK_CONT_KIND_CONTAINER);
        CHECK(c3 && osk_inv_count(c3, kItem) == 0);
    }
    std::printf("load interior: pos %.2f %.2f %.2f (saved %.2f %.2f %.2f)\n", F->player_pos[0], F->player_pos[1],
                F->player_pos[2], pi[0], pi[1], pi[2]);
    osk_app_pause(0);
    F = until_idle(&in, F->transitions_done - 1);
    CHECK_EQ(F->transition, OSK_APP_TRANSITION_NONE);
    // corrupt image: rejected, nothing happens
    a[na - 8] ^= 0x10;
    u32 before = F->transitions_done;
    CHECK_EQ(osk_app_load_state(a.data(), na), OSK_ERR_FORMAT);
    F = run(&in, 5);
    CHECK_EQ(F->transition, OSK_APP_TRANSITION_NONE);
    CHECK_EQ(F->transitions_done, before);
    CHECK_EQ(F->interior, 1);
    osk_app_shutdown();
    std::printf("app_save_test: %s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
