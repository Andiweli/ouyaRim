/* Interactive Skyrim LE Developer Console implementation (see ui_console.h). */
#include "ui/ui_console.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "ui/ui_internal.h"

#define PLAYER_REF 0x00000014u

typedef struct ConsoleCmdHelp {
    const char *name;
    const char *usage;
} ConsoleCmdHelp;

static const ConsoleCmdHelp k_help[] = {
    {"coc", "coc <cell_edid> - Center on cell"},
    {"tgm", "tgm - Toggle God Mode"},
    {"tcl", "tcl - Toggle Collision"},
    {"tfc", "tfc - Toggle Freefly Camera"},
    {"tai", "tai - Toggle AI"},
    {"tcai", "tcai - Toggle Combat AI"},
    {"prid", "prid <ref_id> - Pick reference by ID"},
    {"additem", "player.additem <form_id> [count] - Add item"},
    {"removeitem", "player.removeitem <form_id> [count] - Remove item"},
    {"addspell", "player.addspell <form_id> - Teach spell"},
    {"addperk", "player.addperk <form_id> - Add perk"},
    {"setlevel", "player.setlevel <level> - Set player level"},
    {"advskill", "advskill <skill> <amount> - Advance skill XP"},
    {"setav", "setav <av> <value> - Set actor value"},
    {"modav", "modav <av> <delta> - Modify actor value"},
    {"forceav", "forceav <av> <value> - Force actor value"},
    {"getav", "getav <av> - Query actor value"},
    {"setstage", "setstage <quest> <stage> - Set quest stage"},
    {"getstage", "getstage <quest> - Get quest stage"},
    {"sqt", "sqt - Show current quest targets"},
    {"completequest", "completequest <quest> - Complete quest"},
    {"showracemenu", "showracemenu - Open character creator"},
    {"moveto", "moveto <ref_id> - Move target to reference"},
    {"kill", "kill - Kill selected target"},
    {"resurrect", "resurrect - Resurrect selected target"},
    {"setscale", "setscale <scale> - Set target scale"},
    {"getscale", "getscale - Get target scale"},
    {"tmm", "tmm <0|1> [0|1] [0|1] - Toggle map markers"},
    {"unlock", "unlock - Unlock selected lock"},
    {"lock", "lock [level] - Lock selected target"},
    {"disable", "disable - Disable selected reference"},
    {"enable", "enable - Enable selected reference"},
    {"fov", "fov <world_deg> [1st_deg] - Set field of view"},
    {"set", "set <global> to <value> - Set global / timescale"},
    {"help", "help [filter] - List commands"},
    {"save", "save [name] - Save game"},
    {"load", "load [name] - Load game"},
    {"qqq", "qqq - Fast quit"},
};

static const char *const k_presets[] = {
    "tgm", "tcl", "tfc", "tai", "tcai", "tmm 1", "showracemenu",
    "set timescale to 20", "player.additem f 1000", "unlock", "help"
};

static struct {
    int open;
    u32 target_ref;
    OskConsoleCallbacks cb;
    /* output ring buffer */
    char log[OSK_CONSOLE_LOG_LINES][OSK_CONSOLE_LINE_LEN];
    u32 log_head; /* next write index */
    u32 log_count;
    /* command history */
    char hist[OSK_CONSOLE_HIST_MAX][OSK_CONSOLE_INPUT_LEN];
    u32 hist_count;
    int hist_pos;
    /* current input line */
    char input[OSK_CONSOLE_INPUT_LEN];
    u32 input_len;
    /* Vita D-pad quick preset selector when no hardware keyboard */
    int preset_sel;
    /* built-in toggle flags */
    int f_tgm, f_tcl, f_tfc, f_tai, f_tcai;
} C;

void osk_console_init(void) {
    memset(&C, 0, sizeof C);
    C.hist_pos = -1;
}

void osk_console_set_callbacks(const OskConsoleCallbacks *cb) {
    if (cb) C.cb = *cb;
    else memset(&C.cb, 0, sizeof C.cb);
}

void osk_console_open(int open) {
    C.open = open != 0;
    C.hist_pos = -1;
}

