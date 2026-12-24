/* The conversation menu's movie: the speaker's lines and the player's choices. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "game/num.h"
#include "ui/ui_internal.h"
#include "ui/ui_data.h"
#include "ui/ui_swf_int.h"

#define W ui_swf

/* Skyrim.esm GLOB SpeechVeryEasy .. SpeechVeryHard, the same as osk_quest_persuade_skill. */
static const int k_speech_diff[5] = {10, 25, 50, 75, 100};

int osk_ui_talk_speech_check(f32 speech_skill, int difficulty_tier, int has_amulet_bonus) {
    if (difficulty_tier < 0) difficulty_tier = 0;
    if (difficulty_tier > 4) difficulty_tier = 4;
    const f32 eff = speech_skill + (has_amulet_bonus ? 10.0f : 0.0f);
    return eff >= (f32)k_speech_diff[difficulty_tier] ? 1 : 0;
}

/* Skyrim.esm GMST bribe cost: fBribeCostCurve=1.4, fBribeScale=0.5, fBribeSpeechcraftMult=0.1. */
s32 osk_ui_talk_bribe_cost(s32 player_level, f32 speech_skill) {
    if (player_level < 1) player_level = 1;
    const f32 base = powf((f32)player_level, 1.4f) * 20.0f * 0.5f;
    f32 mult = 1.0f - (speech_skill * 0.01f * 0.1f * 4.0f);
    if (!(mult > 0.25f)) mult = 0.25f;
    const s32 cost = osk_s32_of(base * mult + 0.5f);
    return cost < 10 ? 10 : cost;
}

static int has_ci_sub(const char *hay, const char *needle) {
    if (!hay || !needle) return 0;
    const size_t nlen = strlen(needle);
    for (; *hay; hay++)
        if (strncasecmp(hay, needle, nlen) == 0) return 1;
    return 0;
}

void osk_ui_talk_format_choice(const char *text, u8 tag, s32 bribe_cost, char *out, u32 cap) {
    if (!out || !cap) return;
    const char *src = text ? text : "";
    if (tag == OSK_SPEECH_PERSUADE && !has_ci_sub(src, "(Persuade)")) {
        snprintf(out, cap, ui_say("%s (Persuade)"), src);
    } else if (tag == OSK_SPEECH_INTIMIDATE && !has_ci_sub(src, "(Intimidate)")) {
        snprintf(out, cap, ui_say("%s (Intimidate)"), src);
    } else if (tag == OSK_SPEECH_BRIBE && !has_ci_sub(src, "(Bribe")) {
        if (bribe_cost > 0) snprintf(out, cap, ui_say("%s (Bribe: %d Gold)"), src, (int)bribe_cost);
        else snprintf(out, cap, ui_say("%s (Bribe)"), src);
    } else {
        snprintf(out, cap, "%s", src);
    }
}

static struct {
    u32 turn;
    int hiding; /* 1 = fading out */
    int shown;  /* 1 = topic list shown at least once */
    f32 t;
} V;

/* ---- text size ----
 * The movie was drawn for a television. Its own layout does the work: the text fields get a larger format and more width (so
 * lines break where they did), and the list stacks its rows by the height of their fields. Two things are ours. The list
 * stops at the first row that does not fit, counted from the top, which with tall rows can be before the selected one (with
 * the original's size too): here it lays out all of them and rows outside the window are hidden. And a text that would still leave the screen gets smaller. */
#define TALK_MC "DialogueMenu_mc"
#define LIST_MC TALK_MC ".TopicListHolder.List_mc"
#define ROWS 8
#define ROW_SELECTED 4
/* in the list's own units, 0.6 screen pixels each; its corner is at (619, 229) px. The exit button starts at 505 px. */
#define LIST_MID 182.7f      /* the middle of the selected row, whatever its height */
#define LIST_TOP (-120.f)
#define LIST_BOTTOM 440.f
#define LIST_MAX_WIDTH 555.f
/* in DialogueMenu_mc's, 0.75 screen pixels each; its origin is at (450, 232) px */
#define SUB_BOTTOM 355.f
#define SUB_MAX_WIDTH 1180.f
#define SUB_MAX_HEIGHT 190.f /* below the speaker's name */

