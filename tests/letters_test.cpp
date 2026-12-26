// The letters of languages with thousands of them: letters.osk (osk/letters.h, core/letters.h), where a line may end without
// a space, the HUD's texts with them.
#include <osk/hud.h>
#include <osk/utf8.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "bc_codec.h"
extern "C" {
#include "core/letters.h"
#include "hud/hud_view.h"
}
#include "core_check.h"

static std::vector<u32> g_up;
static int up(const void *, u32 w, u32 h) { return g_up.push_back(w << 16 | h), 40 + (int)g_up.size(); }
static int no_room(const void *, u32, u32) { return -1; }

static const u32 k_codes[] = {0x3000, 0x3002, 0x4E2D, 0x597D, 0x6587, 0xFF0C};  // 　。中好文，
enum { N = 6 };
static std::vector<u8> file() {
    std::vector<u8> b(sizeof(OskLettersFile));
    OskLettersFile h{};
    h.magic = OSK_LETTERS_MAGIC, h.version = OSK_LETTERS_VERSION, h.count = N, h.size_count = 2, h.page_count = 2;
    auto put = [&](const void *p, size_t n) { const u32 at = (u32)b.size(); b.insert(b.end(), (const u8 *)p, (const u8 *)p + n); return at; };
    h.codes_off = put(k_codes, sizeof k_codes);
    for (u32 s = 0; s < 2; s++) {
        OskLetter l[N] = {};
        const u32 px = s ? 20 : 10;
        for (u32 i = 0; i < N; i++) {
            l[i].advance_q4 = (u16)(px * 16);
            if (i) l[i].u = (u16)(i * 4), l[i].v = 8, l[i].w = (u8)px, l[i].h = (u8)px, l[i].x_off = 1, l[i].y_off = (s8)-(int)px;
        }
        h.sizes[s].px = (f32)px, h.sizes[s].letters_off = put(l, sizeof l);
        h.sizes[s].page_w = 64, h.sizes[s].page_h = 32, h.sizes[s].pages = 1, h.sizes[s].first_page = (u16)s;
    }
    h.pages_off = (u32)b.size();
    for (u32 s = 0; s < 2; s++) h.sizes[s].pages_off = (u32)b.size(), b.resize(b.size() + 64 * 32 / 2);
    h.size = (u32)b.size();
    memcpy(b.data(), &h, sizeof h);
    return b;
}

static void test_file() {
    std::vector<u8> b = file();
    OskLetterPic p;
    CHECK(!osk_letters_there() && !osk_letters_get(0x4E2D, 10, 10, &p));
    for (size_t n = 0; n < b.size(); n += 7) {  // cut short, and every word of the tables damaged
        std::vector<u8> c(b.begin(), b.begin() + (long)n);
        CHECK(osk_letters_open(c.data(), (u32)n, up) == -1);
    }
    for (size_t at = 0; at + 4 <= ((const OskLettersFile *)b.data())->pages_off; at += 4) {
        std::vector<u8> c = b;
        memset(&c[at], 0xFF, 4);
        if (osk_letters_open(c.data(), (u32)c.size(), up) == 0)
            for (u32 k : k_codes) osk_letters_get(k, 12, 12, &p);
    }
    CHECK(osk_letters_open(b.data(), (u32)b.size(), no_room) == -1 && !osk_letters_there());
    g_up.clear();
    CHECK(osk_letters_open(b.data(), (u32)b.size(), up) == 0 && osk_letters_there());
    CHECK(g_up.size() == 2 && g_up[0] == (64u << 16 | 32));
    CHECK(!osk_letters_get('A', 10, 10, &p) && !osk_letters_get(0x4E2E, 10, 10, &p) && !osk_letters_get(0xFFFF, 10, 10, &p));
    CHECK(osk_letters_get(0x4E2D, 5, 10, &p));  // half as large in the text's own space, drawn at 10 px: the small picture
    CHECK(p.image == 41 && p.advance == 5 && p.w == 5 && p.x == 0.5f && p.y == -5 && p.u0 == 8 / 64.f && p.u1 == 18 / 64.f && p.v0 == 0.25f);
    CHECK(osk_letters_get(0x4E2D, 5, 15, &p) && p.image == 42 && p.advance == 5 && p.w == 5);
    CHECK(osk_letters_get(0x3000, 10, 10, &p) && p.w == 0 && p.advance == 10);
    static std::vector<u8> tables;  // the pages are the GPU's now
    tables.assign(b.begin(), b.begin() + ((const OskLettersFile *)b.data())->pages_off);
    memset(b.data(), 0, b.size());
    osk_letters_moved(tables.data());
    CHECK(osk_letters_get(0x6587, 10, 10, &p) && p.image == 41);
}