void osk_console_toggle(void) { osk_console_open(!C.open); }
int osk_console_is_open(void) { return C.open; }

void osk_console_set_target(u32 ref_form_id) { C.target_ref = ref_form_id; }
u32 osk_console_target(void) { return C.target_ref; }

void osk_console_clear_log(void) {
    C.log_head = 0;
    C.log_count = 0;
}

void osk_console_print(const char *fmt, ...) {
    char buf[OSK_CONSOLE_LINE_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    snprintf(C.log[C.log_head], OSK_CONSOLE_LINE_LEN, "%s", buf);
    C.log_head = (C.log_head + 1u) % OSK_CONSOLE_LOG_LINES;
    if (C.log_count < OSK_CONSOLE_LOG_LINES) C.log_count++;
}

u32 osk_console_log_count(void) { return C.log_count; }

const char *osk_console_log_line(u32 age_from_newest) {
    if (age_from_newest >= C.log_count) return "";
    u32 idx = (C.log_head + OSK_CONSOLE_LOG_LINES - 1u - age_from_newest) % OSK_CONSOLE_LOG_LINES;
    return C.log[idx];
}

int osk_console_flag(const char *flag_name) {
    if (!flag_name) return 0;
    if (!strcasecmp(flag_name, "tgm")) return C.f_tgm;
    if (!strcasecmp(flag_name, "tcl")) return C.f_tcl;
    if (!strcasecmp(flag_name, "tfc")) return C.f_tfc;
    if (!strcasecmp(flag_name, "tai")) return C.f_tai;
    if (!strcasecmp(flag_name, "tcai")) return C.f_tcai;
    return 0;
}

static int *flag_ptr(const char *name) {
    if (!strcasecmp(name, "tgm")) return &C.f_tgm;
    if (!strcasecmp(name, "tcl")) return &C.f_tcl;
    if (!strcasecmp(name, "tfc")) return &C.f_tfc;
    if (!strcasecmp(name, "tai")) return &C.f_tai;
    if (!strcasecmp(name, "tcai")) return &C.f_tcai;
    return NULL;
}

static int parse_hex_u32(const char *s, u32 *out) {
    if (!s || !*s) return 0;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (end == s || *end != '\0') return 0;
    *out = (u32)v;
    return 1;
}

static int parse_int_s32(const char *s, s32 *out) {
    if (!s || !*s) return 0;
    char *end = NULL;
    long v = strtol(s, &end, 0);
    if (end == s || *end != '\0') return 0;
    *out = (s32)v;
    return 1;
}

static int parse_f32(const char *s, f32 *out) {
    if (!s || !*s) return 0;
    char *end = NULL;
    float v = strtof(s, &end);
    if (end == s || *end != '\0') return 0;
    *out = v;
    return 1;
}

static int ci_contains(const char *hay, const char *needle) {
    if (!needle || !*needle) return 1;
    if (!hay) return 0;
    size_t nlen = strlen(needle);
    for (; *hay; hay++)
        if (strncasecmp(hay, needle, nlen) == 0) return 1;
    return 0;
}

static int tokenize(const char *line, char toks[8][64]) {
    int n = 0;
    const char *p = line;
    while (*p && n < 8) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p || *p == ';') break;
        char *dst = toks[n];
        int len = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"' && len < 63) dst[len++] = *p++;
            if (*p == '"') p++;
        } else {
            while (*p && !isspace((unsigned char)*p) && *p != ';' && len < 63) dst[len++] = *p++;
        }
        dst[len] = '\0';
        n++;
    }
    return n;
}

static void push_history(const char *line) {
    if (!line || !line[0]) return;
    if (C.hist_count > 0 && strcmp(C.hist[(C.hist_count - 1u) % OSK_CONSOLE_HIST_MAX], line) == 0) return;
    snprintf(C.hist[C.hist_count % OSK_CONSOLE_HIST_MAX], OSK_CONSOLE_INPUT_LEN, "%s", line);
    C.hist_count++;
    C.hist_pos = -1;
}

