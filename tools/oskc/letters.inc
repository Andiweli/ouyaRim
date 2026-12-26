// osk-hud letters: letters.osk (osk/letters.h), the letters the game's texts use when there are thousands of them. Part of main_hud.cpp.

// Where a letter's outline comes from: the font the menus' texts are in, any other font of the game's font files, then a font of
// this computer (the pictures stay in the user's own conversion).
struct LetterSource {
    std::vector<const SwfFont *> game;
    std::vector<std::map<u32, const SwfGlyph *>> index;
    SystemFont system;
    std::string system_path;
    std::map<u32, SwfGlyph> made;

    void add(const SwfFont *f) {
        if (!f || f->glyphs.empty() || std::find(game.begin(), game.end(), f) != game.end()) return;
        game.push_back(f);
        index.emplace_back();
        for (auto &g : f->glyphs) index.back()[g.code] = &g;
    }
    const SwfGlyph *find(u32 code, float &em) {
        for (size_t i = 0; i < game.size(); i++) {
            auto it = index[i].find(code);
            if (it == index[i].end() || (it->second->edges.empty() && code != 0x3000)) continue;
            em = game[i]->em();
            return it->second;
        }
        em = 20480.f;
        auto it = made.find(code);
        if (it != made.end()) return &it->second;
        SwfGlyph g;
        if (!system.glyph(code, g)) return nullptr;
        return &(made[code] = std::move(g));
    }
};

std::vector<u8> bc4_page(const std::vector<u8> &px, int W, int H) {
    const int bw = W / 4, bh = H / 4;
    std::vector<u8> lin((size_t)bw * bh * 8), out(lin.size());
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            u8 t[16];
            for (int i = 0; i < 16; i++) t[i] = px[(size_t)(by * 4 + i / 4) * W + bx * 4 + i % 4];
            bc4_encode_block(t, &lin[((size_t)by * bw + bx) * 8]);
        }
    gxm_swizzle(lin.data(), out.data(), 8, (u32)bw, (u32)bh);
    return out;
}

