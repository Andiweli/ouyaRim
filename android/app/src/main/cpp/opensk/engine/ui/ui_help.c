/* The game's own help: the boxes that explain a thing the first time it is met, and the manual in the journal's system
 * page. Every title and text is a message in the player's data; only which one belongs where is here, as in TESV.exe. */
#include <stdio.h>
#include <string.h>

#include "game/settings.h"
#include "ui/ui_data.h"
#include "ui/ui_help.h"
#include "ui/ui_internal.h"

/* ---- the controls' names in a text: "Press [Activate] to ..." ---- */
static const char *button_word(u32 b) {
    switch (b) {
    case OSK_BTN_CROSS: return "O";
    case OSK_BTN_CIRCLE: return "A";
    case OSK_BTN_SQUARE: return "U";
    case OSK_BTN_TRIANGLE: return "Y";
    case OSK_BTN_L: return "L2";
    case OSK_BTN_R: return "R2";
    case OSK_BTN_UP: return "Up";
    case OSK_BTN_DOWN: return "Down";
    case OSK_BTN_LEFT: return "Left";
    case OSK_BTN_RIGHT: return "Right";
    case OSK_BTN_SELECT: return "L3";
    default: return "R3";
    }
}
static const char *control_word(const char *t, u32 n, int menu) {
    static const char *const k_fixed[][2] = {
        {"Look", "the right stick"}, {"Move", "the left stick"}, {"Favorites", "Up"}, {"Pause", "R3"}, {"Wait", "Right"},
        {"Accept", "O"}, {"Cancel", "A"}, {"RotatePick", "the left stick"}, {"RotateLock", "the right stick"}, {"LeftEquip", "L2"},
        {"RightEquip", "R2"}, {"ChargeItem", "L3"}, {"XButton", "U"}, {"YButton", "Y"}, {"NextPage", "R2"}, {"PrevPage", "L2"},
        {"Rotate", "the right stick"}, {"Left", "Left"}, {"Right", "Right"},
    };
    if (menu && n == 8 && !strncmp(t, "Activate", 8)) return "O"; /* the menus' keys are never moved */
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k_fixed); i++)
        if (strlen(k_fixed[i][0]) == n && !strncmp(k_fixed[i][0], t, n)) return ui_say(k_fixed[i][1]);
    for (int i = 0; i < OSK_ACT_COUNT; i++) {
        const char *a = osk_ui_controls_action_name(i);
        if (strlen(a) == n && !strncmp(a, t, n)) { /* L1 sprints and R1 shouts beside the Vita's buttons */
            const u32 b = osk_ui_settings()->keybinds[i];
            return i == OSK_ACT_SPRINT && b == OSK_BTN_CIRCLE ? "L1" : i == OSK_ACT_SHOUT && b == OSK_BTN_RIGHT ? "R1" : ui_say(button_word(b));
        }
    }
    return NULL;
}
static void names(char *out, u32 cap, const char *t, int menu) {
    u32 o = 0;
    while (*t && o + 1 < cap) {
        const char *e = *t == '[' ? strchr(t, ']') : NULL;
        if (!e) {
            if (*t != '\r') out[o++] = *t;
            t++;
            continue;
        }
        const u32 n = (u32)(e - t - 1);
        const char *w = control_word(t + 1, n, menu);
        o += (u32)snprintf(out + o, cap - o, "%.*s", w ? (int)strlen(w) : (int)n, w ? w : t + 1);
        if (o >= cap) o = cap - 1;
        t = e + 1;
    }
    out[o] = 0;
}
void osk_ui_control_names(char *out, u32 cap, const char *text) { names(out, cap, text, 0); }

/* What the player set in the settings' control list: his buttons become the ones the game listens to. */
void osk_ui_controls_apply(OskInput *in) {
    u32 plain[OSK_ACT_COUNT], all = 0;
    const u32 *mine = osk_ui_settings()->keybinds, b = in->buttons, p = in->pressed;
    osk_ui_controls_defaults(plain);
    for (int i = 0; i < OSK_ACT_COUNT; i++) all |= plain[i];
    in->buttons &= ~all, in->pressed &= ~all;
    for (int i = 0; i < OSK_ACT_COUNT; i++) {
        const u32 to = i == OSK_ACT_SHOUT ? OSK_BTN_EXT_R2 : plain[i];
        if (b & mine[i]) in->buttons |= to;
        if (p & mine[i]) in->pressed |= to;
    }
}

