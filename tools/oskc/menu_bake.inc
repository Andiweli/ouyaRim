// Original menu presentation, sharing the HUD's rasterizer and OSKU writer.
// Each anchor is read from a named movie instance at its settled timeline frame.
struct MenuBake {
    Interface &ui;
    std::vector<Placed> sprites;
    std::map<std::pair<std::string, int>, float> font_sizes;
    bool ok = true;
    bool title_locks = false;
    bool system_locks = false;
    bool tween_locks = false;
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
            if (system_locks && part == "BottomBar") apply_lock("B", m, local);
            if (tween_locks && part == "BottomBarTweener_mc") apply_lock("B", m, local);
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
        // Movies deliberately overscan the stage (notably full-width bottom bars). The Vita cannot see
        // these texels; clip them offline so each sprite fits the shared 1024-wide atlas.
        int x0 = std::max(0, int(std::ceil(-p.x))), y0 = std::max(0, int(std::ceil(-p.y)));
        int x1 = std::min(p.img.w, int(std::floor(960.f - p.x)));
        int y1 = std::min(p.img.h, int(std::floor(544.f - p.y)));
        if (x1 <= x0 || y1 <= y0) { ok = false; return; }
        Img clipped;
        clipped.w = x1 - x0; clipped.h = y1 - y0;
        clipped.px.resize(size_t(clipped.w) * clipped.h * 4);
        for (int y = 0; y < clipped.h; y++)
            memcpy(clipped.px.data() + size_t(y) * clipped.w * 4,
                p.img.px.data() + (size_t(y + y0) * p.img.w + x0) * 4, size_t(clipped.w) * 4);
        p.x += x0; p.y += y0; p.img = std::move(clipped);
        sprites.push_back(std::move(p));
    }

    // T-SKILLS: fill columns of `full` (sprite pixels) = screen columns where full and empty differ.
    // Returns false (sprite unusable, caller drops it) when the two renders do not differ.
    bool meter_span(const Placed &empty, Placed &full) {
        if (!ok) return false;
        int c0 = full.img.w, c1 = -1;
        for (int x = 0; x < full.img.w; x++) {
            int ex = int(std::lround(full.x + x - empty.x));
            for (int y = 0; y < full.img.h; y++) {
                int ey = int(std::lround(full.y + y - empty.y));
                const u8 *p = &full.img.px[(size_t(y) * full.img.w + x) * 4];
                u8 q[4] = {0, 0, 0, 0};
                if (ex >= 0 && ex < empty.img.w && ey >= 0 && ey < empty.img.h)
                    memcpy(q, &empty.img.px[(size_t(ey) * empty.img.w + ex) * 4], 4);
                int d = 0;
                for (int c = 0; c < 4; c++) d += std::abs(int(p[c]) - int(q[c]));
                if (d > 24) { c0 = std::min(c0, x); c1 = std::max(c1, x); break; }
            }
        }
        if (c1 < c0) {
            fprintf(stderr, "osk-hud: menu meter %s: no fill span (dropped; the skills menu draws a rect meter)\n",
                    full.name.c_str());
            return false;
        }
        full.fill_mode = OSK_HUD_FILL_LEFT;
        full.fill_x0 = float(c0);
        full.fill_x1 = float(c1 + 1);
        printf("menu meter %s: %dx%d at (%.1f, %.1f), fill %d..%d (empty %dx%d at (%.1f, %.1f))\n", full.name.c_str(),
               full.img.w, full.img.h, full.x, full.y, c0, c1 + 1, empty.img.w, empty.img.h, empty.x, empty.y);
        return true;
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
    bool system() {
        SwfMovie *m = ui.movie("exported/quest_journal.gfx");
        if (!m) return false;
        system_locks = true;
        const std::string root = "QuestJournalFader.Menu_mc.";
        const std::string page = root + "SystemFader.Page_mc.";
        const std::map<std::string, u32> frames = {{"QuestJournalFader",19}, {"SystemFader",8},
            {"SaveLoadPanel",10}, {"SettingsPanel",10}, {"OptionsListsPanel",10}};
        art(*m, "sys_chrome", root + "#1", frames);
        art(*m, "sys_divider", page + "SystemDivider", frames);
        art(*m, "sys_bottom", root + "BottomBar", frames, {"DateText","ButtonRect","LevelMeterRect"});
        text(*m, "text_sys_date", root + "BottomBar.DateText", frames, "$EverywhereMediumFont");
        for (const auto &tab : {"QuestsTab", "StatsTab", "SystemTab"}) {
            std::string name = "text_sys_" + std::string(tab);
            text(*m, name.c_str(), root + tab + ".textField", frames, "$EverywhereMediumFont");
        }
        for (int i = 0; i < 13; i++) {
            std::string name = "text_sys_cat" + std::to_string(i);
            text(*m, name.c_str(), page + "CategoryList_mc.List_mc.Entry" + std::to_string(i) + ".textField",
                 frames, "$EverywhereMediumFont");
        }
        for (int i = 0; i < 4; i++) {
            std::string path = page + "SaveLoadPanel.List_mc.Entry" + std::to_string(i) + ".textField";
            std::string name = "text_sys_slot" + std::to_string(i);
            auto f = frames;
            f["Entry" + std::to_string(i)] = 1; // Selected row's white font/colour; dim unselected at runtime.
            text(*m, name.c_str(), path, f);
        }
        for (int i = 0; i < 6; i++) {
            std::string path = page + "OptionsListsPanel.OptionsLists.List_mc.Entry" + std::to_string(i) + ".textField";
            std::string name = "text_sys_setting" + std::to_string(i);
            auto f = frames;
            f["Entry" + std::to_string(i)] = 1;
            text(*m, name.c_str(), path, f);
            name = "text_sys_value" + std::to_string(i);
            path = page + "OptionsListsPanel.OptionsLists.List_mc.Entry" + std::to_string(i) + ".optionStepper.textField";
            text(*m, name.c_str(), path, f, "$EverywhereBoldFont");
        }
        text(*m, "text_sys_info", page + "SaveLoadPanel.PlayerInfoText.textField", frames);
        text(*m, "text_sys_playtime", page + "SaveLoadPanel.PlayerInfoText.PlayTimeText", frames);
        text(*m, "text_sys_savedate", page + "SaveLoadPanel.PlayerInfoText.DateText", frames);
        text(*m, "text_sys_hint", page + "ErrorText", frames, "$EverywhereMediumFont");
        for (int row : {0,3}) {
            std::string name = "sys_step" + std::to_string(row);
            art(*m, name.c_str(), page + "OptionsListsPanel.OptionsLists.List_mc.Entry" + std::to_string(row) + ".optionStepper",
                frames, {"textField"});
        }
        for (int row : {1,2}) for (int state = 0; state < 2; state++) {
            std::string name = "sys_check" + std::to_string(row) + "_" + std::to_string(state);
            art(*m, name.c_str(), page + "OptionsListsPanel.OptionsLists.List_mc.Entry" + std::to_string(row) + ".checkBox",
                frames, {}, state);
        }
        system_locks = false;
        return ok;
    }
    bool tween() {
        SwfMovie *m = ui.movie("tweenmenu.swf");
        if (!m) return false;
        tween_locks = true;
        // Frame 10 is the fully expanded pose; endExpand (11) already starts the closing tween.
        const std::map<std::string, u32> frames = {{"TweenMenu_mc",10}, {"BottomBarTweener_mc",10}};
        const std::string root = "TweenMenu_mc.", bottom = root + "BottomBarTweener_mc.BottomBar_mc.";
        art(*m, "tween_compass", root + "#3", frames);
        for (int i = 1; i <= 4; i++) {
            auto f = frames; f["Selections_mc"] = i;
            std::string name = "tween_select" + std::to_string(i);
            art(*m, name.c_str(), root + "Selections_mc", f,
                {"SkillsText_mc", "MagicText", "InventoryText", "MapText"}, i);
        }
        text(*m, "text_tween_skills", root + "Selections_mc.SkillsText_mc.textField", frames);
        text(*m, "text_tween_magic", root + "Selections_mc.MagicText.MagicTextInstance", frames);
        text(*m, "text_tween_items", root + "Selections_mc.InventoryText.ItemsTextInstance", frames);
        text(*m, "text_tween_map", root + "Selections_mc.MapText.MapTextInstance", frames);
        art(*m, "tween_bottom", root + "BottomBarTweener_mc.BottomBar_mc.#1", frames);
        text(*m, "text_tween_date", bottom + "DateText", frames, "$EverywhereMediumFont");
        // Level progress meter (Components.Meter: frame 0 "Full", 139 empty). T-SKILLS: both ends are baked; the fill
        // span is where the two renders differ (the fill slides left behind a mask as it empties: anchored left).
        art(*m, "tween_meter_empty", bottom + "LevelProgressBar", frames, {}, 139);
        art(*m, "tween_meter_full", bottom + "LevelProgressBar", frames, {}, 0);
        if (ok && sprites.size() >= 2 && sprites.back().name == "tween_meter_full" &&
            !meter_span(sprites[sprites.size() - 2], sprites.back()))
            sprites.pop_back();
        tween_locks = false;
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
    if (!b.title() || !b.system() || !b.tween()) return 1;
    return b.write(out, preview);
}
