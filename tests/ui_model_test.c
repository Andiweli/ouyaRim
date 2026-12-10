/* The models the menus show (engine/ui/ui_model.h): where they land on the screen, how they stand. */
#include "core_check.h"
#include "ui/ui_model.h"

#include <math.h>

static const OskUiModelPlace k_place = {{-22, -500, 12}, 1.5f};
static const f32 k_still[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};

static void to_screen(const OskFrameView *v, const f32 w[12], f32 x, f32 y, f32 z, f32 out[3]) {
    f32 p[4], c[4];
    for (int i = 0; i < 3; i++) p[i] = w[i * 4] * x + w[i * 4 + 1] * y + w[i * 4 + 2] * z + w[i * 4 + 3];
    for (int i = 0; i < 4; i++) c[i] = v->view_proj[i * 4] * p[0] + v->view_proj[i * 4 + 1] * p[1] + v->view_proj[i * 4 + 2] * p[2] + v->view_proj[i * 4 + 3];
    CHECK(c[3] > 0 && c[2] >= 0 && c[2] <= c[3]);
    out[0] = (c[0] / c[3] * 0.5f + 0.5f) * 960;
    out[1] = (0.5f - c[1] / c[3] * 0.5f) * 544;
    out[2] = c[2] / c[3];
}
static int near(f32 a, f32 b, f32 e) { return fabsf(a - b) <= e; }

int main(void) {
    OskFrameView v;
    osk_ui_model_camera(&v);
    CHECK(v.interior && !v.light_sets && !v.point_light_count);
    for (int i = 0; i < 16; i++) { /* view_proj is proj * view */
        f32 s = 0;
        for (int k = 0; k < 4; k++) s += v.proj[i / 4 * 4 + k] * v.view[k * 4 + i % 4];
        CHECK(near(s, v.view_proj[i], 1e-4f * (1 + fabsf(s))));
    }
    OskRecInvm m = {0};
    f32 w[12], a[3], b[3];
    m.zoom = 1;
    m.sphere[0] = 3, m.sphere[1] = -40, m.sphere[2] = 7, m.sphere[3] = 25;
    osk_ui_model_matrix(&m, &k_place, k_still, w);
    to_screen(&v, w, 3, -40, 7, a); /* its middle: measured in the game's pictures at 1290, 364 of 1920x1088 */
    CHECK(near(a[0], 645, 2) && near(a[1], 182, 2));
    to_screen(&v, w, 3, -40, 8, b);
    CHECK(b[1] < a[1] && near(b[0], a[0], 0.1f)); /* z is up */
    to_screen(&v, w, 2, -40, 7, b);
    CHECK(b[0] > a[0]); /* seen from its +y side */
    to_screen(&v, w, 3, -39, 7, b);
    CHECK(b[2] < a[2]);
    for (int i = 0; i < 3; i++) CHECK(near(sqrtf(w[i * 4] * w[i * 4] + w[i * 4 + 1] * w[i * 4 + 1] + w[i * 4 + 2] * w[i * 4 + 2]), 1.5f * 12.5f / 25, 1e-4f));
    m.rot[0] = 4712; /* the iron dagger's: the blade, along +y in its file, points up */
    m.rot[1] = 6283;
    osk_ui_model_matrix(&m, &k_place, k_still, w);
    to_screen(&v, w, 3, -40, 7, a);
    to_screen(&v, w, 3, -20, 7, b);
    CHECK(near(a[0], 645, 2) && near(b[0], a[0], 1) && b[1] < a[1] - 50);
    m.sphere[3] = 0; /* nothing known: no division by 0 */
    osk_ui_model_matrix(&m, &k_place, k_still, w);
    CHECK(isfinite(w[0]));
    const OskFrameView *view;
    OskDrawList *list;
    osk_ui_model_tick(NULL, &v, 0.1f); /* no menu, no data */
    CHECK(!osk_ui_model_draws(&view, &list));
    puts("ok");
    return 0;
}
