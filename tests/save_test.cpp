// Save system + menus host tests (owner U1).
//  - format: writer/parser round trip, chunk lookup, overflow, header/chunk/payload corruption and truncation rejected
//  - files: atomic write (temp + rename), .bak fallback when the main file is corrupt
//  - worker: write/scan/latest/read/delete on its thread, busy rejection
//  - ui: title/pause/save/load/settings navigation events, drawing every screen within the debug-text budget,
//        settings image round trip, string sanitising
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "asset_test_util.h"

extern "C" {
#include "platform/thread.h"
#include "save/save.h"
#include "ui/ui.h"
}

static std::vector<u8> make_image(u32 payload_bytes, u32 *size_out) {
    std::vector<u8> buf(payload_bytes + 4096);
    OskSaveWriter w;
    osk_save_writer_init(&w, buf.data(), (u32)buf.size());
    const char hello[] = "hello";
    osk_save_put(&w, OSK_FOURCC('T', 'E', 'S', 'T'), 3, hello, 5); // odd size: padded
    u32 room = 0;
    u8 *p = osk_save_begin(&w, OSK_FOURCC('B', 'I', 'G', ' '), 1, &room);
    CHECK(p && room >= payload_bytes);
    for (u32 i = 0; i < payload_bytes; i++) p[i] = (u8)(i * 7 + 1);
    osk_save_end(&w, payload_bytes);
    OskSaveMeta m{};
    m.label = "UNIT, TEST";
    m.playtime_ms = 123456;
    m.world_form = 0x3C;
    m.pos[0] = 1.f, m.pos[1] = 2.f, m.pos[2] = 3.f;
    m.game_hour = 13.5f;
    m.game_day = 4;
    m.save_index = 9;
    u32 n = osk_save_finish(&w, &m);
    CHECK(n > 0);
    buf.resize(n);
    *size_out = n;
    return buf;
}

static OskSaveHeader meta_header(const char *label, const char *name, u32 level) {
    std::vector<u8> buf(4096);
    OskSaveWriter w;
    osk_save_writer_init(&w, buf.data(), (u32)buf.size());
    OskSaveMeta m{};
    m.label = label;
    m.name = name;
    m.level = level;
    m.race = 0x13746u;
    CHECK(osk_save_finish(&w, &m) > 0);
    OskSaveHeader h;
    std::memcpy(&h, buf.data(), sizeof h);
    CHECK_EQ(osk_save_check_header(&h, sizeof h), OSK_OK);
    return h;
}
static void header_meta_tests() {
    OskSaveHeader h = meta_header("Riverwood", "Lydia", 12);
    CHECK(!std::strcmp(h.label, "Riverwood"));
    CHECK(!std::strcmp(osk_save_name(&h), "Lydia"));
    CHECK_EQ(osk_save_level(&h), 12u);
    CHECK_EQ(osk_save_race(&h), 0x13746u);
    CHECK(!(h.flags & OSK_SAVEF_PACKED_LABEL));
    // a name over 15 characters is packed after the place
    h = meta_header("Whiterun", "Dovahkiin of the North", 300);
    CHECK(h.flags & OSK_SAVEF_PACKED_LABEL);
    CHECK(!std::strcmp(h.label, "Whiterun"));
    CHECK(!std::strcmp(osk_save_name(&h), "Dovahkiin of the North"));
    CHECK_EQ(osk_save_level(&h), 300u); // the full level (flags keep 255 for older readers)
    CHECK_EQ((h.flags >> 8) & 255u, 255u);
    // both long: the place gives way, the name survives (31 characters at most)
    h = meta_header("Bleak Falls Barrow, Sanctum Antechamber", "Abcdefghijklmnopqrstuvwxyz0123456789", 5);
    CHECK(h.flags & OSK_SAVEF_PACKED_LABEL);
    CHECK_EQ(std::strlen(osk_save_name(&h)), 31u);
    CHECK(std::strlen(h.label) + 1 + 31 + 1 <= sizeof h.label);
    // an older header: level in flags only, name at byte 32
    h = meta_header("Helgen", "Ralof", 7);
    h.reserved = 0;
    CHECK_EQ(osk_save_level(&h), 7u);
}

