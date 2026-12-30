// osk-hud bookpics: the pictures of the books and notes -> bookpics.osk (osk/bookpics.h). Part of main_hud.cpp.

// To w x h: every texel is the mean of what it covers, colours weighted by how solid they are.
std::vector<u8> bookpic_scaled(const osk::Image &im, int w, int h) {
    std::vector<u8> out((size_t)w * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const double x0 = (double)x * im.w / w, x1 = (double)(x + 1) * im.w / w, y0 = (double)y * im.h / h, y1 = (double)(y + 1) * im.h / h;
            double sum[4] = {0, 0, 0, 0}, area = 0;
            for (int sy = (int)y0; sy < im.h && sy < y1; sy++)
                for (int sx = (int)x0; sx < im.w && sx < x1; sx++) {
                    const double a = (std::min<double>(sx + 1, x1) - std::max<double>(sx, x0)) * (std::min<double>(sy + 1, y1) - std::max<double>(sy, y0));
                    const size_t i = (size_t)sy * im.w + sx;
                    const double solid = a * (im.alpha.empty() ? 255 : im.alpha[i]);
                    for (int k = 0; k < 3; k++) sum[k] += solid * im.rgb[i * 3 + k];
                    sum[3] += solid, area += a;
                }
            u8 *o = &out[((size_t)y * w + x) * 4];
            if (sum[3] <= 0) continue;
            for (int k = 0; k < 3; k++) o[k] = (u8)std::lround(sum[2 - k] / sum[3]);  // the game shows its PNGs with red and blue swapped (the S of "Sithis" is blue)
            o[3] = (u8)std::lround(sum[3] / area);
        }
    return out;
}

int cmd_bookpics(Interface &ui, const char *out_path) {
    const std::string dir = "textures/interface/books/";
    BsaSet bsa;
    std::string err;
    if (!bsa.open_data_dir(ui.data_dir, {"Textures"}, &err)) {
        fprintf(stderr, "osk-hud: %s\n", err.c_str());
        return 1;
    }
    std::set<std::string> paths;
    for (auto &p : bsa.list(dir)) paths.insert(lower(p));
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(ui.data_dir + "/Textures/Interface/Books", ec), end; !ec && it != end; it.increment(ec))
        paths.insert(dir + lower(std::filesystem::relative(it->path(), ui.data_dir + "/Textures/Interface/Books").generic_string()));
    std::vector<OskBookPic> pics;
    std::vector<std::vector<u8>> px;
    for (auto &p : paths) {
        if (p.size() < 4 || p.compare(p.size() - 4, 4, ".png") || p.compare(0, dir.size() + 13, dir + "constellation") == 0) continue;  // (those are in no book)
        std::vector<u8> d;
        osk::Image im;
        if (!oska::read_file_nocase(ui.data_dir, p, d) && !bsa.extract(p, d, nullptr)) continue;
        if (!osk::png_decode(d, im, &err) || !im.w || !im.h) {
            fprintf(stderr, "osk-hud: %s: %s\n", p.c_str(), err.c_str());
            continue;
        }
        // about as many texels as it gets on the screen: a page is 300 wide and 470 high there
        const bool letter = p.find("_letter") != std::string::npos;
        const auto side = [&](int n, int most) {
            int s = 32;
            while (s < most && s * 4 < n * 3) s *= 2;
            return s;
        };
        const int w = letter ? 64 : side(im.w, 256), h = letter ? 64 : side(im.h, OSK_BOOKPIC_SIDE);
        pics.push_back({osk_path_key(p.c_str()), 0, (u16)w, (u16)h});
        px.push_back(SwfPak::bc3_page(bookpic_scaled(im, w, h), w, h));
    }
    if (pics.empty() || pics.size() > OSK_BOOKPICS_MAX) {
        fprintf(stderr, "osk-hud: %u pictures of books found\n", (unsigned)pics.size());
        return 1;
    }
    std::vector<size_t> ord(pics.size());
    for (size_t i = 0; i < ord.size(); i++) ord[i] = i;
    std::sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return pics[a].key < pics[b].key; });
    std::vector<u8> out(sizeof(OskBookPicsFile) + pics.size() * sizeof(OskBookPic));
    for (size_t k = 0; k < ord.size(); k++) {
        OskBookPic e = pics[ord[k]];
        e.off = (u32)out.size();
        memcpy(&out[sizeof(OskBookPicsFile) + k * sizeof e], &e, sizeof e);
        out.insert(out.end(), px[ord[k]].begin(), px[ord[k]].end());
    }
    const OskBookPicsFile h = {OSK_BOOKPICS_MAGIC, OSK_BOOKPICS_VERSION, (u32)out.size(), (u32)pics.size()};
    memcpy(out.data(), &h, sizeof h);
    std::ofstream f(out_path, std::ios::binary);
    f.write((const char *)out.data(), (std::streamsize)out.size());
    printf("bookpics: %u pictures, %u KB\n", (unsigned)pics.size(), (unsigned)(out.size() >> 10));
    return f ? 0 : 1;
}
