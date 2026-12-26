#include "system_font.h"

#include <cstdio>
#include <cstdlib>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wcast-qual"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace oska {

struct SystemFont::Impl {
    std::vector<unsigned char> file;
    stbtt_fontinfo info{};
    float k = 0;
};
SystemFont::SystemFont() = default;
SystemFont::~SystemFont() = default;

bool SystemFont::open(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::unique_ptr<Impl> n(new Impl);
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    rewind(f);
    n->file.resize(size > 0 ? (size_t)size : 0);
    const bool whole = size > 12 && fread(n->file.data(), 1, n->file.size(), f) == n->file.size();
    fclose(f);
    if (!whole) return false;
    const int at = stbtt_GetFontOffsetForIndex(n->file.data(), 0);
    if (at < 0 || !stbtt_InitFont(&n->info, n->file.data(), at)) return false;
    n->k = stbtt_ScaleForMappingEmToPixels(&n->info, 20480.f);
    m = std::move(n);
    return true;
}
bool SystemFont::has(u32 code) const { return m && stbtt_FindGlyphIndex(&m->info, (int)code) != 0; }
bool SystemFont::glyph(u32 code, SwfGlyph &out) const {
    const int g = m ? stbtt_FindGlyphIndex(&m->info, (int)code) : 0;
    if (!g) return false;
    int adv = 0, left = 0;
    stbtt_GetGlyphHMetrics(&m->info, g, &adv, &left);
    out = SwfGlyph();
    out.code = (u16)code;
    out.advance = adv * m->k;
    stbtt_vertex *v = nullptr;
    const int n = stbtt_GetGlyphShape(&m->info, g, &v);
    float px = 0, py = 0;
    auto edge = [&](float cx, float cy, float x, float y, bool quad) {
        SwfEdge e{};
        e.x0 = px, e.y0 = py, e.cx = quad ? cx : (px + x) / 2, e.cy = quad ? cy : (py + y) / 2, e.x1 = x, e.y1 = y;
        e.quad = quad;
        e.fill0 = 0, e.fill1 = -1, e.line = -1;
        out.edges.push_back(e);
        px = x, py = y;
    };
    for (int i = 0; i < n; i++) {
        const float x = v[i].x * m->k, y = -v[i].y * m->k;
        if (v[i].type == STBTT_vmove) px = x, py = y;
        else if (v[i].type == STBTT_vline) edge(0, 0, x, y, false);
        else if (v[i].type == STBTT_vcurve) edge(v[i].cx * m->k, -v[i].cy * m->k, x, y, true);
        else {  // a cubic: four quadratic pieces are closer than a pixel can show
            const float x0 = px, y0 = py, ax = v[i].cx * m->k, ay = -v[i].cy * m->k, bx = v[i].cx1 * m->k, by = -v[i].cy1 * m->k;
            auto at = [&](float t, float &ox, float &oy) {
                const float s = 1 - t;
                ox = s * s * s * x0 + 3 * s * s * t * ax + 3 * s * t * t * bx + t * t * t * x;
                oy = s * s * s * y0 + 3 * s * s * t * ay + 3 * s * t * t * by + t * t * t * y;
            };
            for (int j = 0; j < 4; j++) {
                float mx, my, ex, ey;
                at((j + 0.5f) / 4, mx, my);
                at((j + 1) / 4.f, ex, ey);
                edge(2 * mx - (px + ex) / 2, 2 * my - (py + ey) / 2, ex, ey, true);
            }
        }
    }
    stbtt_FreeShape(&m->info, v);
    return true;
}

std::vector<std::string> system_font_paths(const std::string &lang) {
    std::vector<std::string> o;
    const char *own = getenv("OSK_FONT");
    if (own && *own) o.push_back(own);
    const bool ja = lang == "japanese";
#if defined(_WIN32)
    const char *win = getenv("WINDIR");
    const std::string d = std::string(win && *win ? win : "C:\\Windows") + "\\Fonts\\";
    for (const char *f : {"YuGothM.ttc", "meiryo.ttc", "msgothic.ttc"})
        if (ja) o.push_back(d + f);
    for (const char *f : {"msyh.ttc", "msyh.ttf", "msjh.ttc", "msjh.ttf", "simhei.ttf", "simsun.ttc", "mingliu.ttc", "YuGothM.ttc", "msgothic.ttc"}) o.push_back(d + f);
#elif defined(__APPLE__)
    const std::string d = "/System/Library/Fonts/";
    if (ja) o.push_back(d + "ヒラギノ角ゴシック W4.ttc");
    for (const char *f : {"STHeiti Medium.ttc", "Hiragino Sans GB.ttc", "PingFang.ttc", "Supplemental/Songti.ttc", "Supplemental/Arial Unicode.ttf"}) o.push_back(d + f);
#else
    for (const char *d : {"/usr/share/fonts/opentype/noto/", "/usr/share/fonts/truetype/noto/", "/usr/share/fonts/noto-cjk/", "/usr/share/fonts/google-noto-cjk/",
                          "/usr/share/fonts/noto/", "/usr/share/fonts/OTF/"}) o.push_back(std::string(d) + "NotoSansCJK-Regular.ttc");
    for (const char *f : {"/usr/share/fonts/truetype/wqy/wqy-microhei.ttc", "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", "/usr/share/fonts/wenquanyi/wqy-zenhei/wqy-zenhei.ttc",
                          "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf"}) o.push_back(f);
#endif
    return o;
}

}  // namespace oska