int osk_console_exec(const char *cmdline) {
    if (!cmdline) return 0;
    while (*cmdline && isspace((unsigned char)*cmdline)) cmdline++;
    if (!*cmdline) return 0;
    push_history(cmdline);
    osk_console_print("> %s", cmdline);

    char tok[8][64];
    int ntok = tokenize(cmdline, tok);
    if (ntok <= 0) return 0;

    /* Split optional prefix: "player.additem" or "00013478.kill" */
    u32 ref = C.target_ref;
    int explicit_player = 0;
    const char *cmd = tok[0];
    const char *dot = strchr(tok[0], '.');
    if (dot) {
        char pfx[64];
        size_t pl = (size_t)(dot - tok[0]);
        if (pl >= sizeof pfx) pl = sizeof pfx - 1;
        memcpy(pfx, tok[0], pl);
        pfx[pl] = '\0';
        if (!strcasecmp(pfx, "player")) {
            ref = PLAYER_REF;
            explicit_player = 1;
        } else {
            u32 parsed_ref = 0;
            if (!parse_hex_u32(pfx, &parsed_ref)) {
                osk_console_print("Invalid reference prefix '%s'", pfx);
                return 0;
            }
            ref = parsed_ref;
        }
        cmd = dot + 1;
    }

    /* prid <ref> */
    if (!strcasecmp(cmd, "prid")) {
        if (ntok < 2) {
            C.target_ref = 0;
            osk_console_print("Target cleared");
            return 1;
        }
        u32 r = 0;
        if (!strcasecmp(tok[1], "player")) r = PLAYER_REF;
        else if (!parse_hex_u32(tok[1], &r)) {
            osk_console_print("Invalid ref ID: %s", tok[1]);
            return 0;
        }
        C.target_ref = r;
        osk_console_print("Target set to %08X", (unsigned)r);
        return 1;
    }

    /* Toggle flags: tgm, tcl, tfc, tai, tcai */
    if (flag_ptr(cmd)) {
        int *fp = flag_ptr(cmd);
        int state = !*fp;
        if (C.cb.toggle_flag) C.cb.toggle_flag(C.cb.user, cmd, &state);
        *fp = state != 0;
        osk_console_print("%s -> %s", cmd, *fp ? "ON" : "OFF");
        return 1;
    }

    /* coc <cell> */
    if (!strcasecmp(cmd, "coc")) {
        if (ntok < 2) { osk_console_print("Usage: coc <cell>"); return 0; }
        int ok = C.cb.coc ? C.cb.coc(C.cb.user, tok[1]) : 1;
        osk_console_print(ok ? "Teleporting to %s" : "Unknown cell: %s", tok[1]);
        return ok;
    }

    /* additem / removeitem */
    if (!strcasecmp(cmd, "additem") || !strcasecmp(cmd, "removeitem")) {
        const int is_remove = !strcasecmp(cmd, "removeitem");
        if (ntok < 2) { osk_console_print("Usage: %s <form_id> [count]", cmd); return 0; }
        u32 form = 0;
        if (!parse_hex_u32(tok[1], &form)) { osk_console_print("Invalid form ID: %s", tok[1]); return 0; }
        s32 count = 1;
        if (ntok >= 3 && !parse_int_s32(tok[2], &count)) { osk_console_print("Invalid count: %s", tok[2]); return 0; }
        if (count < 1) count = 1;
        const u32 target = ref ? ref : PLAYER_REF;
        const s32 delta = is_remove ? -count : count;
        int ok = C.cb.add_item ? C.cb.add_item(C.cb.user, target, form, delta) : 1;
        osk_console_print(ok ? "%s %d x %08X (%08X)" : "Failed: %s %08X", is_remove ? "Removed" : "Added",
                          (int)count, (unsigned)form, (unsigned)target);
        return ok;
    }

    /* addspell / addperk / setlevel */
    if (!strcasecmp(cmd, "addspell")) {
        u32 form = 0;
        if (ntok < 2 || !parse_hex_u32(tok[1], &form)) { osk_console_print("Usage: addspell <form_id>"); return 0; }
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.add_spell ? C.cb.add_spell(C.cb.user, target, form) : 1;
        osk_console_print(ok ? "Added spell %08X" : "Failed to add spell %08X", (unsigned)form);
        return ok;
    }
    if (!strcasecmp(cmd, "addperk")) {
        u32 form = 0;
        if (ntok < 2 || !parse_hex_u32(tok[1], &form)) { osk_console_print("Usage: addperk <form_id>"); return 0; }
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.add_perk ? C.cb.add_perk(C.cb.user, target, form) : 1;
        osk_console_print(ok ? "Added perk %08X" : "Failed to add perk %08X", (unsigned)form);
        return ok;
    }
    if (!strcasecmp(cmd, "setlevel")) {
        s32 lvl = 1;
        if (ntok < 2 || !parse_int_s32(tok[1], &lvl) || lvl < 1) { osk_console_print("Usage: setlevel <level>"); return 0; }
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.set_level ? C.cb.set_level(C.cb.user, target, lvl) : 1;
        osk_console_print(ok ? "Level set to %d" : "Failed to set level", (int)lvl);
        return ok;
    }

    /* advskill <skill> <amount> */
    if (!strcasecmp(cmd, "advskill")) {
        f32 amt = 0.0f;
        if (ntok < 3 || !parse_f32(tok[2], &amt)) { osk_console_print("Usage: advskill <skill> <amount>"); return 0; }
        int ok = C.cb.adv_skill ? C.cb.adv_skill(C.cb.user, tok[1], amt) : 1;
        osk_console_print(ok ? "Advanced %s by %.1f" : "Unknown skill: %s", tok[1], (double)amt);
        return ok;
    }

    /* getav / setav / modav / forceav */
    if (!strcasecmp(cmd, "getav") || !strcasecmp(cmd, "setav") || !strcasecmp(cmd, "modav") || !strcasecmp(cmd, "forceav")) {
        const int op = !strcasecmp(cmd, "getav") ? 0 : !strcasecmp(cmd, "setav") ? 1 : !strcasecmp(cmd, "modav") ? 2 : 3;
        if (ntok < (op == 0 ? 2 : 3)) { osk_console_print("Usage: %s <av>%s", cmd, op ? " <val>" : ""); return 0; }
        f32 val = 0.0f, out_v = 0.0f;
        if (op != 0 && !parse_f32(tok[2], &val)) { osk_console_print("Invalid value: %s", tok[2]); return 0; }
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.actor_value ? C.cb.actor_value(C.cb.user, target, op, tok[1], val, &out_v) : 1;
        if (!ok) { osk_console_print("Unknown actor value: %s", tok[1]); return 0; }
        if (op == 0) osk_console_print("%s = %.2f", tok[1], (double)out_v);
        else osk_console_print("%s %s -> %.2f", cmd, tok[1], (double)(C.cb.actor_value ? out_v : val));
        return 1;
    }

    /* setstage / getstage / sqt / completequest */
    if (!strcasecmp(cmd, "setstage")) {
        s32 stg = 0;
        if (ntok < 3 || !parse_int_s32(tok[2], &stg)) { osk_console_print("Usage: setstage <quest> <stage>"); return 0; }
        int ok = C.cb.set_stage ? C.cb.set_stage(C.cb.user, tok[1], stg) : 1;
        osk_console_print(ok ? "Quest %s stage -> %d" : "Unknown quest: %s", tok[1], (int)stg);
        return ok;
    }
    if (!strcasecmp(cmd, "getstage")) {
        if (ntok < 2) { osk_console_print("Usage: getstage <quest>"); return 0; }
        s32 stg = 0;
        int ok = C.cb.get_stage ? C.cb.get_stage(C.cb.user, tok[1], &stg) : 1;
        osk_console_print(ok ? "GetStage %s >> %d" : "Unknown quest: %s", tok[1], (int)stg);
        return ok;
    }
    if (!strcasecmp(cmd, "sqt")) {
        char buf[256] = "No active quest targets.";
        if (C.cb.sqt) C.cb.sqt(C.cb.user, buf, sizeof buf);
        osk_console_print("%s", buf);
        return 1;
    }
    if (!strcasecmp(cmd, "completequest")) {
        if (ntok < 2) { osk_console_print("Usage: completequest <quest>"); return 0; }
        int ok = C.cb.complete_quest ? C.cb.complete_quest(C.cb.user, tok[1]) : 1;
        osk_console_print(ok ? "Completed quest %s" : "Unknown quest: %s", tok[1]);
        return ok;
    }

    /* showracemenu */
    if (!strcasecmp(cmd, "showracemenu")) {
        int ok = C.cb.show_race_menu ? C.cb.show_race_menu(C.cb.user) : 1;
        osk_console_print("Opening RaceMenu");
        return ok;
    }

    /* moveto */
    if (!strcasecmp(cmd, "moveto")) {
        u32 dest = 0;
        if (ntok < 2) { osk_console_print("Usage: moveto <ref_id>"); return 0; }
        if (!strcasecmp(tok[1], "player")) dest = PLAYER_REF;
        else if (!parse_hex_u32(tok[1], &dest)) { osk_console_print("Invalid ref ID: %s", tok[1]); return 0; }
        const u32 mover = (explicit_player || !ref) ? PLAYER_REF : ref;
        int ok = C.cb.move_to ? C.cb.move_to(C.cb.user, mover, dest) : 1;
        osk_console_print(ok ? "Moved %08X to %08X" : "MoveTo failed", (unsigned)mover, (unsigned)dest);
        return ok;
    }

    /* kill / resurrect */
    if (!strcasecmp(cmd, "kill")) {
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.kill ? C.cb.kill(C.cb.user, target) : 1;
        osk_console_print(ok ? "Killed %08X" : "Kill failed", (unsigned)target);
        return ok;
    }
    if (!strcasecmp(cmd, "resurrect")) {
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.resurrect ? C.cb.resurrect(C.cb.user, target) : 1;
        osk_console_print(ok ? "Resurrected %08X" : "Resurrect failed", (unsigned)target);
        return ok;
    }

    /* setscale / getscale */
    if (!strcasecmp(cmd, "setscale")) {
        f32 sc = 1.0f;
        if (ntok < 2 || !parse_f32(tok[1], &sc) || sc <= 0.0f) { osk_console_print("Usage: setscale <float>"); return 0; }
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.set_scale ? C.cb.set_scale(C.cb.user, target, sc) : 1;
        osk_console_print(ok ? "Scale(%08X) = %.2f" : "SetScale failed", (unsigned)target, (double)sc);
        return ok;
    }
    if (!strcasecmp(cmd, "getscale")) {
        f32 sc = 1.0f;
        const u32 target = ref ? ref : PLAYER_REF;
        int ok = C.cb.get_scale ? C.cb.get_scale(C.cb.user, target, &sc) : 1;
        osk_console_print(ok ? "GetScale(%08X) >> %.2f" : "GetScale failed", (unsigned)target, (double)sc);
        return ok;
    }

    /* tmm <show> [discovered] [fast_travel] */
    if (!strcasecmp(cmd, "tmm")) {
        s32 show = 1, disc = 1, ft = 1;
        if (ntok < 2 || !parse_int_s32(tok[1], &show)) { osk_console_print("Usage: tmm <0|1> [0|1] [0|1]"); return 0; }
        if (ntok >= 3) parse_int_s32(tok[2], &disc);
        if (ntok >= 4) parse_int_s32(tok[3], &ft);
        osk_ui_map_show_all(show != 0);
        int ok = C.cb.tmm ? C.cb.tmm(C.cb.user, show != 0, disc != 0, ft != 0) : 1;
        osk_console_print("Map markers: show=%d discovered=%d", (int)(show != 0), (int)(disc != 0));
        return ok;
    }

    /* unlock / lock [level] */
    if (!strcasecmp(cmd, "unlock") || !strcasecmp(cmd, "lock")) {
        const int is_lock = !strcasecmp(cmd, "lock");
        s32 lvl = 50;
        if (is_lock && ntok >= 2) parse_int_s32(tok[1], &lvl);
        int ok = C.cb.set_lock ? C.cb.set_lock(C.cb.user, ref, is_lock, lvl) : 1;
        osk_console_print(ok ? (is_lock ? "Locked %08X (level %d)" : "Unlocked %08X") : "Lock op failed",
                          (unsigned)ref, (int)lvl);
        return ok;
    }

    /* disable / enable */
    if (!strcasecmp(cmd, "disable") || !strcasecmp(cmd, "enable")) {
        const int en = !strcasecmp(cmd, "enable");
        int ok = C.cb.set_enabled ? C.cb.set_enabled(C.cb.user, ref, en) : 1;
        osk_console_print(ok ? "%s %08X" : "Enable/Disable failed", en ? "Enabled" : "Disabled", (unsigned)ref);
        return ok;
    }

    /* fov <world> [first] */
    if (!strcasecmp(cmd, "fov")) {
        f32 wf = 65.0f, fp = 0.0f;
        if (ntok < 2 || !parse_f32(tok[1], &wf)) { osk_console_print("Usage: fov <world_deg> [1st_deg]"); return 0; }
        if (ntok >= 3) parse_f32(tok[2], &fp);
        int ok = C.cb.set_fov ? C.cb.set_fov(C.cb.user, wf, fp) : 1;
        osk_console_print("FOV -> %.1f", (double)wf);
        return ok;
    }

    /* set <global> to <val> (including set timescale to <val>) */
    if (!strcasecmp(cmd, "set")) {
        f32 val = 0.0f;
        int val_idx = (ntok >= 4 && !strcasecmp(tok[2], "to")) ? 3 : (ntok >= 3 ? 2 : -1);
        if (val_idx < 0 || !parse_f32(tok[val_idx], &val)) {
            osk_console_print("Usage: set <global> to <value>");
            return 0;
        }
        if (!strcasecmp(tok[1], "timescale")) {
            osk_ui_settings()->timescale = val;
        }
        int ok = C.cb.set_global ? C.cb.set_global(C.cb.user, tok[1], val) : 1;
        osk_console_print("Global %s = %.3f", tok[1], (double)val);
        return ok;
    }

    /* help [filter] */
    if (!strcasecmp(cmd, "help")) {
        const char *flt = ntok >= 2 ? tok[1] : NULL;
        int shown = 0;
        for (u32 i = 0; i < OSK_ARRAY_COUNT(k_help); i++) {
            if (!flt || ci_contains(k_help[i].name, flt) || ci_contains(k_help[i].usage, flt)) {
                osk_console_print("  %s", k_help[i].usage);
                shown++;
            }
        }
        if (!shown) osk_console_print("No commands matching '%s'", flt);
        return 1;
    }

    /* save / load / qqq */
    if (!strcasecmp(cmd, "save")) {
        const char *nm = ntok >= 2 ? tok[1] : "quicksave";
        int ok = C.cb.save_game ? C.cb.save_game(C.cb.user, nm) : 1;
        osk_console_print(ok ? "Saving '%s'..." : "Save failed", nm);
        return ok;
    }
    if (!strcasecmp(cmd, "load")) {
        const char *nm = ntok >= 2 ? tok[1] : "quicksave";
        int ok = C.cb.load_game ? C.cb.load_game(C.cb.user, nm) : 1;
        osk_console_print(ok ? "Loading '%s'..." : "Load failed", nm);
        return ok;
    }
    if (!strcasecmp(cmd, "qqq")) {
        osk_console_print("Quitting...");
        if (C.cb.quit_game) C.cb.quit_game(C.cb.user);
        return 1;
    }

    osk_console_print("Script command \"%s\" not found.", cmd);
    return 0;
}

