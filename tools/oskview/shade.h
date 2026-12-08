// CPU mirror of the Vita shading model (engine/shaders/inc_common.cg and the *_v/*_f programs).
// Owner: E2. Every function here names the Cg function/program it mirrors; keep them in sync, so
// osk-view renders can be diffed against Vita3K captures pixel for pixel (modulo half precision,
// rasterisation rules and texture filtering).
#pragma once

#include <algorithm>
#include <cmath>

namespace osk {

struct V3 { float x, y, z; };
static inline V3 v3(float x, float y, float z) { return {x, y, z}; }
static inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline V3 mul(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline V3 norm(V3 a) { float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1.f / l) : a; }
static inline float sat(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static inline V3 lerp3(V3 a, V3 b, float t) { return a + (b - a) * t; }
static inline float smooth01(float x) { return x * x * (3.f - 2.f * x); }

// OskShFrame equivalent (shader_abi.h slot names in comments).
struct ShFrame {
    V3 sun_dir = norm(v3(0.35f, 0.25f, 0.90f));  // OSK_F_SUN_DIR (app.c default)
    V3 sun_color = v3(1.00f, 0.94f, 0.82f);      // OSK_F_SUN_COLOR
    float ambient[3][4] = {{0, 0, 0, 0.40f}, {0, 0, 0, 0.43f}, {0, 0, 0, 0.50f}};  // OSK_F_AMBIENT rows
    V3 fog_near = v3(0.62f, 0.70f, 0.80f);       // OSK_F_FOG_NEAR
    V3 fog_far = v3(0.62f, 0.70f, 0.80f);        // OSK_F_FOG_FAR
    float fog_params[4] = {0, 0, 1, 1};          // OSK_F_FOG_PARAMS: near/(far-near), 1/(far-near), power, max
    float grade[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};  // OSK_F_GRADE rows
    V3 sky[3] = {v3(0.30f, 0.50f, 0.75f), v3(0.62f, 0.70f, 0.80f), v3(0.50f, 0.55f, 0.60f)};  // OSK_F_SKY_COLOR: upper, horizon, lower
    float sky_params[4] = {1.f, 0.99996f, 0.9997f, 0.25f};  // OSK_F_SKY_PARAMS: brightness, disc cos-inner/outer, glow
    V3 sun_disc = v3(1.f, 0.95f, 0.85f);         // OSK_F_SUN_DISC rgb
    float sun_glow_exp = 64.f;                   // OSK_F_SUN_DISC w
    bool grade_on = true;                        // OSK_GRADE

    void set_fog(float near_d, float far_d, float power, float maxf) {
        float r = far_d - near_d;
        if (r < 1.f) r = 1.f;
        fog_params[0] = near_d / r; fog_params[1] = 1.f / r; fog_params[2] = power; fog_params[3] = maxf;
    }
    void set_flat_ambient(V3 a) {
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) ambient[r][c] = 0;
        ambient[0][3] = a.x; ambient[1][3] = a.y; ambient[2][3] = a.z;
    }
    // Skyrim directional ambient (DALC x+, x-, y+, y-, z+, z-) as the linear 3x4 the shader consumes:
    // amb(n) = c + M n with M column i = (C_i- - C_i+)/2 and c = mean over axes of (C_i+ + C_i-)/2.
    // W2 parity (E3 report item 1): DALC colours are stored under the OPPOSITE axis of the normals they light, as
    // engine/env ambient_from_dalc reads them (SkyrimClearFF z- is the bright sky colour and must light up-facing
    // surfaces). osk-view used (C_i+ - C_i-)/2 before; the rows are now identical to the Vita frame block.
    void set_dalc(const V3 d[6]) {
        V3 c = v3(0, 0, 0);
        for (int i = 0; i < 3; i++) c = c + (d[2 * i] + d[2 * i + 1]) * (0.5f / 3.f);
        for (int i = 0; i < 3; i++) {
            V3 m = (d[2 * i + 1] - d[2 * i]) * 0.5f;
            ambient[0][i] = m.x; ambient[1][i] = m.y; ambient[2][i] = m.z;
        }
        ambient[0][3] = c.x; ambient[1][3] = c.y; ambient[2][3] = c.z;
    }
};

// osk_fog: f = min(pow(saturate(len * y - x), z), w), len = length(clip.xyz) (D3D clip z in [0, w]).
struct Fog { V3 c; float f; };
static inline Fog sh_fog(const ShFrame &F, float clip_len) {
    float f = sat(clip_len * F.fog_params[1] - F.fog_params[0]);
    f = std::min(std::pow(f, F.fog_params[2]), F.fog_params[3]);
    return {lerp3(F.fog_near, F.fog_far, f), f};
}

// osk_ambient
static inline V3 sh_ambient(const ShFrame &F, V3 n) {
    return v3(F.ambient[0][0] * n.x + F.ambient[0][1] * n.y + F.ambient[0][2] * n.z + F.ambient[0][3],
              F.ambient[1][0] * n.x + F.ambient[1][1] * n.y + F.ambient[1][2] * n.z + F.ambient[1][3],
              F.ambient[2][0] * n.x + F.ambient[2][1] * n.y + F.ambient[2][2] * n.z + F.ambient[2][3]);
}

// osk_vertex_light: ambient + emit + sun * saturate(N.L)
static inline V3 sh_vertex_light(const ShFrame &F, V3 n, V3 emit) {
    return sh_ambient(F, n) + emit + F.sun_color * sat(dot(n, F.sun_dir));
}

// inc_lit_vert.cg OSK_TREE soft-lighting term
static inline V3 sh_soft_light(const ShFrame &F, V3 n, float wrap) {
    float ndl = dot(n, F.sun_dir);
    float sw = sat((ndl + wrap) / (1.f + wrap)), sn = sat(ndl);
    return F.sun_color * sat(smooth01(sw) - smooth01(sn));
}

// osk_apply_fog then osk_grade
static inline V3 sh_apply_fog(V3 c, V3 fog_c, float fog_f) { return lerp3(c, fog_c, fog_f); }
static inline V3 sh_grade(const ShFrame &F, V3 c) {
    if (!F.grade_on) return c;
    const float(*g)[4] = F.grade;
    return v3(g[0][0] * c.x + g[0][1] * c.y + g[0][2] * c.z + g[0][3], g[1][0] * c.x + g[1][1] * c.y + g[1][2] * c.z + g[1][3],
              g[2][0] * c.x + g[2][1] * c.y + g[2][2] * c.z + g[2][3]);
}

// Colour grade matrix (SKYRIM_RENDERING.md "Colour grade matrix"): saturation s, tint (t, a),
// brightness b, contrast k around m, fade (f, alpha). Rec.709 luma weights.
static inline void sh_build_grade(ShFrame &F, float s, V3 t, float a, float b, float k, float m, V3 f = v3(0, 0, 0),
                                  float alpha = 0) {
    const float w[3] = {0.2125f, 0.7154f, 0.0721f};
    float S[3][3], T[3][3], M[3][3];
    const float tc[3] = {t.x, t.y, t.z};
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            S[r][c] = (r == c ? s : 0.f) + (1.f - s) * w[c];
            T[r][c] = (r == c ? (1.f - a) : 0.f) + a * tc[r] * w[c];
        }
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            float acc = 0;
            for (int i = 0; i < 3; i++) acc += T[r][i] * S[i][c];
            M[r][c] = (1.f - alpha) * k * b * acc;
        }
    const float fc[3] = {f.x, f.y, f.z};
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) F.grade[r][c] = M[r][c];
        F.grade[r][3] = (1.f - alpha) * (1.f - k) * m + alpha * fc[r];
    }
}

