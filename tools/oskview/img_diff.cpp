// img-diff: compare two PNG captures (PC Skyrim, Vita3K, osk-view reference). Owner: E2.
//
//   img-diff A.png B.png [--heatmap out.png] [--resize] [--regions file]
//
// Prints PSNR (RGB, dB), SSIM-lite (mean SSIM of luma over 8x8 blocks, no Gaussian window), mean
// absolute error per channel and mean colour of each image; writes a heatmap PNG (per-pixel luma
// |A-B| mapped black->red->yellow->white, 0..64 levels). --resize box-filters B to A's size when the
// sizes differ (e.g. a 1920x1088 PC capture against a 960x544 render). --regions: lines
// "name x0 y0 x1 y1" (pixels in A's space) -> per-region mean colours of A and B and CIE76 dE
// (sRGB -> Lab, D65), as VALIDATION.md step 2 asks.
#include "png_io.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace osk;

static void resize_box(const Image &src, int w, int h, Image &dst) {
    dst.w = w; dst.h = h;
    dst.rgb.assign((size_t)w * h * 3, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int x0 = x * src.w / w, x1 = std::max(x0 + 1, (x + 1) * src.w / w);
            int y0 = y * src.h / h, y1 = std::max(y0 + 1, (y + 1) * src.h / h);
            double acc[3] = {};
            int n = 0;
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++) {
                    for (int k = 0; k < 3; k++) acc[k] += src.rgb[((size_t)yy * src.w + xx) * 3 + k];
                    n++;
                }
            for (int k = 0; k < 3; k++) dst.rgb[((size_t)y * w + x) * 3 + k] = (unsigned char)(acc[k] / n + 0.5);
        }
}

static double luma(const unsigned char *p) { return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]; }

static void to_lab(const double rgb[3], double lab[3]) {
    double l[3];
    for (int i = 0; i < 3; i++) {
        double c = rgb[i] / 255.0;
        l[i] = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    }
    double X = (0.4124 * l[0] + 0.3576 * l[1] + 0.1805 * l[2]) / 0.95047;
    double Y = (0.2126 * l[0] + 0.7152 * l[1] + 0.0722 * l[2]);
    double Z = (0.0193 * l[0] + 0.1192 * l[1] + 0.9505 * l[2]) / 1.08883;
    auto f = [](double t) { return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116.0; };
    lab[0] = 116 * f(Y) - 16;
    lab[1] = 500 * (f(X) - f(Y));
    lab[2] = 200 * (f(Y) - f(Z));
}

