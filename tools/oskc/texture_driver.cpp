#include "texture_driver.h"

#include "util.h"
#include "subspec.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

namespace oska {

std::string default_skyrim_data_dir() {
    const char *h = std::getenv("HOME");
    return std::string(h ? h : "") + "/Library/Application Support/Steam/steamapps/common/Skyrim/Data";
}

std::string default_out_dir() {
    const char *h = std::getenv("HOME");
    return std::string(h ? h : "") + "/OpenSK-Vita-data";
}

static const char *tex_fmt_name(u32 f) {
    switch (f) {
    case OSK_TEX_UBC1: return "UBC1";
    case OSK_TEX_UBC2: return "UBC2";
    case OSK_TEX_UBC3: return "UBC3";
    case OSK_TEX_UBC4: return "UBC4";
    case OSK_TEX_UBC5: return "UBC5";
    case OSK_TEX_RGBA8: return "RGBA8";
    default: return "?";
    }
}

TexBatchSummary convert_textures(const BsaSet &bsa, std::vector<std::string> paths, const std::string &out_pak,
                                 const std::string &report_prefix, const TexOptions &opt, unsigned threads) {
    Timer timer;
    TexBatchSummary sum;
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
    sum.requested = paths.size();
    struct Item {
        std::string path, err;
        bool missing = false, ok = false;
        TexResult res;
        u64 src = 0;
    };
    osk::PakWriter pak;
    if (!pak.open(out_pak)) {
        std::fprintf(stderr, "error: cannot create %s\n", out_pak.c_str());
        return sum;
    }
    std::string json = "{\n  \"textures\": [\n";
    bool first_json = true;
    std::vector<std::string> missing, failed;
    std::map<std::string, u32> by_fmt, by_class, by_layout;
    std::map<std::string, u64> bytes_by_class;
    size_t over_cap = 0, npot = 0, cubes = 0, dropped_total = 0;
    const size_t kChunk = 256;
    for (size_t c0 = 0; c0 < paths.size(); c0 += kChunk) {
        size_t cn = std::min(kChunk, paths.size() - c0);
        std::vector<Item> items(cn);
        parallel_for(cn, threads, [&](size_t i) {
            Item &it = items[i];
            it.path = paths[c0 + i];
            std::vector<u8> d;
            size_t bar = it.path.find('|');
            if (bar != std::string::npos && it.path.compare(bar, std::string::npos, weapon_blood_suffix()) == 0) {
                const std::string part = it.path.substr(0, bar);  // issue #4: weapon blood, its masks made colour
                std::vector<u8> src;
                if (!bsa.find(part)) { it.missing = true; return; }
                if (!bsa.extract(part, src, &it.err)) return;
                it.src = src.size();
                if (!build_weapon_blood_dds(src.data(), src.size(), d, it.err)) return;
            } else if (Layered l; layered_parse(it.path, l)) {
                std::vector<u8> src[4];
                const std::string *part[4] = {&l.outer, &l.inner, &l.cube, &l.normal};
                for (int k = 0; k < 4; k++) {
                    if (k >= 2 && !bsa.find(*part[k])) continue;
                    if (!bsa.find(*part[k])) { it.missing = true; return; }
                    if (!bsa.extract(*part[k], src[k], &it.err)) return;
                    it.src += src[k].size();
                }
                if (!build_layered_dds(l, src[0], src[1], src[2], src[3], d, it.err)) return;
            } else if (Glowing g; glowing_parse(it.path, g)) {
                std::vector<u8> src;
                if (!bsa.find(g.base)) { it.missing = true; return; }
                if (!bsa.extract(g.base, src, &it.err)) return;
                it.src += src.size();
                if (!build_glowing_dds(g, src, d, it.err)) return;
            } else if (bar != std::string::npos) {
                // T-CHARS2 [v1.8] derived skin texture "<sk>|<s>" (osk/mesh.h "[v1.8] skin subsurface / specular")
                std::string part[2] = {it.path.substr(0, bar), it.path.substr(bar + 1)};
                std::vector<u8> src[2];
                for (int k = 0; k < 2; k++) {
                    if (part[k].empty()) continue;
                    if (!bsa.find(part[k])) {
                        if (k == 1) continue;  // _s is optional (derived sibling may not exist): no specular
                        it.missing = true;
                        return;
                    }
                    if (!bsa.extract(part[k], src[k], &it.err)) return;
                    it.src += src[k].size();
                }
                if (!build_subspec_dds(src[0].data(), src[0].size(), src[1].data(), src[1].size(), 256, d, it.err))
                    return;
            } else {
                if (!bsa.find(it.path)) { it.missing = true; return; }
                if (!bsa.extract(it.path, d, &it.err)) return;
                it.src = d.size();
            }
            it.ok = convert_dds(d.data(), d.size(), it.path, opt, it.res, it.err);
            if (!it.ok) it.res.payload.clear();
        });
        for (Item &it : items) {
            if (it.missing) { sum.missing++; missing.push_back(it.path); continue; }
            if (!it.ok) { sum.failed++; failed.push_back(it.path + ": " + it.err); continue; }
            const OskTextureHeader &h = it.res.hdr;
            Layered l;
            const u64 key = layered_parse(it.path, l) && !l.normal.empty()
                                ? osk_layers_key(osk_path_key(l.outer.c_str()), osk_path_key(l.normal.c_str())) : osk_path_key(it.path.c_str());
            pak.add(key, OSK_ASSET_TEXTURE, it.res.payload.data(), it.res.payload.size(), it.path);
            sum.converted++;
            sum.src_bytes += it.src;
            sum.out_bytes += it.res.payload.size();
            by_fmt[it.res.src_format + "->" + tex_fmt_name(h.format)]++;
            by_class[tex_class_name(h.tex_class)]++;
            bytes_by_class[tex_class_name(h.tex_class)] += it.res.payload.size();
            by_layout[h.layout == OSK_TEX_LAYOUT_SWIZZLED ? "swizzled" : "linear"]++;
            over_cap += it.res.over_cap;
            npot += it.res.npot;
            cubes += (h.flags & OSK_TEXF_CUBE) != 0;
            dropped_total += it.res.dropped_mips;
            json += std::string(first_json ? "" : ",\n") +
                    fmt("    {\"path\":\"%s\",\"src\":\"%s\",\"src_w\":%u,\"src_h\":%u,\"src_mips\":%u,\"fmt\":\"%s\","
                        "\"w\":%u,\"h\":%u,\"mips\":%u,\"dropped\":%u,\"class\":\"%s\",\"layout\":\"%s\",\"flags\":%u,"
                        "\"bytes\":%zu,\"over_cap\":%s}",
                        json_escape(it.path).c_str(), json_escape(it.res.src_format).c_str(), h.src_width, h.src_height,
                        it.res.src_mips, tex_fmt_name(h.format), h.width, h.height, h.mip_count, it.res.dropped_mips,
                        tex_class_name(h.tex_class), h.layout == 0 ? "swizzled" : "linear", h.flags,
                        it.res.payload.size(), it.res.over_cap ? "true" : "false");
            first_json = false;
        }
    }
    pak.finish();
    sum.seconds = timer.sec();
    json += "\n  ],\n  \"missing\": [";
    for (size_t i = 0; i < missing.size(); i++) json += (i ? "," : "") + std::string("\"") + json_escape(missing[i]) + "\"";
    json += "],\n  \"failed\": [";
    for (size_t i = 0; i < failed.size(); i++) json += (i ? "," : "") + std::string("\"") + json_escape(failed[i]) + "\"";
    json += fmt("],\n  \"summary\": {\"requested\":%zu,\"converted\":%zu,\"missing\":%zu,\"failed\":%zu,"
                "\"src_bytes\":%llu,\"out_bytes\":%llu,\"seconds\":%.2f}\n}\n",
                sum.requested, sum.converted, sum.missing, sum.failed, (unsigned long long)sum.src_bytes,
                (unsigned long long)sum.out_bytes, sum.seconds);
    write_text(report_prefix + ".json", json);

    std::string t;
    t += fmt("OSKT texture conversion -> %s\n", out_pak.c_str());
    t += fmt("requested %zu  converted %zu  missing %zu  failed %zu\n", sum.requested, sum.converted, sum.missing, sum.failed);
    t += fmt("source DDS %.1f MB -> OSKT %.1f MB  (%.2fs, %u threads)\n", sum.src_bytes / 1048576.0,
             sum.out_bytes / 1048576.0, sum.seconds, threads);
    t += fmt("mips dropped (total levels) %zu, over-cap (no mips to drop) %zu, npot (linear) %zu, cubemaps %zu\n",
             dropped_total, over_cap, npot, cubes);
    t += "formats:\n";
    for (auto &kv : by_fmt) t += fmt("  %-40s %u\n", kv.first.c_str(), kv.second);
    t += "classes (count, MB):\n";
    for (auto &kv : by_class) t += fmt("  %-10s %6u %8.1f\n", kv.first.c_str(), kv.second, bytes_by_class[kv.first] / 1048576.0);
    t += "layouts:\n";
    for (auto &kv : by_layout) t += fmt("  %-10s %u\n", kv.first.c_str(), kv.second);
    t += fmt("missing (%zu):\n", missing.size());
    for (size_t i = 0; i < missing.size() && i < 200; i++) t += "  " + missing[i] + "\n";
    t += fmt("failed (%zu):\n", failed.size());
    for (auto &f : failed) t += "  " + f + "\n";
    write_text(report_prefix + ".txt", t);
    return sum;
}

}  // namespace oska
