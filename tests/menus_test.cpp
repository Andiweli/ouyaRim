// Offline menu bake + presentation integration; all fixtures here are original test geometry.
#define main osk_hud_tool_main
#include "../tools/oskc/main_hud.cpp"
#undef main
#include "ui/menu_art.h"
#include "ui/menu_input.h"
#include <osk/map.h>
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
    // T-GLITCH3 world map art: a synthetic 64x64 map.osk (original test data) over the tween fixture's fonts.
    {
        std::vector<u8> map(sizeof(OskMapHeader) + 2 * sizeof(OskMapMarker) + 4, 0);
        map.resize((map.size() + 127) & ~(size_t)127);
        const size_t img_off = map.size(), img_size = 16 * 16 * 8;
        map.resize(img_off + img_size, 0);
        OskMapHeader mh{};
        mh.magic = OSK_MAP_MAGIC; mh.version = OSK_MAP_VERSION; mh.header_size = sizeof mh; mh.world = 0x3c;
        mh.width = mh.height = 64; mh.format = OSK_TEX_UBC1; mh.layout = OSK_TEX_LAYOUT_SWIZZLED; mh.marker_count = 2;
        mh.origin[0] = -8192.f; mh.origin[1] = 8192.f; mh.units_per_texel = 256.f;
        mh.usable[0] = -4096.f; mh.usable[1] = -4096.f; mh.usable[2] = 4096.f; mh.usable[3] = 4096.f;
        mh.marker_off = sizeof mh; mh.child_count = 1; mh.child_off = mh.marker_off + 2 * sizeof(OskMapMarker);
        mh.image_off = (u32)img_off; mh.image_size = (u32)img_size;
        mh.arrow_x = 0; mh.arrow_y = 56; mh.arrow_size = 8; mh.arrow_frames = 4;
        std::memcpy(map.data(), &mh, sizeof mh);
        OskMapMarker mm[2] = {{0x100, 7, 1, 0}, {0x200, 12, 3, 0}};
        std::memcpy(map.data() + mh.marker_off, mm, sizeof mm);
        const u32 child = 0x1a26f;
        std::memcpy(map.data() + mh.child_off, &child, 4);
        osk_ui_open(OSK_UI_MAP);
        CHECK(!osk_ui_build_art(&out, &ctx)); // no map.osk: the text map stays
        CHECK(osk_ui_set_map(map.data(), (u32)map.size() - 1) != 0); // truncated image
        CHECK(osk_ui_set_map(map.data(), (u32)map.size()) == 0);
        ctx.world_form = 0x1a26f; ctx.player_pos[0] = 1000.f; ctx.player_pos[1] = -500.f; ctx.player_heading = 1.5708f;
        CHECK(osk_ui_build_art(&out, &ctx));
        CHECK(out.quad_count >= 5 && out.quads[0].image == OSK_UI_IMG_MAP && out.quads[1].image == OSK_UI_IMG_MAP);
        const OskHudQuad &mq = out.quads[1]; // the image: centred on the player (child world on the parent's map)
        CHECK(mq.x <= 480.f && mq.x + mq.w >= 480.f && mq.u0 >= 0.f && mq.u1 <= 1.f && mq.v0 >= 0.f && mq.v1 <= 1.f);
        CHECK(std::fabs(mq.x - (480.f - (1000.f + 8192.f) / 96.f)) < .5f); // image west edge (x -8192) at its screen x
        CHECK(std::fabs(mq.y - (272.f - (8192.f + 500.f) / 96.f)) < .5f);  // north edge (y 8192)
        bool arrow = false; // east-facing frame 1 of 4, centred on the player
        for (u32 i = 0; i < out.quad_count; i++) {
            const OskHudQuad &q = out.quads[i];
            if (q.image == OSK_UI_IMG_MAP && q.w == 8.f && std::fabs(q.u0 - 8.f / 64.f) < 1e-6f && std::fabs(q.v0 - 56.f / 64.f) < 1e-6f &&
                std::fabs(q.x + 4.f - 480.f) < .01f && std::fabs(q.y + 4.f - 272.f) < .01f)
                arrow = true;
        }
        CHECK(arrow);
        const u32 follow_quads = out.quad_count;
        OskInput pan{}; pan.lx = 1.f; osk_ui_update(&pan, &ctx, .5f); // stick pan: free cursor, clamped to usable
        CHECK(osk_ui_build_art(&out, &ctx)); CHECK(out.quad_count == follow_quads + 2); // + cursor cross
        for (int i = 0; i < 40; i++) osk_ui_update(&pan, &ctx, .5f);
        CHECK(osk_ui_build_art(&out, &ctx));
        { const OskHudQuad &q = out.quads[1]; // centre clamped at usable x1 = 4096: image x 4096 at screen 480
          CHECK(std::fabs(q.x + (4096.f + 8192.f) / 96.f - 480.f) < .5f); }
        press(OSK_BTN_SQUARE); press(OSK_BTN_L); CHECK(osk_ui_build_art(&out, &ctx)); CHECK(out.quad_count == follow_quads);
        CHECK(osk_ui_set_map(nullptr, 0) == 0); CHECK(!osk_ui_build_art(&out, &ctx));
        press(OSK_BTN_CIRCLE);
    }
    CHECK(osk_ui_set_art(nullptr,0) != 0); osk_ui_open(OSK_UI_TITLE); CHECK(!osk_ui_build_art(&out,&ctx));
    OskHudFile *hdr = (OskHudFile *)data.data(); hdr->kern_count = 0xffffffffu;
    CHECK(osk_ui_set_art(data.data(),data.size()) != 0);
    puts("menus: synthetic bake, anchors, navigation and fallback passed");
    return 0;
}