void osk_console_char(char ch) {
    if (ch == '\r' || ch == '\n') {
        if (C.input_len > 0) {
            char copy[OSK_CONSOLE_INPUT_LEN];
            snprintf(copy, sizeof copy, "%s", C.input);
            C.input[0] = '\0';
            C.input_len = 0;
            osk_console_exec(copy);
        }
        return;
    }
    if (ch == '\b' || ch == 127) {
        if (C.input_len > 0) C.input[--C.input_len] = '\0';
        return;
    }
    if ((unsigned char)ch >= 32 && (unsigned char)ch < 127 && C.input_len + 1u < OSK_CONSOLE_INPUT_LEN) {
        C.input[C.input_len++] = ch;
        C.input[C.input_len] = '\0';
    }
}

void osk_console_set_input(const char *text) {
    if (!text) { C.input[0] = '\0'; C.input_len = 0; return; }
    snprintf(C.input, sizeof C.input, "%s", text);
    C.input_len = (u32)strlen(C.input);
}

const char *osk_console_input(void) { return C.input; }

void osk_console_update(const OskInput *in, f32 dt) {
    (void)dt;
    if (!C.open || !in) return;
    const u32 p = in->pressed;
    if (p & (OSK_BTN_CIRCLE | OSK_BTN_SELECT)) {
        C.open = 0;
        return;
    }
    const int np = (int)OSK_ARRAY_COUNT(k_presets);
    if (p & OSK_BTN_LEFT) C.preset_sel = (C.preset_sel + np - 1) % np;
    if (p & OSK_BTN_RIGHT) C.preset_sel = (C.preset_sel + 1) % np;
    if (p & OSK_BTN_UP && C.hist_count > 0) {
        const int maxh = (int)(C.hist_count < OSK_CONSOLE_HIST_MAX ? C.hist_count : OSK_CONSOLE_HIST_MAX);
        if (C.hist_pos + 1 < maxh) C.hist_pos++;
        u32 idx = (C.hist_count - 1u - (u32)C.hist_pos) % OSK_CONSOLE_HIST_MAX;
        osk_console_set_input(C.hist[idx]);
    }
    if (p & OSK_BTN_DOWN && C.hist_pos >= 0) {
        C.hist_pos--;
        if (C.hist_pos < 0) osk_console_set_input("");
        else {
            u32 idx = (C.hist_count - 1u - (u32)C.hist_pos) % OSK_CONSOLE_HIST_MAX;
            osk_console_set_input(C.hist[idx]);
        }
    }
    if (p & OSK_BTN_TRIANGLE) osk_console_set_input(k_presets[C.preset_sel]);
    if (p & OSK_BTN_CROSS) {
        if (C.input_len == 0) osk_console_set_input(k_presets[C.preset_sel]);
        osk_console_char('\n');
    }
}