static void format_tests() {
    u32 n = 0;
    std::vector<u8> img = make_image(1000, &n);
    OskSaveImage im;
    CHECK_EQ(osk_save_parse(img.data(), n, &im), OSK_OK);
    CHECK_EQ(im.hdr->chunk_count, 2);
    CHECK_EQ(im.hdr->playtime_ms, 123456);
    CHECK_EQ(im.hdr->save_index, 9);
    CHECK(std::strcmp(im.hdr->label, "UNIT, TEST") == 0);
    CHECK_EQ(n % 4, 0);
    u32 sz = 0, ver = 0;
    const u8 *t = (const u8 *)osk_save_find(&im, OSK_FOURCC('T', 'E', 'S', 'T'), &sz, &ver);
    CHECK(t && sz == 5 && ver == 3 && std::memcmp(t, "hello", 5) == 0);
    const u8 *b = (const u8 *)osk_save_find(&im, OSK_FOURCC('B', 'I', 'G', ' '), &sz, nullptr);
    CHECK(b && sz == 1000 && b[999] == (u8)(999 * 7 + 1));
    CHECK(osk_save_find(&im, OSK_FOURCC('N', 'O', 'P', 'E'), nullptr, nullptr) == nullptr);
    CHECK_EQ(osk_crc32(0, "123456789", 9), 0xCBF43926u); // standard check value

    // every single-byte flip is detected (header CRC, chunk header + payload CRCs, zero padding)
    int undetected = 0;
    for (u32 i = 0; i < n; i++) {
        std::vector<u8> c = img;
        c[i] ^= 0x40;
        OskSaveImage ci;
        if (osk_save_parse(c.data(), n, &ci) == OSK_OK) undetected++;
    }
    CHECK_EQ(undetected, 0);
    // truncation
    for (u32 cut : {0u, 10u, 127u, 128u, 200u, n - 4, n - 1}) {
        OskSaveImage ci;
        CHECK(osk_save_parse(img.data(), cut, &ci) != OSK_OK);
    }
    // overflow: buffer too small -> finish returns 0
    std::vector<u8> small(300);
    OskSaveWriter w;
    osk_save_writer_init(&w, small.data(), (u32)small.size());
    std::vector<u8> big(400, 1);
    osk_save_put(&w, OSK_FOURCC('B', 'I', 'G', ' '), 1, big.data(), (u32)big.size());
    CHECK_EQ(osk_save_finish(&w, nullptr), 0);
    // unsupported version
    std::vector<u8> v = img;
    OskSaveHeader h;
    std::memcpy(&h, v.data(), sizeof h);
    h.version = 99;
    h.header_crc = 0;
    h.header_crc = osk_crc32(0, &h, sizeof h);
    std::memcpy(v.data(), &h, sizeof h);
    CHECK_EQ(osk_save_parse(v.data(), n, &im), OSK_ERR_UNSUPPORTED);
}

