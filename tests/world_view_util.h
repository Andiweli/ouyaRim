// View/projection helpers for world tests (row-major matrices acting on column vectors, Z-up world).
#pragma once
#include <cmath>
#include <cstring>

#include "common/draw.h"

static inline void mat_mul(float out[16], const float a[16], const float b[16]) {
    float r[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a[i * 4 + k] * b[k * 4 + j];
            r[i * 4 + j] = s;
        }
    std::memcpy(out, r, sizeof r);
}

// Camera at pos looking along (yaw, pitch); GL-style perspective (clip z in [-w, w]).
static inline OskFrameView make_view(float px, float py, float pz, float yaw, float pitch, float fov_y = 1.134f,
                                     float aspect = 960.f / 544.f, float zn = 10.f, float zf = 60000.f) {
    OskFrameView v{};
    float f[3] = {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
    float up[3] = {0, 0, 1};
    float r[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    for (float &c : r) c /= rl;
    float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    float p[3] = {px, py, pz};
    float view[16] = {r[0], r[1], r[2], -(r[0] * p[0] + r[1] * p[1] + r[2] * p[2]),
                      u[0], u[1], u[2], -(u[0] * p[0] + u[1] * p[1] + u[2] * p[2]),
                      -f[0], -f[1], -f[2], (f[0] * p[0] + f[1] * p[1] + f[2] * p[2]),
                      0, 0, 0, 1};
    float t = 1.0f / std::tan(fov_y * 0.5f);
    float proj[16] = {t / aspect, 0, 0, 0, 0, t, 0, 0, 0, 0, (zf + zn) / (zn - zf), 2 * zf * zn / (zn - zf), 0, 0, -1, 0};
    std::memcpy(v.view, view, sizeof view);
    std::memcpy(v.proj, proj, sizeof proj);
    mat_mul(v.view_proj, proj, view);
    v.cam_pos[0] = px; v.cam_pos[1] = py; v.cam_pos[2] = pz;
    v.fov_y = fov_y; v.z_near = zn; v.z_far = zf;
    return v;
}

// Independent brute-force sphere-vs-frustum in double precision; returns signed min plane margin
// (>= 0 means intersecting). Planes from the same Gribb-Hartmann rows but computed in double.
static inline double sphere_margin(const float vp[16], const float c[3], float rad) {
    double m = 1e300;
    for (int k = 0; k < 6; k++) {
        int row = k / 2;
        double s = (k & 1) ? -1.0 : 1.0;
        double pl[4];
        for (int i = 0; i < 4; i++) pl[i] = (double)vp[12 + i] + s * (double)vp[row * 4 + i];
        double l = std::sqrt(pl[0] * pl[0] + pl[1] * pl[1] + pl[2] * pl[2]);
        double d = (pl[0] * c[0] + pl[1] * c[1] + pl[2] * c[2] + pl[3]) / l + rad;
        if (d < m) m = d;
    }
    return m;
}
