/* The conversation menu's movie: the speaker's lines and the player's choices. */
#include <string.h>

#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf

static struct {
    u32 turn;
    int hiding; /* 1 = fading out */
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
    if (t->turn == V.turn) return;
    V.turn = t->turn;
    if (t->speaking) {
        SwfVal v = swfm_str(t->line);
        swf_delegate(W.p, "ShowDialogueText", 1, &v);
        swf_delegate(W.p, "NotifyVoiceReady", 0, NULL);
        return;
    }
    SwfVal a[16 * 3 + 1], show[2] = {swf_bool(1), swf_bool(0)};
    u32 n = 0;
    for (u32 i = 0; i < t->n && i < 16; i++) {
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
    else if (!strcmp(n, "TopicClicked") && argc) t->choose((u32)swf_tonum(W.p, argv[0]));
    else if (!strcmp(n, "CloseMenu")) {
        V.hiding = 1;
        t->leave();
    }
}
const SwfMenu swf_menu_talk = {talk_open, talk_request, NULL, talk_tick, NULL, NULL};
