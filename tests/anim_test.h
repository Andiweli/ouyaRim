// Shared helpers for the F2 animation tests (host only, C++17).
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>

static int g_anim_fail = 0;
#define ACHECK(c)                                                                     \
    do {                                                                              \
        if (!(c)) {                                                                   \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            g_anim_fail++;                                                            \
        }                                                                             \
    } while (0)
#define ANEAR(a, b, eps)                                                                                     \
    do {                                                                                                     \
        double _a = (a), _b = (b);                                                                           \
        if (!(std::fabs(_a - _b) <= (eps))) {                                                                \
            std::fprintf(stderr, "%s:%d: NEAR failed: %s=%g %s=%g eps %g\n", __FILE__, __LINE__, #a, _a, #b, _b, \
                         (double)(eps));                                                                     \
            g_anim_fail++;                                                                                   \
        }                                                                                                    \
    } while (0)

// Rotation angle between two unit quaternions. Chord form (4 asin(|a-b|/2)) stays accurate for tiny angles,
// unlike 2 acos(|a.b|), which bottoms out around 0.04 deg for float inputs.
static inline double quat_angle_deg(const double *a, const double *b) {
    double d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    double sg = d < 0 ? -1.0 : 1.0, c2 = 0;
    for (int i = 0; i < 4; i++) c2 += (a[i] - sg * b[i]) * (a[i] - sg * b[i]);
    double h = std::sqrt(c2) / 2;
    if (h > 1) h = 1;
    return 4.0 * std::asin(h) * 57.29577951308232;
}

static inline void quat_axis_angle(double ax, double ay, double az, double deg, double *q) {
    double l = std::sqrt(ax * ax + ay * ay + az * az), h = deg * 3.14159265358979323846 / 360.0;
    q[0] = ax / l * std::sin(h);
    q[1] = ay / l * std::sin(h);
    q[2] = az / l * std::sin(h);
    q[3] = std::cos(h);
}

// Deterministic LCG for repeatable random tests.
struct ARng {
    unsigned long long s = 0x9E3779B97F4A7C15ull;
    double next() {  // [0,1)
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        return (double)(s >> 11) / 9007199254740992.0;
    }
    double range(double a, double b) { return a + (b - a) * next(); }
    void quat(double *q) {
        double l;
        do {
            for (int i = 0; i < 4; i++) q[i] = range(-1, 1);
            l = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
        } while (l < 0.01 || l > 1);
        l = std::sqrt(l);
        for (int i = 0; i < 4; i++) q[i] /= l;
    }
};
