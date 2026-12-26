// Draws a menu's quads (engine/swf SwfQuad) into a 960x544 float picture, for pictures of menus on the computer.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "oskc/bc_codec.h"
#include "oskview/tex_decode.h"
#include "swf/swf.h"

namespace osk {

struct SwfRgba {  // an image as the sampler wants it: BC3 and BC4 pages decoded
    SwfImage im{};
    std::vector<u8> px;
    const SwfImage &load(const SwfImage &src) {
        if (im.px) return im;
        im = src;
        if (src.fmt == 3) {
            const u32 bw = src.w / 4, bh = src.h / 4;
            px.resize((size_t)src.w * src.h);
            for (u32 y = 0; y < bh; y++)
                for (u32 x = 0; x < bw; x++) {
                    u8 t[16];
                    oska::bc4_decode_block(src.px + (size_t)gxm_swizzle_index(x, y, bw, bh) * 8, t);
                    for (u32 k = 0; k < 4; k++) std::copy_n(t + k * 4, 4, &px[((size_t)y * 4 + k) * src.w + x * 4]);
                }
            im.fmt = 1;
        } else if (src.fmt != 2) {
            px.assign(src.px, src.px + (size_t)src.w * src.h * (src.fmt == 1 ? 1 : 4));
        } else {
            const u32 bw = src.w / 4, bh = src.h / 4;
            std::vector<u8> lin((size_t)bw * bh * 16);
            for (u32 y = 0; y < bh; y++)
                for (u32 x = 0; x < bw; x++) std::copy_n(src.px + (size_t)gxm_swizzle_index(x, y, bw, bh) * 16, 16, &lin[((size_t)y * bw + x) * 16]);
            px.resize((size_t)src.w * src.h * 4);
            oska::bc_decode_image(3, lin.data(), src.w, src.h, px.data());
            im.fmt = 0;
        }
        im.px = px.data();
        return im;
    }
};

inline void swf_raster(std::vector<float> &fb, const SwfQuad &q, const SwfImage *im) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; i++) {
        x0 = std::min(x0, q.x[i]), x1 = std::max(x1, q.x[i]);
        y0 = std::min(y0, q.y[i]), y1 = std::max(y1, q.y[i]);
    }
    const float ax = q.x[1] - q.x[0], ay = q.y[1] - q.y[0], bx = q.x[3] - q.x[0], by = q.y[3] - q.y[0], det = ax * by - ay * bx;
    if (std::fabs(det) < 1e-6f) return;
    const float cx = q.x[3] - q.x[2], cy = q.y[3] - q.y[2], dx2 = q.x[1] - q.x[2], dy2 = q.y[1] - q.y[2], det2 = cx * dy2 - cy * dx2;
    if (std::fabs(det2) < 1e-6f) return;
    float tint[4];
    for (int k = 0; k < 4; k++) tint[k] = (q.rgba >> (k * 8) & 255u) / 255.f;
    for (int y = std::max(0, (int)y0); y <= std::min(543, (int)y1); y++)
        for (int x = std::max(0, (int)x0); x <= std::min(959, (int)x1); x++) {
            const float dx = x + 0.5f - q.x[0], dy = y + 0.5f - q.y[0];
            float s = (dx * by - dy * bx) / det, t = (ax * dy - ay * dx) / det;
            if (!q.axis && s + t >= 1) { // the other triangle, as on the GPU
                const float ex = x + 0.5f - q.x[2], ey = y + 0.5f - q.y[2];
                s = 1 - (ex * dy2 - ey * dx2) / det2, t = 1 - (cx * ey - cy * ex) / det2;
                if (s + t < 1) continue;
            }
            if (s < 0 || s >= 1 || t < 0 || t >= 1) continue;
            float c[4] = {tint[0], tint[1], tint[2], tint[3]};
            if (im) {
                const float u = (q.u0 + (q.u1 - q.u0) * s) * im->w - 0.5f, v = (q.v0 + (q.v1 - q.v0) * t) * im->h - 0.5f;
                const int ix = (int)std::floor(u), iy = (int)std::floor(v);
                float fx = u - ix, fy = v - iy, o[4] = {0, 0, 0, 0};
                for (int j = 0; j < 4; j++) {
                    const int xx = std::max(0, std::min((int)im->w - 1, ix + (j & 1))), yy = std::max(0, std::min((int)im->h - 1, iy + (j >> 1)));
                    const float w = ((j & 1) ? fx : 1 - fx) * ((j >> 1) ? fy : 1 - fy);
                    if (im->fmt == 1) o[3] += w * im->px[(size_t)yy * im->w + xx] / 255.f;
                    else
                        for (int k = 0; k < 4; k++) o[k] += w * im->px[((size_t)yy * im->w + xx) * 4 + k] / 255.f;
                }
                if (im->fmt == 1) o[0] = o[1] = o[2] = 1;
                for (int k = 0; k < 4; k++) c[k] = std::min(1.f, c[k] * o[k] + (k < 3 ? (q.add >> (k * 8) & 255u) / 255.f : 0.f));
            }
            float *d = &fb[((size_t)y * 960 + x) * 3];
            for (int k = 0; k < 3; k++) d[k] += (c[k] - d[k]) * c[3];
        }
}

}  // namespace osk
