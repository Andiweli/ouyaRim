/* The conversation menu's movie: the speaker's lines and the player's choices. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "ui/ui_internal.h"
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
    if (mult < 0.25f) mult = 0.25f;
    s32 cost = (s32)floorf(base * mult + 0.5f);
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
        snprintf(out, cap, "%s (Persuade)", src);
    } else if (tag == OSK_SPEECH_INTIMIDATE && !has_ci_sub(src, "(Intimidate)")) {
        snprintf(out, cap, "%s (Intimidate)", src);
    } else if (tag == OSK_SPEECH_BRIBE && !has_ci_sub(src, "(Bribe")) {
        if (bribe_cost > 0) snprintf(out, cap, "%s (Bribe: %d Gold)", src, (int)bribe_cost);
        else snprintf(out, cap, "%s (Bribe)", src);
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