/* ---- the manual, in the order of the console's form list (FLST 00000165) ---- */
static const u32 k_manual[] = {
    0x170EF, 0xF7EA4, 0xF810F, 0xF810D, 0xF8111, 0x10D9A7, 0x10D9AD, 0xF8113, 0xFCEF0, 0x10DEA8, 0x10FC32, 0x10C330, 0xF7EA2, 0x10E003,
    0xF7EA5, 0x10D9A2, 0x10D9A9, 0xF7CBA, 0x10D9AE, 0x10D9A6, 0x10D9A5, 0xF77EE, 0x10D9AF, 0x10D9A8, 0xCF27F, 0xCF289, 0x10D9AA, 0x10D9AC,
    0x10D9AB, 0x10705D, 0xF81DC, 0x106BD6, 0x184, 0xF627A, 0xCF288, 0x10701F, 0xCF2C1, 0x10701E, 0x10D9A4, 0x10C1D6, 0x10D9A3, 0x10C332,
};
static int message(u32 form, char *title, u32 tcap, char *text, u32 cap, int menu) {
    static char raw[OSK_UI_HELP_TEXT];
    OskRecMesg m;
    if (!ui_row("MESG", form, &m, sizeof m)) return 0;
    if (title) ui_stru(m.title, title, tcap);
    if (text) ui_stru(m.text, raw, sizeof raw), names(text, cap, raw, menu);
    return 1;
}
u32 osk_ui_help_count(void) { return OSK_ARRAY_COUNT(k_manual); }
int osk_ui_help_topic(u32 i, char *title, u32 tcap, char *text, u32 cap) {
    return i < OSK_ARRAY_COUNT(k_manual) && message(k_manual[i], title, tcap, text, cap, 0);
}

/* ---- the first time ---- */
static const struct { u32 form; u8 menu; } k_first[OSK_HELP_COUNT] = {
    [OSK_HELP_LOCKPICKING] = {0x17C, 1}, [OSK_HELP_FORGE] = {0xF7C3F, 1}, [OSK_HELP_COOKING] = {0x10D9A4, 1}, [OSK_HELP_SMELTER] = {0xFFCDD, 1},
    [OSK_HELP_TANNING] = {0x10701D, 1}, [OSK_HELP_ENCHANTING] = {0xF77ED, 1}, [OSK_HELP_GRINDSTONE] = {0xF7C3E, 1},
    [OSK_HELP_WORKBENCH] = {0xF7C3D, 1}, [OSK_HELP_ALCHEMY] = {0xF7C3C, 1}, [OSK_HELP_BARTER] = {0x10705B, 1}, [OSK_HELP_LEVEL_UP] = {0x178, 1},
    [OSK_HELP_WORLD_MAP] = {0xF7EA6, 1}, [OSK_HELP_JOURNAL] = {0xF7EA3, 1}, [OSK_HELP_LOW_HEALTH] = {0x10CC2A, 0},
    [OSK_HELP_LOW_MAGICKA] = {0x10CC2C, 0}, [OSK_HELP_LOW_STAMINA] = {0x10CC2B, 0}, [OSK_HELP_JAIL] = {0x10E000, 0},
    [OSK_HELP_FOLLOWER] = {0x10E004, 0}, [OSK_HELP_RECHARGE] = {0x10F718, 1}, [OSK_HELP_FAVORITES] = {0x10FE3D, 0},
};
static u32 s_seen;
static int s_on;
OSK_STATIC_ASSERT(OSK_HELP_COUNT <= 32, "the first-time boxes seen are bits of one word in the save");

void osk_ui_help_enable(int on) { s_on = on; }
u32 osk_ui_help_seen(void) { return s_seen; }
void osk_ui_help_set_seen(u32 bits) { s_seen = bits; }
void osk_ui_help_first(OskUiHelp what) {
    char title[96], text[1024];
    if (!s_on || (u32)what >= OSK_HELP_COUNT || s_seen >> what & 1u) return;
    if (!message(k_first[what].form, title, sizeof title, text, sizeof text, k_first[what].menu)) return;
    if (ui_help_box(title, text)) s_seen |= 1u << what;
}
void ui_help_menu(OskUiScreen s) {
    if (s == OSK_UI_LOCK) osk_ui_help_first(OSK_HELP_LOCKPICKING);
    else if (s == OSK_UI_BARTER) osk_ui_help_first(OSK_HELP_BARTER);
    else if (s == OSK_UI_MAP) osk_ui_help_first(OSK_HELP_WORLD_MAP);
    else if (s == OSK_UI_PAUSE) osk_ui_help_first(OSK_HELP_JOURNAL);
}
void ui_help_bench(u32 keyword) {
    static const struct { u32 keyword; OskUiHelp what; } k[] = {
        {0x88105, OSK_HELP_FORGE}, {0xF46CE, OSK_HELP_FORGE}, {0xA5CB3, OSK_HELP_COOKING}, {0xA5CCE, OSK_HELP_SMELTER}, {0x7866A, OSK_HELP_TANNING},
        {0x88108, OSK_HELP_GRINDSTONE}, {0xADB78, OSK_HELP_WORKBENCH},
    };
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k); i++)
        if (k[i].keyword == keyword) osk_ui_help_first(k[i].what);
}
