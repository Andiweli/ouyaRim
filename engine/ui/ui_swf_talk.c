/* The conversation menu's movie: the speaker's lines and the player's choices. */
#include <string.h>

#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf

static struct {
    u32 turn;
    int hiding; /* 1 = fading out */
    int shown;  /* 1 = topic list shown at least once */
    f32 t;
} V;

static void say_name(const OskUiTalk *t) {
    SwfVal v = swfm_str(t->speaker ? t->speaker : "");
    swf_delegate(W.p, "SetSpeakerName", 1, &v);
}

static void talk_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)};
    memset(&V, 0, sizeof V);
    swfm_call("DialogueMenu_mc.InitExtensions", 0, NULL);
    swfm_call("DialogueMenu_mc.SetPlatform", 2, plat);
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
        if ((int)swf_tonum(W.p, swf_get(W.p, dm, "eMenuState")) == 1 &&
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
        swf_delegate(W.p, "NotifyVoiceReady", 0, NULL);
        return;
    }
    SwfVal a[64 * 3 + 1], show[2] = {swf_bool(!V.shown), swf_bool(0)};
    V.shown = 1;
    u32 n = 0;
    for (u32 i = 0; i < t->n && i < 64; i++) {
        a[n++] = swfm_str(t->choices[i]);
        a[n++] = swf_bool(t->fresh[i]);
        a[n++] = swf_num(i);
    }
    a[n++] = swf_num(-1);
    swf_delegate(W.p, "HideDialogueText", 0, NULL);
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
