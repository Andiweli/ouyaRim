// Unit checks for the osk-view shading mirror (shade.h), weather parsing (weather.h) and PNG I/O. Owner: E2.
#include "png_io.h"
#include "shade.h"
#include "weather.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace osk;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static bool near(float a, float b, float e = 1e-4f) { return std::fabs(a - b) <= e; }

int main() {
    ShFrame F;
    // Skyrim fog: near 1200, far 60000, power 0.4, max 0.84
    F.set_fog(1200, 60000, 0.4f, 0.84f);
    CHECK(near(sh_fog(F, 1000).f, 0));
    CHECK(near(sh_fog(F, 1200 + 0.5f * 58800).f, std::pow(0.5f, 0.4f)));
    CHECK(near(sh_fog(F, 1e6f).f, 0.84f));
    F.fog_near = v3(0, 0, 0); F.fog_far = v3(1, 1, 1);
    CHECK(near(sh_fog(F, 1e6f).c.x, 0.84f));
    // DALC: exact on the axes when the per-axis means agree. Opposite-axis convention (engine/env, W2): the colour
    // stored under x+ lights normals facing -x.
    V3 d[6] = {v3(1, 0, 0), v3(0, 0, 0), v3(1, 0, 0), v3(0, 0, 0), v3(1, 0, 0), v3(0, 0, 0)};
    F.set_dalc(d);
    CHECK(near(sh_ambient(F, v3(-1, 0, 0)).x, 1));
    CHECK(near(sh_ambient(F, v3(1, 0, 0)).x, 0));
    CHECK(near(sh_ambient(F, v3(0, 0, -1)).x, 1));
    // grade: identity parameters -> identity matrix
    sh_build_grade(F, 1, v3(0, 0, 0), 0, 1, 1, 0.5f);
    V3 g = sh_grade(F, v3(0.2f, 0.4f, 0.6f));
    CHECK(near(g.x, 0.2f) && near(g.y, 0.4f) && near(g.z, 0.6f));
    // saturation 0 -> grey = luma
    sh_build_grade(F, 0, v3(0, 0, 0), 0, 1, 1, 0.5f);
    g = sh_grade(F, v3(1, 0, 0));
    CHECK(near(g.x, 0.2125f) && near(g.y, 0.2125f) && near(g.z, 0.2125f));
    // contrast 2 around 0.5: 0.75 -> 1.0
    sh_build_grade(F, 1, v3(0, 0, 0), 0, 1, 2, 0.5f);
    CHECK(near(sh_grade(F, v3(0.75f, 0.75f, 0.75f)).x, 1.0f));
    // soft light: zero wrap -> zero term
    CHECK(near(sh_soft_light(F, v3(0, 0, 1), 0).x, 0));
    // time of day weights
    float w[4];
    tod_weights(12, w); CHECK(near(w[1], 1));
    tod_weights(2, w); CHECK(near(w[3], 1));
    tod_weights(7.75f, w); CHECK(near(w[0], 1));
    // PNG round trip
    unsigned char px[2 * 2 * 3] = {1, 2, 3, 250, 128, 0, 7, 8, 9, 0, 255, 77};
    const char *path = "oskview_shade_test.png";
    CHECK(png_write(path, 2, 2, px));
    Image im;
    CHECK(png_read(path, im));
    CHECK(im.w == 2 && im.h == 2 && im.rgb.size() == 12);
    bool same = true;
    for (int i = 0; i < 12; i++) same &= im.rgb[i] == px[i];
    CHECK(same);
    std::remove(path);
    std::printf(fails ? "oskview_shade_test: %d failures\n" : "oskview_shade_test: ok\n", fails);
    return fails ? 1 : 0;
}