static struct Field { f32 size, leading, x, y, w, h; } B[ROWS + 3]; /* as the movie has them: the rows, the row that flies off, line, name */
enum { F_COPY = ROWS, F_LINE, F_NAME, F_COUNT };

static const char *field_path(int i, char *b, size_t n) {
    if (i < ROWS) snprintf(b, n, LIST_MC ".Entry%d.textField", i);
    else snprintf(b, n, "%s", i == F_COPY ? TALK_MC ".TopicListHolder.TextCopy_mc.textField" : i == F_LINE ? TALK_MC ".SubtitleText" : TALK_MC ".SpeakerName");
    return b;
}
static SwfVal field(int i) {
    char b[96];
    return swf_path(W.p, field_path(i, b, sizeof b));
}
static f32 num(SwfVal o, const char *k) {
    const f32 v = (f32)swf_tonum(W.p, swf_get(W.p, o, k));
    return isfinite(v) ? v : 0.f;
}
static void fields_read(void) {
    memset(B, 0, sizeof B);
    for (int i = 0; i < F_COUNT; i++) {
        const SwfVal f = field(i);
        if (f.t != SWF_OBJ) continue;
        const SwfVal fmt = swf_method(W.p, f, "getTextFormat", 0, NULL);
        if (fmt.t != SWF_OBJ) continue;
        B[i] = (struct Field){num(fmt, "size"), num(fmt, "leading"), num(f, "_x"), num(f, "_y"), num(f, "_width"), num(f, "_height")};
    }
}
static void field_format(int i, f32 scale, f32 width) {
    if (B[i].size <= 0.f) return;
    const SwfVal f = field(i);
    SwfVal fmt = swf_object(W.p);
    swfm_setn(fmt, "size", B[i].size * scale);
    swfm_setn(fmt, "leading", B[i].leading * scale);
    swf_method(W.p, f, "setTextFormat", 1, &fmt);    /* what it shows, and through it what the movie writes there */
    swf_method(W.p, f, "setNewTextFormat", 1, &fmt);
    swfm_setn(f, "_width", width);
}
/* List_mc.UpdateList: the movie's, with room for every row, then the window. */
static SwfVal update_list(SwfPlayer *p, SwfVal self, int argc, const SwfVal *argv) {
    const SwfVal high = swf_get(p, self, "fListHeight");
    swf_set(p, self, "fListHeight", swf_num(1e6));
    const SwfVal r = swf_method(p, self, "oskUpdateList", argc, argv);
    swf_set(p, self, "fListHeight", high);
    int above = 0, below = 0; /* rows to be seen on either side of the selected one */
    for (int i = 0; i < ROWS; i++) {
        char n[16];
        snprintf(n, sizeof n, "Entry%d", i);
        const SwfVal e = swf_get(p, self, n);
        if (e.t != SWF_OBJ || !swf_tobool(p, swf_get(p, e, "_visible"))) continue;
        const SwfVal f = swf_get(p, e, "textField");
        const f32 y = num(e, "_y");
        if (i != ROW_SELECTED && (y < LIST_TOP || y + num(f, "_y") + num(f, "textHeight") > LIST_BOTTOM)) swf_set(p, e, "_visible", swf_bool(0));
        else if (i < ROW_SELECTED) above++;
        else if (i > ROW_SELECTED) below++;
    }
    const SwfVal arrows = swf_path(p, TALK_MC ".TopicListHolder.ScrollIndicators"), entries = swf_get(p, self, "EntriesA");
    const SwfVal upward = swf_get(p, arrows, "Up"), downward = swf_get(p, arrows, "Down");
    if (entries.t == SWF_OBJ && upward.t == SWF_OBJ && downward.t == SWF_OBJ) {
        const int at = (int)num(self, "iScrollPosition");
        swf_set(p, upward, "_visible", swf_bool(at > above));
        swf_set(p, downward, "_visible", swf_bool((int)num(entries, "length") - at - 1 > below));
    }
    return r;
}
static void list_window(void) {
    const SwfVal list = swf_path(W.p, LIST_MC);
    if (list.t != SWF_OBJ || swf_get(W.p, list, "oskUpdateList").t == SWF_OBJ) return;
    const SwfVal fn = swf_get(W.p, list, "UpdateList");
    if (fn.t != SWF_OBJ) return;
    swf_set(W.p, list, "oskUpdateList", fn);
    swf_set(W.p, list, "UpdateList", swf_func(W.p, update_list));
}
static f32 list_width(f32 scale) {
    const f32 w = B[F_COPY].w;
    return scale <= 1.f ? w : fminf(w * scale, fmaxf(w, LIST_MAX_WIDTH));
}
/* The rows for these choices: at `scale`, or as much smaller as the longest needs to be read whole when it is selected. */
static void size_rows(const OskUiTalk *t, f32 scale) {
    const SwfVal f = field(F_COPY);
    if (t && f.t == SWF_OBJ && B[F_COPY].size > 0.f) {
        for (; scale > OSK_DIALOGUE_FONT_SCALE_MIN; scale -= 0.05f) {
            f32 tall = 0.f;
            field_format(F_COPY, scale, list_width(scale));
            for (u32 i = 0; i < t->n && i < 64; i++) {
                char b[256];
                osk_ui_talk_format_choice(t->choices[i], t->speech_tag ? t->speech_tag[i] : OSK_SPEECH_NONE, t->bribe_cost ? t->bribe_cost[i] : 0, b, sizeof b);
                swfm_sets(f, "text", b);
                tall = fmaxf(tall, num(f, "textHeight"));
            }
            if (tall * 0.5f + 12.f <= LIST_BOTTOM - LIST_MID) break;
        }
        swfm_sets(f, "text", " ");
    }
    scale = fmaxf(scale, OSK_DIALOGUE_FONT_SCALE_MIN);
    for (int i = 0; i <= F_COPY; i++) field_format(i, scale, list_width(scale));
}
/* The spoken line: wider as it grows, never lower than above the buttons, smaller when it is very long. */
static void size_line(f32 scale) {
    const SwfVal f = field(F_LINE);
    const struct Field *b = &B[F_LINE];
    if (f.t != SWF_OBJ || b->size <= 0.f) return;
    const f32 w = scale <= 1.f ? b->w : fminf(b->w * scale, fmaxf(b->w, SUB_MAX_WIDTH));
    f32 h = 0.f;
    for (;; scale -= 0.05f) {
        field_format(F_LINE, scale, w);
        h = num(f, "_height");
        if (h <= SUB_MAX_HEIGHT || scale <= 0.5f) break;
    }
    swfm_setn(f, "_x", b->x + (b->w - w) * 0.5f);
    swfm_setn(f, "_y", fminf(b->y, SUB_BOTTOM - h));
}
/* The speaker's name, level with the arrow and no nearer to the choices. */
static void size_name(f32 scale) {
    const SwfVal f = field(F_NAME);
    const struct Field *b = &B[F_NAME];
    if (f.t != SWF_OBJ || b->size <= 0.f) return;
    const f32 w = b->w * fmaxf(scale, 1.f);
    field_format(F_NAME, scale, w);
    swfm_setn(f, "_x", b->x + b->w - w);
    swfm_setn(f, "_y", b->y - (num(f, "_height") - b->h) * 0.5f);
}

