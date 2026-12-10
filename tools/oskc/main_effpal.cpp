// osk-effpal: effect gradient palettes -> effpal.osk (osk/effpal.h). T-EFFECT2.
//
//   osk-effpal --data <Skyrim/Data> [--out effpal.osk] [--rms 0.055] [--max 0.19] [--bsa "Skyrim - Textures.bsa"]
//
// Also the mean colours of the plants' diffuse textures (osk/effpal.h). Opens the install READ-ONLY. Fits every textures/effects/gradients/*.dds with rgb = bilinear(u, v) by least squares and
// lists the ones under both error limits. Prints every palette with its error.
#include "bc_codec.h"
#include "bsa.h"
#include "dds.h"

#include "common/pak_writer.h"

#include <osk/effpal.h>
#include <osk/hash.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace osk;
using namespace oska;

namespace {

// Solves the 4x4 system A x = b in place (Gauss with pivoting). false = singular.
bool solve4(double A[4][4], double b[4]) {
    for (int c = 0; c < 4; c++) {
        int p = c;
        for (int r = c + 1; r < 4; r++)
            if (std::fabs(A[r][c]) > std::fabs(A[p][c])) p = r;
        if (std::fabs(A[p][c]) < 1e-12) return false;
        std::swap(A[p], A[c]);
        std::swap(b[p], b[c]);
        for (int r = 0; r < 4; r++) {
            if (r == c) continue;
            const double k = A[r][c] / A[c][c];
            for (int j = c; j < 4; j++) A[r][j] -= k * A[c][j];
            b[r] -= k * b[c];
        }
    }
    for (int c = 0; c < 4; c++) b[c] /= A[c][c];
    return true;
}

// The textures the soft-lit plants use as their own subsurface map (osk-nifdump over every mesh: 54 textures).
bool plant_diffuse(const std::string &p) {
    if (p.size() < 5 || p.compare(p.size() - 4, 4, ".dds") != 0) return false;
    if (p.rfind("textures/plants/", 0) != 0 && p.rfind("textures/landscape/trees/", 0) != 0 &&
        p.rfind("textures/landscape/plants/", 0) != 0 && p.rfind("textures/landscape/grass/", 0) != 0)
        return false;
    for (const char *s : {"_n.dds", "_sk.dds", "_s.dds", "_m.dds", "_g.dds", "_e.dds", "_p.dds"})
        if (p.size() > std::strlen(s) && p.compare(p.size() - std::strlen(s), std::string::npos, s) == 0) return false;
    return true;
}

} // namespace

