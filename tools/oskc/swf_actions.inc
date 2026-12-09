// Small AS2 inspection aid. Decodes constants and nested function bodies; no bytecode is executed.
void action_dump(const std::vector<u8> &bytes, std::vector<std::string> pool = {}, int depth = 0) {
    if (depth > 16) return;
    size_t p = 0;
    auto word = [&](size_t &at) -> u16 {
        if (at + 2 > bytes.size()) { at = bytes.size(); return 0; }
        u16 v = bytes[at] | u16(bytes[at + 1]) << 8;
        at += 2;
        return v;
    };
    auto str = [&](size_t &at) {
        std::string s;
        while (at < bytes.size() && bytes[at]) s += char(bytes[at++]);
        if (at < bytes.size()) at++;
        return s;
    };
    while (p < bytes.size()) {
        size_t start = p;
        u8 op = bytes[p++];
        if (!op) break;
        u16 n = op >= 0x80 ? word(p) : 0;
        size_t end = p + n;
        if (end > bytes.size()) return;
        printf("%*s%04zu %02x", depth * 2, "", start, op);
        if (op == 0x88) {
            u16 count = word(p);
            pool.clear();
            for (u16 i = 0; i < count && p < end; i++) pool.push_back(str(p));
            printf(" pool %zu", pool.size());
        } else if (op == 0x96) {
            while (p < end) {
                u8 type = bytes[p++];
                if (type == 0) printf(" \"%s\"", str(p).c_str());
                else if (type == 8 || type == 9) {
                    u16 i = type == 8 ? (p < end ? bytes[p++] : 0) : word(p);
                    printf(" [%u:%s]", i, i < pool.size() ? pool[i].c_str() : "?");
                } else if ((type == 1 || type == 7) && p + 4 <= end) {
                    u32 v = u32(bytes[p]) | u32(bytes[p+1]) << 8 | u32(bytes[p+2]) << 16 | u32(bytes[p+3]) << 24;
                    p += 4;
                    float f; memcpy(&f, &v, 4);
                    if (type == 1) printf(" %g", f); else printf(" %d", (s32)v);
                } else if (type == 4 || type == 5) {
                    if (p < end) printf(" %s%u", type == 4 ? "reg" : "bool", bytes[p++]);
                } else if (type == 2 || type == 3) printf(" %s", type == 2 ? "null" : "undefined");
                else if (type == 6 && p + 8 <= end) {
                    u8 d[8]; memcpy(d, &bytes[p + 4], 4); memcpy(d + 4, &bytes[p], 4);
                    double v; memcpy(&v, d, 8); p += 8; printf(" %g", v);
                } else break;
            }
        } else if (op == 0x8e || op == 0x9b) {
            std::string name = str(p);
            u16 count = word(p);
            if (op == 0x8e) { if (p >= end) return; p++; word(p); }
            for (u16 i = 0; i < count && p < end; i++) {
                if (op == 0x8e) p++;
                str(p);
            }
            u16 size = word(p);
            printf(" function %s (%u bytes)\n", name.c_str(), size);
            if (p + size <= bytes.size()) {
                action_dump(std::vector<u8>(bytes.begin() + p, bytes.begin() + p + size), pool, depth + 1);
                end = std::max(end, p + size);
            }
            p = end;
            continue;
        } else if (op == 0x81 || op == 0x99 || op == 0x9d) printf(" %d", (s16)word(p));
        else if (op == 0x8b || op == 0x8c) printf(" %s", str(p).c_str());
        printf("\n");
        p = end;
    }
}

int cmd_actions(Interface &ui, const char *path) {
    const SwfMovie *mv = ui.movie(path);
    if (!mv) return 1;
    for (const auto &a : mv->actions) {
        printf("\nSPRITE %u FRAME %u%s\n", a.sprite, a.frame, a.init ? " INIT" : "");
        action_dump(a.bytes);
    }
    return 0;
}
