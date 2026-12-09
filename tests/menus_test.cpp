// Offline menu bake + presentation integration; all fixtures here are original test geometry.
#define main osk_hud_tool_main
#include "../tools/oskc/main_hud.cpp"
#undef main
#include "ui/menu_art.h"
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
    CHECK(osk_ui_set_art(nullptr,0) != 0); osk_ui_open(OSK_UI_TITLE); CHECK(!osk_ui_build_art(&out,&ctx));
    OskHudFile *hdr = (OskHudFile *)data.data(); hdr->kern_count = 0xffffffffu;
    CHECK(osk_ui_set_art(data.data(),data.size()) != 0);
    puts("menus: synthetic bake, anchors, navigation and fallback passed");
    return 0;
}