static void say_name(const OskUiTalk *t) {
    SwfVal v = swfm_str(t->speaker ? t->speaker : "");
    swf_delegate(W.p, "SetSpeakerName", 1, &v);
    size_name(osk_ui_dialogue_font_scale());
}

static void talk_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)};
    memset(&V, 0, sizeof V);
    swfm_call("DialogueMenu_mc.InitExtensions", 0, NULL);
    swfm_call("DialogueMenu_mc.SetPlatform", 2, plat);
    fields_read();
    list_window();
    size_rows(NULL, osk_ui_dialogue_font_scale());
    if (W.ctx->talk) say_name(W.ctx->talk);
}

static void talk_tick(f32 dt) {
    const OskUiTalk *t = W.ctx->talk;
    if (!t || !t->active) {
        if (!V.hiding) swf_delegate(W.p, "StartHideMenu", 0, NULL);
        V.hiding = 1;
        V.t += dt;
        if (V.t > 1.f) swfm_go(OSK_UI_NONE);
        return;
    }
    if (V.hiding) { /* the next conversation began before this one had faded */
        swfm_go(OSK_UI_NONE);
        return;
    }
    /* DialogueMenu.swf clears bAllowProgress on TopicClicked AND if the player presses Cross while the list is still
     * sliding in (eMenuState == 3), only re-arming it via NotifyVoiceReady's 750 ms timer. When a topic has no spoken
     * line, is skipped early, or receives a press mid-transition, the list settles in TOPIC_LIST_SHOWN (1) with
     * bAllowProgress == false and every choice becomes permanently unclickable. Keep it armed whenever idle in state 1. */
    if (!t->speaking) {
        SwfVal dm = swf_path(W.p, "DialogueMenu_mc");
        if (swf_tonum(W.p, swf_get(W.p, dm, "eMenuState")) == 1.0 &&
            !swf_tobool(W.p, swf_get(W.p, dm, "bAllowProgress"))) {
            swf_call(W.p, "DialogueMenu_mc.SetAllowProgress", 0, NULL);
            swf_set(W.p, dm, "bAllowProgress", swf_bool(1));
        }
    }
    if (t->turn == V.turn) return;
    V.turn = t->turn;
    if (t->speaking) {
        SwfVal v = swfm_str(t->line);
        swf_delegate(W.p, "ShowDialogueText", 1, &v);
        size_line(osk_ui_dialogue_font_scale());
        swf_delegate(W.p, "NotifyVoiceReady", 0, NULL);
        return;
    }
    SwfVal a[64 * 3 + 1], show[2] = {swf_bool(!V.shown), swf_bool(0)};
    V.shown = 1;
    u32 n = 0;
    for (u32 i = 0; i < t->n && i < 64; i++) {
        char fmt[256];
        const u8 tag = t->speech_tag ? t->speech_tag[i] : OSK_SPEECH_NONE;
        const s32 bcost = t->bribe_cost ? t->bribe_cost[i] : 0;
        osk_ui_talk_format_choice(t->choices[i], tag, bcost, fmt, sizeof fmt);
        a[n++] = swfm_str(fmt);
        a[n++] = swf_bool(t->fresh[i]);
        a[n++] = swf_num(i);
    }
    a[n++] = swf_num(-1);
    swf_delegate(W.p, "HideDialogueText", 0, NULL);
    size_rows(t, osk_ui_dialogue_font_scale()); /* before the list measures its rows */
    swf_delegate(W.p, "PopulateDialogueList", (int)n, a);
    swf_delegate(W.p, "ShowDialogueList", 2, show);
}

