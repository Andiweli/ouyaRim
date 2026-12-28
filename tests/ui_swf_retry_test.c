/* A menu whose pictures find no memory for a moment: it is tried again and comes, and one that never comes is plain only until it
 * is closed. (It used to stay plain text for the rest of the session.) Needs converted data (OSK_DATA); without it nothing to do. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/thread.h"
#include "ui/ui.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf.h"
#include "ui/ui_swf_int.h"

static int s_fail, s_up, s_rooms, s_bad;
static int image(const SwfImage *im) {
    (void)im;
    if (s_fail > 0) { s_fail--; return -1; }
    return ++s_up;
}
static void image_free(int id) { (void)id; }
static void poly(int id, const SwfQuad *q) { (void)id, (void)q; }
static void room(void) { s_rooms++; }
#define CHECK(c) do { if (!(c)) printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), s_bad++; } while (0)

/* Seconds until its pictures are up, -1 = the built-in menu */
static float opens(OskUiScreen s) {
    static OskInput in;
    static OskUiContext ctx;
    OskUiScreen now = s;
    const int before = s_up;
    for (int i = 0; i < 1200; i++) {
        SwfResult r;
        if (!ui_swf_update(now, &in, 0, &ctx, 1.f / 60.f, &r)) return -1.f;
        if (s_up > before && !s_fail) return (float)i / 60.f;
        osk_thread_sleep_us(500);
    }
    return 99.f;
}
int main(void) {
    static const OskUiSwfHost host = {image, image_free, poly, NULL, NULL, NULL, room};
    const char *root = getenv("OSK_DATA");
    char path[400];
    snprintf(path, sizeof path, "%s/sleepwaitmenu.oswz", root ? root : "");
    FILE *f = root ? fopen(path, "rb") : NULL;
    if (!f) { printf("no data: skipped\n"); return 0; }
    fclose(f);
    snprintf(path, sizeof path, "%s/", root);
    osk_ui_swf_init(path, &host);
    s_fail = 2;
    const float t = opens(OSK_UI_WAIT);
    CHECK(t >= .4f && t < 3.f && s_rooms == 2);
    osk_ui_swf_tick(); /* no screen is open: closed */
    s_fail = 100000;
    CHECK(opens(OSK_UI_WAIT) < 0.f && !osk_ui_swf_has(OSK_UI_WAIT));
    osk_ui_swf_tick();
    s_fail = 0;
    CHECK(osk_ui_swf_has(OSK_UI_WAIT) && opens(OSK_UI_WAIT) >= 0.f);
    printf("%s: came after %.2f s\n", s_bad ? "FAILED" : "ok", (double)t);
    return s_bad != 0;
}
