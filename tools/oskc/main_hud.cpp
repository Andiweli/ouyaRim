// osk-hud: Skyrim interface movies (Scaleform GFX/SWF) -> baked HUD atlases + layout (T-HUD).
//   osk-hud info   <data-dir> <movie>                          tags, exports, named instances
//   osk-hud render <data-dir> <movie> <char> <out.png> [--scale s] [--frame n] [--bg rrggbb]
//                  [--text inst=value]... [--child inst=frame]... [--hide inst]...
//       <char> = export name, numeric id or "root"; renders the character with its bounds at `scale` px per
//       stage pixel (default 0.75 = 1280x720 stage -> 960x544 Vita screen) for visual checks.
// The movies come from "Skyrim - Interface.bsa" (+ loose files under Data/Interface, which win).
// Fonts imported from gfxfontlib.swf resolve through interface/fontconfig.txt to the fonts in the fontlib movies.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "bsa.h"
#include "oskview/png_io.h"
#include "swf.h"

using namespace oska;

namespace {

std::string lower(std::string s) {
    for (auto &c : s) c = (char)tolower((unsigned char)c);
    for (auto &c : s)
        if (c == '\\') c = '/';
    return s;
}

struct Interface : SwfResolver {
    std::string data_dir;
    BsaSet bsa;
    std::map<std::string, std::unique_ptr<SwfMovie>> movies;  // lower path -> movie
    std::map<std::string, SwfBitmap> bitmaps;                 // lower path -> image
    std::vector<std::string> fontlibs;                        // movie paths
    std::map<std::string, std::pair<std::string, bool>> font_map;  // "$EverywhereFont" -> (name, bold)

    bool read_file(const std::string &rel, std::vector<u8> &out) {
        std::string l = lower(rel);
        std::string loose = data_dir + "/" + l;
        std::ifstream f(loose, std::ios::binary);
        if (f) {
            out.assign(std::istreambuf_iterator<char>(f), {});
            return true;
        }
        return bsa.extract(l, out, nullptr);
    }

    bool open(const std::string &dir) {
        data_dir = dir;
        std::string err;
        if (!bsa.open_data_dir(dir, {"Interface"}, &err)) {
            fprintf(stderr, "osk-hud: %s\n", err.c_str());
            return false;
        }
        std::vector<u8> cfg;
        if (read_file("interface/fontconfig.txt", cfg)) {
            std::istringstream in(std::string(cfg.begin(), cfg.end()));
            std::string line;
            while (std::getline(in, line)) {
                auto q = [&](size_t from, size_t &a, size_t &b) {
                    a = line.find('"', from);
                    b = a == std::string::npos ? a : line.find('"', a + 1);
                    return b != std::string::npos;
                };
                size_t a, b;
                if (line.rfind("fontlib", 0) == 0 && q(0, a, b)) fontlibs.push_back(lower(line.substr(a + 1, b - a - 1)));
                if (line.rfind("map", 0) == 0 && q(0, a, b)) {
                    std::string key = line.substr(a + 1, b - a - 1);
                    size_t c, d;
                    if (q(b + 1, c, d)) {
                        std::string name = line.substr(c + 1, d - c - 1);
                        bool bold = line.find("Bold", d) != std::string::npos;
                        font_map[key] = {name, bold};
                    }
                }
            }
        }
        return true;
    }

    SwfMovie *movie(const std::string &path) {
        std::string l = lower(path);
        if (l.rfind("interface/", 0) != 0) l = "interface/" + l;
        auto it = movies.find(l);
        if (it != movies.end()) return it->second.get();
        std::vector<u8> d;
        std::unique_ptr<SwfMovie> mv;
        if (read_file(l, d)) {
            mv.reset(new SwfMovie);
            std::string err;
            if (!swf_parse(d.data(), d.size(), *mv, err)) {
                fprintf(stderr, "osk-hud: %s: %s\n", l.c_str(), err.c_str());
                mv.reset();
            }
        }
        SwfMovie *p = mv.get();
        movies[l] = std::move(mv);
        return p;
    }

    std::string movie_path(const SwfMovie &mv) const {
        for (auto &kv : movies)
            if (kv.second.get() == &mv) return kv.first;
        return "";
    }

    const SwfBitmap *bitmap(const SwfMovie &mv, u16 id) override {
        auto it = mv.images.find(id);
        if (it == mv.images.end()) return nullptr;
        std::string dir = movie_path(mv);
        dir = dir.substr(0, dir.rfind('/') + 1);
        std::string path = lower(dir + it->second.file);
        auto b = bitmaps.find(path);
        if (b != bitmaps.end()) return b->second.w ? &b->second : nullptr;
        SwfBitmap bm;
        std::vector<u8> d;
        std::string err;
        if (!read_file(path, d) || !swf_decode_dds(d.data(), d.size(), bm, err)) {
            fprintf(stderr, "osk-hud: image %s: %s\n", path.c_str(), err.empty() ? "missing" : err.c_str());
            bm = SwfBitmap();
        }
        auto &slot = bitmaps[path] = std::move(bm);
        return slot.w ? &slot : nullptr;
    }