static void test_break() {
    CHECK(osk_letter_break(0x4E2D, 0x597D));                                        // 中|好
    CHECK(!osk_letter_break(0x597D, 0x3002) && !osk_letter_break(0x597D, 0xFF0C));  // never 好|。 好|，
    CHECK(!osk_letter_break(0x300A, 0x4E2D) && osk_letter_break(0x300B, 0x4E2D));   // 《中 stays, 》|中
    CHECK(osk_letter_break(0x3002, 0x4E2D));
    CHECK(osk_letter_break('m', 0x4E2D) && osk_letter_break(0x4E2D, '5') && !osk_letter_break(0x4E2D, ')') && !osk_letter_break('(', 0x4E2D));
    CHECK(!osk_letter_break('a', 'b') && !osk_letter_break(' ', 'b') && !osk_letter_break(0x416, 0x417) && !osk_letter_break(0, 0x4E2D));
    CHECK(!osk_letter_break(0x2014, 0x2014) && !osk_letter_break(0x4E2D, 0x2026));
    CHECK(!osk_letter_break(0x30AB, 0x30FC) && osk_letter_break(0x30AB, 0x30AB));  // カ|ー never
    for (u32 c = 1; c < 0x2E80; c++) CHECK(!osk_letter_wide(c));
}

// A HUD file with one font of 10 px that has only "a" (5 px wide) and one text box of 43 px (40 for the letters).
static std::vector<u8> hud_file() {
    std::vector<u8> b(sizeof(OskHudFile));
    OskHudFile h{};
    h.magic = OSK_HUD_FILE_MAGIC, h.version = OSK_HUD_FILE_VERSION, h.image_count = 1, h.sprite_count = 1, h.font_count = 1, h.glyph_count = 1, h.stage_scale = 0.75f;
    auto put = [&](const void *p, size_t n) { const u32 at = (u32)b.size(); b.insert(b.end(), (const u8 *)p, (const u8 *)p + n); return at; };
    u8 px[16] = {};
    OskHudImage im{};
    im.width = im.height = 4, im.format = OSK_HUD_IMG_A8, im.data_off = put(px, sizeof px), im.data_size = 16;
    h.images_off = put(&im, sizeof im);
    OskHudSprite s{};
    strcpy(s.name, "text_t");
    s.aux[0] = 43, s.aux[1] = 100, s.aux[2] = 10;
    const u32 white = 0xFFFFFFFFu;
    memcpy(&s.fill_x0, &white, 4);
    h.sprites_off = put(&s, sizeof s);
    OskHudFont f{};
    strcpy(f.name, "$F");
    f.size_px = 10, f.glyph_count = 1, f.ascent = 8, f.descent = 2, f.line_height = 12;
    h.fonts_off = put(&f, sizeof f);
    OskHudGlyph g{};
    g.code = 'a', g.advance_q4 = 5 * 16, g.w = g.h = 4;
    h.glyphs_off = put(&g, sizeof g);
    h.kern_off = (u32)b.size();
    memcpy(b.data(), &h, sizeof h);
    return b;
}
// The lines of `s`, as many letters as each has.
static std::string lines(const OskHudView *v, const char *s) {
    static OskHudList l;
    memset(&l, 0, sizeof l);
    const int n = osk_hud_view_anchor(v, &l, "text_t", 0, 1, 1, s);
    std::string o;
    for (int k = 0; k < n; k++) {
        int c = 0;
        for (u32 i = 0; i < l.quad_count; i++) {
            const f32 base = l.quads[i].y + (l.quads[i].image & OSK_HUD_LETTERS ? 10.f : 0.f);
            c += (int)std::lround(base - 10) / 12 == k;
        }
        o += (char)('0' + c);
    }
    return o;
}
static void test_hud() {
    std::vector<u8> b = hud_file();
    OskHudView v;
    CHECK(osk_hud_view_init(&v, b.data(), (u32)b.size(), 7) == 0);
    CHECK(osk_hud_view_text_width(&v, 10, "a中文a") == 30);
    CHECK(lines(&v, "中文中文") == "4");
    CHECK(lines(&v, "中文中文中文") == "42");       // no space needed
    CHECK(lines(&v, "中文中文。中文") == "34");     // 。 takes a letter along
    CHECK(lines(&v, "中文中　文文") == "32");       // the blank a line ends with is gone
    CHECK(lines(&v, "aaaa aaaaa") == "45");          // as ever: words stay whole
    CHECK(lines(&v, "中aaaaaaa") == "17");
    CHECK(lines(&v, "aaaaaaaaaa") == "82");
    static OskHudList l;
    osk_hud_view_text(&v, &l, 10, 0, 0, 100, 0, 0xFFFFFFFFu, "a中");
    CHECK(l.quad_count == 2 && l.quads[0].image == 7 && l.quads[1].image == (OSK_HUD_LETTERS | 41));
}

static void test_bc4() {
    u8 in[16], d[8], out[16];
    for (int t = 0; t < 2000; t++) {
        const u32 lo = rnd_below(200), span = rnd_below(56);
        for (u8 &x : in) x = (u8)(lo + rnd_below(span + 1));
        oska::bc4_encode_block(in, d);
        oska::bc4_decode_block(d, out);
        for (int i = 0; i < 16; i++) CHECK(std::abs(in[i] - out[i]) <= (int)span / 14 + 1);
    }
}

int main() {
    test_file();
    test_break();
    test_hud();
    test_bc4();
    puts("letters_test: ok");
    return 0;
}