void osk_console_draw(const OskUiDraw *d) {
    if (!C.open || !d || !d->text) return;
    const int x = 24, y0 = 260, cols = 76, rows = 15;
    ui_panel(d, x, y0, cols, rows, 2);
    char hdr[96];
    if (C.target_ref) snprintf(hdr, sizeof hdr, "CONSOLE  [TARGET %08X]   PRESET: %s", (unsigned)C.target_ref, k_presets[C.preset_sel]);
    else snprintf(hdr, sizeof hdr, "CONSOLE  [NO TARGET]   PRESET: %s", k_presets[C.preset_sel]);
    char san[96];
    osk_ui_sanitize(san, sizeof san, hdr);
    d->text(d->user, x + 8, y0 + 4, 0xff80e8ffu, san);
    /* Show up to 11 newest log lines from top to bottom */
    const u32 vis = C.log_count < 11u ? C.log_count : 11u;
    for (u32 i = 0; i < vis; i++) {
        const u32 age = vis - 1u - i;
        osk_ui_sanitize(san, sizeof san, osk_console_log_line(age));
        d->text(d->user, x + 8, y0 + (int)(1 + i) * UI_LH + 4, 0xffffffffu, san);
    }
    char prompt[96];
    snprintf(prompt, sizeof prompt, "> %.70s_", C.input);
    osk_ui_sanitize(san, sizeof san, prompt);
    d->text(d->user, x + 8, y0 + 12 * UI_LH + 6, 0xff40d0ffu, san);
    d->text(d->user, x + 8, y0 + 13 * UI_LH + 6, 0xff909090u, "$; PRESET   ^ LOAD   ~ EXEC   @& HIST   } CLOSE");
}