    const SwfFont *font_by_name(const std::string &name, bool bold, const SwfMovie **owner) {
        const SwfFont *fallback = nullptr;
        const SwfMovie *fo = nullptr;
        for (auto &lib : fontlibs) {
            SwfMovie *m = movie(lib);
            if (!m) continue;
            for (auto &kv : m->fonts) {
                if (kv.second.name != name || kv.second.glyphs.empty()) continue;
                if (kv.second.bold == bold) {
                    *owner = m;
                    return &kv.second;
                }
                if (!fallback) {
                    fallback = &kv.second;
                    fo = m;
                }
            }
        }
        *owner = fo;
        return fallback;
    }

    const SwfFont *font_symbol(const std::string &sym, const SwfMovie **owner) {
        auto it = font_map.find(sym);
        if (it != font_map.end()) return font_by_name(it->second.first, it->second.second, owner);
        return font_by_name(sym, false, owner);
    }

    const SwfFont *font(const SwfMovie &mv, u16 id, const SwfMovie **owner) override {
        auto it = mv.fonts.find(id);
        if (it != mv.fonts.end() && !it->second.glyphs.empty()) {
            *owner = &mv;
            return &it->second;
        }
        if (it != mv.fonts.end()) {  // empty device font: by name
            const SwfFont *f = font_symbol(it->second.name, owner);
            if (f) return f;
        }
        for (auto &im : mv.imports)
            if (im.id == id) return font_symbol(im.name, owner);
        return nullptr;
    }