int main(int argc, char **argv) {
    std::string data_dir, out = "effpal.osk", bsa_name = "Skyrim - Textures.bsa";
    double lim_rms = 0.055, lim_max = 0.19;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--bsa" && i + 1 < argc) bsa_name = argv[++i];
        else if (a == "--rms" && i + 1 < argc) lim_rms = std::atof(argv[++i]);
        else if (a == "--max" && i + 1 < argc) lim_max = std::atof(argv[++i]);
        else { data_dir.clear(); break; }
    }
    if (data_dir.empty()) {
        std::fprintf(stderr, "usage: osk-effpal --data <Skyrim Data dir> [--out effpal.osk] [--rms R] [--max M] [--bsa name]\n");
        return 2;
    }
    BsaArchive bsa;
    if (!bsa.open(data_dir + "/" + bsa_name)) { std::fprintf(stderr, "error: cannot open %s\n", bsa_name.c_str()); return 1; }
    std::vector<OskEffPal> list;
    size_t plants = 0;
    for (const BsaFile &f : bsa.files()) {
        const bool plant = plant_diffuse(f.path);
        if (!plant && (f.path.rfind("textures/effects/gradients/", 0) != 0 || f.path.size() < 4 ||
                       f.path.compare(f.path.size() - 4, 4, ".dds") != 0))
            continue;
        std::vector<u8> bytes;
        DdsImage img;
        std::string err;
        if (!bsa.extract(f, bytes, &err) || !dds_parse(bytes.data(), bytes.size(), img, err) || img.faces.empty() || img.faces[0].empty()) {
            std::printf("%-60s unreadable: %s\n", f.path.c_str(), err.c_str());
            continue;
        }
        const DdsLevel &l = img.faces[0][0];
        const u32 w = l.width, h = l.height;
        std::vector<u8> px((size_t)w * h * 4);
        const int fmt = img.format == DdsFormat::BC1 ? 1 : img.format == DdsFormat::BC2 ? 2 : img.format == DdsFormat::BC3 ? 3 : 0;
        if (fmt) bc_decode_image(fmt, l.data.data(), w, h, px.data());
        else if (img.format == DdsFormat::RGBA8) std::memcpy(px.data(), l.data.data(), px.size());
        else { std::printf("%-60s format not handled\n", f.path.c_str()); continue; }
        if (plant) { /* colour x (light + soft x colour): the mean that keeps the total, sum(a c c) / sum(a c) */
            double n[3] = {}, d[3] = {};
            for (size_t i = 0; i < (size_t)w * h; i++)
                for (int c = 0; c < 3; c++) {
                    const double v = px[i * 4 + c] / 255.0, al = px[i * 4 + 3];
                    n[c] += al * v * v;
                    d[c] += al * v;
                }
            OskEffPal e{};
            e.palette_key = osk_path_key(f.path.c_str());
            for (int c = 0; c < 3; c++)
                for (int k = 0; k < 4; k++) e.corner[k][c] = (u8)std::lround(d[c] > 0 ? n[c] / d[c] * 255.0 : 255.0);
            std::printf("%-60s plant %3u %3u %3u\n", f.path.c_str(), e.corner[0][0], e.corner[0][1], e.corner[0][2]);
            list.push_back(e);
            plants++;
            continue;
        }
        // least squares on the corner weights (1-g)(1-v), (1-g)v, g(1-v), gv
        double A[4][4] = {}, B[3][4] = {};
        auto weights = [&](u32 x, u32 y, double o[4]) {
            const double g = (x + 0.5) / w, v = (y + 0.5) / h;
            o[0] = (1 - g) * (1 - v); o[1] = (1 - g) * v; o[2] = g * (1 - v); o[3] = g * v;
        };
        for (u32 y = 0; y < h; y++)
            for (u32 x = 0; x < w; x++) {
                double k[4];
                weights(x, y, k);
                const u8 *p = &px[((size_t)y * w + x) * 4];
                for (int i = 0; i < 4; i++) {
                    for (int j = 0; j < 4; j++) A[i][j] += k[i] * k[j];
                    for (int c = 0; c < 3; c++) B[c][i] += k[i] * p[c] / 255.0;
                }
            }
        OskEffPal e{};
        e.palette_key = osk_path_key(f.path.c_str());
        bool ok = true;
        for (int c = 0; c < 3; c++) {
            double M[4][4];
            std::memcpy(M, A, sizeof M);
            if (!solve4(M, B[c])) { ok = false; break; }
            for (int i = 0; i < 4; i++) e.corner[i][c] = (u8)std::lround(std::clamp(B[c][i], 0.0, 1.0) * 255.0);
        }
        if (!ok) continue;
        double sum = 0, mx = 0;
        for (u32 y = 0; y < h; y++)
            for (u32 x = 0; x < w; x++) {
                double k[4];
                weights(x, y, k);
                const u8 *p = &px[((size_t)y * w + x) * 4];
                for (int c = 0; c < 3; c++) {
                    double d = -(double)p[c];
                    for (int i = 0; i < 4; i++) d += k[i] * e.corner[i][c];
                    d = std::fabs(d) / 255.0;
                    sum += d * d;
                    mx = std::max(mx, d);
                }
            }
        const double rms = std::sqrt(sum / (3.0 * w * h));
        const bool take = rms <= lim_rms && mx <= lim_max;
        e.rms = (u16)std::lround(std::min(rms, 1.0) * 65535);
        e.max_err = (u16)std::lround(std::min(mx, 1.0) * 65535);
        std::printf("%-60s rms %.3f max %.3f %s\n", f.path.c_str(), rms, mx, take ? "FIT" : "-");
        if (take) list.push_back(e);
    }
    std::sort(list.begin(), list.end(), [](const OskEffPal &a, const OskEffPal &b) { return a.palette_key < b.palette_key; });
    OskEffPalHeader h{};
    h.magic = OSK_EFFPAL_MAGIC;
    h.version = OSK_EFFPAL_VERSION;
    h.count = (u32)list.size();
    std::vector<u8> payload((const u8 *)&h, (const u8 *)&h + sizeof h);
    payload.insert(payload.end(), (const u8 *)list.data(), (const u8 *)(list.data() + list.size()));
    PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_EFFPAL_KEY_PATH), OSK_ASSET_RAW, payload.data(), payload.size(), OSK_EFFPAL_KEY_PATH) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu palettes fitted, %zu plant colours\n", out.c_str(), list.size() - plants, plants);
    return 0;
}
