// Offline menu bake + presentation integration; all fixtures here are original test geometry.
#define main osk_hud_tool_main
#include "../tools/oskc/main_hud.cpp"
#undef main
#include "../tools/oskc/oswz.h"
#include "ui/menu_art.h"
#include "ui/menu_input.h"
extern "C" {
#include "asset/pak.h"
#include "game/perks.h"
#include "ui/ui_data.h"
#include "ui/ui_internal.h"
}
#include <osk/oswz.h>
#include <osk/texture.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "menus: %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static SwfPlace place(u16 id, const char *name, float x = 0, float y = 0) {
    SwfPlace p; p.id = id; p.name = name; p.m.tx = x * 20; p.m.ty = y * 20; return p;
}
static void sprite(SwfMovie &m, u16 id, std::initializer_list<SwfPlace> list) {
    SwfSprite s; s.id = id; s.frames.resize(1);
    u16 depth = 1;
    for (auto p : list) s.frames[0][depth++] = p;
    m.sprites[id] = s;
}
int main() {
    Interface ui;
    auto m = std::make_unique<SwfMovie>();
    SwfShape shape; shape.id = 1; shape.bounds = {0, 200, 0, 200};
    SwfFill fill; fill.rgba = 0xffffffff; shape.fills.push_back(fill);
    shape.edges = {{0,0,100,0,200,0,false,-1,0,-1}, {200,0,200,100,200,200,false,-1,0,-1},
                   {200,200,100,200,0,200,false,-1,0,-1}, {0,200,0,100,0,0,false,-1,0,-1}};
    m->shapes[1] = shape;
    SwfEditText t; t.id = 2; t.bounds = {0,2000,0,400}; t.height = 400; t.align = 1;
    t.letter_spacing = .5f; t.kerning = true; m->edit_texts[2] = t;
    sprite(*m, 3, {place(2,"textField",2,2)});
    SwfSprite list; list.id = 4; list.frames.resize(1);
    for (int i = 0; i < 11; i++) list.frames[0][i + 1] = place(3,("Entry" + std::to_string(i)).c_str(), 0, i*24);
    m->sprites[4] = list;
    sprite(*m, 5, {place(1,"SelectionArrow",100,120),place(4,"List_mc")});
    sprite(*m, 6, {place(1,"Logo_mc",-1220,-90),place(5,"MainListHolder",-250,-288)});
    sprite(*m, 7, {place(6,"Menu_mc")});
    m->root.frames.resize(1); m->root.frames[0][1] = place(7,"MenuHolder",1280,720);
    auto lib = std::make_unique<SwfMovie>();
    SwfFont f; f.id = 1; f.name = "Menu test"; f.ascent = 800; f.descent = 200;
    for (int c = 32; c < 127; c++) {
        SwfGlyph g; g.code = c; g.advance = 500; g.edges = shape.edges; f.glyphs.push_back(g);
    }
    f.kerning[(u32)'A' << 16 | 'V'] = -100;
    lib->fonts[1] = f;
    ui.fontlibs.push_back("fixture.swf"); ui.font_map["$EverywhereFont"] = {"Menu test", false};
    ui.font_map["$EverywhereMediumFont"] = {"Menu test", false};
    ui.font_map["$EverywhereBoldFont"] = {"Menu test", false};
    ui.movies["interface/fixture.swf"] = std::move(lib);
    ui.movies["interface/startmenu.swf"] = std::move(m);
    MenuBake b{ui}; CHECK(b.title());
    char path[] = "/tmp/osk-menu-test-XXXXXX";
    int fd = mkstemp(path); CHECK(fd >= 0); close(fd);
    CHECK(b.write(path, nullptr) == 0);
    std::ifstream in(path, std::ios::binary); std::vector<u8> data((std::istreambuf_iterator<char>(in)), {});
    unlink(path);
    OskHudView view; CHECK(osk_hud_view_init(&view, data.data(), data.size(), 0) == 0);
    const auto *anchor = osk_hud_view_sprite(&view,"text_title_5"); CHECK(anchor);
    CHECK(std::fabs(anchor->x - 762.75f) < .01f); CHECK(std::fabs(anchor->y - 408.25f) < .01f);
    CHECK(anchor->flags & OSK_HUD_SPRITE_KERN);
    CHECK(osk_ui_set_art(data.data(), data.size()) == 0);
    osk_ui_init(); osk_ui_open(OSK_UI_TITLE);
    OskHudList out; OskUiContext ctx{};
    CHECK(osk_ui_build_art(&out, &ctx)); CHECK(out.rect_count == 1); CHECK(out.quad_count > 2);
    OskInput input{}; input.pressed = OSK_BTN_DOWN;
    osk_ui_update(&input,&ctx,1.f/30.f); // NEW -> LOAD, same controls after presentation change
    input.pressed = OSK_BTN_CROSS; osk_ui_update(&input,&ctx,1.f/30.f);
    CHECK(osk_ui_screen() == OSK_UI_LOAD);
    CHECK(!osk_ui_build_art(&out,&ctx)); // missing screen art retains the old UI
    // Add original fixture art/anchors for the system presentation. Exercise the existing state machine
    // through it: selecting a manual save, rejecting an empty load and changing settings still work.
    Placed art = b.sprites[0], text = b.sprites[7];
    for (const char *name : {"sys_chrome", "sys_divider", "sys_bottom", "sys_step0", "sys_step3",
                            "sys_check1_0", "sys_check1_1", "sys_check2_0", "sys_check2_1"}) {
        art.name = name; b.sprites.push_back(art);
    }
    auto anchor_copy = [&](std::string name) { text.name = name; b.sprites.push_back(text); };
    for (const char *name : {"QuestsTab", "StatsTab", "SystemTab", "date", "info", "playtime", "savedate", "hint"})
        anchor_copy(std::string("text_sys_") + name);
    for (int i = 0; i < 13; i++) anchor_copy("text_sys_cat" + std::to_string(i));
    for (int i = 0; i < 6; i++) {
        anchor_copy("text_sys_setting" + std::to_string(i));
        anchor_copy("text_sys_value" + std::to_string(i));
        if (i < 4) anchor_copy("text_sys_slot" + std::to_string(i));
    }
    b.font_sizes[{"$EverywhereMediumFont", 2000}] = 20;
    b.font_sizes[{"$EverywhereBoldFont", 2000}] = 20;
    char system_path[] = "/tmp/osk-menu-system-XXXXXX";
    fd = mkstemp(system_path); CHECK(fd >= 0); close(fd);
    CHECK(b.write(system_path, nullptr) == 0);
    std::ifstream sys(system_path, std::ios::binary);
    std::vector<u8> system_data((std::istreambuf_iterator<char>(sys)), {}); unlink(system_path);
    CHECK(osk_ui_set_art(system_data.data(), system_data.size()) == 0);
    auto press = [&](u32 button) { OskInput pad{}; pad.pressed = button; return osk_ui_update(&pad, &ctx, 1.f/30.f); };
    osk_ui_open(OSK_UI_PAUSE);
    CHECK(osk_ui_build_art(&out, &ctx)); CHECK(out.quad_count > 20);
    press(OSK_BTN_DOWN); press(OSK_BTN_DOWN); press(OSK_BTN_CROSS);
    CHECK(osk_ui_screen() == OSK_UI_SAVE); CHECK(osk_ui_build_art(&out, &ctx));
    OskUiEvent save = press(OSK_BTN_CROSS); CHECK(save.action == OSK_UI_ACT_SAVE && save.slot == 1);
    press(OSK_BTN_CIRCLE); press(OSK_BTN_DOWN); press(OSK_BTN_CROSS);
    CHECK(osk_ui_screen() == OSK_UI_LOAD); CHECK(osk_ui_build_art(&out, &ctx));
    CHECK(press(OSK_BTN_CROSS).action == OSK_UI_ACT_NONE); // no valid slot
    press(OSK_BTN_CIRCLE); osk_ui_open(OSK_UI_SETTINGS);
    CHECK(osk_ui_build_art(&out, &ctx));
    CHECK(press(OSK_BTN_RIGHT).action == OSK_UI_ACT_OPTIONS_CHANGED);
    CHECK(osk_ui_settings()->timescale == 40.f);
    press(OSK_BTN_DOWN); press(OSK_BTN_CROSS); CHECK(osk_ui_settings()->hud == 1);
    CHECK(press(OSK_BTN_START).action == OSK_UI_ACT_RESUME);
    osk_ui_open(OSK_UI_INVENTORY); CHECK(!osk_ui_build_art(&out, &ctx));
    // Four-way tween navigation and back destinations work with old art files too.
    osk_ui_open(OSK_UI_TWEEN); CHECK(!osk_ui_build_art(&out, &ctx));
    press(OSK_BTN_CROSS); CHECK(osk_ui_screen() == OSK_UI_TWEEN); // no direction selected
    press(OSK_BTN_RIGHT); press(OSK_BTN_CROSS); CHECK(osk_ui_screen() == OSK_UI_INVENTORY);
    press(OSK_BTN_CIRCLE); CHECK(osk_ui_screen() == OSK_UI_TWEEN);
    press(OSK_BTN_UP); press(OSK_BTN_CROSS); CHECK(osk_ui_screen() == OSK_UI_SKILLS);
    press(OSK_BTN_CIRCLE); CHECK(osk_ui_screen() == OSK_UI_TWEEN);
    press(OSK_BTN_DOWN); press(OSK_BTN_CROSS); CHECK(osk_ui_screen() == OSK_UI_MAP);
    press(OSK_BTN_CIRCLE); CHECK(osk_ui_screen() == OSK_UI_TWEEN);
    press(OSK_BTN_LEFT); press(OSK_BTN_CROSS); CHECK(osk_ui_screen() == OSK_UI_MAGIC);
    CHECK(press(0).action == OSK_UI_ACT_MAGIC); // no movie here: the app's own list
    CHECK(osk_ui_screen() == OSK_UI_NONE);
    osk_ui_open(OSK_UI_TWEEN); CHECK(press(OSK_BTN_SELECT).action == OSK_UI_ACT_RESUME);

    // The new movie bake uses the same walker/rasterizer, including per-direction selection artwork.
    auto tween = std::make_unique<SwfMovie>(); tween->shapes[1] = shape; tween->edit_texts[2] = t;
    sprite(*tween, 3, {place(2,"textField"), place(2,"MagicTextInstance"),
                       place(2,"ItemsTextInstance"), place(2,"MapTextInstance")});
    sprite(*tween, 4, {place(3,"SkillsText_mc",0,-100), place(3,"MagicText",-200,0),
                       place(3,"InventoryText",200,0), place(3,"MapText",0,100), place(1,"art")});
    tween->sprites[4].frames.resize(5, tween->sprites[4].frames[0]);
    sprite(*tween, 5, {place(1,""),place(2,"DateText",800,-50),place(1,"LevelProgressBar",600,-40)});
    sprite(*tween, 6, {place(5,"BottomBar_mc")});
    sprite(*tween, 7, {place(6,"BottomBarTweener_mc",-640,360),place(4,"Selections_mc"),place(1,"" )});
    tween->root.frames.resize(1); tween->root.frames[0][1] = place(7,"TweenMenu_mc",640,360);
    ui.movies["interface/tweenmenu.swf"] = std::move(tween);
    CHECK(b.tween());
    char tween_path[] = "/tmp/osk-menu-tween-XXXXXX";
    fd = mkstemp(tween_path); CHECK(fd >= 0); close(fd); CHECK(b.write(tween_path,nullptr) == 0);
    std::ifstream tw(tween_path, std::ios::binary);
    std::vector<u8> tween_data((std::istreambuf_iterator<char>(tw)), {}); unlink(tween_path);
    CHECK(osk_ui_set_art(tween_data.data(), tween_data.size()) == 0);
    osk_ui_open(OSK_UI_TWEEN); CHECK(osk_ui_build_art(&out, &ctx));
    u32 none_quads = out.quad_count;
    press(OSK_BTN_RIGHT); CHECK(osk_ui_build_art(&out, &ctx)); CHECK(out.quad_count == none_quads + 1);
    press(OSK_BTN_UP); press(OSK_BTN_CROSS); CHECK(osk_ui_build_art(&out, &ctx));
    CHECK(out.quad_count < OSK_HUD_MAX_QUADS);

    OskMenuInput shortcuts{};
    auto pad = [&](u32 buttons, f32 dt = .05f, int enabled = 1) {
        OskInput p{}; p.buttons = buttons; p.pressed = buttons & ~shortcuts.previous;
        return osk_menu_input(&shortcuts, &p, dt, enabled);
    };
    CHECK(pad(OSK_BTN_SELECT) == OSK_MENU_SHORTCUT_NONE);
    CHECK(pad(0) == OSK_MENU_SHORTCUT_TWEEN); CHECK(pad(0) == OSK_MENU_SHORTCUT_NONE);
    CHECK(pad(OSK_BTN_SELECT | OSK_BTN_L) == OSK_MENU_SHORTCUT_CAMERA);
    CHECK(pad(OSK_BTN_SELECT | OSK_BTN_L, .4f) == OSK_MENU_SHORTCUT_NONE);
    CHECK(pad(0) == OSK_MENU_SHORTCUT_NONE);
    CHECK(pad(OSK_BTN_SELECT | OSK_BTN_SQUARE) == OSK_MENU_SHORTCUT_MAGIC); pad(0);
    CHECK(pad(OSK_BTN_SELECT,.34f) == OSK_MENU_SHORTCUT_NONE);
    CHECK(pad(OSK_BTN_SELECT,.02f) == OSK_MENU_SHORTCUT_INVENTORY);
    CHECK(pad(0) == OSK_MENU_SHORTCUT_NONE);
    CHECK(pad(OSK_BTN_SELECT | OSK_BTN_START) == OSK_MENU_SHORTCUT_NONE);
    CHECK(pad(0) == OSK_MENU_SHORTCUT_NONE);
    pad(OSK_BTN_SELECT,.1f,0); CHECK(pad(0) == OSK_MENU_SHORTCUT_NONE); // menu close must consume release
    // map.osk: two places, one child world; a save names places by marker, older ones by location
    const u32 child = 0x1a26f;
    std::vector<u8> map(sizeof(OskMapHeader) + 2 * sizeof(OskMapMarker) + 4, 0);
    {
        const OskMapHeader mh = {OSK_MAP_MAGIC, OSK_MAP_VERSION, 0x3c, 2, 1};
        OskMapMarker mm[2] = {};
        mm[0].ref = 0x100; mm[0].location = 0x500; mm[0].world = 0x3c; mm[0].pos[0] = 50000.f;
        mm[1].ref = 0x200; mm[1].world = child;
        std::memcpy(map.data(), &mh, sizeof mh);
        std::memcpy(map.data() + sizeof mh, mm, sizeof mm);
        std::memcpy(map.data() + sizeof mh + sizeof mm, &child, 4);
        CHECK(osk_ui_set_map(map.data(), (u32)map.size() - 1) != 0); // truncated
        CHECK(osk_ui_set_map(map.data(), (u32)map.size()) == 0);
        CHECK(ui_map_covers(0x3c)); CHECK(ui_map_covers(child)); CHECK(!ui_map_covers(0x2ee41));
        const OskUiMarker *m;
        CHECK(osk_ui_map_markers(&m) == 2); CHECK(m[1].at.ref == 0x200);
        for (const u32 id : {0x100u, 0x500u, 0x999u}) {
            std::vector<u8> buf(4096);
            OskSaveWriter w;
            OskSaveMeta meta{};
            OskSaveImage img;
            const u32 ids[2] = {1, id};
            osk_save_writer_init(&w, buf.data(), (u32)buf.size());
            osk_save_put(&w, OSK_SAVE_CHUNK_MAP, 1, ids, sizeof ids);
            CHECK(osk_save_parse(buf.data(), osk_save_finish(&w, &meta), &img) == OSK_OK);
            osk_ui_map_read_chunk(&img);
            CHECK(m[0].discovered == (id != 0x999)); CHECK(!m[1].discovered);
            osk_save_writer_init(&w, buf.data(), (u32)buf.size()); // and back: an unknown place stays
            osk_ui_map_write_chunk(&w);
            CHECK(osk_save_parse(buf.data(), osk_save_finish(&w, &meta), &img) == OSK_OK);
            u32 size = 0;
            const u32 *got = (const u32 *)osk_save_find(&img, OSK_SAVE_CHUNK_MAP, &size, nullptr);
            CHECK(got && size == 8 && got[0] == 1 && got[1] == (id == 0x999 ? id : 0x100u));
        }
        CHECK(osk_ui_set_map(nullptr, 0) == 0); CHECK(osk_ui_map_markers(&m) == 0);
        osk_ui_map_reset_discovered();
    }
    { // the player's own marker and the local map's fog, saved and loaded; with no room for the fog the save is still good
        const f32 at[3] = {1000.f, -2000.f, 30.f}, far_off[3] = {9000.f, 0.f, 0.f};
        for (const size_t room : {(size_t)4096, (size_t)200}) {
            std::vector<u8> buf(room);
            OskSaveWriter w;
            OskSaveMeta meta{};
            OskSaveImage img;
            osk_ui_map_set_mark(at);
            ui_fog_visit(0x3c, at, 0);
            osk_save_writer_init(&w, buf.data(), (u32)buf.size());
            osk_ui_map_write_chunk(&w);
            osk_ui_map_reset_discovered();
            CHECK(!osk_ui_map_mark()); CHECK(!ui_fog_seen(0x3c, at));
            const u32 size = osk_save_finish(&w, &meta);
            CHECK(size && osk_save_parse(buf.data(), size, &img) == OSK_OK);
            osk_ui_map_read_chunk(&img);
            CHECK(osk_ui_map_mark() && !std::memcmp(osk_ui_map_mark(), at, sizeof at));
            CHECK(ui_fog_seen(0x3c, at) == (room > 1000)); CHECK(!ui_fog_seen(0x3c, far_off)); CHECK(!ui_fog_seen(0x3d, at));
        }
    }
    CHECK(osk_ui_set_art(nullptr,0) != 0); osk_ui_open(OSK_UI_TITLE); CHECK(!osk_ui_build_art(&out,&ctx));
    OskHudFile *hdr = (OskHudFile *)data.data(); hdr->kern_count = 0xffffffffu;
    CHECK(osk_ui_set_art(data.data(),data.size()) != 0);
    { // packed movies: what goes in comes out; a damaged one is refused and never written past its end
        u32 seed = 7;
        auto rnd = [&]() { return seed = seed * 1664525u + 1013904223u, seed >> 16; };
        for (size_t n : {(size_t)1, (size_t)4, (size_t)12, (size_t)13, (size_t)17, (size_t)300, (size_t)70000, (size_t)300000})
            for (int kind = 0; kind < 4; kind++) { // flat, noise, a short pattern, runs of colour
                std::vector<u8> raw(n);
                u8 c = 0;
                for (size_t i = 0; i < n; i++) raw[i] = kind == 0 ? 9 : kind == 1 ? (u8)rnd() : kind == 2 ? (u8)(i % 7) : (c = rnd() % 50 ? c : (u8)rnd());
                const std::vector<u8> z = lz4_pack(raw.data(), n);
                std::vector<u8> got(n + 16, 0xA5);
                CHECK(osk_lz4_unpack(z.data(), (u32)z.size(), got.data(), (u32)n)); CHECK(!std::memcmp(got.data(), raw.data(), n));
                CHECK(!osk_lz4_unpack(z.data(), (u32)z.size(), got.data(), (u32)n + 1));
                if (z.size() > 1) CHECK(!osk_lz4_unpack(z.data(), (u32)z.size() - 1, got.data(), (u32)n));
                for (int t = 0; t < 200; t++) {
                    std::vector<u8> bad = z;
                    bad[rnd() % bad.size()] ^= (u8)(1 + rnd() % 255);
                    osk_lz4_unpack(bad.data(), (u32)bad.size(), got.data(), (u32)n);
                }
                for (int i = 1; i < 16; i++) CHECK(got[n + (size_t)i] == 0xA5);
            }
    }
    { // real Skyrim ui_records.osk perk gating (CTDA AND/OR, skill level, NNAM multi-rank order) when present
        static OskPlayerSkills s_sk;
        auto has_fn = +[](u32 p) -> int { return osk_skills_has_perk(&s_sk, p); };
        const char *home = getenv("HOME");
        std::string uirec = home ? std::string(home) + "/OpenSK-Vita-data/ui_records.osk" : "";
        OskPak *upak = !uirec.empty() && access(uirec.c_str(), R_OK) == 0 ? osk_pak_mount(uirec.c_str()) : nullptr;
        if (upak) {
            osk_skills_init(&s_sk);
            f32 need = 0.f;
            u32 need_p = 0u;
            // Novice Destruction: open at skill 15
            CHECK(ui_perk_check(OSK_PERK_DEST_NOVICE, &s_sk, has_fn, &need, &need_p) == 1);
            // Destruction Dual Casting: locked at Destruction 15, locked at 20 without Novice, OPEN at 20 with Novice
            CHECK(ui_perk_check(OSK_PERK_DEST_DUAL_CAST, &s_sk, has_fn, &need, &need_p) == 0 && need == 20.f);
            osk_skills_set_base(&s_sk, OSK_AV_DESTRUCTION - OSK_AV_FIRST_SKILL, 20.f);
            CHECK(ui_perk_check(OSK_PERK_DEST_DUAL_CAST, &s_sk, has_fn, &need, &need_p) == 0 && need_p == OSK_PERK_DEST_NOVICE);
            osk_skills_add_perk(&s_sk, OSK_PERK_DEST_NOVICE);
            CHECK(ui_perk_check(OSK_PERK_DEST_DUAL_CAST, &s_sk, has_fn, &need, &need_p) == 1);
            // Impact: needs Destruction 40 AND Destruction Dual Casting
            osk_skills_set_base(&s_sk, OSK_AV_DESTRUCTION - OSK_AV_FIRST_SKILL, 40.f);
            CHECK(ui_perk_check(OSK_PERK_IMPACT, &s_sk, has_fn, &need, &need_p) == 0 && need_p == OSK_PERK_DEST_DUAL_CAST);
            osk_skills_add_perk(&s_sk, OSK_PERK_DEST_DUAL_CAST);
            CHECK(ui_perk_check(OSK_PERK_IMPACT, &s_sk, has_fn, &need, &need_p) == 1);
            // Dragon Armor (OR branch): locked at Smithing 100 without Glass/Daedric, open with EITHER
            osk_skills_set_base(&s_sk, OSK_AV_SMITHING - OSK_AV_FIRST_SKILL, 100.f);
            CHECK(ui_perk_check(0x00052190u, &s_sk, has_fn, &need, &need_p) == 0);
            osk_skills_add_perk(&s_sk, 0x000CB411u); // Glass Smithing
            CHECK(ui_perk_check(0x00052190u, &s_sk, has_fn, &need, &need_p) == 1);
            osk_skills_remove_perk(&s_sk, 0x000CB411u);
            osk_skills_add_perk(&s_sk, 0x000CB413u); // Daedric Smithing
            CHECK(ui_perk_check(0x00052190u, &s_sk, has_fn, &need, &need_p) == 1);
            // Experimenter Rank 3 (0x105F2B): Skyrim.esm CTDA checks Rank 1 (0x58218), NNAM chain enforces Rank 2 (0x105F2A)!
            osk_skills_set_base(&s_sk, OSK_AV_ALCHEMY - OSK_AV_FIRST_SKILL, 90.f);
            osk_skills_add_perk(&s_sk, 0x00058218u); // Rank 1 only
            CHECK(ui_perk_check(0x00105F2Bu, &s_sk, has_fn, &need, &need_p) == 0 && need_p == 0x00105F2Au);
            osk_skills_add_perk(&s_sk, 0x00105F2Au); // Rank 2
            CHECK(ui_perk_check(0x00105F2Bu, &s_sk, has_fn, &need, &need_p) == 1);
            // Armsman multi-rank thresholds: Rank 1 at 15, Rank 2 at 20, Rank 3 at 40
            osk_skills_set_base(&s_sk, OSK_AV_ONE_HANDED - OSK_AV_FIRST_SKILL, 15.f);
            CHECK(ui_perk_check(OSK_PERK_ARMSMAN_1, &s_sk, has_fn, &need, &need_p) == 1);
            osk_skills_add_perk(&s_sk, OSK_PERK_ARMSMAN_1);
            CHECK(ui_perk_check(OSK_PERK_ARMSMAN_2, &s_sk, has_fn, &need, &need_p) == 0 && need == 20.f);
            osk_skills_set_base(&s_sk, OSK_AV_ONE_HANDED - OSK_AV_FIRST_SKILL, 20.f);
            CHECK(ui_perk_check(OSK_PERK_ARMSMAN_2, &s_sk, has_fn, &need, &need_p) == 1);
            osk_pak_unmount(upak);
            puts("menus: real Skyrim ui_records.osk perk gating (CTDA AND/OR + NNAM chains) passed");
        }
    }
    /* Verify HUD underwater breath bar, charge bars, poison badge, and red Steal prompt styling */
    {
        OskHud hud;
        osk_hud_init(&hud);
        OskHudInput hi{};
        hi.dt = 1.f / 30.f;
        hi.av[0] = hi.av[1] = hi.av[2] = 0.8f;
        hi.breath = 0.5f;
        hi.breath_shown = 1;
        hi.charge_shown[1] = 1;
        hi.charge[1] = 0.6f;
        hi.poisoned[1] = 1;
        hi.prompt = "~ Steal Iron Sword";
        hi.prompt_steal = 1;
        OskHudList hl{};
        osk_hud_set_art(nullptr, 0);
        osk_hud_build(&hud, &hi, &hl);
        bool saw_breath = false, saw_poison = false, saw_red_steal = false;
        for (u32 i = 0; i < hl.text_count; i++) {
            if (std::strcmp(hl.texts[i].text, "BREATH") == 0) saw_breath = true;
            if (std::strcmp(hl.texts[i].text, "POISON") == 0) saw_poison = true;
            if (std::strstr(hl.texts[i].text, "Steal") && hl.texts[i].rgba == 0xFF3838FFu) saw_red_steal = true;
        }
        CHECK(saw_breath && saw_poison && saw_red_steal);
    }
    puts("menus: synthetic bake, anchors, navigation and fallback passed");
    return 0;
}