static void file_tests(const std::string &dir) {
    u32 n = 0;
    std::vector<u8> img = make_image(5000, &n);
    std::string path = dir + "file.oss";
    CHECK_EQ(osk_save_write_file(path.c_str(), img.data(), n), OSK_OK);
    struct stat st;
    CHECK(stat((path + ".tmp").c_str(), &st) != 0); // temp renamed away
    std::vector<u8> rd(1 << 20);
    CHECK_EQ(osk_save_read_file(path.c_str(), rd.data(), (u32)rd.size()), (long long)n);
    CHECK(std::memcmp(rd.data(), img.data(), n) == 0);
    OskSaveHeader h;
    CHECK_EQ(osk_save_read_header(path.c_str(), &h), OSK_OK);
    CHECK_EQ(h.file_size, n);
    // too small a buffer
    CHECK_EQ(osk_save_read_file(path.c_str(), rd.data(), 100), OSK_ERR_NOMEM);
    // corrupt main file + good .bak (crash between the Vita renames) -> recovered
    std::vector<u8> bad = img;
    bad[n - 10] ^= 1;
    CHECK_EQ(osk_savefs_write((path + ".bak").c_str(), img.data(), n), OSK_OK);
    CHECK_EQ(osk_savefs_write(path.c_str(), bad.data(), n), OSK_OK);
    CHECK_EQ(osk_save_read_file(path.c_str(), rd.data(), (u32)rd.size()), (long long)n);
    // corrupt main, no .bak -> rejected
    osk_savefs_remove((path + ".bak").c_str());
    CHECK_EQ(osk_save_read_file(path.c_str(), rd.data(), (u32)rd.size()), OSK_ERR_FORMAT);
    // torn file (shorter than file_size) -> header check fails too
    CHECK_EQ(osk_savefs_write(path.c_str(), img.data(), n / 2), OSK_OK);
    CHECK(osk_save_read_header(path.c_str(), &h) != OSK_OK);
    CHECK_EQ(osk_save_remove_file(path.c_str()), OSK_OK);
    CHECK(stat(path.c_str(), &st) != 0);
    CHECK_EQ(osk_save_read_file(path.c_str(), rd.data(), (u32)rd.size()), OSK_ERR_NOT_FOUND);
}

static OskSaveIoResult wait_io() {
    OskSaveIoResult r{};
    for (int i = 0; i < 20000 && !osk_save_io_poll(&r); i++) osk_thread_sleep_us(100);
    return r;
}

