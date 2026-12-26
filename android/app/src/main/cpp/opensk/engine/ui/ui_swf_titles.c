/* The opening's titles: Skyrim's own movie (titles.swf), one picture sequence at a time, over the game. */
#include <stdio.h>

#include "core/log.h"
#include "ui/ui_swf.h"
#include "ui/ui_swf_int.h"

static struct { SwfSide s; int on, prewarmed; f32 t; } T;

static SwfVal nothing(void *user, SwfPlayer *p, const char *name, int argc, const SwfVal *argv) {
    (void)user, (void)p, (void)name, (void)argc, (void)argv;
    return swf_undef();
}
void osk_ui_titles_prewarm(void) {
    if (T.on || T.prewarmed) return;
    T.prewarmed = ui_swf_side_open(&T.s, "titles", nothing);
}
void osk_ui_titles(int show) {
    if (show == T.on) return;
    if (!show) {
        ui_swf_side_close(&T.s);
        T.on = 0;
        T.prewarmed = 0;
        T.t = 0.f;
        return;
    }
    if (T.prewarmed) {
        T.on = 1;
        T.prewarmed = 0;
    } else {
        T.on = ui_swf_side_open(&T.s, "titles", nothing);
    }
    T.t = 0.f;
    if (!T.on) OSK_LOGW("titles: no movie");
}
void osk_ui_title(const char *name) {
    char path[64];
    if (!T.on) return;
    snprintf(path, sizeof path, "%s.gotoAndPlay", name);
    SwfVal a = swf_num(2);
    for (char *c = path; *c && *c != '.'; c++)
        if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
    swf_call(T.s.p, path, 1, &a);
    T.t = 0.f;
}
static void emit(void *user, const SwfQuad *q) {
    (void)user;
    ui_swf_quad(q->img >= 0 && (u32)q->img < T.s.nimg ? T.s.img[q->img] : 0, q);
}
void osk_ui_titles_draw(f32 dt) {
    if (!T.on) return;
    swf_advance(T.s.p, dt);
    if ((T.t += dt) > 60.f) { /* the script that shows them is gone */
        osk_ui_titles(0);
        return;
    }
    swf_draw(T.s.p, emit, NULL);
}
