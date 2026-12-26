/* Private math helpers for engine/game until core/math.h lands (lead may remap these).
 * Vectors are f32[3]. Matrices are row-major acting on column vectors (D-006):
 * mat4 = f32[16], affine = f32[12] (3x4, last row 0,0,0,1 implied).
 * All names are prefixed gm_ so they cannot collide with core/math.h. */
#ifndef OSK_GAME_MATH_H
#define OSK_GAME_MATH_H

#include <math.h>
#include <osk/types.h>

#define GM_PI 3.14159265358979323846f
#define GM_DEG(d) ((d) * (GM_PI / 180.0f))

static inline f32 gm_minf(f32 a, f32 b) { return a < b ? a : b; }
static inline f32 gm_maxf(f32 a, f32 b) { return a > b ? a : b; }
static inline f32 gm_clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

static inline void gm_set(f32 r[3], f32 x, f32 y, f32 z) { r[0] = x; r[1] = y; r[2] = z; }
static inline void gm_copy(f32 r[3], const f32 a[3]) { r[0] = a[0]; r[1] = a[1]; r[2] = a[2]; }
static inline void gm_add(f32 r[3], const f32 a[3], const f32 b[3]) {
    r[0] = a[0] + b[0]; r[1] = a[1] + b[1]; r[2] = a[2] + b[2];
}
static inline void gm_sub(f32 r[3], const f32 a[3], const f32 b[3]) {
    r[0] = a[0] - b[0]; r[1] = a[1] - b[1]; r[2] = a[2] - b[2];
}
static inline void gm_scale(f32 r[3], const f32 a[3], f32 s) {
    r[0] = a[0] * s; r[1] = a[1] * s; r[2] = a[2] * s;
}
/* r = a + b * s */
static inline void gm_madd(f32 r[3], const f32 a[3], const f32 b[3], f32 s) {
    r[0] = a[0] + b[0] * s; r[1] = a[1] + b[1] * s; r[2] = a[2] + b[2] * s;
}
static inline f32 gm_dot(const f32 a[3], const f32 b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void gm_cross(f32 r[3], const f32 a[3], const f32 b[3]) {
    f32 x = a[1] * b[2] - a[2] * b[1];
    f32 y = a[2] * b[0] - a[0] * b[2];
    f32 z = a[0] * b[1] - a[1] * b[0];
    gm_set(r, x, y, z);
}
static inline f32 gm_len(const f32 a[3]) { return sqrtf(gm_dot(a, a)); }
/* Returns the original length; leaves r zero when the input is (near) zero. */
static inline f32 gm_normalize(f32 r[3], const f32 a[3]) {
    f32 l = gm_len(a);
    if (l > 1e-12f) gm_scale(r, a, 1.0f / l);
    else gm_set(r, 0, 0, 0);
    return l;
}

/* p' = M * (p,1) for a 3x4 affine matrix. */
static inline void gm_xform_point(f32 r[3], const f32 m[12], const f32 p[3]) {
    f32 x = m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3];
    f32 y = m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7];
    f32 z = m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[11];
    gm_set(r, x, y, z);
}
static inline void gm_xform_vec(f32 r[3], const f32 m[12], const f32 v[3]) {
    f32 x = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    f32 y = m[4] * v[0] + m[5] * v[1] + m[6] * v[2];
    f32 z = m[8] * v[0] + m[9] * v[1] + m[10] * v[2];
    gm_set(r, x, y, z);
}

/* Inverse of a general 3x4 affine matrix. Returns 0 when singular. */
static inline int gm_affine_inverse(f32 r[12], const f32 m[12]) {
    f32 a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    f32 A = e * i - f * h, B = f * g - d * i, C = d * h - e * g;
    f32 det = a * A + b * B + c * C;
    if (fabsf(det) < 1e-20f) return 0;
    f32 id = 1.0f / det;
    f32 inv[9] = { A * id, (c * h - b * i) * id, (b * f - c * e) * id,
                   B * id, (a * i - c * g) * id, (c * d - a * f) * id,
                   C * id, (b * g - a * h) * id, (a * e - b * d) * id };
    f32 t[3] = { m[3], m[7], m[11] };
    for (int row = 0; row < 3; row++) {
        r[row * 4 + 0] = inv[row * 3 + 0];
        r[row * 4 + 1] = inv[row * 3 + 1];
        r[row * 4 + 2] = inv[row * 3 + 2];
        r[row * 4 + 3] = -(inv[row * 3 + 0] * t[0] + inv[row * 3 + 1] * t[1] + inv[row * 3 + 2] * t[2]);
    }
    return 1;
}

/* r = a * b (column-vector convention: b applies first). r must not alias a or b. */
static inline void gm_mat4_mul(f32 r[16], const f32 a[16], const f32 b[16]) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            r[i * 4 + j] = a[i * 4 + 0] * b[0 * 4 + j] + a[i * 4 + 1] * b[1 * 4 + j] +
                           a[i * 4 + 2] * b[2 * 4 + j] + a[i * 4 + 3] * b[3 * 4 + j];
}

static inline void gm_mat4_vec4(f32 r[4], const f32 m[16], const f32 v[4]) {
    f32 t[4];
    for (int i = 0; i < 4; i++)
        t[i] = m[i * 4 + 0] * v[0] + m[i * 4 + 1] * v[1] + m[i * 4 + 2] * v[2] + m[i * 4 + 3] * v[3];
    for (int i = 0; i < 4; i++) r[i] = t[i];
}

#endif