static void worker_tests(const std::string &dir) {
    CHECK_EQ(osk_save_io_init(dir.c_str(), 1 << 20), OSK_OK);
    CHECK_EQ(osk_save_io_scan(), OSK_OK);
    OskSaveIoResult r = wait_io();
    CHECK_EQ(r.op, OSK_SAVE_OP_SCAN);
    CHECK_EQ(osk_save_io_latest(), -1);
    u32 n = 0;
    std::vector<u8> img = make_image(20000, &n);
    for (int slot = 0; slot < OSK_SAVE_SLOTS; slot++) {
        OskSaveHeader h;
        std::memcpy(&h, img.data(), sizeof h);
        h.save_index = (u32)(10 + (slot == 2 ? 50 : slot)); // slot 2 newest
        h.header_crc = 0;
        h.header_crc = osk_crc32(0, &h, sizeof h);
        std::memcpy(img.data(), &h, sizeof h);
        CHECK_EQ(osk_save_io_write(slot, img.data(), n), OSK_OK);
        CHECK_EQ(osk_save_io_write(slot, img.data(), n), OSK_ERR_BUSY); // one job at a time
        r = wait_io();
        CHECK_EQ(r.op, OSK_SAVE_OP_WRITE);
        CHECK_EQ(r.result, OSK_OK);
        CHECK_EQ(r.size, n);
    }
    for (int slot = 0; slot < OSK_SAVE_SLOTS; slot++) CHECK(osk_save_io_slot(slot)->valid);
    CHECK_EQ(osk_save_io_latest(), 2);
    CHECK_EQ(osk_save_io_read(2), OSK_OK);
    r = wait_io();
    CHECK_EQ(r.op, OSK_SAVE_OP_READ);
    CHECK_EQ(r.result, OSK_OK);
    CHECK(r.data && r.size == n);
    // Regression: submitting a new READ after polling must NOT overwrite the previous poll's r.data buffer
    std::vector<u8> snap((const u8 *)r.data, (const u8 *)r.data + r.size);
    CHECK_EQ(osk_save_io_read(0), OSK_OK);
    for (int i = 0; i < 50 && osk_save_io_busy(); i++) osk_thread_sleep_us(100);
    CHECK(std::memcmp(r.data, snap.data(), snap.size()) == 0);
    OskSaveIoResult r_next = wait_io();
    CHECK_EQ(r_next.op, OSK_SAVE_OP_READ);
    CHECK_EQ(r_next.result, OSK_OK);
    // The player died: the newest save, then the next older one while they cannot be loaded, then the title screen, once
    {
        OskSaveReload rl{};
        int slot = -1;
        CHECK_EQ(osk_save_reload_tick(&rl, 0, &slot), OSK_RELOAD_NOTHING); // alive
        std::vector<int> order;
        OskReloadStep st = OSK_RELOAD_NOTHING;
        for (int i = 0; i < 2 * OSK_SAVE_SLOTS + 4 && st != OSK_RELOAD_NONE_LEFT; i++) {
            st = osk_save_reload_tick(&rl, 1, &slot);
            if (st != OSK_RELOAD_READING) continue;
            order.push_back(slot);
            CHECK_EQ(osk_save_reload_tick(&rl, 1, &slot), OSK_RELOAD_NOTHING); // one at a time
            r = wait_io();
            CHECK(r.op == OSK_SAVE_OP_READ && r.slot == order.back());
            CHECK_EQ(osk_save_reload_tick(&rl, 1, &slot), OSK_RELOAD_NOTHING); // until the caller says it was no good
            osk_save_reload_failed(&rl);
        }
        CHECK_EQ(st, OSK_RELOAD_NONE_LEFT);
        CHECK_EQ((int)order.size(), OSK_SAVE_SLOTS);
        CHECK_EQ(order[0], 2);
        for (size_t i = 1; i < order.size(); i++) CHECK(osk_save_io_slot(order[i])->hdr.save_index < osk_save_io_slot(order[i - 1])->hdr.save_index);
        CHECK_EQ(osk_save_reload_tick(&rl, 1, &slot), OSK_RELOAD_NOTHING);
        osk_save_reload_tick(&rl, 0, &slot); // loaded by hand, alive: the next death begins with the newest again
        CHECK_EQ(osk_save_reload_tick(&rl, 1, &slot), OSK_RELOAD_READING);
        CHECK_EQ(slot, 2);
        wait_io();
    }
    // corrupt payload in slot 1 on disk -> the scan reads headers only (still listed), the read rejects it
    std::string p1 = dir + "slot1.oss";
    std::vector<u8> bad = img;
    bad[sizeof(OskSaveHeader) + 40] ^= 0xFF;
    CHECK_EQ(osk_savefs_write(p1.c_str(), bad.data(), n), OSK_OK);
    CHECK_EQ(osk_save_io_scan(), OSK_OK);
    wait_io();
    CHECK(osk_save_io_slot(1)->valid && !osk_save_io_slot(1)->corrupt);
    CHECK_EQ(osk_save_io_read(1), OSK_OK);
    r = wait_io();
    CHECK_EQ(r.result, OSK_ERR_FORMAT);
    // corrupt header -> the scan flags it
    bad = img;
    bad[20] ^= 0xFF;
    CHECK_EQ(osk_savefs_write(p1.c_str(), bad.data(), n), OSK_OK);
    CHECK_EQ(osk_save_io_scan(), OSK_OK);
    wait_io();
    CHECK(osk_save_io_slot(1)->corrupt && !osk_save_io_slot(1)->valid);
    // truncated file (header claims more) -> flagged too
    CHECK_EQ(osk_savefs_write(p1.c_str(), img.data(), n - 4), OSK_OK);
    CHECK_EQ(osk_save_io_scan(), OSK_OK);
    wait_io();
    CHECK(osk_save_io_slot(1)->corrupt && !osk_save_io_slot(1)->valid);
    // settings file slot is not listed by scans
    CHECK_EQ(osk_save_io_write(OSK_SAVE_SLOT_SETTINGS, img.data(), n), OSK_OK);
    wait_io();
    struct stat st;
    CHECK(stat((dir + "settings.oss").c_str(), &st) == 0);
    for (int slot = 0; slot <= OSK_SAVE_SLOT_SETTINGS; slot++) {
        CHECK_EQ(osk_save_io_delete(slot), OSK_OK);
        wait_io();
    }
    CHECK_EQ(osk_save_io_latest(), -1);
    CHECK(stat(p1.c_str(), &st) != 0);
    osk_save_io_shutdown();
}