// inc_sky_vert/frag: per-vertex BlendColor gradient * VParams.x + analytic sun disc and glow.
// Without Skyrim's dome mesh (not converted) the vertex-colour weights are analytic in the view
// direction's elevation: upper above ~20 deg, horizon at 0, lower below. Clouds are not modelled.
static inline void sh_sky_weights(float elev_z, float w[3]) {
    if (elev_z >= 0) {
        float t = smooth01(sat(elev_z / 0.35f));
        w[0] = t; w[1] = 1 - t; w[2] = 0;
    } else {
        float t = smooth01(sat(-elev_z / 0.15f));
        w[0] = 0; w[1] = 1 - t; w[2] = t;
    }
}
static inline V3 sh_sky(const ShFrame &F, V3 dir) {
    float w[3];
    sh_sky_weights(dir.z, w);
    V3 c = (F.sky[0] * w[0] + F.sky[1] * w[1] + F.sky[2] * w[2]) * F.sky_params[0];
    float mu = dot(norm(dir), F.sun_dir);
    float lo = F.sky_params[2], hi = F.sky_params[1];
    float disc = smooth01(sat((mu - lo) / (hi - lo)));
    float glow = std::pow(sat(mu), F.sun_glow_exp) * F.sky_params[3];
    c = c + F.sun_disc * (disc + glow);
    return sh_grade(F, c);
}

}  // namespace osk