int main(int argc, char **argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: img-diff A.png B.png [--heatmap out.png] [--resize] [--regions file]\n");
        return 2;
    }
    std::string heat, regions;
    bool resize = false;
    for (int i = 3; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--heatmap" && i + 1 < argc) heat = argv[++i];
        else if (a == "--regions" && i + 1 < argc) regions = argv[++i];
        else if (a == "--resize") resize = true;
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    Image A, B;
    std::string err;
    if (!png_read(argv[1], A, &err)) { std::fprintf(stderr, "%s: %s\n", argv[1], err.c_str()); return 1; }
    if (!png_read(argv[2], B, &err)) { std::fprintf(stderr, "%s: %s\n", argv[2], err.c_str()); return 1; }
    if (A.w != B.w || A.h != B.h) {
        if (!resize) { std::fprintf(stderr, "size mismatch %dx%d vs %dx%d (use --resize)\n", A.w, A.h, B.w, B.h); return 1; }
        Image R;
        resize_box(B, A.w, A.h, R);
        B = R;
    }
    const size_t n = (size_t)A.w * A.h;
    double se = 0, mae[3] = {}, meanA[3] = {}, meanB[3] = {};
    for (size_t i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) {
            double d = (double)A.rgb[i * 3 + k] - B.rgb[i * 3 + k];
            se += d * d;
            mae[k] += std::fabs(d);
            meanA[k] += A.rgb[i * 3 + k];
            meanB[k] += B.rgb[i * 3 + k];
        }
    double mse = se / (n * 3.0);
    double psnr = mse > 0 ? 10.0 * std::log10(255.0 * 255.0 / mse) : 99.0;
    // SSIM-lite on luma, 8x8 non-overlapping blocks
    const double C1 = (0.01 * 255) * (0.01 * 255), C2 = (0.03 * 255) * (0.03 * 255);
    double ssim_sum = 0;
    int blocks = 0;
    for (int by = 0; by + 8 <= A.h; by += 8)
        for (int bx = 0; bx + 8 <= A.w; bx += 8) {
            double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
            for (int y = by; y < by + 8; y++)
                for (int x = bx; x < bx + 8; x++) {
                    double a = luma(&A.rgb[((size_t)y * A.w + x) * 3]), b = luma(&B.rgb[((size_t)y * A.w + x) * 3]);
                    sa += a; sb += b; saa += a * a; sbb += b * b; sab += a * b;
                }
            double ma = sa / 64, mb = sb / 64, va = saa / 64 - ma * ma, vb = sbb / 64 - mb * mb, cov = sab / 64 - ma * mb;
            ssim_sum += ((2 * ma * mb + C1) * (2 * cov + C2)) / ((ma * ma + mb * mb + C1) * (va + vb + C2));
            blocks++;
        }
    std::printf("size %dx%d  PSNR %.2f dB  SSIM-lite %.4f  MAE rgb %.2f %.2f %.2f\n", A.w, A.h, psnr, blocks ? ssim_sum / blocks : 1.0,
                mae[0] / n, mae[1] / n, mae[2] / n);
    std::printf("mean A %.1f %.1f %.1f  mean B %.1f %.1f %.1f\n", meanA[0] / n, meanA[1] / n, meanA[2] / n, meanB[0] / n, meanB[1] / n,
                meanB[2] / n);
    if (!regions.empty()) {
        FILE *f = std::fopen(regions.c_str(), "r");
        if (!f) { std::fprintf(stderr, "cannot open %s\n", regions.c_str()); return 1; }
        char name[64];
        int x0, y0, x1, y1;
        std::printf("%-16s %-18s %-18s %s\n", "region", "mean A", "mean B", "dE76");
        while (std::fscanf(f, "%63s %d %d %d %d", name, &x0, &y0, &x1, &y1) == 5) {
            double ma[3] = {}, mb[3] = {};
            int c = 0;
            for (int y = std::max(0, y0); y < std::min(A.h, y1); y++)
                for (int x = std::max(0, x0); x < std::min(A.w, x1); x++) {
                    for (int k = 0; k < 3; k++) { ma[k] += A.rgb[((size_t)y * A.w + x) * 3 + k]; mb[k] += B.rgb[((size_t)y * A.w + x) * 3 + k]; }
                    c++;
                }
            if (!c) continue;
            for (int k = 0; k < 3; k++) { ma[k] /= c; mb[k] /= c; }
            double la[3], lb[3];
            to_lab(ma, la); to_lab(mb, lb);
            double de = std::sqrt((la[0] - lb[0]) * (la[0] - lb[0]) + (la[1] - lb[1]) * (la[1] - lb[1]) + (la[2] - lb[2]) * (la[2] - lb[2]));
            std::printf("%-16s %5.1f %5.1f %5.1f  %5.1f %5.1f %5.1f  %6.2f\n", name, ma[0], ma[1], ma[2], mb[0], mb[1], mb[2], de);
        }
        std::fclose(f);
    }
    if (!heat.empty()) {
        std::vector<unsigned char> h(n * 3);
        for (size_t i = 0; i < n; i++) {
            double d = std::fabs(luma(&A.rgb[i * 3]) - luma(&B.rgb[i * 3])) / 64.0;
            if (d > 1) d = 1;
            double r = std::min(1.0, d * 3), g = std::min(1.0, std::max(0.0, d * 3 - 1)), b = std::max(0.0, d * 3 - 2);
            h[i * 3] = (unsigned char)(r * 255); h[i * 3 + 1] = (unsigned char)(g * 255); h[i * 3 + 2] = (unsigned char)(b * 255);
        }
        if (!png_write(heat.c_str(), A.w, A.h, h.data())) { std::fprintf(stderr, "cannot write %s\n", heat.c_str()); return 1; }
        std::printf("heatmap -> %s\n", heat.c_str());
    }
    return 0;
}
