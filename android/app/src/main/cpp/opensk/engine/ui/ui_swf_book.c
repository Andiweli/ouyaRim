/* Reading: the book lies open in 3D (ui_model.c), Skyrim's own page movie (book.swf) is drawn onto its two pages, and its
 * book menu (bookmenu.swf) has the bottom bar. A note is a single sheet. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <osk/hash.h>
#include "ui/ui_data.h"
#include "ui/ui_internal.h"
#include "ui/ui_model.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
/* a page as the movie's units see it: its size, and where the text's corner is on it; a book's, a note's */
static const struct { f32 w, h, left, top; } k_page[2] = {{385, 515, 42, 16}, {495, 531, 28, 30}};
#define SHARP 0.834f   /* stage -> screen, about: the size its letters are picked for */
#define FADE 0.12f
#define TEXT_MAX (96u << 10)

static struct {
    u32 form, ref;   /* ref: it lies in the world, 0 = carried */
    int take, steal; /* the button */
    OskUiScreen back;
    OskRecUbok model;
    SwfSide s;
    f32 t, turned;   /* since it was opened; since a page was turned */
    char *text;
} B;

/* Skyrim's pictures in the text are only the big first letters: "<img src='img://.../T_letter.png' ...>". */
static char *page_text(const char *in, u32 n) {
    char *out = malloc(n * 2u + 16u), *o = out;
    if (!out) return NULL;
    for (const char *p = in; *p && (u32)(o - out) < n * 2u - 64u;) {
        if (!strncmp(p, "<img", 4)) {
            const char *end = strchr(p, '>'), *l = strstr(p, "_letter");
            if (!l) l = strstr(p, "_Letter");
            if (!end) break;
            if (l && l < end && l > p) o += snprintf(o, 48, "<font size='44'>%c</font>", l[-1]);
            p = end + 1;
        } else if (*p == '\r') p++;
        else *o++ = *p++;
    }
    *o = 0;
    return out;
}
static char *text_of(u32 form) {
    OskRecBook r;
    const OskRecLookup *t = ui_tab("STRL");
    char *raw = t && ui_row("BOOK", form, &r, sizeof r) && r.text ? malloc(TEXT_MAX) : NULL, *out = NULL;
    if (raw && osk_rec_lookup_str(t, r.text, raw, TEXT_MAX) && raw[0]) out = page_text(raw, (u32)strlen(raw));
    free(raw);
    return out;
}

static SwfVal nothing(void *user, SwfPlayer *p, const char *name, int argc, const SwfVal *argv) {
    (void)user, (void)p, (void)name, (void)argc, (void)argv;
    return swf_undef();
}
static void book_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)}, take[2] = {swf_bool(B.take), swf_bool(B.steal)};
    swfm_call("InitExtensions", 0, NULL);
    swfm_call("SetPlatform", 2, plat);
    swf_delegate(W.p, "ShowTakeButton", 2, take);
    if (!ui_swf_side_open(&B.s, "book", nothing)) return;
    SwfVal a[2] = {swf_string(B.s.p, B.text ? B.text : ""), swf_bool(B.model.note)};
    swf_delegate(B.s.p, "SetBookText", 2, a);
    ui_swf_sound(B.model.note ? "ITMNoteOpen" : "ITMBookOpenSD");
}
static void book_close(void) {
    ui_swf_side_close(&B.s);
    free(B.text);
    B.text = NULL;
}
static void leave(void) {
    ui_swf_sound(B.model.note ? "ITMNoteClose" : "ITMBookCloseSD");
    swfm_go(B.back);
}
static void turn_page(int by) {
    if (!B.s.p) return;
    SwfVal a = swf_num(B.model.note ? by : by * 2);
    if (!swf_tobool(B.s.p, swf_call(B.s.p, "BookMenu_mc.TurnPage", 1, &a))) return;
    B.turned = 0;
    ui_swf_sound(B.model.note ? "ITMNotePageTurn" : by > 0 ? "ITMBookPageTurnForwardSD" : "ITMBookPageTurnBackwardSD");
}
static void book_tick(f32 dt) {
    B.t += dt;
    B.turned += dt;
    if (B.s.p) swf_advance(B.s.p, dt);
}
static int book_buttons(u32 pressed) {
    if (pressed & (OSK_BTN_CIRCLE | OSK_BTN_START)) leave();
    else if (pressed & OSK_BTN_CROSS && B.take) {
        if (W.ctx->take_book) W.ctx->take_book(B.ref);
        leave();
    } else if (pressed & (OSK_BTN_RIGHT | OSK_BTN_R)) turn_page(1);
    else if (pressed & (OSK_BTN_LEFT | OSK_BTN_L)) turn_page(-1);
    return 1;
}
static void book_request(const char *n, SwfVal id, int argc, const SwfVal *argv) { (void)n, (void)id, (void)argc, (void)argv; }

/* ---- its pages ---- */
static int s_right;
static f32 s_alpha;
static void on_page(void *user, const SwfQuad *q) {
    (void)user;
    SwfQuad o = *q;
    for (int k = 0; k < 4; k++) osk_ui_book_point(s_right, (q->x[k] / SHARP + k_page[B.model.note].left) / k_page[B.model.note].w, (q->y[k] / SHARP + k_page[B.model.note].top) / k_page[B.model.note].h, &o.x[k], &o.y[k]);
    o.axis = 0;
    o.rgba = (q->rgba & 0xFFFFFFu) | (u32)((f32)(q->rgba >> 24) * s_alpha) << 24;
    if (q->img == SWF_BUTTONS) return;
    ui_swf_quad(q->img >= 0 && (u32)q->img < B.s.nimg ? B.s.img[q->img] : 0, &o);
}
static void book_draw(void) {
    const float w = k_page[B.model.note].w * SHARP, h = k_page[B.model.note].h * SHARP, clip[4] = {-w, -h, w, h};
    if (!B.s.p || !osk_ui_book_shown()) return;
    s_alpha = B.turned < FADE ? B.turned / FADE : 1;
    const double at = swf_tonum(B.s.p, swf_path(B.s.p, "BookMenu_mc.iLeftPageNumber")) - swf_tonum(B.s.p, swf_path(B.s.p, "BookMenu_mc.iPageSetIndex"));
    for (int side = 0; side < (B.model.note ? 1 : 2); side++) {
        SwfVal a = swf_num(at + side);
        swf_call(B.s.p, "BookMenu_mc.ShowPageAtOffset", 1, &a);
        s_right = side;
        swf_draw_at(B.s.p, SHARP, 0, 0, clip, on_page, NULL);
    }
}
const SwfMenu swf_menu_book = {book_open, book_request, book_buttons, book_tick, book_close, book_draw};

void osk_ui_book_pose(OskUiBookPose *p) {
    p->model = B.model.model_key;
    p->note = B.model.note;
    p->journal = B.model.journal;
    p->opened = B.t;
}
int osk_ui_open_book(u32 form, u32 ref, int take, int steal) {
    char *text = text_of(form);
    if (!text) return 0;
    free(B.text);
    B.text = text;
    B.form = form;
    B.ref = ref;
    B.take = take;
    B.steal = steal;
    B.t = 0;
    B.turned = FADE;
    if (!ui_row("UBOK", form, &B.model, sizeof B.model)) B.model.model_key = osk_path_key("meshes/clutter/books/book02/character assets/book02.nif");
    B.back = osk_ui_screen() == OSK_UI_INVENTORY ? OSK_UI_INVENTORY : OSK_UI_NONE;
    if (B.back) swfm_go(OSK_UI_BOOK);
    else osk_ui_open(OSK_UI_BOOK);
    return 1;
}