// 0 = written, 3 = the language needs none (nothing written).
int cmd_letters(Interface &ui, const char *out_path) {
    if (ui.shared.empty()) {
        printf("letters: this language's are all in the fonts\n");
        return 3;
    }
    LetterSource src;
    const SwfMovie *o;
    for (const char *f : {"$EverywhereMediumFont", "$EverywhereFont", "$DialogueFont", "$SkyrimBooks"}) src.add(ui.font_symbol(f, &o));
    for (auto &lib : ui.fontlibs)
        if (SwfMovie *m = ui.movie(lib))
            for (auto &f : m->fonts) src.add(&f.second);
    auto lacking = [&]() {
        std::vector<u32> v;
        float em;
        for (u32 c : ui.shared)
            if (!src.find(c, em)) v.push_back(c);
        return v;
    };
    std::vector<u32> miss = lacking();
    if (!miss.empty())  // font files that lie there without fontconfig.txt naming them
        for (auto &p : ui.font_files()) {
            if (std::find(ui.fontlibs.begin(), ui.fontlibs.end(), p) != ui.fontlibs.end()) continue;
            if (SwfMovie *m = ui.movie(p))
                for (auto &f : m->fonts) src.add(&f.second);
        }
    miss = lacking();
    if (!miss.empty()) {
        std::string best;
        size_t most = 0;
        for (auto &p : system_font_paths(lower(ui.lang))) {
            SystemFont f;
            if (!f.open(p)) continue;
            size_t n = 0;
            for (u32 c : miss) n += f.has(c);
            if (n > most) most = n, best = p;
            if (n * 1000 >= miss.size() * 995) break;
        }
        if (!best.empty()) src.system.open(best);
        printf("letters: %zu of %zu are not in the game's font files; %zu of them from %s\n", miss.size(), ui.shared.size(), most, best.empty() ? "nowhere" : best.c_str());
    }
    std::vector<u32> codes;
    std::string lost;
    float em;
    for (u32 c : ui.shared) {
        if (src.find(c, em)) codes.push_back(c);
        else if (lost.size() < 60) {
            char b[4];
            lost.append(b, osk_utf8_put(b, c));
        }
    }
    if (codes.size() < ui.shared.size()) fprintf(stderr, "osk-hud: no font has %zu letters: %s\n", ui.shared.size() - codes.size(), lost.c_str());
    if (codes.size() * 10 < ui.shared.size() * 9) {
        fprintf(stderr, "osk-hud: the texts need letters that neither the game's font files nor this computer's fonts have. Install a font for the "
                        "language, or name one: OSK_FONT=/path/to/font.ttf\n");
        return 1;
    }

    static const float k_px[OSK_LETTERS_SIZES] = {17, 28};
    OskLettersFile h{};
    h.magic = OSK_LETTERS_MAGIC, h.version = OSK_LETTERS_VERSION;
    h.count = (u32)codes.size(), h.size_count = OSK_LETTERS_SIZES;
    std::vector<u8> blob(sizeof h);
    auto put = [&](const void *p, size_t n) {
        const u32 at = (u32)blob.size();
        blob.insert(blob.end(), (const u8 *)p, (const u8 *)p + n);
        while (blob.size() & 63) blob.push_back(0);
        return at;
    };
    h.codes_off = put(codes.data(), codes.size() * 4);
    std::vector<std::vector<u8>> pages[OSK_LETTERS_SIZES];
    for (int s = 0; s < OSK_LETTERS_SIZES; s++) {
        std::vector<OskLetter> l(codes.size());
        std::vector<Img> im(codes.size());
        for (size_t i = 0; i < codes.size(); i++) {
            const SwfGlyph *g = src.find(codes[i], em);
            const float k = k_px[s] / em;
            l[i].advance_q4 = (u16)std::lround(std::max(0.f, g->advance * k * 16.f));
            s8 ox = 0, oy = 0;
            if (!glyph_picture(*g, k, im[i], ox, oy)) continue;
            l[i].w = (u8)im[i].w, l[i].h = (u8)im[i].h, l[i].x_off = ox, l[i].y_off = oy;
        }
        std::vector<size_t> ord(codes.size());
        for (size_t i = 0; i < ord.size(); i++) ord[i] = i;
        std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return im[a].h > im[b].h; });
        // the smallest page that holds them all; else as many of the largest as it takes
        int W = 256, H = 0, n = 0;
        for (;; W *= 2) {
            Packer pk(W);
            n = 1;
            for (size_t i : ord) {
                int x, y;
                pk.place(im[i].w, im[i].h, x, y);
                if (W == 2048 && y + im[i].h > W) pk = Packer(W), pk.place(im[i].w, im[i].h, x, y), n++;
                l[i].u = (u16)x, l[i].v = (u16)y, l[i].page = (u16)(n - 1);
            }
            if (W == 2048 || pk.height() <= W) {
                H = n > 1 ? W : 4;
                while (n == 1 && H < pk.height()) H *= 2;
                break;
            }
        }
        std::vector<std::vector<u8>> px((size_t)n, std::vector<u8>((size_t)W * H));
        for (size_t i = 0; i < codes.size(); i++)
            for (int y = 0; y < im[i].h; y++) memcpy(&px[l[i].page][(size_t)(l[i].v + y) * W + l[i].u], &im[i].px[(size_t)y * im[i].w], (size_t)im[i].w);
        for (auto &p : px) pages[s].push_back(bc4_page(p, W, H));
        OskLettersSize &z = h.sizes[s];
        z.px = k_px[s];
        z.letters_off = put(l.data(), l.size() * sizeof l[0]);
        z.page_w = (u16)W, z.page_h = (u16)H, z.pages = (u16)n, z.first_page = (u16)h.page_count;
        h.page_count += (u32)n;
        printf("letters: %zu at %.0f px on %d page(s) of %dx%d\n", codes.size(), k_px[s], n, W, H);
    }
    if (h.page_count > OSK_LETTERS_PAGES) {
        fprintf(stderr, "osk-hud: too many letters (%zu)\n", codes.size());
        return 1;
    }
    h.pages_off = (u32)blob.size();
    for (int s = 0; s < OSK_LETTERS_SIZES; s++) {
        h.sizes[s].pages_off = (u32)blob.size();
        for (auto &p : pages[s]) blob.insert(blob.end(), p.begin(), p.end());
    }
    h.size = (u32)blob.size();
    memcpy(blob.data(), &h, sizeof h);
    FILE *f = fopen(out_path, "wb");
    if (!f || fwrite(blob.data(), 1, blob.size(), f) != blob.size() || fclose(f)) {
        perror(out_path);
        return 1;
    }
    printf("%s: %.2f MB\n", out_path, blob.size() / 1048576.0);
    return 0;
}