// ---- ui ----
struct Rec {
    std::vector<std::string> lines;
    u32 quads = 0; // gfx debug text cost: 1 backing quad per call + 1 per visible glyph
};
static void rec_text(void *user, int x, int y, u32 rgba, const char *s) {
    Rec *r = (Rec *)user;
    (void)rgba;
    CHECK(x >= -12 && x < 960 && y >= -18 && y < 544);
    CHECK(std::strlen(s) <= 96);
    r->lines.push_back(s);
    r->quads += 1;
    for (const char *c = s; *c; c++) r->quads += *c != ' ';
}
static bool drew(const Rec &r, const char *needle) {
    for (auto &l : r.lines)
        if (l.find(needle) != std::string::npos) return true;
    return false;
}
static OskUiEvent press(u32 b, const OskUiContext &c) {
    OskInput in{};
    in.pressed = b;
    in.buttons = b;
    OskUiEvent e = osk_ui_update(&in, &c, 1.f / 30.f);
    OskInput up{};
    osk_ui_update(&up, &c, 1.f / 30.f); // release (resets auto repeat)
    return e;
}

static void ui_tests(const std::string &dir) {
    CHECK_EQ(osk_save_io_init(dir.c_str(), 1 << 20), OSK_OK);
    osk_ui_init();
    OskUiContext c{};
    c.player_pos[0] = 21600.f, c.player_pos[1] = -45600.f;
    c.world_form = 0x3C;
    c.hour = 14.25f;
    c.playtime_ms = 3723000;
    OskUiDraw d{rec_text, nullptr};
    // title without saves: CONTINUE disabled, NEW GAME selected
    osk_ui_open(OSK_UI_TITLE);
    wait_io();
    CHECK_EQ(osk_ui_screen(), OSK_UI_TITLE);
    Rec r;
    d.user = &r;
    osk_ui_draw(&d, &c);
    CHECK(drew(r, "NO SAVED GAMES") && drew(r, "> NEW GAME"));
    CHECK(r.quads < 1536);
    CHECK_EQ(press(OSK_BTN_CROSS, c).action, OSK_UI_ACT_NEW_GAME);
    // pause -> save slot 1 (empty: immediate), then overwrite needs a second press
    osk_ui_open(OSK_UI_PAUSE);
    CHECK(osk_ui_active());
    r = Rec();
    osk_ui_draw(&d, &c);
    CHECK(drew(r, "PAUSED") && drew(r, "DAY 1 14:15") && drew(r, "1H 02M"));
    press(OSK_BTN_DOWN, c);
    press(OSK_BTN_DOWN, c);
    press(OSK_BTN_CROSS, c);
    CHECK_EQ(osk_ui_screen(), OSK_UI_SAVE);
    wait_io(); // scan started by entering the screen
    OskUiEvent e = press(OSK_BTN_CROSS, c);
    CHECK_EQ(e.action, OSK_UI_ACT_SAVE);
    CHECK_EQ(e.slot, 1);
    u32 n = 0;
    std::vector<u8> img = make_image(100, &n);
    CHECK_EQ(osk_save_io_write(1, img.data(), n), OSK_OK);
    wait_io();
    r = Rec();
    osk_ui_draw(&d, &c);
    CHECK(drew(r, "SLOT 1") && drew(r, "UNIT. TEST")); // label sanitised (no ',' glyph)
    CHECK_EQ(press(OSK_BTN_CROSS, c).action, OSK_UI_ACT_NONE); // occupied: confirm first
    r = Rec();
    osk_ui_draw(&d, &c);
    CHECK(drew(r, "OVERWRITE?"));
    CHECK_EQ(press(OSK_BTN_CROSS, c).action, OSK_UI_ACT_SAVE);
    // back to pause, load screen: quick (empty) then slot 1
    press(OSK_BTN_CIRCLE, c);
    CHECK_EQ(osk_ui_screen(), OSK_UI_PAUSE);
    press(OSK_BTN_DOWN, c); // LOAD GAME
    press(OSK_BTN_CROSS, c);
    CHECK_EQ(osk_ui_screen(), OSK_UI_LOAD);
    wait_io();
    CHECK_EQ(press(OSK_BTN_CROSS, c).action, OSK_UI_ACT_NONE); // quick slot empty
    press(OSK_BTN_DOWN, c);
    e = press(OSK_BTN_CROSS, c);
    CHECK_EQ(e.action, OSK_UI_ACT_LOAD);
    CHECK_EQ(e.slot, 1);
    // journal / map without records: draw placeholders; settings change + persistence image
    press(OSK_BTN_CIRCLE, c);
    for (OskUiScreen s : {OSK_UI_JOURNAL, OSK_UI_MAP, OSK_UI_SETTINGS, OSK_UI_CONFIRM_QUIT}) {
        osk_ui_open(OSK_UI_PAUSE);
        osk_ui_open(s);
        r = Rec();
        osk_ui_draw(&d, &c);
        CHECK(!r.lines.empty());
        CHECK(r.quads < 1536);
    }
    osk_ui_open(OSK_UI_PAUSE);
    osk_ui_open(OSK_UI_SETTINGS);
    f32 ts0 = osk_ui_settings()->timescale;
    CHECK_EQ(press(OSK_BTN_RIGHT, c).action, OSK_UI_ACT_OPTIONS_CHANGED);
    CHECK(osk_ui_settings()->timescale > ts0);
    press(OSK_BTN_DOWN, c);
    press(OSK_BTN_DOWN, c);
    CHECK_EQ(press(OSK_BTN_CROSS, c).action, OSK_UI_ACT_OPTIONS_CHANGED); // invert Y on
    CHECK_EQ(osk_ui_settings()->invert_y, 1);
    std::vector<u8> sb(4096);
    u32 sn = osk_ui_settings_image(sb.data(), (u32)sb.size());
    CHECK(sn > 0);
    OskUiSettings saved = *osk_ui_settings();
    osk_ui_init(); // defaults
    CHECK_EQ(osk_ui_settings()->invert_y, 0);
    CHECK_EQ(osk_ui_settings_from_image(sb.data(), sn), 1);
    CHECK(std::memcmp(osk_ui_settings(), &saved, sizeof saved) == 0);
    sb[sn - 3] ^= 1;
    CHECK_EQ(osk_ui_settings_from_image(sb.data(), sn), 0);
    // quit to title
    osk_ui_open(OSK_UI_PAUSE);
    osk_ui_open(OSK_UI_CONFIRM_QUIT);
    CHECK_EQ(press(OSK_BTN_CROSS, c).action, OSK_UI_ACT_NONE); // "NO" -> back to pause
    CHECK_EQ(osk_ui_screen(), OSK_UI_PAUSE);
    osk_ui_open(OSK_UI_CONFIRM_QUIT);
    press(OSK_BTN_DOWN, c);
    CHECK_EQ(press(OSK_BTN_CROSS, c).action, OSK_UI_ACT_QUIT_TITLE);
    CHECK_EQ(osk_ui_screen(), OSK_UI_TITLE);
    // START resumes from any in-game menu
    osk_ui_open(OSK_UI_PAUSE);
    osk_ui_open(OSK_UI_MAP);
    CHECK_EQ(press(OSK_BTN_START, c).action, OSK_UI_ACT_RESUME);
    CHECK(!osk_ui_active());
    char s[32];
    osk_ui_sanitize(s, sizeof s, "Dragon's Reach, Whiterun;");
    CHECK(std::strcmp(s, "Dragon`s Reach. Whiterun:") == 0);
    osk_save_io_delete(1);
    wait_io();
    osk_save_io_shutdown();
}

int main() {
    std::string dir = test_tmp_path("saves/");
    mkdir(dir.c_str(), 0755);
    format_tests();
    header_meta_tests();
    file_tests(dir);
    worker_tests(dir);
    ui_tests(dir);
    rmdir(dir.c_str());
    std::printf("save_test: %s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
