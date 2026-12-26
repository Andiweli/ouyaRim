/* Interactive Skyrim LE Developer Console (engine/ui/ui_console.h).
 *
 * Full command parser, output ring buffer, command history, target selection (prid),
 * and callback dispatch for Skyrim LE console commands. Zero allocation per frame. */
#ifndef OSK_UI_CONSOLE_H
#define OSK_UI_CONSOLE_H

#include <osk/types.h>
#include "platform/input.h"
#include "ui/ui.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_CONSOLE_LOG_LINES 128u
#define OSK_CONSOLE_LINE_LEN 128u
#define OSK_CONSOLE_HIST_MAX 16u
#define OSK_CONSOLE_INPUT_LEN 128u
#define OSK_CONSOLE_MAX_ARGS 8u
#define OSK_CONSOLE_ARG_LEN 64u

/* Callbacks implemented by the app layer (any may be NULL: its commands then say that they are not
 * available, and do nothing). Commands are named by their short name, whichever name was typed. */
typedef struct OskConsoleCallbacks {
    void *user;
    int (*coc)(void *user, const char *cell_name);
    int (*toggle_flag)(void *user, const char *flag_name, int *out_state); /* tgm, tcl, tm ..: 0 = this game cannot */
    int (*add_item)(void *user, u32 target_ref, u32 item_form, s32 count); /* player.additem / removeitem (count < 0) */
    int (*add_spell)(void *user, u32 target_ref, u32 spell_form);
    int (*add_perk)(void *user, u32 target_ref, u32 perk_form);
    int (*set_level)(void *user, u32 target_ref, s32 level);
    int (*adv_skill)(void *user, const char *skill_name, f32 amount);
    /* op: 0=getav, 1=setav, 2=modav, 3=forceav */
    int (*actor_value)(void *user, u32 target_ref, int op, const char *av_name, f32 value, f32 *out_value);
    int (*set_stage)(void *user, const char *quest_id, s32 stage);
    int (*get_stage)(void *user, const char *quest_id, s32 *out_stage);
    int (*sqt)(void *user, char *out_buf, u32 cap);
    int (*complete_quest)(void *user, const char *quest_id);
    int (*show_race_menu)(void *user);
    int (*move_to)(void *user, u32 mover_ref, u32 dest_ref);
    int (*kill)(void *user, u32 target_ref);
    int (*resurrect)(void *user, u32 target_ref);
    int (*set_scale)(void *user, u32 target_ref, f32 scale);
    int (*get_scale)(void *user, u32 target_ref, f32 *out_scale);
    int (*tmm)(void *user, int show, int discovered, int fast_travel);
    int (*set_lock)(void *user, u32 target_ref, int locked, s32 level);
    int (*set_enabled)(void *user, u32 target_ref, int enabled);
    int (*set_fov)(void *user, f32 world_fov, f32 first_person_fov);
    int (*set_global)(void *user, const char *global_name, f32 value);
    int (*save_game)(void *user, const char *name);
    int (*load_game)(void *user, const char *name);
    int (*quit_game)(void *user);
    /* Every other command. `ref` is the picked or prefixed reference (the player when none), argv its arguments, a form
     * given as an editor id already as its hexadecimal id where the command takes a form. `out`: what to print, lines
     * split by \n. 1 done, 0 failed, -1 this game has no such thing. */
    int (*command)(void *user, const char *cmd, u32 ref, int argc, const char *const argv[], char *out, u32 cap);
} OskConsoleCallbacks;

void osk_console_init(void);
void osk_console_set_callbacks(const OskConsoleCallbacks *cb);

/* Open / close / toggle interactive console overlay. */
void osk_console_open(int open);
void osk_console_toggle(void);
int osk_console_is_open(void);

/* Target reference selection (prid). 0 = none selected (defaults to player for player-applicable cmds). */
void osk_console_set_target(u32 ref_form_id);
u32 osk_console_target(void);

/* Execute a single Skyrim LE console command line. Returns 1 = done, 0 = error / unknown / not available. */
int osk_console_exec(const char *cmdline);

/* Feed text character or control key (host keyboard or Vita IME/OSK). */
void osk_console_char(char ch);
void osk_console_set_input(const char *text);
const char *osk_console_input(void);

/* Update & render interactive overlay (on-screen D-pad picker + log ring buffer). */
void osk_console_update(const OskInput *in, f32 dt);
void osk_console_draw(const OskUiDraw *d);

/* Output ring buffer inspection (0 = newest line, count - 1 = oldest). */
void osk_console_print(const char *fmt, ...);
u32 osk_console_log_count(void);
const char *osk_console_log_line(u32 age_from_newest);
void osk_console_clear_log(void);

/* Built-in state flags (updated even when no app callback is registered, for queries & tests). */
int osk_console_flag(const char *flag_name); /* tgm, tcl, tfc, tai .. (or their long names) */
/* The short name of a command given by any of its names (letter case aside), NULL = no such command. */
const char *osk_console_command(const char *name);

#ifdef __cplusplus
}
#endif

#endif
