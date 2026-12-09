// Original menu presentation, sharing the HUD's rasterizer and OSKU writer.
// Each anchor is read from a named movie instance at its settled timeline frame.
struct MenuBake {
    Interface &ui;
    std::vector<Placed> sprites;
    std::map<std::pair<std::string, int>, float> font_sizes;
    bool ok = true;
    bool title_locks = false;
    explicit MenuBake(Interface &interface) : ui(interface) {}
    // Follows named instances through imported Inventory components as well as local sprites.
    bool walk(const SwfMovie &movie, const std::string &path, const std::map<std::string, u32> &frames,
              const SwfMovie *&owner, SwfMatrix &m, u16 &id) {
        owner = &movie;
        const SwfSprite *sp = &movie.root;
        m = SwfMatrix();
        size_t start = 0;
        u32 frame = 0;
        for (;;) {
            size_t dot = path.find('.', start);
            std::string part = path.substr(start, dot == std::string::npos ? dot : dot - start);
            if (!sp || sp->frames.empty()) return false;
            const auto &dl = sp->frames[std::min<size_t>(frame, sp->frames.size() - 1)];
            const SwfPlace *hit = nullptr;
            for (const auto &kv : dl)
                if (kv.second.name == part || (part == "#" + std::to_string(kv.first))) hit = &kv.second;
            if (!hit) return false;
            SwfMatrix local = hit->m;
            if (title_locks && part == "MenuHolder") apply_lock("BR", m, local);
            if (title_locks && part == "Logo_mc") {
                apply_lock("BL", m, local);
                local.ty -= 80.f * 20.f; // StartMenu.InitExtensions, after Lock("BL")
            }
            m = m.mul(local);
            id = hit->id;
            const SwfMovie *imported;
            u16 real;
            if (ui.import_char(*owner, id, &imported, &real)) { owner = imported; id = real; }
            if (dot == std::string::npos) return true;
            auto f = frames.find(part);
            frame = f == frames.end() ? 0 : f->second;
            auto next = owner->sprites.find(id);
            sp = next == owner->sprites.end() ? nullptr : &next->second;
            start = dot + 1;
        }
    }
    void text(const SwfMovie &mv, const char *name, const std::string &path,
              const std::map<std::string, u32> &frames, const char *font = "$EverywhereFont") {
        SwfMatrix m;
        const SwfMovie *owner;
        u16 id;
        if (!walk(mv, path, frames, owner, m, id) || !owner->edit_texts.count(id)) {
            fprintf(stderr, "osk-hud: menu anchor %s missing (%s)\n", name, path.c_str());
            ok = false;
            return;
        }
        anchor_from(*owner, name, m, id, sprites);
        float px = sprites.back().aux[2];
        font_sizes[{font, int(std::lround(px * 100))}] = px;
    }
    void art(const SwfMovie &mv, const char *name, const std::string &path,
             const std::map<std::string, u32> &frames = {}, const std::vector<std::string> &hide = {}, u32 frame = 0) {
        SwfMatrix m;
        const SwfMovie *owner;
        u16 id;
        if (!walk(mv, path, frames, owner, m, id)) {
            fprintf(stderr, "osk-hud: menu art %s missing (%s)\n", name, path.c_str());
            ok = false;
            return;
        }
        SwfDrawOpts opt;
        opt.frame = frame;
        opt.hide = hide;
        opt.child_frames = frames;
        Placed p;
        p.name = name;
        if (!render_cropped(ui, *owner, id, m, opt, p.img, p.x, p.y)) {
            fprintf(stderr, "osk-hud: menu art %s empty\n", name);
            ok = false;
            return;
        }
        sprites.push_back(std::move(p));
    }

    bool title() {
        SwfMovie *m = ui.movie("startmenu.swf");
        if (!m) return false;
        // MainStartAnim is frame 14 (0-based); MenuHolder fadeIn settles on frame 19.
        const std::map<std::string, u32> frames = {{"MenuHolder", 19}, {"Menu_mc", 14}};
        title_locks = true;
        const std::string root = "MenuHolder.Menu_mc.";
        art(*m, "title_logo", root + "Logo_mc", frames);
        art(*m, "title_arrow", root + "MainListHolder.SelectionArrow", frames);
        for (int i = 0; i < 11; i++) {
            std::string name = "text_title_" + std::to_string(i);
            text(*m, name.c_str(), root + "MainListHolder.List_mc.Entry" + std::to_string(i) + ".textField", frames);
        }
        title_locks = false;
        return ok;
    }
    int write(const char *out, const char *preview) {
        if (!ok) return 1;
        std::vector<BakedFont> fonts;
        for (const auto &f : font_sizes) {
            BakedFont bf;
            if (!bake_font(ui, f.first.first, f.second, bf)) return 1;
            fonts.push_back(std::move(bf));
        }
        return write_art(sprites, fonts, out, preview);
    }
};

int cmd_bake_menus(Interface &ui, const char *out, const char *preview) {
    g_translate = &ui.translate;
    MenuBake b{ui};
    if (!b.title()) return 1;
    return b.write(out, preview);
}