static void talk_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    const OskUiTalk *t = W.ctx->talk;
    (void)id;
    if (!strcmp(n, "FadeDone")) swfm_go(OSK_UI_NONE);
    if (!t || !t->active || V.hiding) return;
    if (!strcmp(n, "SkipText")) t->skip();
    else if (!strcmp(n, "TopicClicked") && argc) {
        const u32 before = t->turn;
        t->choose((u32)swf_tonum(W.p, argv[0]));
        /* If choose() could not start a line (e.g. failed re-pick), DialogueMenu.swf already moved eMenuState to
         * TOPIC_CLICKED (2) and locked bAllowProgress = false; re-arm the list so the menu never soft-locks. */
        const OskUiTalk *after = W.ctx->talk;
        if (after && after->active && !after->speaking && after->turn == before) {
            SwfVal dm = swf_path(W.p, "DialogueMenu_mc");
            swf_set(W.p, dm, "eMenuState", swf_num(1));
            swf_call(W.p, "DialogueMenu_mc.SetAllowProgress", 0, NULL);
            swf_set(W.p, dm, "bAllowProgress", swf_bool(1));
        }
    }
    else if (!strcmp(n, "CloseMenu")) {
        V.hiding = 1;
        t->leave();
    }
}
const SwfMenu swf_menu_talk = {talk_open, talk_request, NULL, talk_tick, NULL, NULL};