    bool import_char(const SwfMovie &mv, u16 id, const SwfMovie **owner, u16 *real) override {
        for (auto &im : mv.imports) {
            if (im.id != id) continue;
            std::string url = lower(im.url);
            if (url == "gfxfontlib.swf") return false;
            SwfMovie *m = movie(url);
            if (!m) return false;
            auto e = m->exports.find(im.name);
            if (e == m->exports.end()) return false;
            *owner = m;
            *real = e->second;
            return true;
        }
        return false;
    }
};

void named_instances(const SwfMovie &mv, const SwfSprite &sp, const std::string &prefix, int depth) {
    if (depth > 12 || sp.frames.empty()) return;
    for (auto &kv : sp.frames[0]) {
        const SwfPlace &p = kv.second;
        std::string exp;
        for (auto &e : mv.exports)
            if (e.second == p.id) exp = e.first;
        std::string path = prefix + (p.name.empty() ? "#" + std::to_string(p.depth) : p.name);
        const char *kind = mv.shapes.count(p.id) ? "shape" : mv.sprites.count(p.id) ? "sprite"
                           : mv.edit_texts.count(p.id) ? "edittext" : mv.texts.count(p.id) ? "text" : "?";
        if (!p.name.empty() || mv.sprites.count(p.id))
            printf("%-70s id %-4u %-8s frames %-3zu at (%.1f, %.1f)%s%s%s\n", path.c_str(), p.id, kind,
                   mv.sprites.count(p.id) ? mv.sprites.at(p.id).frames.size() : (size_t)1, p.m.tx / 20, p.m.ty / 20,
                   exp.empty() ? "" : " export ", exp.c_str(), p.clip_depth ? " [mask]" : "");
        if (mv.edit_texts.count(p.id)) {
            auto &t = mv.edit_texts.at(p.id);
            printf("%-70s   font %u '%s' h %.1f px color %08x align %u text \"%s\"\n", "", t.font, t.font_class.c_str(),
                   t.height / 20, t.rgba, t.align, t.text.substr(0, 60).c_str());
        }
        auto s = mv.sprites.find(p.id);
        if (s != mv.sprites.end()) named_instances(mv, s->second, path + ".", depth + 1);
    }
}

int cmd_info(Interface &ui, const char *movie) {
    SwfMovie *mv = ui.movie(movie);
    if (!mv) return 1;
    printf("version %u stage %.0fx%.0f fps %.1f shapes %zu sprites %zu fonts %zu edittexts %zu texts %zu images %zu "
           "unknown tags %u\n",
           mv->version, (mv->stage.xmax - mv->stage.xmin) / 20, (mv->stage.ymax - mv->stage.ymin) / 20, mv->fps,
           mv->shapes.size(), mv->sprites.size(), mv->fonts.size(), mv->edit_texts.size(), mv->texts.size(),
           mv->images.size(), mv->unknown_tags);
    for (auto &f : mv->fonts)
        printf("font %u '%s' ('%s')%s%s glyphs %zu ascent %.0f descent %.0f\n", f.first, f.second.name.c_str(), f.second.full_name.c_str(),
               f.second.bold ? " bold" : "", f.second.font3 ? " (font3)" : "", f.second.glyphs.size(), f.second.ascent,
               f.second.descent);
    for (auto &im : mv->imports) printf("import %u '%s' from %s\n", im.id, im.name.c_str(), im.url.c_str());
    for (auto &sp : mv->sprites)
        for (auto &l : sp.second.labels) printf("label sprite %u frame %u '%s'\n", sp.first, l.second, l.first.c_str());
    named_instances(*mv, mv->root, "", 0);
    return 0;
}

int cmd_render(Interface &ui, int argc, char **argv) {
    if (argc < 4) return 2;
    SwfMovie *mv = ui.movie(argv[0]);
    if (!mv) return 1;
    std::string ch = argv[1];
    const char *out = argv[2];
    float scale = 0.75f;
    u32 bg = 0x202020;
    SwfDrawOpts opt;
    for (int i = 3; i < argc; i++) {
        std::string a = argv[i];
        auto kv = [&](std::string s, std::string &k, std::string &v) {
            size_t e = s.find('=');
            k = s.substr(0, e);
            v = e == std::string::npos ? "" : s.substr(e + 1);
        };
        if (a == "--scale" && i + 1 < argc) scale = (float)atof(argv[++i]);
        else if (a == "--frame" && i + 1 < argc) opt.frame = (u32)atoi(argv[++i]);
        else if (a == "--bg" && i + 1 < argc) bg = (u32)strtoul(argv[++i], nullptr, 16);
        else if (a == "--hide" && i + 1 < argc) opt.hide.push_back(argv[++i]);
        else if ((a == "--text" || a == "--child") && i + 1 < argc) {
            std::string k, v;
            kv(argv[++i], k, v);
            if (a == "--text") opt.texts[k] = v;
            else opt.child_frames[k] = (u32)atoi(v.c_str());
        }
    }
    u16 id = 0;
    bool root = ch == "root";
    if (!root) {
        auto e = mv->exports.find(ch);
        id = e != mv->exports.end() ? e->second : (u16)atoi(ch.c_str());
    }
    SwfRect r;
    if (root) {
        r = mv->stage;
    } else if (!swf_bounds(*mv, id, opt.frame, ui, r)) {
        fprintf(stderr, "osk-hud: no bounds for %s\n", ch.c_str());
        return 1;
    }
    float k = scale / 20.f;
    int pad = 2;
    int w = (int)((r.xmax - r.xmin) * k) + 2 * pad, h = (int)((r.ymax - r.ymin) * k) + 2 * pad;
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) {
        fprintf(stderr, "osk-hud: bad size %dx%d\n", w, h);
        return 1;
    }
    SwfCanvas cv;
    cv.init(w, h);
    SwfMatrix m;
    m.a = m.d = k;
    m.tx = -r.xmin * k + pad;
    m.ty = -r.ymin * k + pad;
    SwfCxform cx;
    if (root) {
        SwfSprite &sp = mv->root;
        SwfSprite tmp = sp;
        mv->sprites[0xffff] = tmp;
        swf_draw(cv, *mv, 0xffff, m, cx, ui, opt);
        mv->sprites.erase(0xffff);
    } else {
        swf_draw(cv, *mv, id, m, cx, ui, opt);
    }
    std::vector<unsigned char> rgb((size_t)w * h * 3);
    float bgc[3] = {(float)((bg >> 16) & 255) / 255.f, (float)((bg >> 8) & 255) / 255.f, (float)(bg & 255) / 255.f};
    for (size_t i = 0; i < (size_t)w * h; i++) {
        float a = cv.px[i * 4 + 3];
        for (int c = 0; c < 3; c++) {
            float v = cv.px[i * 4 + c] + bgc[c] * (1 - a);
            rgb[i * 3 + c] = (unsigned char)std::min(255.f, std::max(0.f, v * 255.f + 0.5f));
        }
    }
    if (!osk::png_write(out, w, h, rgb.data())) return 1;
    printf("%s: %dx%d bounds (%.1f %.1f)-(%.1f %.1f) px\n", out, w, h, r.xmin / 20, r.ymin / 20, r.xmax / 20,
           r.ymax / 20);
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr,
                "usage: osk-hud info <data-dir> <movie>\n"
                "       osk-hud render <data-dir> <movie> <export|id|root> <out.png> [--scale s] [--frame n]\n"
                "               [--bg rrggbb] [--text inst=value] [--child inst=frame] [--hide inst]\n");
        return 2;
    }
    Interface ui;
    if (!ui.open(argv[2])) return 1;
    std::string cmd = argv[1];
    if (cmd == "info") return cmd_info(ui, argv[3]);
    if (cmd == "render") return cmd_render(ui, argc - 3, argv + 3);
    fprintf(stderr, "osk-hud: unknown command %s\n", cmd.c_str());
    return 2;
}
