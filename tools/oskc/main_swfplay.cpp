// osk-swfplay: runs a menu pak (osk-hud swf) with engine/swf and writes pictures of it, to check menus on the computer.
//   osk-swfplay <menu.oswf> [script]      script lines (stdin when absent):
//     call <path> [json...]      call a function           delegate <name> [json...]   GameDelegate call
//     set <path> <name> <json>   set a property            get <path>                  print a value
//     key <code>                 press and release         wait <seconds>              run the movie
//     mouse <x> <y> <1|0|-1>     shot <out.png>            tree [path]                 list the clips
//     bg <rrggbb>                background colour         stat                        counters
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "oskview/png_io.h"
#include "swf/swf_int.h"

namespace {

SwfPlayer *g_p;
std::vector<float> g_fb;
unsigned g_bg = 0x303030;

std::string show(SwfVal v, int depth = 0) {
    if (v.t == SWF_STR) return std::string("\"") + v.s->c + "\"";
    if (v.t == SWF_OBJ && depth < 3) {
        if (Arr *a = as_arr(v)) {
            std::string s = "[";
            for (u32 i = 0; i < a->n && i < 24; i++) s += (i ? ", " : "") + show(a->v[i], depth + 1);
            return s + (a->n > 24 ? ", ...]" : "]");
        }
        if (v.o->kind == K_OBJ) {
            std::string s = "{";
            for (u32 i = 0; i < v.o->n; i++) {
                const Prop &pr = v.o->props[i];
                if (pr.flags & PF_DONTENUM) continue;
                s += std::string(s.size() > 1 ? ", " : "") + pr.k->c + ": " + (pr.flags & PF_ACC ? "<property>" : show(pr.v, depth + 1));
            }
            return s + "}";
        }
    }
    return swf_tostr(g_p, v);
}

SwfVal ext(void *, SwfPlayer *p, const char *name, int argc, const SwfVal *argv) {
    g_p = p;
    printf("[movie] %s(", name);
    for (int i = 0; i < argc; i++) printf("%s%s", i ? ", " : "", show(argv[i]).c_str());
    printf(")\n");
    return swf_undef();
}

void ws(const char *&s) {
    while (*s == ' ' || *s == '\t') s++;
}
SwfVal parse(const char *&s) {
    ws(s);
    if (*s == '"') {
        std::string t;
        for (s++; *s && *s != '"'; s++) {
            if (*s == '\\' && s[1]) {
                s++;
                t += *s == 'n' ? '\n' : *s;
            } else
                t += *s;
        }
        if (*s) s++;
        return swf_string(g_p, t.c_str());
    }
    if (*s == '[') {
        SwfVal a = swf_array(g_p);
        for (s++, ws(s); *s && *s != ']'; ws(s)) {
            swf_push(g_p, a, parse(s));
            ws(s);
            if (*s == ',') s++;
        }
        if (*s) s++;
        return a;
    }
    if (*s == '{') {
        SwfVal o = swf_object(g_p);
        for (s++, ws(s); *s && *s != '}'; ws(s)) {
            std::string k;
            if (*s == '"') {
                for (s++; *s && *s != '"'; s++) k += *s;
                if (*s) s++;
            } else
                while (*s && *s != ':' && *s != ' ') k += *s++;
            ws(s);
            if (*s == ':') s++;
            swf_set(g_p, o, k.c_str(), parse(s));
            ws(s);
            if (*s == ',') s++;
        }
        if (*s) s++;
        return o;
    }
    std::string w;
    while (*s && *s != ' ' && *s != ',' && *s != ']' && *s != '}') w += *s++;
    if (w == "true" || w == "false") return swf_bool(w == "true");
    if (w == "undefined" || w.empty()) return swf_undef();
    if (w[0] == '@') return swf_path(g_p, w.c_str() + 1);
    return swf_num(atof(w.c_str()));
}

void plot(int x, int y, const float c[4]) {
    if (x < 0 || y < 0 || x >= 960 || y >= 544) return;
    float *d = &g_fb[((size_t)y * 960 + x) * 3];
    for (int k = 0; k < 3; k++) d[k] += (c[k] - d[k]) * c[3];
}
void emit(void *user, const SwfQuad *q) {
    SwfPlayer *p = (SwfPlayer *)user;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; i++) {
        x0 = std::min(x0, q->x[i]), x1 = std::max(x1, q->x[i]);
        y0 = std::min(y0, q->y[i]), y1 = std::max(y1, q->y[i]);
    }
    float ax = q->x[1] - q->x[0], ay = q->y[1] - q->y[0], bx = q->x[3] - q->x[0], by = q->y[3] - q->y[0], det = ax * by - ay * bx;
    if (std::fabs(det) < 1e-6f) return;
    SwfImage im{};
    if (q->img >= 0) im = swf_image(p, (u32)q->img);
    float tint[4];
    for (int k = 0; k < 4; k++) tint[k] = (q->rgba >> (k * 8) & 255u) / 255.f;
    for (int y = std::max(0, (int)y0); y <= std::min(543, (int)y1); y++)
        for (int x = std::max(0, (int)x0); x <= std::min(959, (int)x1); x++) {
            float dx = x + 0.5f - q->x[0], dy = y + 0.5f - q->y[0];
            float s = (dx * by - dy * bx) / det, t = (ax * dy - ay * dx) / det;
            if (s < 0 || s >= 1 || t < 0 || t >= 1) continue;
            float c[4] = {tint[0], tint[1], tint[2], tint[3]};
            if (q->img >= 0) {
                float u = (q->u0 + (q->u1 - q->u0) * s) * im.w - 0.5f, v = (q->v0 + (q->v1 - q->v0) * t) * im.h - 0.5f;
                int ix = (int)std::floor(u), iy = (int)std::floor(v);
                float fx = u - ix, fy = v - iy, o[4] = {0, 0, 0, 0};
                for (int j = 0; j < 4; j++) {
                    int xx = std::max(0, std::min((int)im.w - 1, ix + (j & 1))), yy = std::max(0, std::min((int)im.h - 1, iy + (j >> 1)));
                    float w = ((j & 1) ? fx : 1 - fx) * ((j >> 1) ? fy : 1 - fy);
                    if (im.fmt == 1) o[3] += w * im.px[(size_t)yy * im.w + xx] / 255.f;
                    else
                        for (int k = 0; k < 4; k++) o[k] += w * im.px[((size_t)yy * im.w + xx) * 4 + k] / 255.f;
                }
                if (im.fmt == 1) o[0] = o[1] = o[2] = 1;
                for (int k = 0; k < 4; k++) c[k] *= o[k];
            }
            plot(x, y, c);
        }
}
void tree(Clip *c, int depth) {
    printf("%*s%s ch %u kind %u frame %u/%u at %.1f,%.1f scale %.0f,%.0f alpha %.2f%s%s", depth * 2, "", c->name ? c->name->c : "-", c->ch, c->kind,
           c->frame + 1, c->nframes, c->m[4], c->m[5], c->xs, c->ys, c->mul[3], c->visible ? "" : " HIDDEN", c->clip_depth ? " MASK" : "");
    if (c->tx) printf(" \"%.60s\"%s", c->tx->s ? c->tx->s : "", c->tx->html ? " html" : "");
    printf("\n");
    for (u32 i = 0; i < c->nkid; i++)
        if (c->kid[i]->kind != 1) tree(c->kid[i], depth + 1);
}

}  // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: osk-swfplay <menu.oswf> [script]\n");
        return 2;
    }
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<char> pak((std::istreambuf_iterator<char>(f)), {});
    SwfPlayer *p = swf_open(pak.data(), (u32)pak.size(), ext, nullptr);
    if (!p) {
        fprintf(stderr, "osk-swfplay: cannot open %s\n", argv[1]);
        return 1;
    }
    g_p = p;
    std::ifstream sf;
    if (argc > 2) sf.open(argv[2]);
    std::istream &in = argc > 2 ? (std::istream &)sf : std::cin;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string cmd, a;
        ls >> cmd;
        if (cmd.empty() || cmd[0] == '#') continue;
        auto args = [&]() {
            std::vector<SwfVal> v;
            std::string rest;
            std::getline(ls, rest);
            const char *s = rest.c_str();
            for (ws(s); *s; ws(s)) v.push_back(parse(s));
            return v;
        };
        if (cmd == "wait") {
            float t = 0;
            ls >> t;
            for (float k = 0; k < t - 1e-4f; k += 1 / 60.f) swf_advance(p, 1 / 60.f);
        } else if (cmd == "key") {
            int k = 0;
            ls >> k;
            swf_key(p, k, 1);
            swf_advance(p, 1 / 60.f);
            swf_key(p, k, 0);
            swf_advance(p, 1 / 60.f);
        } else if (cmd == "mouse") {
            float x = 0, y = 0;
            int d = -1;
            ls >> x >> y >> d;
            swf_mouse(p, x, y, d);
        } else if (cmd == "call" || cmd == "delegate") {
            ls >> a;
            auto v = args();
            SwfVal r = cmd == "call" ? swf_call(p, a.c_str(), (int)v.size(), v.data()) : swf_delegate(p, a.c_str(), (int)v.size(), v.data());
            if (r.t != SWF_UNDEF) printf("%s = %s\n", a.c_str(), show(r).c_str());
        } else if (cmd == "set") {
            std::string n;
            ls >> a >> n;
            auto v = args();
            if (!v.empty()) swf_set(p, swf_path(p, a.c_str()), n.c_str(), v[0]);
        } else if (cmd == "get") {
            ls >> a;
            printf("%s = %s\n", a.c_str(), show(swf_path(p, a.c_str())).c_str());
        } else if (cmd == "tree") {
            ls >> a;
            Clip *c = a.empty() ? p->root : as_clip(swf_path(p, a.c_str()));
            if (c) tree(c, 0);
        } else if (cmd == "bg") {
            ls >> std::hex >> g_bg >> std::dec;
        } else if (cmd == "stat") {
            SwfStats s = swf_stats(p);
            printf("objects %u strings %u heap %u KB quads %u errors %u\n", s.objects, s.strings, s.heap_kb, s.quads, s.errors);
        } else if (cmd == "shot") {
            ls >> a;
            g_fb.assign(960 * 544 * 3, 0);
            for (size_t i = 0; i < 960 * 544; i++)
                for (int k = 0; k < 3; k++) g_fb[i * 3 + (size_t)k] = (g_bg >> (16 - k * 8) & 255u) / 255.f;
            swf_draw(p, emit, p);
            std::vector<unsigned char> out(960 * 544 * 3);
            for (size_t i = 0; i < out.size(); i++) out[i] = (unsigned char)std::min(255.f, g_fb[i] * 255.f + 0.5f);
            osk::png_write(a.c_str(), 960, 544, out.data());
            printf("%s: %u quads\n", a.c_str(), swf_stats(p).quads);
        } else
            fprintf(stderr, "osk-swfplay: unknown command %s\n", cmd.c_str());
    }
    swf_close(p);
    return 0;
}
